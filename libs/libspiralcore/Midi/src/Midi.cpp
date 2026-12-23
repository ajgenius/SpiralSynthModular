/*
 *  Copyleft (C) 2000 David Griffiths <dave@pawfal.org>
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

#include "Midi.h"
#include "NativeMidi.h"
#include "EventBuffer.h"
#include <algorithm>
#include "unistd.h"
#include "sys/types.h"
#include "signal.h"
#include "pthread.h"

using namespace Spiral::Core;

namespace Spiral
{
namespace Core
{
	class MidiChannelHistory
	{
	public:
		enum { Capacity = 1024 };

		MidiChannelHistory(): first(0), next(0), legacy(0) {}

		void Append(const MidiEvent &event)
		{
			events[next % Capacity] = event;
			if (++next - first > Capacity)
				++first;
		}

		void Reset()
		{
			first = ++next;
			legacy = next;
		}

		MidiEvent events[Capacity];
		uint64_t first, next, legacy;
	};

	class PatchMidiInput : public MidiQueue
	{
	public:
		PatchMidiInput(): resetPending(false) {}

		void Collect(const MidiPacket &packet)
		{
			FlushReset();
			if (!resetPending && !Push(packet))
				resetPending = true;
		}

		void FlushReset()
		{
			if (resetPending && Push(MidiPacket(0xff)))
				resetPending = false;
		}

	private:
		bool resetPending;
	};
}
}

static const int MIDI_SCANBUFSIZE=256;
static const int MIDI_KEYOFFSET=0;

static const unsigned char STATUS_START            = 0x80;
static const unsigned char STATUS_NOTE_OFF         = 0x80;
static const unsigned char STATUS_NOTE_ON          = 0x90;
static const unsigned char STATUS_AFTERTOUCH       = 0xa0;
static const unsigned char STATUS_CONTROL_CHANGE   = 0xb0;
static const unsigned char STATUS_PROG_CHANGE      = 0xc0;
static const unsigned char STATUS_CHANNEL_PRESSURE = 0xd0;
static const unsigned char STATUS_PITCH_WHEEL      = 0xe0;
static const unsigned char STATUS_END              = 0xf0;
static const unsigned char SYSEX_START             = 0xf0;
static const unsigned char SYSEX_TERMINATOR        = 0xf7;
static const unsigned char MIDI_CLOCK              = 0xf8;
static const unsigned char ACTIVE_SENSE            = 0xfe;

static int NKEYS = 30;

MidiDevice *MidiDevice::m_Singleton;
string MidiDevice::m_AppName;
string MidiDevice::m_DeviceName;
string MidiDevice::m_WantedBackend;

void MidiDevice::Init(const string &name, Type t)
{
	if (!m_Singleton)
	{
		m_AppName=name;
		m_Singleton=new MidiDevice(t);
	}
}

static string HostMidiBackend(const string &requested)
{
	MidiBackendRegistry *registry = MidiBackendRegistry::Get();
	if (!requested.empty() && registry->Find(requested))
		return requested;

	const vector<string> names = registry->Names();
	return names.empty() ? string() : names.front();
}

void MidiDevice::SetBackendName(const string &name)
{
	m_WantedBackend = name;
	if (m_Singleton && (!m_Singleton->m_Backend || m_Singleton->m_BackendName != HostMidiBackend(name)))
	{
		pthread_mutex_lock(m_Singleton->m_Mutex);
		m_Singleton->CloseBackend();
		m_Singleton->OpenBackend(MidiRoute(name, m_DeviceName, m_DeviceName), true);
		pthread_mutex_unlock(m_Singleton->m_Mutex);
	}
}

void MidiDevice::SetDeviceName(string s)
{
	if (!m_Singleton)
	{
		m_DeviceName = s;
		return;
	}

	pthread_mutex_lock(m_Singleton->m_Mutex);
	try
	{
		if (m_DeviceName != s)
		{
			m_Singleton->ReleaseNoteOutputsLocked();
			if (m_Singleton->m_Backend)
				m_Singleton->m_Backend->Select(s, s);
			m_DeviceName.swap(s);
			m_Singleton->ClearEvents();
			m_Singleton->m_PatchInput->Collect(MidiPacket(0xff));
		}
	}
	catch (...)
	{
		pthread_mutex_unlock(m_Singleton->m_Mutex);
		throw;
	}
	pthread_mutex_unlock(m_Singleton->m_Mutex);
}

string MidiDevice::GetDeviceName()
{
	if (!m_Singleton)
		return m_DeviceName;

	string name;
	pthread_mutex_lock(m_Singleton->m_Mutex);
	try
	{
		name = m_DeviceName;
	}
	catch (...)
	{
		pthread_mutex_unlock(m_Singleton->m_Mutex);
		throw;
	}
	pthread_mutex_unlock(m_Singleton->m_Mutex);
	return name;
}

MidiDevice::MidiDevice(Type t) :
m_Poly (1),
m_Clock (1.0f),
m_ClockCount (0),
m_Channels (new MidiChannelHistory[16]),
m_PatchInput (new PatchMidiInput),
m_Backend (NULL)
{
     m_Mutex = new pthread_mutex_t;
     pthread_mutex_init (m_Mutex, NULL);
     OpenBackend(MidiRoute(m_WantedBackend, m_DeviceName, m_DeviceName), true);
}

MidiDevice::MidiDevice(const MidiRoute &route):
	m_Poly(1), m_Clock(1.0f), m_ClockCount(0), m_Channels(new MidiChannelHistory[16]), m_PatchInput(NULL),
	  m_Backend(NULL)
{
	m_Mutex = new pthread_mutex_t;
	pthread_mutex_init(m_Mutex, NULL);
	OpenBackend(route, false);
}

void MidiDevice::SelectPorts(const string &source, const string &destination)
{
	pthread_mutex_lock(m_Mutex);
	ReleaseNoteOutputsLocked();
	for (int channel = 0; channel < 16; ++channel)
		m_Channels[channel].Reset();
	if (m_Backend)
		m_Backend->Select(source, destination);
	pthread_mutex_unlock(m_Mutex);
}

MidiDevice::~MidiDevice() {
     pthread_mutex_lock (m_Mutex);
     CloseBackend();
     for (size_t i = 0; i < m_NoteOutputs.size(); ++i)
         m_NoteOutputs[i]->m_Device = NULL;
     pthread_mutex_unlock (m_Mutex);
     pthread_mutex_destroy (m_Mutex);
     delete m_Mutex;
     delete m_PatchInput;
     delete[] m_Channels;
}

// The named backend, else the first registered that is not the dummy,
// else the dummy; connected to whatever device name is set.
void MidiDevice::OpenBackend(const MidiRoute &route, bool host)
{
	MidiBackendRegistry *registry=MidiBackendRegistry::Get();
	m_BackendName = host ? HostMidiBackend(route.Backend) : route.Backend;
	m_Backend=registry->Create(m_BackendName);
	if (!m_Backend)
	{
		cerr<<"MidiDevice: no midi backend"<<endl;
		return;
	}
	cerr<<"MidiDevice: using "<<m_BackendName<<" backend"<<endl;
	m_Backend->Select(route.Source, route.Destination);
}

void MidiDevice::CloseBackend()
{
	if (m_Backend)
	{
		ReleaseNoteOutputsLocked();
		MidiBackendRegistry::Get()->Destroy(m_BackendName,m_Backend);
		if (m_PatchInput)
			m_PatchInput->Collect(MidiPacket(0xff));
	}
	m_Backend=NULL;
	ClearEvents();
}

void MidiDevice::ClearEvents()
{
	for (int n=0; n<16; n++)
		m_Channels[n].Reset();
}

string MidiDevice::GetStatus()
{
	pthread_mutex_lock(m_Mutex);
	string status=m_Backend ? m_Backend->Status() : "Missing MIDI backend " + m_BackendName;
	pthread_mutex_unlock(m_Mutex);
	return status;
}

vector<string> MidiDevice::Sources()
{
	return Ports(false);
}

vector<string> MidiDevice::Ports(bool output)
{
	pthread_mutex_lock(m_Mutex);
	vector<string> ports;
	if (m_Backend)
		ports = m_Backend->Ports(output);
	pthread_mutex_unlock(m_Mutex);

	return ports;
}

void MidiDevice::Collect()
{
	pthread_mutex_lock(m_Mutex);
	CollectEvents();
	pthread_mutex_unlock(m_Mutex);
}

bool MidiDevice::ReadPatchInput(MidiPacket &packet)
{
	return m_PatchInput && m_PatchInput->Pop(packet);
}

// returns the next event off the list, or an
// empty event if the list is exhausted
MidiEvent MidiDevice::GetEvent(int Device)
{
	if (Device<0 || Device>15)
	{
		cerr<<"GetEvent: Invalid Midi device "<<Device<<endl;
		return MidiEvent(MidiEvent::NONE,0,0);
	}

	pthread_mutex_lock(m_Mutex);
	CollectEvents();
	MidiChannelHistory &history = m_Channels[Device];
	history.legacy = std::max(history.first, history.legacy);
	MidiEvent event;

	if (history.legacy < history.next)
		event = history.events[history.legacy++ % MidiChannelHistory::Capacity];
	pthread_mutex_unlock(m_Mutex);

	return event;
}

MidiInputReader::MidiInputReader()
{
	std::fill(m_Next, m_Next + 16, 0);
	m_Events.reserve(MidiChannelHistory::Capacity);
}

void MidiDevice::StartInput(MidiInputReader &reader)
{
	pthread_mutex_lock(m_Mutex);
	reader.m_Events.clear();
	for (int channel = 0; channel < 16; ++channel)
		reader.m_Next[channel] = m_Channels[channel].next;
	pthread_mutex_unlock(m_Mutex);
}

bool MidiDevice::ReadInput(MidiInputReader &reader, int channel)
{
	pthread_mutex_lock(m_Mutex);
	CollectEvents();
	reader.m_Events.clear();
	bool continuous = true;

	if (channel >= 0 && channel < 16)
	{
		const MidiChannelHistory &history = m_Channels[channel];
		uint64_t pos = reader.m_Next[channel];
		continuous = pos >= history.first;
		for (pos = std::max(pos, history.first); pos < history.next; ++pos)
			reader.m_Events.push_back(history.events[pos % MidiChannelHistory::Capacity]);
	}

	for (int i = 0; i < 16; ++i)
		reader.m_Next[i] = m_Channels[i].next;
	pthread_mutex_unlock(m_Mutex);
	return continuous;
}

MidiNoteOutput::MidiNoteOutput(MidiDevice &device) :
	m_Device(&device), m_Count(0), m_Channel(0)
{
	std::fill(m_Notes, m_Notes + 128, 0u);
	pthread_mutex_lock(device.m_Mutex);
	device.m_NoteOutputs.push_back(this);
	pthread_mutex_unlock(device.m_Mutex);
}

MidiNoteOutput::~MidiNoteOutput()
{
	if (!m_Device)
		return;

	pthread_mutex_lock(m_Device->m_Mutex);
	ReleaseLocked();
	vector<MidiNoteOutput *> &outputs = m_Device->m_NoteOutputs;
	outputs.erase(std::find(outputs.begin(), outputs.end(), this));
	pthread_mutex_unlock(m_Device->m_Mutex);
}

void MidiNoteOutput::ReleaseLocked()
{
	for (unsigned key = 0; m_Count && key < 128; ++key)
		while (m_Notes[key])
		{
			m_Device->SendEventLocked(m_Channel, MidiEvent(MidiEvent::OFF, key, 0));
			--m_Notes[key];
			--m_Count;
		}
}

void MidiNoteOutput::Release()
{
	if (!m_Device)
		return;

	pthread_mutex_lock(m_Device->m_Mutex);
	ReleaseLocked();
	pthread_mutex_unlock(m_Device->m_Mutex);
}

void MidiNoteOutput::Send(int channel, const MidiEvent &event)
{
	const int key = event.GetNote();
	if (!m_Device || key < 0 || key > 127)
		return;

	pthread_mutex_lock(m_Device->m_Mutex);
	const bool on = event.GetType() == MidiEvent::ON;

	if (m_Channel != channel || (on && m_Count == EventBuffer::Capacity))
		ReleaseLocked();
	m_Channel = channel;
	if (m_Device->SendEventLocked(channel, event))
	{
		if (on)
		{
			++m_Notes[key];
			++m_Count;
		}
		else if (m_Notes[key])
		{
			--m_Notes[key];
			--m_Count;
		}
	}

	pthread_mutex_unlock(m_Device->m_Mutex);
}

void MidiDevice::ReleaseNoteOutputsLocked()
{
	for (size_t i = 0; i < m_NoteOutputs.size(); ++i)
		m_NoteOutputs[i]->ReleaseLocked();
}

void MidiDevice::SendEvent(int channel, const MidiEvent &event)
{
	pthread_mutex_lock(m_Mutex);
	SendEventLocked(channel, event);
	pthread_mutex_unlock(m_Mutex);
}

bool MidiDevice::SendEventLocked(int Device, const MidiEvent &Event)
{
	if (Device<0 || Device>15)
	{
		cerr<<"SendEvent: Invalid Midi device "<<Device<<endl;
		return false;
	}

	MidiPacket message;
	message.Data1=Event.GetNote()+MIDI_KEYOFFSET;
	message.Data2=(unsigned char)Event.GetVolume();

	if (Event.GetType()==MidiEvent::ON)
		message.Status=STATUS_NOTE_ON+Device;
	else if (Event.GetType()==MidiEvent::OFF)
		message.Status=STATUS_NOTE_OFF+Device;
	else
		return false;

	return m_Backend && m_Backend->Send(message);
}

// collect events drains what the backend has polled since last time
// into the per channel lists; the clock is counted here as it comes.
// Called with the mutex held.
void MidiDevice::CollectEvents()
{
	if (m_PatchInput)
		m_PatchInput->FlushReset();
	if (!m_Backend) return;
	MidiPacket packet;
	for (int n=0; n<1024 && m_Backend->Poll(packet); n++)
	{
		if (packet.Status==MIDI_CLOCK)
		{
			m_ClockCount++;
			if (m_ClockCount==6)
			{
				m_Clock=-m_Clock;
				m_ClockCount=0;
			}
		}
		else if (packet.Status == 0xff)
		{
			if (m_PatchInput)
				m_PatchInput->Collect(packet);
		}
		else if (packet.Status>=STATUS_START && packet.Status<STATUS_END)
		{
			if (m_PatchInput)
				m_PatchInput->Collect(packet);
			AddEvent(packet);
		// 0xff from the backend is a reset: the notes it knew are gone.
	}
	}
}

// addevent converts the midi packet into midi message objects and
// stacks them onto the event list to be picked up by the app
void MidiDevice::AddEvent(const MidiPacket &packet)
{
	const unsigned char midi[3]={packet.Status,packet.Data1,packet.Data2};
	MidiEvent::type MessageType=MidiEvent::NONE;
	int Volume=0,Note=0,EventDevice=0;

	// note off
	if (midi[0] >= STATUS_NOTE_OFF && midi[0] < STATUS_NOTE_ON)
	{
		MessageType=MidiEvent::OFF;
		Note=midi[1]-MIDI_KEYOFFSET;
		EventDevice=midi[0]-STATUS_NOTE_OFF;
	}
	// note on
	else if (midi[0] >= STATUS_NOTE_ON && midi[0] < STATUS_AFTERTOUCH)
	{
		Volume = midi[2];

		// cope with Roland equipment, where note on's
		// with zero velocity are sent as note offs.
		if (Volume) MessageType=MidiEvent::ON;
		else MessageType=MidiEvent::OFF;

		Note=midi[1]-MIDI_KEYOFFSET;
		EventDevice=midi[0]-STATUS_NOTE_ON;
	}
	// aftertouch
	else if (midi[0] >= STATUS_AFTERTOUCH && midi[0] < STATUS_CONTROL_CHANGE)
	{
		MessageType=MidiEvent::AFTERTOUCH;
		Note=midi[1]-MIDI_KEYOFFSET;
		Volume=midi[2];
		EventDevice=midi[0]-STATUS_AFTERTOUCH;
	}
	// parameter
	else if (midi[0] >= STATUS_CONTROL_CHANGE && midi[0] < STATUS_PROG_CHANGE)
	{
		MessageType=MidiEvent::PARAMETER;
		Note=midi[1];
		Volume=midi[2];
		EventDevice=midi[0]-STATUS_CONTROL_CHANGE;
	}
	// channel pressure
	else if (midi[0] >= STATUS_CHANNEL_PRESSURE && midi[0] < STATUS_PITCH_WHEEL)
	{
		MessageType=MidiEvent::CHANNELPRESSURE;
		Volume=midi[1];
		EventDevice=midi[0]-STATUS_CHANNEL_PRESSURE;
	}
	// note pitchbend
	else if (midi[0] >= STATUS_PITCH_WHEEL && midi[0] < STATUS_END)
	{
		MessageType=MidiEvent::PITCHBEND;
		// should probably take the first byte into account too?
		Volume=midi[2];
		EventDevice=midi[0]-STATUS_PITCH_WHEEL;
	}

	if (EventDevice<0 || EventDevice>15)
	{
		cerr<<"Error - Midi device "<<EventDevice<<" ??"<<endl;
		return;
	}

	if (MessageType != MidiEvent::NONE)
		m_Channels[EventDevice].Append(MidiEvent(MessageType,Note,Volume));
}
