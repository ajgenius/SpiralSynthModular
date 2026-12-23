/*  SpiralSound
 *  Copyleft (C) 2001 David Griffiths <dave@pawfal.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/

#include "AudioTransportHub.h"

#include <algorithm>
#include "AtomicClock.h"

#include "AudioBackend.h"

using namespace std;
using namespace Spiral::Core;

struct OutputSession
{
	typedef AudioTransportHub Hub;
	const std::string driver, destination;
	OutputAudioClient client;
	std::vector<AudioEndpoint *> members;
	Hub::Mode mode, requested;
	bool configured, pending, retained;
	int frames, rate, fragmentSize, fragmentCount;
	double nextRetry;

	OutputSession(const HostInfo *host, const std::string &backend, const std::string &target)
		: driver(backend), destination(target), client(host), mode(Hub::NO_MODE), requested(Hub::CLOSED),
		  configured(false), pending(false), retained(false), frames(0), rate(0),
		  fragmentSize(0), fragmentCount(0), nextRetry(0) {}

	bool Streaming() const
	{
		return mode != Hub::CLOSED && mode != Hub::NO_MODE && client.IsAttached();
	}

	void UpdateModes()
	{
		int directions = 0;
		for (size_t i = 0; i < members.size(); ++i)
			directions |= members[i]->RequestedTransportMode() & Hub::DUPLEX;
		const Hub::Mode next = directions ? static_cast<Hub::Mode>(directions) : Hub::CLOSED;
		if (next != requested)
		{
			requested = next;
			pending = true;
		}
	}

	void ReportMode()
	{
		for (size_t i = 0; i < members.size(); ++i)
			members[i]->TransportModeChanged(mode);
	}

	void Open(Hub::Mode next)
	{
		pending = false;
		requested = next;
		nextRetry = AtomicClock::Platform().Now() + 1;

		if (next == Hub::CLOSED)
		{
			client.Close();
			mode = Hub::CLOSED;
		}
		else
		{
			const bool opened = configured && (next == Hub::INPUT ? client.OpenRead() :
				next == Hub::OUTPUT ? client.OpenWrite() : client.OpenReadWrite());
			if (opened)
				mode = next;
			else if (client.IsAttached())
				requested = mode;
			else
				mode = Hub::CLOSED;
		}

		ReportMode();
	}

	void ApplyMode()
	{
		if (pending || mode == Hub::NO_MODE)
		{
			if (mode != requested || requested == Hub::CLOSED)
				Open(requested);
			pending = false;
		}
	}

	void Configure(const HostInfo &host)
	{
		const bool sameFormat = frames == host.BUFSIZE && rate == host.SAMPLERATE &&
			fragmentSize == host.FRAGSIZE && fragmentCount == host.FRAGCOUNT;
		if (sameFormat && !configured && AtomicClock::Platform().Now() < nextRetry)
			return;

		const bool sameTarget = configured && client.Destination() == destination;
		if (sameTarget && sameFormat)
			return;

		if (sameTarget && mode == Hub::OUTPUT && requested == mode && Streaming() &&
			fragmentSize == host.FRAGSIZE && fragmentCount == host.FRAGCOUNT &&
			client.ClientName() == "coreaudio" &&
			client.Stream()->AdoptNativeOutput(host.BUFSIZE, host.SAMPLERATE))
		{
			frames = host.BUFSIZE;
			rate = host.SAMPLERATE;
			client.AllocateBuffer();
			return;
		}

		frames = host.BUFSIZE;
		rate = host.SAMPLERATE;
		fragmentSize = host.FRAGSIZE;
		fragmentCount = host.FRAGCOUNT;

		if (!(sameTarget && driver == "jack" && Streaming()))
		{
			configured = client.Configure(driver, destination);
			mode = Hub::NO_MODE;
		}

		client.AllocateBuffer();
		Open(requested);
	}

	void Service(const HostInfo &host)
	{
		Configure(host);
		ApplyMode();
		if (requested == Hub::CLOSED || (client.IsAttached() && !client.Stream()->Failed()))
			return;

		if (mode != Hub::CLOSED)
		{
			client.Close();
			mode = Hub::CLOSED;
			ReportMode();
		}

		if (client.JackReady() || AtomicClock::Platform().Now() >= nextRetry)
			Open(requested);
	}
};

AudioTransportHub *AudioTransportHub::m_Singleton = NULL;

AudioTransportHub *AudioTransportHub::Get()
{
	if (!m_Singleton) m_Singleton = new AudioTransportHub;
	return m_Singleton;
}

AudioTransportHub::AudioTransportHub() : m_Host(NULL), m_DefaultsChanged(false) {}

void AudioTransportHub::SetHost(const HostInfo *host)
{
	if (m_Host == host)
		return;

	m_Host = host;
	m_Timeline.Reset();
}

OutputAudioClient *AudioEndpoint::Client() const
{
	return m_Session ? &m_Session->client : NULL;
}

int AudioEndpoint::SessionMode() const
{
	return m_Session ? m_Session->mode : AudioTransportHub::NO_MODE;
}

void AudioEndpoint::SetRoute(const std::string &backend, const std::string &destination)
{
	m_Backend = backend.empty() || backend == "none" ? "dummy" : backend;
	m_Destination = destination;
	if (m_Session)
		AudioTransportHub::Get()->Bind(this);
}

void AudioTransportHub::SetDestinationDefaults(const std::map<std::string, std::string> &defaults)
{
	if (defaults == m_DestinationDefaults)
		return;

	m_DestinationDefaults = defaults;
	m_DefaultsChanged = true;
}

static std::string TargetName(const std::string &driver, const std::string &destination)
{
	return destination.empty() || (driver == "jack" && destination == "SSM-Output") ? "default" : destination;
}

std::string AudioTransportHub::ResolvedDestination(const AudioEndpoint &endpoint) const
{
	const std::string &driver = endpoint.m_Backend == "Default" ? m_Host->AUDIOCLIENT : endpoint.m_Backend;
	if (endpoint.m_Destination != "Default")
		return TargetName(driver, endpoint.m_Destination);

	if (driver == m_Host->AUDIOCLIENT)
		return TargetName(driver, m_Host->OUTPUTFILE);

	std::map<std::string, std::string>::const_iterator entry = m_DestinationDefaults.find(driver);
	return entry == m_DestinationDefaults.end() ? "default" : TargetName(driver, entry->second);
}

void AudioTransportHub::Bind(AudioEndpoint *endpoint)
{
	const string driver = endpoint->m_Backend == "Default" ? m_Host->AUDIOCLIENT : endpoint->m_Backend;
	const string destination = ResolvedDestination(*endpoint);
	OutputSession *session = NULL;

	for (size_t i = 0; i < m_Sessions.size(); ++i)
		if (m_Sessions[i]->driver == driver && m_Sessions[i]->destination == destination)
		{
			session = m_Sessions[i];
			break;
		}

	if (session != endpoint->m_Session || !session)
	{
		const float volume = endpoint->Client() ? endpoint->Client()->GetVolume() : 0.5f;
		Detach(endpoint);

		if (!session)
		{
			session = new OutputSession(m_Host, driver, destination);
			session->client.SetVolume(volume);
			m_Sessions.push_back(session);
		}

		session->members.push_back(endpoint);
		endpoint->m_Session = session;
		session->UpdateModes();
	}

	endpoint->TransportModeChanged(session->mode);
}

void AudioTransportHub::Attach(AudioEndpoint *endpoint, const HostInfo *host)
{
	m_Host = host;
	Bind(endpoint);
}

void AudioTransportHub::Release(OutputSession *session)
{
	m_Sessions.erase(find(m_Sessions.begin(), m_Sessions.end(), session));
	delete session;
}

void AudioTransportHub::Detach(AudioEndpoint *endpoint)
{
	OutputSession *session = endpoint->m_Session;
	if (!session)
		return;

	session->members.erase(find(session->members.begin(), session->members.end(), endpoint));
	endpoint->m_Session = NULL;
	if (session->members.empty())
	{
		if (!session->retained)
			Release(session);
	}
	else
		session->UpdateModes();
}

void AudioTransportHub::UpdateMemberModes(AudioEndpoint *endpoint, bool apply)
{
	OutputSession *session = endpoint->m_Session;
	if (!session)
		return;

	session->UpdateModes();
	if (apply)
		session->Service(*m_Host);
	endpoint->TransportModeChanged(session->mode);
}

OutputSession *AudioTransportHub::Preferred(bool allowOverride) const
{
	OutputSession *first = NULL;
	for (size_t i = 0; i < m_Sessions.size(); ++i)
	{
		OutputSession *session = m_Sessions[i];
		if (session->members.empty())
			continue;

		if (m_Host && session->driver == m_Host->AUDIOCLIENT &&
		    session->destination == m_DefaultDestination) return session;
		if (!first)
			first = session;
	}

	return allowOverride ? first : NULL;
}

bool AudioTransportHub::IsRepresentative(const AudioEndpoint *endpoint) const
{
	OutputSession *session = Preferred();
	return session && session->members.front() == endpoint;
}

OutputAudioClient *AudioTransportHub::Transport() const
{
	OutputSession *session = Preferred();
	return session ? &session->client : NULL;
}

AudioTransportHub::Mode AudioTransportHub::GetMode() const
{
	OutputSession *session = Preferred();
	return session ? session->mode : NO_MODE;
}

bool AudioTransportHub::IsCallbackDriven() const
{
	OutputAudioClient *client = Transport();
	return client && client->IsCallbackDriven();
}

unsigned AudioTransportHub::Underruns() const
{
	unsigned total = 0;
	for (size_t i = 0; i < m_Sessions.size(); ++i)
		total += m_Sessions[i]->client.Underruns();
	return total;
}

void AudioTransportHub::OpenMode(Mode mode)
{
	if (OutputSession *session = Preferred())
		session->Open(mode);
}

void AudioTransportHub::Close()
{
	for (size_t i = 0; i < m_Sessions.size(); ++i)
		m_Sessions[i]->Open(CLOSED);
}

void AudioTransportHub::RebindDefaults()
{
	if (!m_Host)
		return;

	m_DefaultDriver = m_Host->AUDIOCLIENT;
	m_DefaultSetting = m_Host->OUTPUTFILE;
	m_DefaultDestination = TargetName(m_Host->AUDIOCLIENT, m_Host->OUTPUTFILE);
	m_DefaultsChanged = false;
	std::vector<AudioEndpoint *> members;

	for (size_t i = 0; i < m_Sessions.size(); ++i)
		members.insert(members.end(), m_Sessions[i]->members.begin(), m_Sessions[i]->members.end());
	for (size_t i = 0; i < members.size(); ++i)
		Bind(members[i]);
}

void AudioTransportHub::BeginPatchReplacement()
{
	AudioBackendRegistry::Get()->BeginReplacement(this);
	for (size_t i = 0; i < m_Sessions.size(); ++i)
	{
		OutputSession &s = *m_Sessions[i];
		if ((!s.Streaming() || s.client.Stream()->Failed()) || (s.driver != "alsa" && s.driver != "jack"))
			continue;

		s.retained = true;
		s.client.Stream()->BeginPatchReplacement();
	}
}

void AudioTransportHub::EndPatchReplacement()
{
	AudioBackendRegistry::Get()->EndReplacement(this);
	for (size_t i = m_Sessions.size(); i > 0; --i)
	{
		OutputSession &s = *m_Sessions[i - 1];
		if (!s.retained)
			continue;

		s.retained = false;
		if (s.members.empty())
			Release(&s);
		else
		{
			m_Timeline.Reset();
			s.client.Stream()->EndPatchReplacement();
		}
	}
}

void AudioTransportHub::RegisterStream(AudioStream *stream)
{
	m_Timeline.Register(stream);
}

void AudioTransportHub::UnregisterStream(AudioStream *stream)
{
	m_Timeline.Unregister(stream);
}

bool AudioTransportHub::PreparePeriod()
{
	return PreparePeriod(AudioMonotonicTime());
}

bool AudioTransportHub::PreparePeriod(double now)
{
	OutputSession *preferred = Preferred(false);
	return m_Host && m_Timeline.Prepare(m_Host->BUFSIZE, m_Host->SAMPLERATE, now,
		preferred && preferred->Streaming() ? preferred->client.Stream() : NULL);
}

bool AudioTransportHub::WaitPeriod()
{
	AtomicClock::Waiter wake;
	for (;;)
	{
		if (PreparePeriod())
	return true;

		if (!m_Host || !wake.Until(Clock(), WakeTime()))
			return false;
	}
}

void AudioTransportHub::BeginPeriod()
{
	m_Timeline.Begin();
	for (size_t i = 0; i < m_Sessions.size(); ++i)
		if (m_Sessions[i]->Streaming())
			m_Sessions[i]->client.BeginPeriod(m_Timeline.CaptureStamp());
}

void AudioTransportHub::CommitPeriod()
{
	for (size_t i = 0; i < m_Sessions.size(); ++i)
		if (m_Sessions[i]->Streaming())
			m_Sessions[i]->client.CommitPeriod(m_Timeline.PlaybackStamp());

	if (m_Host) m_Timeline.Commit(m_Host->BUFSIZE);
}

void AudioTransportHub::Start() { m_Timeline.Start(); }
void AudioTransportHub::Stop() { m_Timeline.Stop(); }
void AudioTransportHub::Locate(unsigned long frame) { m_Timeline.Locate(frame); }

void AudioTransportHub::EngineFormat(bool follow, int &frames, int &rate) const
{
	OutputSession *s = Preferred(false);
	if (!follow || !s || !s->Streaming() || !s->client.IsCallbackDriven())
		return;

	const unsigned long nativeFrames = s->client.BufferSize();
	const unsigned long nativeRate = s->client.SampleRate();
	if (nativeFrames && nativeFrames <= 65536 && nativeRate >= 8000 && nativeRate <= 384000)
	{
		frames = nativeFrames;
		rate = nativeRate;
	}
}

void AudioTransportHub::ServiceConnections()
{
	AudioBackendRegistry::Get()->ServiceSessions();
}

void AudioTransportHub::Reconfigure()
{
	Service();
}

void AudioTransportHub::Service()
{
	if (!m_Host)
		return;

	if (m_DefaultsChanged || m_DefaultDriver != m_Host->AUDIOCLIENT || m_DefaultSetting != m_Host->OUTPUTFILE)
		RebindDefaults();
	for (size_t i = 0; i < m_Sessions.size(); ++i)
		if (!m_Sessions[i]->members.empty())
			m_Sessions[i]->Service(*m_Host);
	OutputSession *s = Preferred(false);

	if (s && s->Streaming() && s->client.IsCallbackDriven() && s->client.BufferSize())
		s->members.front()->NotifyBufferAndSampleRate(s->client.BufferSize(), s->client.SampleRate());
}
