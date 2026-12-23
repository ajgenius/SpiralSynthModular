// Copyright (C) 2003 David Griffiths <dave@pawfal.org>
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif
#include "JackAtomicClock.h"
#include "JackClient.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <algorithm>
#include <pthread.h>
#include <sched.h>
#include <deque>

using namespace Spiral::Core;
using namespace std;

JackClient *JackClient::m_Singleton = NULL;

namespace
{
	pthread_mutex_t ClientLifecycleMutex = PTHREAD_MUTEX_INITIALIZER;
	vector<JackClient *> Clients;

	class ClientLifecycleLock
	{
	public:
		ClientLifecycleLock() { pthread_mutex_lock(&ClientLifecycleMutex); }

		~ClientLifecycleLock() { pthread_mutex_unlock(&ClientLifecycleMutex); }

	};

}

static void ReleasePortList(const char **names)
{
#ifdef HAVE_JACK_FREE
	jack_free(names);
#else
	free(names);
#endif
}

namespace Spiral
{
namespace Core
{
struct JackSession
{
	enum { MaxGroups = 256 };
	const void *owner;
	JackClient clock;
	JackClient *members[MaxGroups];
	SSMCompat::Atomic<JackClient *> running[MaxGroups];
	SSMCompat::Atomic<unsigned> readers, limit;
	string name;
	bool pumping;
	SSMCompat::Atomic<int> prepared;
	double nextTry;

	bool NativeReady() const
	{
		return prepared.load(SSMCompat::Acquire) && clock.IsAttached();
	}

	JackSession(const void *engine, const string &destination):
	    owner(engine), readers(0), limit(0), name(destination), pumping(false), prepared(0), nextTry(0)
	{
		memset(members, 0, sizeof(members));
	}

	static void Run(void *context, unsigned frames)
	{
		JackSession &s = *static_cast<JackSession *>(context);
		if (!frames)
			return;

		s.readers.fetch_add(1);
		const unsigned limit = s.limit.load(SSMCompat::Acquire);
		for (unsigned i = 0; i < limit; ++i)
		{
			JackClient *group = s.running[i].load();
			if (!group)
				continue;

			group->ClearBuffers(frames);
			group->m_CycleTime = s.clock.m_CycleTime;
			group->m_Timing = s.clock.m_Timing;
			group->m_Timing.InputTime -= group->GetInputLatency();
			group->m_Timing.OutputTime = group->m_CycleTime + group->SnapshotOutputLatency();
			group->m_ProcessFrames = frames;
			if (group->m_Run)
				group->m_Run(group->m_Context, frames);
			group->m_ProcessFrames = 0;
		}

		s.readers.fetch_add(-1);
	}
};
}
}

namespace
{
	pthread_mutex_t SessionMutex = PTHREAD_MUTEX_INITIALIZER;
	vector<JackSession *> Sessions;
	struct RouteRequest
	{
		JackClient *client;
		int port;
		unsigned ticket;
		string peer;
		bool connect, recovery;
	};
	std::deque<RouteRequest> routes;
	pthread_mutex_t routeMutex = PTHREAD_MUTEX_INITIALIZER;
	pthread_cond_t routeIdle = PTHREAD_COND_INITIALIZER;
	JackClient *routing = NULL;

	typedef pair<int, string> CableKey;

	struct Cable
	{
		enum State { Connected, Disconnected, Missing, Remove } state;
		jack_port_id_t source, destination;
		double checkAt;
	};

	typedef map<CableKey, Cable> Cables;

	struct GroupRoutes
	{
		JackClient *clock;
		string endpoint, prefix;
		map<string, int> channels;
		Cables cables;
		double nextRetry;
		bool enabled, needsRecovery;
		GroupRoutes() : clock(NULL), nextRetry(0), enabled(false), needsRecovery(false) {}
	};

	typedef map<JackClient *, GroupRoutes> RouteGroups;
	RouteGroups groups;

	struct RouteLock
	{
		RouteLock()
		{
			pthread_mutex_lock(&routeMutex);
		}

		~RouteLock()
		{
			pthread_mutex_unlock(&routeMutex);
		}
	};

	void ObserveCable(GroupRoutes &group, const string &local, const string &peer,
		jack_port_id_t source, jack_port_id_t destination)
	{
		map<string, int>::const_iterator channel = group.channels.find(local);
		if (channel == group.channels.end())
			return;

		Cable cable = {Cable::Connected, source, destination, 0};
		group.cables[make_pair(channel->second, peer)] = cable;
	}

	struct RetainedGroup
	{
		JackClient *client;
		void (*dispose)(RoutedAudioClient *);
	};
	typedef map<string, RetainedGroup> RetainedGroups;
	map<const void *, RetainedGroups> replacements;

	struct SessionLock
	{
		SessionLock()
		{
			pthread_mutex_lock(&SessionMutex);
		}

		~SessionLock()
		{
			pthread_mutex_unlock(&SessionMutex);
		}
	};
}

static void ReleaseEmptySession(JackSession *s)
{
	if (s->pumping)
		return;

	for (unsigned n = 0; n < s->limit.load(SSMCompat::Relaxed); ++n)
		if (s->members[n])
			return;

	Sessions.erase(remove(Sessions.begin(), Sessions.end(), s), Sessions.end());
	delete s;
}

void JackClient::OnCable(jack_port_id_t source, jack_port_id_t destination, int connected, void *context)
{
	JackClient *clock = static_cast<JackClient *>(context);
	string from, to;
	if (connected)
	{
		jack_port_t *a = jack_port_by_id(clock->m_Client, source);
		jack_port_t *b = jack_port_by_id(clock->m_Client, destination);
		const char *sourceName = a ? jack_port_name(a) : NULL;
		const char *destinationName = b ? jack_port_name(b) : NULL;

		if (!sourceName || !destinationName)
			return;

		from = sourceName;
		to = destinationName;
	}

	RouteLock lock;
	for (RouteGroups::iterator entry = groups.begin(); entry != groups.end(); ++entry)
	{
		GroupRoutes &group = entry->second;
		if (group.clock != clock)
			continue;

		if (connected)
		{
			ObserveCable(group, from, to, source, destination);
			ObserveCable(group, to, from, source, destination);
			continue;
		}

		for (Cables::iterator item = group.cables.begin(); item != group.cables.end();)
		{
			Cables::iterator current = item++;
			Cable &cable = current->second;
			const bool matches = (cable.source == source && cable.destination == destination)
				|| (cable.source == destination && cable.destination == source);
			if (!matches)
				continue;

			if (cable.state == Cable::Remove)
				group.cables.erase(current);
			else if (cable.state == Cable::Connected)
			{
				group.needsRecovery = true;
				cable.state = Cable::Disconnected;
				cable.checkAt = AudioMonotonicTime() + 0.25;
			}
		}
	}
}

void JackClient::OnPortRegistration(jack_port_id_t id, int registered, void *context)
{
	RouteLock lock;
	for (RouteGroups::iterator entry = groups.begin(); entry != groups.end(); ++entry)
	{
		GroupRoutes &group = entry->second;
		if (group.clock != context)
			continue;

		if (registered)
		{
			group.nextRetry = 0;
			continue;
		}

		for (Cables::iterator item = group.cables.begin(); item != group.cables.end();)
		{
			Cables::iterator current = item++;
			Cable &cable = current->second;

			if (cable.source != id && cable.destination != id)
				continue;

			if (cable.state == Cable::Remove)
				group.cables.erase(current);
			else
			{
				group.needsRecovery = true;
				cable.state = Cable::Missing;
				cable.checkAt = 0;
			}
		}
	}
}

static string GroupPortName(const string &prefix, bool output, unsigned channel)
{
	char suffix[32];
	snprintf(suffix, sizeof(suffix), "%s%u", output ? "Out" : "In", channel);
	return prefix + suffix;
}

void JackClient::WatchRoutes(unsigned inputs, unsigned outputs)
{
	const char *clientName = jack_get_client_name(Handle());
	if (!clientName)
		return;

	const string name = string(clientName) + ":";
	RouteLock lock;
	GroupRoutes &group = groups[this];

	if (!group.endpoint.empty() && (group.endpoint != m_Session->name || group.prefix != m_Prefix))
		group.cables.clear();
	group.endpoint = m_Session->name;
	group.prefix = m_Prefix;
	group.clock = &m_Session->clock;
	group.channels.clear();
	for (unsigned n = 0; n < inputs; ++n)
		group.channels[name + GroupPortName(m_Prefix, false, n)] = -1 - int(n);
	for (unsigned n = 0; n < outputs; ++n)
		group.channels[name + GroupPortName(m_Prefix, true, n)] = 1 + int(n);
}

JackClient::RouteList JackClient::SavedRoutes()
{
	RouteLock lock;
	RouteList saved;
	RouteGroups::const_iterator group = groups.find(this);
	if (group == groups.end())
		return saved;

	const Cables &cables = group->second.cables;
	for (Cables::const_iterator i = cables.begin(); i != cables.end(); ++i)
	{
		if (i->second.state != Cable::Remove
			&& (i->second.state != Cable::Disconnected || !group->second.clock || !group->second.clock->IsAttached()))
			saved.insert(i->first);
	}

	return saved;
}

void JackClient::RestoreRoutes(const RouteList &saved)
{
	RouteLock lock;
	GroupRoutes &group = groups[this];
	Cables &cables = group.cables;

	for (Cables::iterator i = cables.begin(); i != cables.end();)
	{
		if (saved.count(i->first))
			++i;
		else if (i->second.state == Cable::Connected || i->second.state == Cable::Remove)
		{
			i->second.state = Cable::Remove;
			++i;
		}
		else
			cables.erase(i++);
	}

	const Cable missing = {Cable::Missing, 0, 0, 0};
	for (RouteList::const_iterator i = saved.begin(); i != saved.end(); ++i)
	{
		if (!i->first || i->first < -MAX_INPUTPORTS || i->first > MAX_OUTPUTPORTS
			|| i->second.empty() || i->second.find(char(0)) != string::npos)
			continue;

		Cables::iterator existing = cables.find(*i);
		if (existing != cables.end() && existing->second.state == Cable::Remove)
			existing->second.state = Cable::Connected;
		else if (existing == cables.end() || existing->second.state != Cable::Connected)
			cables[*i] = missing;
	}

	group.needsRecovery = true;
	group.nextRetry = 0;
}

void JackClient::ForgetRoutes()
{
	RouteLock lock;
	groups.erase(this);
}

static void QueueRecovery()
{
	const double now = AudioMonotonicTime();
	for (RouteGroups::iterator entry = groups.begin(); entry != groups.end(); ++entry)
	{
		GroupRoutes &group = entry->second;
		if (!group.needsRecovery || !group.enabled || now < group.nextRetry
			|| !group.clock || !group.clock->IsAttached())
			continue;

		group.nextRetry = now + 0.25;
		group.needsRecovery = false;
		for (Cables::const_iterator item = group.cables.begin(); item != group.cables.end(); ++item)
		{
			const Cable &cable = item->second;
			if (cable.state == Cable::Connected)
				continue;

			group.needsRecovery = true;
			if (now < cable.checkAt)
				continue;

			const RouteRequest request = {entry->first, item->first.first, 0, item->first.second, true, true};
			routes.push_back(request);
		}
	}
}

void JackClient::RecoverRoute(int port, const string &peer)
{
	ClientLifecycleLock native;
	if (!IsAttached()) return;
	const CableKey key(port, peer);
	const bool present = jack_port_by_name(Handle(), peer.c_str()) != NULL;

	bool connect = true;
	{
		RouteLock lock;
		RouteGroups::iterator group = groups.find(this);

		if (group == groups.end() || !group->second.clock || !IsAttached())
			return;

		Cables &cables = group->second.cables;
		Cables::iterator i = cables.find(key);

		if (i == cables.end() || i->second.state == Cable::Connected
			|| AudioMonotonicTime() < i->second.checkAt)
			return;

		if (i->second.state == Cable::Disconnected && present)
		{
			cables.erase(i);
			return;
		}

		connect = i->second.state != Cable::Remove;
		if (!connect && !present)
		{
			cables.erase(i);
			return;
		}

		if (connect)
			i->second.state = Cable::Missing;
	}

	if (present)
		SetPeerConnected(port < 0, abs(port) - 1, peer, connect);
}

void JackClient::RequestRoutes(int port, unsigned ticket, const string &peer, bool connect)
{
	if (!IsAttached() || port == 0 || port < -64 || port > 64)
		return;

	const RouteRequest request = {this, port, ticket, peer, connect, false};
	pthread_mutex_lock(&routeMutex);
	routes.push_back(request);
	pthread_mutex_unlock(&routeMutex);
}

bool JackClient::TakeRoutes(string &result)
{
	if (!m_HaveRouteReply.load(SSMCompat::Acquire))
		return false;

	pthread_mutex_lock(&routeMutex);
	const bool ready = !m_RouteReply.empty();
	if (ready)
	{
		result.swap(m_RouteReply);
		m_HaveRouteReply.store(0, SSMCompat::Release);
		m_RouteReply.clear();
	}

	pthread_mutex_unlock(&routeMutex);
	return ready;
}

void JackClient::WithdrawRoutes()
{
	pthread_mutex_lock(&routeMutex);
	for (std::deque<RouteRequest>::iterator i = routes.begin(); i != routes.end();)
	{
		if (i->client == this)
			i = routes.erase(i);
		else
			++i;
	}

	RouteGroups::iterator group = groups.find(this);
	if (group != groups.end())
		group->second.enabled = false;
	while (routing == this)
		pthread_cond_wait(&routeIdle, &routeMutex);
	m_HaveRouteReply.store(0, SSMCompat::Release);
	m_RouteReply.clear();
	pthread_mutex_unlock(&routeMutex);
}

void JackClient::ServiceRoutes()
{
	{
		RouteLock lock;
		if (!routing)
			QueueRecovery();
	}
	for (;;)
	{
		pthread_mutex_lock(&routeMutex);
		if (routing || routes.empty())
		{
			pthread_mutex_unlock(&routeMutex);
			return;
		}

		const RouteRequest request = routes.front();
		routes.pop_front();
		routing = request.client;
		pthread_mutex_unlock(&routeMutex);

		const bool input = request.port < 0;
		const int channel = (input ? -request.port : request.port) - 1;
		JackClient *client = request.client;

		if (request.recovery)
		{
			client->RecoverRoute(request.port, request.peer);
			RouteLock lock;
			routing = NULL;
			pthread_cond_broadcast(&routeIdle);
			continue;
		}

		if (!request.peer.empty())
			client->SetPeerConnected(input, channel, request.peer, request.connect);

		vector<string> inputs, outputs;
		client->GetPortNames(inputs, outputs);
		const vector<string> &names = input ? outputs : inputs;
		const vector<string> peers = client->Peers(input, channel);
		char number[32];
		snprintf(number, sizeof(number), "%d %u", request.port, request.ticket);
		string reply(number);
		reply += char(0);
		for (size_t n = 0; n < names.size(); ++n)
		{
			reply += find(peers.begin(), peers.end(), names[n]) == peers.end() ? '+' : '-';
			reply += names[n];
			reply += char(0);
		}

		pthread_mutex_lock(&routeMutex);
		client->m_RouteReply.swap(reply);
		client->m_HaveRouteReply.store(1, SSMCompat::Release);
		routing = NULL;
		pthread_cond_broadcast(&routeIdle);
		pthread_mutex_unlock(&routeMutex);
	}
}

void JackClient::ServiceSessions()
{
	ServiceRoutes();
	for (;;)
	{
		JackSession *s = NULL;
		{
			SessionLock lock;
			const double now = AudioMonotonicTime();

			for (size_t n = 0; n < Sessions.size(); ++n)
			{
				JackSession *candidate = Sessions[n];
				if (!candidate->prepared.load(SSMCompat::Acquire) && !candidate->pumping && candidate->nextTry <= now)
				{
					candidate->pumping = true;
					s = candidate;
					break;
				}
			}
		}

		if (!s)
			return;

		const bool opened = s->clock.Attach(s->name);
		SessionLock lock;
		s->nextTry = AudioMonotonicTime() + 1;
		s->pumping = false;
		s->prepared.store(opened ? 1 : 0, SSMCompat::Release);
		ReleaseEmptySession(s);
	}
}

bool JackClient::WaitingForSession() const
{
	return m_Session && m_DeferOpen && !m_PortsReady;
}

bool JackClient::SessionReady() const
{
	return WaitingForSession() && m_Session->prepared.load(SSMCompat::Acquire);
}

void JackClient::SetPortGroup(const void *owner, const string &prefix, bool deferOpen, bool exactName)
{
	m_Owner = owner;
	m_Prefix = prefix;
	m_DeferOpen = deferOpen;
	m_ExactName = exactName;
}

jack_client_t *JackClient::Handle() const
{
	return m_Session ? m_Session->clock.m_Client : m_Client;
}

bool JackClient::IsAttached() const
{
	return m_Session ? m_PortsReady && m_Session->NativeReady() : __sync_fetch_and_add(&m_Attached, 0) != 0;
}

unsigned long JackClient::GetBufferSize() const
{
	return m_Session ? m_Session->clock.GetBufferSize() : __sync_fetch_and_add(&m_BufferSize, 0);
}

unsigned long JackClient::GetSampleRate() const
{
	return m_Session ? m_Session->clock.GetSampleRate() : __sync_fetch_and_add(&m_SampleRate, 0);
}

void JackClient::BeginReplacement(const void *scope)
{
	SessionLock lock;
	replacements.insert(make_pair(scope, RetainedGroups()));
}

void JackClient::EndReplacement(const void *scope)
{
	RetainedGroups unused;
	{
		SessionLock lock;
		map<const void *, RetainedGroups>::iterator it = replacements.find(scope);
		if (it == replacements.end())
			return;

		unused.swap(it->second);
		replacements.erase(it);
	}

	for (RetainedGroups::iterator it = unused.begin(); it != unused.end(); ++it)
		it->second.dispose(it->second.client);
}

bool JackClient::Retain(const void *scope, const string &key, void (*dispose)(RoutedAudioClient *))
{
	if (!HasPortGroup() || !IsAttached())
		return false;
	{
		SessionLock lock;
		map<const void *, RetainedGroups>::iterator it = replacements.find(scope);
		if (it == replacements.end() || it->second.count(key))
			return false;

		RetainedGroup entry = {this, dispose};
		it->second[key] = entry;
	}

	SuspendPortGroup();
	SetCallback(NULL, NULL);
	for (PortMap::iterator it = m_InputPortMap.begin(); it != m_InputPortMap.end(); ++it)
		it->second.Buffer = NULL;
	for (PortMap::iterator it = m_OutputPortMap.begin(); it != m_OutputPortMap.end(); ++it)
		it->second.Buffer = NULL;
	Start();

	return true;
}

RoutedAudioClient *JackClient::Reclaim(const void *scope, const string &key)
{
	SessionLock lock;
	map<const void *, RetainedGroups>::iterator it = replacements.find(scope);
	if (it == replacements.end())
		return NULL;

	RetainedGroups::iterator entry = it->second.find(key);
	if (entry == it->second.end())
		return NULL;

	JackClient *client = entry->second.client;
	it->second.erase(entry);
	return client;
}

void JackClient::SuspendPortGroup()
{
	if (!m_Session)
		return;

	WithdrawRoutes();
	m_Session->running[m_Slot].store(NULL);
	while (m_Session->readers.load())
		sched_yield();
}

bool JackClient::ResizePortGroup(unsigned inputs, unsigned outputs)
{
	if (!m_Session || !m_Session->NativeReady() || inputs > MAX_INPUTPORTS || outputs > MAX_OUTPUTPORTS)
		return false;

	SuspendPortGroup();
	PortMap *maps[] = {&m_InputPortMap, &m_OutputPortMap};
	const unsigned old[] = {unsigned(m_InputPortMap.size()), unsigned(m_OutputPortMap.size())};
	const unsigned sizes[] = {inputs, outputs};
	WatchRoutes(max(old[0], inputs), max(old[1], outputs));
	bool ok = true;

	for (unsigned dir = 0; ok && dir < 2; ++dir)
	{
		for (unsigned n = old[dir]; n < sizes[dir]; ++n)
		{
			JackPort port;
			port.Name = GroupPortName(m_Prefix, dir != 0, n);
			port.Port = jack_port_register(Handle(), port.Name.c_str(), JACK_DEFAULT_AUDIO_TYPE,
				dir ? JackPortIsOutput : JackPortIsInput, 0);
			if (!port.Port)
			{
				ok = false;
				break;
			}

			(*maps[dir])[int(n)] = port;
		}
	}

	for (unsigned dir = 0; dir < 2; ++dir)
	{
		PortMap &ports = *maps[dir];
		while (ports.size() > (ok ? sizes[dir] : old[dir]))
		{
			PortMap::iterator last = --ports.end();
			jack_port_unregister(Handle(), last->second.Port);
			ports.erase(last);
		}
	}
	{
		RouteLock lock;
		Cables &cables = groups[this].cables;

		for (Cables::iterator i = cables.begin(); i != cables.end();)
		{
			const int port = i->first.first;
			if (port < -int(m_InputPortMap.size()) || port > int(m_OutputPortMap.size()))
				cables.erase(i++);
			else
				++i;
		}
	}

	return ok;
}

bool JackClient::AttachGroup(const string &name, unsigned inputs, unsigned outputs)
{
	{
		SessionLock lock;
		for (size_t n = 0; n < Sessions.size(); ++n)
			if (Sessions[n]->owner == m_Owner && Sessions[n]->name == name &&
			    (!Sessions[n]->prepared.load(SSMCompat::Acquire) || Sessions[n]->NativeReady()))
			{
				m_Session = Sessions[n];
				break;
			}

		if (!m_Session)
		{
			JackSession *s = new JackSession(m_Owner, name);
			s->clock.m_AutoActivate = false;
			s->clock.m_ExactName = m_ExactName;
			if (!m_DeferOpen && !s->clock.Attach(name))
			{
				delete s;
				return false;
			}

			s->prepared.store(m_DeferOpen ? 0 : 1, SSMCompat::Release);
			s->clock.SetCallback(JackSession::Run, s);
			Sessions.push_back(s);
			m_Session = s;
		}

		m_Slot = 0;
		while (m_Slot < JackSession::MaxGroups && m_Session->members[m_Slot])
			++m_Slot;
		if (m_Slot == JackSession::MaxGroups)
		{
			m_Session = NULL;
			return false;
		}

		m_Session->members[m_Slot] = this;
		if (m_Slot >= m_Session->limit.load(SSMCompat::Relaxed))
			m_Session->limit.store(m_Slot + 1, SSMCompat::Release);
	}

	m_InputPortMap.clear();
	m_OutputPortMap.clear();
	if (!m_Session->NativeReady())
		return false;

	if (ResizePortGroup(inputs, outputs))
		return m_PortsReady = true;

	DetachGroup();
	return false;
}

void JackClient::DetachGroup()
{
	SessionLock lock;

	SuspendPortGroup();
	{
		RouteLock routesLock;
		RouteGroups::iterator group = groups.find(this);

		if (group != groups.end())
		{
			group->second.clock = NULL;
			group->second.needsRecovery = true;
			group->second.nextRetry = 0;
			Cables &cables = group->second.cables;

			for (Cables::iterator item = cables.begin(); item != cables.end();)
			{
				if (item->second.state == Cable::Remove)
					cables.erase(item++);
				else
				{
					item->second.state = Cable::Missing;
					++item;
				}
			}
		}
	}

	if (IsAttached())
	{
		for (PortMap::iterator i = m_InputPortMap.begin(); i != m_InputPortMap.end(); ++i)
			jack_port_unregister(Handle(), i->second.Port);
		for (PortMap::iterator i = m_OutputPortMap.begin(); i != m_OutputPortMap.end(); ++i)
			jack_port_unregister(Handle(), i->second.Port);
	}

	m_InputPortMap.clear();
	m_OutputPortMap.clear();
	JackSession *s = m_Session;
	m_Session = NULL;
	m_PortsReady = false;
	s->members[m_Slot] = NULL;
	ReleaseEmptySession(s);
}

JackClient *JackClient::Get()
{
	if (!m_Singleton) m_Singleton = new JackClient;

	return m_Singleton;
}

void JackClient::PackUpAndGoHome()
{
	delete m_Singleton;
	m_Singleton = NULL;
}

JackClient::JackClient() :
	m_Owner(NULL), m_Session(NULL), m_Slot(0), m_DeferOpen(false), m_PortsReady(false), m_ExactName(true),
	  m_HaveRouteReply(0), m_Client(NULL), m_BufferSize(0), m_SampleRate(0), m_Attached(false),
	m_AutoActivate(true), m_Active(false), m_ProcessFrames(0),
	m_CycleTime(0),
	m_NextInputID(0), m_NextOutputID(0), m_Run(NULL), m_Context(NULL)
{
	ClientLifecycleLock lock;
	Clients.push_back(this);
}

JackClient::~JackClient()
{
	WithdrawRoutes();
	if (m_Session)
		DetachGroup();
	ForgetRoutes();
	ClientLifecycleLock lock;
	DetachClient();
	Clients.erase(remove(Clients.begin(), Clients.end(), this), Clients.end());
}

void JackClient::SetCallback(void (*run)(void *, unsigned int), void *context)
{
	m_Run = run;
	m_Context = context;
}

bool JackClient::RegisterPorts(PortMap &ports, bool input)
{
	for (PortMap::iterator i = ports.begin(); i != ports.end(); ++i)
	{
		i->second.Port = jack_port_register(m_Client, i->second.Name.c_str(),
			JACK_DEFAULT_AUDIO_TYPE, input ? JackPortIsInput : JackPortIsOutput, 0);
		if (!i->second.Port) return false;

	}

	return true;
}

bool JackClient::Attach(const string &clientName)
{
	ClientLifecycleLock lock;
	if (IsAttached()) return true;

	// A server shutdown leaves a handle that still needs to be closed.
	DetachClient();
	// A failed open after server shutdown can make libjack discard its
	// remaining clients. Retire every stale handle before attempting it,
	// so another wrapper cannot later close an already destroyed client.
	for (size_t n=0; n<Clients.size(); ++n)
		if (Clients[n]->m_Client && !Clients[n]->IsAttached())
			Clients[n]->DetachClient();

#ifdef HAVE_JACK_CLIENT_OPEN
	m_Client = jack_client_open(clientName.c_str(),
		static_cast<jack_options_t>(JackNoStartServer | (m_ExactName ? JackUseExactName : 0)), NULL);
#else
	m_Client = jack_client_new(clientName.c_str());
#endif
	if (!m_Client) return false;

	m_BufferSize = jack_get_buffer_size(m_Client);
	m_SampleRate = jack_get_sample_rate(m_Client);
	if (jack_set_process_callback(m_Client, Process, this) ||
		jack_set_port_connect_callback(m_Client, OnCable, this) ||
		jack_set_port_registration_callback(m_Client, OnPortRegistration, this) ||
		jack_set_sample_rate_callback(m_Client, OnSRateChange, this) ||
		jack_set_buffer_size_callback(m_Client, OnBufferSizeChange, this))
	{
		DetachClient();
		return false;
	}

	jack_on_shutdown(m_Client, OnJackShutdown, this);
	if (!RegisterPorts(m_InputPortMap, true) || !RegisterPorts(m_OutputPortMap, false))
	{
		DetachClient();
		return false;
	}

	__sync_lock_test_and_set(&m_Attached, 1);
	return !m_AutoActivate || StartClient();
}

void JackClient::Detach()
{
	WithdrawRoutes();
	if (m_Session)
	{
		DetachGroup();
		return;
	}

	ClientLifecycleLock lock;
	DetachClient();
}

void JackClient::DetachClient()
{
	bool notify = IsAttached();
	if (m_Client)
	{
		// Closing waits for process callbacks before releasing native ports.
		jack_client_close(m_Client);
		m_Client = NULL;
	}

	__sync_lock_test_and_set(&m_Attached, 0);
	m_Active = false;
	m_ProcessFrames = 0;
	for (PortMap::iterator i = m_InputPortMap.begin(); i != m_InputPortMap.end(); ++i)
	{
		i->second.Port = NULL;
		i->second.Buffer = NULL;
	}

	for (PortMap::iterator i = m_OutputPortMap.begin(); i != m_OutputPortMap.end(); ++i)
	{
		i->second.Port = NULL;
		i->second.Buffer = NULL;
	}

	if (notify && m_Run) m_Run(m_Context, 0);

}

void JackClient::ClearBuffers(unsigned frames)
{
	for (PortMap::iterator i = m_InputPortMap.begin(); i != m_InputPortMap.end(); ++i)
	{
		JackPort &port = i->second;
		if (!port.Buffer || !port.Port) continue;

		if (frames <= port.Frames && jack_port_connected(port.Port))
			memcpy(port.Buffer, jack_port_get_buffer(port.Port, frames), sizeof(float) * frames);

		else
			memset(port.Buffer, 0, sizeof(float) * port.Frames);
	}

	for (PortMap::iterator i = m_OutputPortMap.begin(); i != m_OutputPortMap.end(); ++i)
	{
		JackPort &port = i->second;
		if (!port.Port) continue;

		float *output = static_cast<float *>(jack_port_get_buffer(port.Port, frames));
		if (port.Buffer && frames <= port.Frames)
			memcpy(output, port.Buffer, sizeof(float) * frames);

		else
			memset(output, 0, sizeof(float) * frames);
	}
}

const AtomicClock &JackClient::Clock() const
{
	return JackAtomicClock::Get();
}

int JackClient::Process(jack_nframes_t frames, void *context)
{
	JackClient *client = static_cast<JackClient *>(context);
	client->ClearBuffers(frames);

	__sync_lock_test_and_set(&client->m_BufferSize, frames);
	const double rate = client->GetSampleRate();
	client->m_Timing.Frames = frames;
	client->m_Timing.SampleRate = rate;
	client->m_Timing.Valid = rate > 0;
	client->m_Timing.Step = rate > 0 ? 1 / rate : 0;
	client->m_Timing.CallbackTime = AudioMonotonicTime();
	client->m_Timing.Frame = JackAtomicClock::Get().Cycle(jack_last_frame_time(client->m_Client), rate,
		client->m_Timing.CallbackTime);
	client->m_CycleTime = rate > 0 ? client->m_Timing.Frame / rate : 0;
	client->m_Timing.InputTime = client->m_CycleTime - client->GetInputLatency();
	client->m_Timing.OutputTime = client->m_CycleTime + client->SnapshotOutputLatency();
	client->m_ProcessFrames = frames;
	if (client->m_Run) client->m_Run(client->m_Context, frames);

	client->m_ProcessFrames = 0;
	return 0;
}

int JackClient::OnSRateChange(jack_nframes_t rate, void *context)
{
	__sync_lock_test_and_set(&static_cast<JackClient *>(context)->m_SampleRate, rate);
	return 0;
}

int JackClient::OnBufferSizeChange(jack_nframes_t frames, void *context)
{
	__sync_lock_test_and_set(&static_cast<JackClient *>(context)->m_BufferSize, frames);
	return 0;
}

void JackClient::OnJackShutdown(void *context)
{
	JackClient *client = static_cast<JackClient *>(context);
	__sync_lock_test_and_set(&client->m_Attached, 0);
	client->m_Active = false;
	if (client->m_Run) client->m_Run(client->m_Context, 0);

}

int JackClient::AddPort(PortMap &ports, int &nextID, bool input)
{
	char name[32];
	snprintf(name, sizeof(name), "%s%d", input ? "In" : "Out", nextID);
	JackPort port;
	port.Name = name;
	bool active = m_Active;
	if (active && jack_deactivate(m_Client)) return -1;

	if (m_Client)
	{
		port.Port = jack_port_register(m_Client, name, JACK_DEFAULT_AUDIO_TYPE,
			input ? JackPortIsInput : JackPortIsOutput, 0);
		if (!port.Port)
		{
			if (active && jack_activate(m_Client)) Detach();

			return -1;
		}

	}

	ports[nextID] = port;
	int id = nextID++;
	if (active && jack_activate(m_Client))
	{
		Detach();
		return -1;
	}

	return id;
}

int JackClient::AddInputPort() { return AddPort(m_InputPortMap, m_NextInputID, true); }

int JackClient::AddOutputPort() { return AddPort(m_OutputPortMap, m_NextOutputID, false); }

int JackClient::AddInputPort(int id)
{
	if (m_InputPortMap.find(id) != m_InputPortMap.end()) return id;

	int next = id;

	int result = AddPort(m_InputPortMap, next, true);
	if (result >= m_NextInputID) m_NextInputID = result + 1;

	return result;
}

int JackClient::AddOutputPort(int id)
{
	if (m_OutputPortMap.find(id) != m_OutputPortMap.end()) return id;

	int next = id;

	int result = AddPort(m_OutputPortMap, next, false);
	if (result >= m_NextOutputID) m_NextOutputID = result + 1;

	return result;
}

void JackClient::RemovePort(PortMap &ports, int id)
{
	PortMap::iterator i = ports.find(id);
	if (i == ports.end()) return;

	// Port maps are traversed by Process; stop callbacks before changing them.
	bool active = m_Active;
	if (active && jack_deactivate(m_Client)) return;

	if (m_Client && i->second.Port) jack_port_unregister(m_Client, i->second.Port);

	ports.erase(i);
	if (active && jack_activate(m_Client)) Detach();

}

void JackClient::RemoveInputPort(int id) { RemovePort(m_InputPortMap, id); }

void JackClient::RemoveOutputPort(int id) { RemovePort(m_OutputPortMap, id); }

void JackClient::GetPortNames(vector<string> &inputs, vector<string> &outputs)
{
	inputs.clear();
	outputs.clear();
	if (!IsAttached()) return;

	const char **names = jack_get_ports(Handle(), NULL, JACK_DEFAULT_AUDIO_TYPE, JackPortIsInput);
	if (names)
	{
		for (int i = 0; names[i]; ++i) inputs.push_back(names[i]);

		ReleasePortList(names);
	}

	names = jack_get_ports(Handle(), NULL, JACK_DEFAULT_AUDIO_TYPE, JackPortIsOutput);
	if (names)
	{
		for (int i = 0; names[i]; ++i) outputs.push_back(names[i]);

		ReleasePortList(names);
	}

}

string JackClient::GetInputName(int id) const
{
	PortMap::const_iterator i = m_InputPortMap.find(id);
	return i == m_InputPortMap.end() ? string() : i->second.Name;
}

string JackClient::GetOutputName(int id) const
{
	PortMap::const_iterator i = m_OutputPortMap.find(id);
	return i == m_OutputPortMap.end() ? string() : i->second.Name;
}

vector<string> JackClient::Peers(bool input, int id) const
{
	vector<string> peers;
	const PortMap &ports = input ? m_InputPortMap : m_OutputPortMap;
	PortMap::const_iterator port = ports.find(id);
	if (!IsAttached() || port == ports.end() || !port->second.Port)
		return peers;

	const char **names = jack_port_get_all_connections(Handle(), port->second.Port);
	if (names)
	{
		for (size_t i = 0; names[i]; ++i)
			peers.push_back(names[i]);
		ReleasePortList(names);
	}

	return peers;
}

bool JackClient::SetPeerConnected(bool input, int id, const string &peer, bool connected)
{
	const PortMap &ports = input ? m_InputPortMap : m_OutputPortMap;
	PortMap::const_iterator port = ports.find(id);
	if (!IsAttached() || peer.empty() || port == ports.end() || !port->second.Port)
		return false;

	const char *local = jack_port_name(port->second.Port);
	const char *from = input ? peer.c_str() : local;
	const char *to = input ? local : peer.c_str();
	const int result = connected ? jack_connect(Handle(), from, to) : jack_disconnect(Handle(), from, to);

	if (result)
	{
		const vector<string> peers = Peers(input, id);
		if ((find(peers.begin(), peers.end(), peer) != peers.end()) != connected)
			return false;
	}

	if (!connected)
	{
		RouteLock lock;
		RouteGroups::iterator group = groups.find(this);

		if (group != groups.end())
			group->second.cables.erase(make_pair(input ? -1 - id : 1 + id, peer));
	}

	return true;
}

string JackClient::Connection(const PortMap &ports, int id) const
{
	PortMap::const_iterator i = ports.find(id);
	if (!IsAttached() || i == ports.end() || !i->second.Port) return string();

	const char **names = jack_port_get_all_connections(Handle(), i->second.Port);
	string name = names && names[0] ? names[0] : "";
	ReleasePortList(names);
	return name;
}

string JackClient::GetInputConnection(int id) const { return Connection(m_InputPortMap, id); }

string JackClient::GetOutputConnection(int id) const { return Connection(m_OutputPortMap, id); }

void JackClient::Disconnect(PortMap &ports, int id)
{
	PortMap::iterator i = ports.find(id);
	if (!IsAttached() || i == ports.end() || !i->second.Port) return;
	if (jack_port_disconnect(Handle(), i->second.Port) != 0)
		return;

	RouteLock lock;
	RouteGroups::iterator group = groups.find(this);
	if (group == groups.end())
		return;

	const int channel = &ports == &m_InputPortMap ? -1 - id : 1 + id;
	Cables &cables = group->second.cables;
	Cables::iterator cable = cables.lower_bound(CableKey(channel, string()));
	while (cable != cables.end() && cable->first.first == channel)
		cables.erase(cable++);

}

void JackClient::Connect(PortMap &ports, int id, const string &name, bool input)
{
	PortMap::iterator i = ports.find(id);
	if (!IsAttached() || i == ports.end() || !i->second.Port) return;

	Disconnect(ports, id);
	const char *local = jack_port_name(i->second.Port);
	int error = input ? jack_connect(Handle(), name.c_str(), local)
		: jack_connect(Handle(), local, name.c_str());
	if (error) cerr << "JACK: cannot connect " << local << " to " << name << endl;

}

void JackClient::ConnectInput(int id, const string &port) { Connect(m_InputPortMap, id, port, true); }

void JackClient::ConnectOutput(int id, const string &port) { Connect(m_OutputPortMap, id, port, false); }

void JackClient::DisconnectInput(int id) { Disconnect(m_InputPortMap, id); }

void JackClient::DisconnectOutput(int id) { Disconnect(m_OutputPortMap, id); }

void JackClient::SetBuffer(PortMap &ports, int id, float *buffer, unsigned int frames)
{
	PortMap::iterator i = ports.find(id);
	if (i == ports.end()) return;

	i->second.Buffer = buffer;
	i->second.Frames = frames ? frames : m_BufferSize;
}

void JackClient::SetInputBuf(int id, float *buffer, unsigned int frames)
{
	SetBuffer(m_InputPortMap, id, buffer, frames);
}

void JackClient::SetOutputBuf(int id, float *buffer, unsigned int frames)
{
	SetBuffer(m_OutputPortMap, id, buffer, frames);
}

// These requests do not change engine pause state. A host may opt into transport
// synchronization separately, without making every audio client a transport owner.
bool JackClient::QueryTransport(jack_transport_state_t &state, jack_position_t &position) const
{
	if (!IsAttached() || !Handle())
		return false;

	state = jack_transport_query(Handle(), &position);
	return true;
}

bool JackClient::GetTransport(unsigned long &frame, bool &rolling) const
{
	jack_transport_state_t state;
	jack_position_t position;
	if (!QueryTransport(state, position)) return false;

	frame = position.frame;
	rolling = state == JackTransportRolling;
	return true;
}

bool JackClient::StartTransport()
{
	if (!IsAttached() || !Handle())
		return false;

	jack_transport_start(Handle());
	return true;
}

bool JackClient::StopTransport()
{
	if (!IsAttached() || !Handle())
		return false;

	jack_transport_stop(Handle());
	return true;
}

bool JackClient::LocateTransport(unsigned long frame)
{
	return IsAttached() && Handle() && jack_transport_locate(Handle(), (jack_nframes_t)frame) == 0;
}


bool JackClient::Attach(const string &clientName, const AudioClientOptions &options)
{
	if (WaitingForSession())
	{
		if (!m_Session->NativeReady())
		{
			if (!m_Session->prepared.load(SSMCompat::Acquire))
				return false;
		}
		else if (ResizePortGroup(options.InChannels, options.OutChannels))
			return m_PortsReady = true;
	}
	Detach();
	if (options.InChannels > MAX_INPUTPORTS || options.OutChannels > MAX_OUTPUTPORTS ||
		(!options.InChannels && !options.OutChannels))
		return false;

	if (m_Owner)
		return AttachGroup(clientName, options.InChannels, options.OutChannels);

	m_InputPortMap.clear();
	m_OutputPortMap.clear();
	m_NextInputID = m_NextOutputID = 0;
	for (unsigned int i = 0; i < options.InChannels; ++i)
		AddInputPort();

	for (unsigned int i = 0; i < options.OutChannels; ++i)
		AddOutputPort();

	m_AutoActivate = false;
	const bool opened = Attach(clientName);
	m_AutoActivate = true;
	return opened;
}

bool JackClient::Start()
{
	if (m_Session)
	{
		if (!IsAttached() || !m_Session->clock.Start())
			return false;
		{
			RouteLock lock;
			groups[this].enabled = true;
		}

		m_Session->running[m_Slot].store(this);
		return true;
	}

	ClientLifecycleLock lock;
	return StartClient();
}

bool JackClient::StartClient()
{
	if (!IsAttached() || !m_Client)
		return false;

	if (m_Active)
		return true;

	if (jack_activate(m_Client))
	{
		DetachClient();
		return false;
	}

	m_Active = true;
	return true;
}

bool JackClient::Read(float *interleaved, unsigned int frames)
{
	if (!interleaved || !frames || frames != m_ProcessFrames)
		return false;

	const size_t channels = m_InputPortMap.size();

	size_t channel = 0;
	for (PortMap::iterator i = m_InputPortMap.begin(); i != m_InputPortMap.end(); ++i, ++channel)
	{
		const float *input = static_cast<const float *>(jack_port_get_buffer(i->second.Port, frames));
		for (unsigned int frame = 0; frame < frames; ++frame)
			interleaved[frame * channels + channel] = input[frame];

	}

	return true;
}

bool JackClient::Write(const float *interleaved, unsigned int frames)
{
	if (!interleaved || !frames || frames != m_ProcessFrames)
		return false;

	const size_t channels = m_OutputPortMap.size();

	size_t channel = 0;
	for (PortMap::iterator i = m_OutputPortMap.begin(); i != m_OutputPortMap.end(); ++i, ++channel)
	{
		float *output = static_cast<float *>(jack_port_get_buffer(i->second.Port, frames));
		for (unsigned int frame = 0; frame < frames; ++frame)
			output[frame] = interleaved[frame * channels + channel];

	}

	return true;
}


bool JackClient::GetCycleTiming(AudioCycleTiming &timing) const
{
	if (!m_ProcessFrames || !m_Timing.Valid) return false;

	timing = m_Timing;
	timing.RouteLatency = m_Timing.OutputTime - m_CycleTime;
	return true;
}

double JackClient::PortLatency(const JackPort &port, bool input) const
{
	if (!port.Port || !GetSampleRate()) return 0;

#ifdef HAVE_JACK_PORT_GET_LATENCY_RANGE
	jack_latency_range_t range;
	jack_port_get_latency_range(port.Port, input ? JackCaptureLatency : JackPlaybackLatency, &range);
	return double(range.max) / GetSampleRate();
#else
	return double(jack_port_get_total_latency(Handle(), port.Port)) / GetSampleRate();
#endif
}

double JackClient::MaximumLatency(const PortMap &ports, bool input) const
{
	double latency = 0;
	for (PortMap::const_iterator i = ports.begin(); i != ports.end(); ++i)
		latency = std::max(latency, PortLatency(i->second, input));

	return latency;
}

double JackClient::SnapshotOutputLatency()
{
	double longest = 0;
	for (PortMap::iterator i = m_OutputPortMap.begin(); i != m_OutputPortMap.end(); ++i)
	{
		JackPort &port = i->second;
		port.CycleDelay = PortLatency(port, false);
		longest = std::max(longest, port.CycleDelay);
	}

	for (PortMap::iterator i = m_OutputPortMap.begin(); i != m_OutputPortMap.end(); ++i)
	{
		JackPort &port = i->second;
		const double relative = port.CycleDelay - longest;
		if (port.PendingDelay > 0 || relative == port.PendingDelay)
			port.RelativeDelay = relative;
		port.PendingDelay = relative;
	}

	return longest;
}

double JackClient::GetInputLatency() const
{
	return MaximumLatency(m_InputPortMap, true);
}

double JackClient::GetOutputLatency() const
{
	return MaximumLatency(m_OutputPortMap, false);
}

double JackClient::GetChannelTime(bool input, unsigned channel) const
{
	const PortMap &ports = input ? m_InputPortMap : m_OutputPortMap;
	PortMap::const_iterator i = ports.begin();
	while (channel && i != ports.end()) { --channel; ++i; }

	if (!m_ProcessFrames || i == ports.end()) return 0;

	if (!input)
		return m_Timing.OutputTime + i->second.RelativeDelay;
	return m_CycleTime - PortLatency(i->second, true);
}
