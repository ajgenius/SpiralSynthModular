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

#include <math.h>
#include <limits.h>
#include "MidiPlugin.h"
#include "NoteTable.h"
#include "Midi.h"
#include "EventBuffer.h"
using Spiral::Core::MidiDevice;
using Spiral::Core::MidiEvent;
#include "MidiIcon.xpm"
#include "DeviceClassRegistry.h"
#include <iostream>

using namespace std;
using namespace Spiral::Core;

int MidiPlugin::m_RefCount = 0;
bool MidiPlugin::m_OpenedDevice = false;

#include <config.h>

const unsigned char *MidiManifest(size_t *size);

static SpiralPlugin *CreateInstance()
{
	return new MidiPlugin;
}

const DeviceClass &MidiPlugin::Class()
{
	static DeviceClass device;

	if (device.ID < 0)
	{
		size_t size = 0;
		const unsigned char *manifest = MidiManifest(&size);
		std::string error;

		if (!DeviceClassRegistry::ReadManifest(manifest, size, device, error))
			std::cerr << "MidiPlugin: " << error << std::endl;

		device.Icon = SpiralIcon_xpm;
		device.Create = CreateInstance;
	}

	return device;
}

static const BuiltinDevice Registration(MidiPlugin::Class);

///////////////////////////////////////////////////////

MidiPlugin::MidiPlugin() :
m_NoteLevel(0),
m_TriggerLevel(0),
m_PitchBendLevel(0),
m_ChannelPressureLevel(0),
m_AfterTouchLevel(0),
m_LastVoiceLanes(true),
m_NextID(0),
m_LastChannel(-1),
m_OutNote(-1),
m_OutChannel(0),
m_ResetEvents(false)
{
	ClearMonoNotes();
	for (int n = 0; n < 1024; n++)
		m_Held[n].ID = -1;

	m_Version=2;

	if (m_RefCount==0 && !MidiDevice::Get())
	{
		MidiDevice::Init("SpiralModular",MidiDevice::READ);
		m_OpenedDevice=true;
	}

	m_RefCount++;
	m_Endpoint = MidiDevice::Get();
	m_Endpoint->StartInput(m_InputReader);
	m_Playback = new MidiNoteOutput(*m_Endpoint);

	m_PluginInfo.Name="Midi";
	m_PluginInfo.Width=80;
	m_PluginInfo.Height=140;
	m_PluginInfo.NumInputs=3;
	m_PluginInfo.NumOutputs=7;
	m_PluginInfo.PortTips.push_back("Note CV");
	m_PluginInfo.PortTips.push_back("Trigger CV");
	m_PluginInfo.PortTips.push_back("Events");
	m_PluginInfo.PortTips.push_back("Note CV");
	m_PluginInfo.PortTips.push_back("Trigger CV");
	m_PluginInfo.PortTips.push_back("PitchBend CV");
	m_PluginInfo.PortTips.push_back("ChannelPressure CV");
	m_PluginInfo.PortTips.push_back("Aftertouch CV");
	m_PluginInfo.PortTips.push_back("Clock CV");
	m_PluginInfo.PortTips.push_back("Events");

	for (int n = 0; n < 128; n++)
		m_ControlLevel[n] = 0;
	SetUnsigned(DeviceVersion, 2);

	m_DeviceNum = SignedProperty(DefaultLinearFlags, 0, 0, 15, 1, 1);
	m_NoteCut = ToggleProperty(Property::WriteOnly, false);
	m_ContinuousNotes = ToggleProperty(Property::WriteOnly, false);
	m_VoiceLanes = ToggleProperty(Property::WriteOnly, true);

	RegisterSharedProperty(m_DeviceNum, "DeviceNum", "MIDI device number");
	RegisterSharedProperty(m_NoteCut, "NoteCut", "Clear pitch on note release");
	RegisterSharedProperty(m_ContinuousNotes, "ContinuousNotes", "Keep the trigger up between notes");
	RegisterSharedProperty(m_VoiceLanes, "Voice Lanes", "Use the voice allocator for direct MIDI at one voice");
	m_Controls = VectorProperty(Property::WriteOnly);
	RegisterSharedPropertyWithKey(m_Controls, "CONTROLS", "Controls", "Controller output mappings");
	m_Status[0] = m_Mapped[0] = 0;
	m_StatusAge = 0;
	m_AudioCH->RegisterData("Status", ChannelHandler::OUTPUT, m_Status, sizeof(m_Status));
	m_AudioCH->RegisterData("Mapped", ChannelHandler::OUTPUT, m_Mapped, sizeof(m_Mapped));
	TellStatus();
	m_AudioCH->Register("CC",&m_GUIArgs.s);
	m_AudioCH->RegisterData("Name",ChannelHandler::INPUT,
		&m_GUIArgs.Name,sizeof(m_GUIArgs.Name));
	{
		std::vector<std::string> none, args;
		args.clear();
		args.push_back("CC");
		args.push_back("Name");
		m_AudioCH->RegisterCommand("ADDCONTROL", ADDCONTROL, args);
		m_AudioCH->RegisterCommand("DELCONTROL", DELCONTROL, none);
	}
}

MidiPlugin::~MidiPlugin()
{
	delete m_Playback;
	ReleaseOutputNote();
	if (m_Endpoint != MidiDevice::Get())
		delete m_Endpoint;
	m_RefCount--;
	if (m_RefCount==0 && m_OpenedDevice)
	{
		MidiDevice::PackUpAndGoHome();
		m_OpenedDevice=false;
	}
}

PluginInfo &MidiPlugin::Initialise(const HostInfo *Host)
{
	PluginInfo& Info= SpiralPlugin::Initialise(Host);
	if (m_OpenedDevice && m_RefCount == 1)
		MidiDevice::SetDeviceName(Host->MIDIFILE);
	PlacePortTypes();

	return Info;
}

void MidiPlugin::SetVoice(SpiralPlugin *, unsigned, unsigned voices)
{
	if (m_Voices.Count() == voices)
		return;

	m_Voices.Configure(voices);
	m_ExtraVoices.resize(m_Voices.Count() - 1);
	ClearVoiceOutputs();
}

Sample *MidiPlugin::VoiceOutput(unsigned port, unsigned voice)
{
	if (port > 1 || voice >= m_Voices.Count())
		return NULL;

	if (!voice)
		return GetOutputBuf(port);
	return port == 0 ? &m_ExtraVoices[voice - 1].Pitch : &m_ExtraVoices[voice - 1].Gate;
}

void MidiPlugin::Reset()
{
	m_Playback->Release();
	ReleaseOutputNote();
	SpiralPlugin::Reset();
	m_ResetEvents = m_LastChannel >= 0;
	ClearVoiceOutputs();
}

void MidiPlugin::ClearVoiceOutputs()
{
	m_Voices.Reset();
	ClearMonoNotes();
	ResizeVoiceOutputs();
	for (size_t i = 0; i < m_ExtraVoices.size(); ++i)
	{
		VoiceCV &cv = m_ExtraVoices[i];
		cv.Pitch.Set(-1);
		cv.Gate.Zero();
	}
}

void MidiPlugin::ChangeAudioFormat()
{
	SpiralPlugin::Reset();
	ResizeVoiceOutputs();
}

void MidiPlugin::ResizeVoiceOutputs()
{
	for (size_t i = 0; i < m_ExtraVoices.size(); ++i)
	{
		VoiceCV &cv = m_ExtraVoices[i];
		if (cv.Pitch.GetLength() != m_HostInfo->BUFSIZE)
		{
			cv.Pitch.Allocate(m_HostInfo->BUFSIZE);
			cv.Gate.Allocate(m_HostInfo->BUFSIZE);
		}
	}
}

void MidiPlugin::RenderVoices(const EventBuffer &events, bool attack)
{
	for (unsigned i = 0; i < events.Count(); ++i)
		m_Voices.Apply(events.At(i));
	for (unsigned v = 0; v < m_Voices.Count(); ++v)
	{
		const EventVoices::Voice &note = m_Voices.Get(v);
		const bool mono = m_Voices.Count() == 1;
		const float hz = note.ID < 0 || (AsBoolean(m_NoteCut) && note.Level == 0)
			? 0 : (mono ? NoteTable[note.Key] : note.Frequency);
		Sample *pitch = VoiceOutput(0, v);
		Sample *gate = VoiceOutput(1, v);
		pitch->Set(hz / MAX_FREQ * 2 - 1);
		gate->Set(note.Level);
		const float edge = m_Voices.Gate(v);

		if (!AsBoolean(m_ContinuousNotes) && (edge != note.Level || (mono && attack)))
			gate->Set(0, 0.f);
		pitch->Stamp(m_HostInfo->FRAME);
		gate->Stamp(m_HostInfo->FRAME);
	}
}

void MidiPlugin::SetRoute(const MidiRoute &route)
{
	if (route.Backend == m_Route.Backend && route.Source == m_Route.Source && route.Destination == m_Route.Destination)
		return;

	m_Playback->Release();
	ReleaseOutputNote();
	if (route.Backend != m_Route.Backend)
	{
		delete m_Playback;
		if (m_Endpoint != MidiDevice::Get())
			delete m_Endpoint;
		m_Endpoint = route.Backend == "Default" ? MidiDevice::Get() : new MidiDevice(route);
		m_Endpoint->StartInput(m_InputReader);
		m_Playback = new MidiNoteOutput(*m_Endpoint);
	}
	else if (route.Backend != "Default")
		m_Endpoint->SelectPorts(route.Source, route.Destination);

	m_Route = route;
	m_ResetEvents = m_LastChannel >= 0;
	m_PitchBendLevel = m_ChannelPressureLevel = m_AfterTouchLevel = 0;
	std::fill(m_ControlLevel, m_ControlLevel + 128, 0);
	ClearVoiceOutputs();
	TellStatus();
}

void MidiPlugin::TellStatus()
{
	const std::string status = m_Endpoint->GetStatus();

	strncpy(m_Status, status.c_str(), sizeof(m_Status) - 1);
	m_Status[sizeof(m_Status) - 1] = 0;
}

void MidiPlugin::TellMapped()
{
	std::string names;

	for (unsigned n = 0; n < m_Controls.size(); n++)
		names += (n ? ", " : "") + ControlName(n).Value;

	strncpy(m_Mapped, names.c_str(), sizeof(m_Mapped) - 1);
	m_Mapped[sizeof(m_Mapped) - 1] = 0;
}

void MidiPlugin::ReleaseOutputNote()
{
	if (m_OutNote >= 0)
		m_Endpoint->SendEvent(m_OutChannel, MidiEvent(MidiEvent::OFF, m_OutNote, 0));
	m_OutNote = -1;
}

void MidiPlugin::ProcessCVOutput(int channel)
{
	if (!InputExists(1))
	{
		ReleaseOutputNote();
		return;
	}

	if (channel != m_OutChannel)
		ReleaseOutputNote();
	const bool pitchConnected = InputExists(0);

	for (int i = 0; i < m_HostInfo->BUFSIZE; ++i)
	{
		const float gate = GetInput(1, i);
		if (!SSMCompat::IsFinite(gate) || gate <= 0)
		{
			if (m_OutNote >= 0)
				ReleaseOutputNote();
			continue;
		}

		if (m_OutNote >= 0 || !pitchConnected)
			continue;

		const float frequency = GetInputPitch(0, i);
		if (!SSMCompat::IsFinite(frequency) || frequency <= 0)
			continue;

		m_OutNote = NearestMidiNote(frequency);
		m_OutChannel = channel;
		const int velocity = std::max(1, int(std::min(gate, 1.0f) * 127));
		m_Endpoint->SendEvent(channel, MidiEvent(MidiEvent::ON, m_OutNote, velocity));
	}
}

void MidiPlugin::ClearMonoNotes()
{
	std::fill(m_MonoKeys, m_MonoKeys + 128, MonoKey());
	m_MonoOrder = 0;
	m_Sustain = false;
	m_CurrentNote = -1;
	m_NoteLevel = m_TriggerLevel = 0;
}

bool MidiPlugin::UpdateMonoNotes(const MidiEvent &event)
{
	const int key = event.GetNote();
	if (key < 0 || key >= 128)
		return false;

	if (event.GetType() == MidiEvent::ON)
	{
		MonoKey &note = m_MonoKeys[key];
		note.Down = true;
		note.Order = ++m_MonoOrder;
		note.Level = event.GetVolume() / 127.0f;
		m_CurrentNote = key;
		m_NoteLevel = NoteTable[key];
		m_TriggerLevel = note.Level;

		return true;
	}

	if (event.GetType() == MidiEvent::OFF)
		m_MonoKeys[key].Down = false;
	else if (event.GetType() == MidiEvent::PARAMETER)
	{
		if (key == 120 || key == 123)
		{
			ClearMonoNotes();
			return false;
		}

		if (key != 64 && key != 121)
			return false;

		m_Sustain = key == 64 && event.GetVolume() >= 64;
	}
	else
		return false;

	if (m_Sustain)
		return false;

	const int previous = m_CurrentNote;
	m_CurrentNote = -1;
	for (int n = 0; n < 128; ++n)
		if (m_MonoKeys[n].Down && (m_CurrentNote < 0 || m_MonoKeys[n].Order > m_MonoKeys[m_CurrentNote].Order))
			m_CurrentNote = n;

	if (m_CurrentNote >= 0)
	{
		m_NoteLevel = NoteTable[m_CurrentNote];
		m_TriggerLevel = m_MonoKeys[m_CurrentNote].Level;
		return m_CurrentNote != previous;
	}
	m_TriggerLevel = 0;
	if (AsBoolean(m_NoteCut))
		m_NoteLevel = 0;
	return false;
}

void MidiPlugin::Execute()
{
	m_StatusAge += m_HostInfo->BUFSIZE;

	if (m_StatusAge >= 2L * m_HostInfo->SAMPLERATE)
	{
		m_StatusAge = 0;
		TellStatus();
	}


	// Done to clear IsEmpty field...
	GetOutputBuf(0)->Zero();
	GetOutputBuf(1)->Zero();
	GetOutputBuf(2)->Zero();
	GetOutputBuf(3)->Zero();
	GetOutputBuf(4)->Zero();
	GetOutputBuf(5)->Zero();

	for (unsigned int c=0; c<m_Controls.size(); c++)
	{
		GetOutputBuf(c+6)->Zero();
	}

	bool Triggered=false;

	SendEvents();
	Spiral::Core::EventBuffer *Events=GetEventOutput(m_PluginInfo.NumOutputs-1);

	if (Events)
		Events->Clear(m_HostInfo->BUFSIZE);
	const int channel = AsSigned(m_DeviceNum);
	const bool lanes = AsBoolean(m_VoiceLanes);
	const bool allocate = m_Voices.Count() > 1 || lanes;

	if (!m_Endpoint->ReadInput(m_InputReader, channel))
		m_ResetEvents = true;
	if (m_Voices.Count() == 1 && lanes != m_LastVoiceLanes)
		ClearVoiceOutputs();
	m_LastVoiceLanes = lanes;
	if (m_ResetEvents || (m_LastChannel >= 0 && channel != m_LastChannel))
	{
		m_Voices.Reset();
		ClearMonoNotes();

		for (unsigned i = 0; i < 1024; ++i)
			m_Held[i].ID = -1;
		Spiral::Core::Event reset;
		reset.Type = Spiral::Core::Event::Reset;

		if (Events)
			Events->Append(0, reset);
		m_ResetEvents = false;
	}

	m_LastChannel = channel;

	ProcessCVOutput(channel);

	const vector<MidiEvent> &input = m_InputReader.Events();
	for (size_t i = 0; i < input.size(); ++i)
	{
		const MidiEvent &Event = input[i];
		ReceiveEvent(Event);

		if (allocate)
			Triggered = Triggered || Event.GetType() == MidiEvent::ON;
		else if (UpdateMonoNotes(Event))
			Triggered = true;

		if (Event.GetType()==MidiEvent::PITCHBEND)
		{
			m_PitchBendLevel=Event.GetVolume()/127.0f*2.0f-1.0f;
		}

		if (Event.GetType()==MidiEvent::CHANNELPRESSURE)
		{
			m_ChannelPressureLevel=Event.GetVolume()/127.0f;
		}

		if (Event.GetType()==MidiEvent::AFTERTOUCH)
		{
			m_AfterTouchLevel=Event.GetVolume()/127.0f;
		}

		if (Event.GetType()==MidiEvent::PARAMETER)
		{
			// just to make sure
			if (Event.GetNote()>=0 && Event.GetNote()<128)
			{
				m_ControlLevel[Event.GetNote()]=Event.GetVolume()/127.0f;
			}
		}
	}

	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		SetOutput(2,n,m_PitchBendLevel);
		SetOutput(3,n,m_ChannelPressureLevel);
		SetOutput(4,n,m_AfterTouchLevel);
		SetOutput(5,n,m_Endpoint->GetClock());
	}

	for (unsigned int c=0; c<m_Controls.size(); c++)
	{
		GetOutputBuf(c+6)->Set(m_ControlLevel[AsSigned(Control(c))]);
	}

	if (allocate && Events)
		RenderVoices(*Events, Triggered);
	else
	{
		GetOutputBuf(0)->Set(m_NoteLevel / MAX_FREQ * 2 - 1);
		GetOutputBuf(1)->Set(m_TriggerLevel);
		if (Triggered && !AsBoolean(m_ContinuousNotes))
			SetOutput(1, 0, 0);
	}
}

void  MidiPlugin::ExecuteCommands()
{
	// Process any commands from the GUI
	if (m_AudioCH->IsCommandWaiting())
	{
		switch (m_AudioCH->GetCommand())
		{
			case (ADDCONTROL):
				AddControl(m_GUIArgs.s, m_GUIArgs.Name);
				break;
			case (DELCONTROL) : DeleteControl();
		};
	}
}

void MidiPlugin::AddControl(int s, const string &Name)
{
	VectorProperty *control = new VectorProperty(Property::WriteOnly);
	control->Add(new SignedProperty(DefaultLinearFlags, s, 0, 127, 1, 1));
	control->Add(new StringProperty(Property::WriteOnly, Name));
	m_Controls.Add(control);
	RemoveOutput();
	AddOutput();
	AddOutput();
	m_PluginInfo.NumOutputs++;
	m_PluginInfo.PortTips.pop_back();
	m_PluginInfo.PortTips.push_back(Name);
	m_PluginInfo.PortTips.push_back("Events");
	PlacePortTypes();
	UpdatePluginInfoWithHost();
	TellMapped();
}

void MidiPlugin::DeleteControl()
{
	if (m_Controls.size() == 0)
		return;

	m_Controls.RemoveLast();
	RemoveOutput();
	RemoveOutput();
	AddOutput();
	m_PluginInfo.NumOutputs--;
	m_PluginInfo.PortTips.pop_back();
	m_PluginInfo.PortTips.pop_back();
	m_PluginInfo.PortTips.push_back("Events");
	PlacePortTypes();
	UpdatePluginInfoWithHost();
	TellMapped();
}

void MidiPlugin::PlacePortTypes()
{
	m_PluginInfo.PortTypes.assign(m_PluginInfo.NumInputs+m_PluginInfo.NumOutputs, Sample::CONTROL);
	SetInPortType(m_PluginInfo, 2, Sample::EVENT);
	SetOutPortType(m_PluginInfo, m_PluginInfo.NumOutputs-1, Sample::EVENT);
}

void MidiPlugin::MusicalInputChanged(unsigned port)
{
	if (port == 2)
		m_Playback->Release();
}

void MidiPlugin::SendEvents()
{
	const int channel = AsSigned(m_DeviceNum);
	if (m_LastChannel >= 0 && m_LastChannel != channel)
		m_Playback->Release();
	const Spiral::Core::EventBuffer *In=GetEventInput(2);
	for (unsigned i=0; In && i<In->Count(); i++)
	{
		const Spiral::Core::Event &Event=In->At(i);
		if (Event.Type == Spiral::Core::Event::NoteOn)
			m_Playback->Send(channel, MidiEvent(MidiEvent::ON, Event.NoteNum, std::max(1, int(Event.Volume * 127))));
		else if (Event.Type == Spiral::Core::Event::NoteOff)
			m_Playback->Send(channel, MidiEvent(MidiEvent::OFF, Event.NoteNum, 0));
		else if (Event.Type == Spiral::Core::Event::Reset || (Event.Type == Spiral::Core::Event::Controller
			&& (Event.Parameter == 120 || Event.Parameter == 123)))
			m_Playback->Release();
	}
}

void MidiPlugin::ReceiveEvent(const MidiEvent &In)
{
	Spiral::Core::EventBuffer *Events=GetEventOutput(m_PluginInfo.NumOutputs-1);
	Spiral::Core::Event Event;
	Event.Channel=AsSigned(m_DeviceNum);
	Event.NoteNum=In.GetNote();
	Event.Volume=In.GetVolume()/127.0f;
	if (!Events || Event.NoteNum < 0 || Event.NoteNum > 127 || Event.Volume < 0 || Event.Volume > 1)
		return;

	Event.Frequency=440.0*pow(2.0,(Event.NoteNum-69)/12.0);

	if (In.GetType()==MidiEvent::ON)
	{
		int slot=0;
		while (slot < 1024 && m_Held[slot].ID >= 0)
			slot++;
		if (slot==1024 || m_NextID==INT_MAX)
		{
			for (int n = 0; n < 1024; n++)
				m_Held[n].ID = -1;
			m_NextID=0;
			Event.Type=Spiral::Core::Event::Reset;
		}
		else
		{
			Event.Type=Spiral::Core::Event::NoteOn;
			Event.ID=++m_NextID;
			m_Held[slot].ID=Event.ID;
			m_Held[slot].Key=Event.NoteNum;
		}
	}
	else if (In.GetType()==MidiEvent::OFF)
	{
		int slot=-1;
		for (int n=0; n<1024; n++)
			if (m_Held[n].ID>=0 && m_Held[n].Key==Event.NoteNum && (slot<0 || m_Held[n].ID<m_Held[slot].ID))
				slot=n;
		if (slot < 0)
			return;

		Event.Type=Spiral::Core::Event::NoteOff;
		Event.ID=m_Held[slot].ID;
		m_Held[slot].ID=-1;
	}
	else if (In.GetType()==MidiEvent::PARAMETER)
	{
		Event.Type=Spiral::Core::Event::Controller;
		Event.Parameter=Event.NoteNum;
		Event.NoteNum=0;
		Event.Value=Event.Volume;

		if (Event.Parameter==120 || Event.Parameter==123)
			for (int n = 0; n < 1024; n++)
				m_Held[n].ID = -1;
	}
	else if (In.GetType()==MidiEvent::PITCHBEND)
	{
		Event.Type=Spiral::Core::Event::PitchBend;
		Event.Value=Event.Volume*2-1;
	}
	else if (In.GetType()==MidiEvent::CHANNELPRESSURE)
	{
		Event.Type=Spiral::Core::Event::ChannelPressure;
		Event.Value=Event.Volume;
	}
	else if (In.GetType()==MidiEvent::AFTERTOUCH)
	{
		Event.Type=Spiral::Core::Event::NotePressure;
		Event.Value=Event.Volume;
	}
	else
		return;

	Events->Append(0,Event);
}

void MidiPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(DeviceVersion).Separator(" ").Value(m_DeviceNum).Separator(" ").Value(m_NoteCut).Separator(" ");
	d.Value(m_Controls.size()).Line();
	d.Shaped("CONTROLS", "VectorProperty", "");
	for (unsigned n = 0; n < m_Controls.size(); ++n)
		d.Value(Control(n))
			.Separator(" ")
			.Value(ControlName(n).Value.size())
			.Separator(" ")
			.Value(ControlName(n))
			.Line();

	if (!d.PositionalText())
	{
		d.Value(m_ContinuousNotes);
		d.Value(m_VoiceLanes);
		d.Value(m_Route.Backend).Key("BACKEND", "StringProperty");
		d.Value(m_Route.Source).Key("SOURCE", "StringProperty");
		d.Value(m_Route.Destination).Key("DESTINATION", "StringProperty");
	}
}

void MidiPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int version = r.Named() ? 2 : 0;
	if (r.Named())
	{
		Spiral::Core::Description::Reader header(r);
		header.Value(version);
	}
	else
		r.Value(version);
	if (version < 1 || version > (r.Named() ? 4 : 2))
		return;

	r.Value(m_DeviceNum).Value(m_NoteCut);
	m_ContinuousNotes.Value.AsBoolean = false;
	m_VoiceLanes.Value.AsBoolean = version < 3;

	if (r.Named())
	{
		r.Value(m_ContinuousNotes).Value(m_VoiceLanes);
		if (version == 3 && r.Find("DEVICENUM") < 0 && r.Find("CHANNEL") >= 0)
			r.At(r.Find("CHANNEL"), m_DeviceNum.Value.AsSigned);
	}

	vector<pair<int, string> > mappings;
	const int text = r.Named() ? r.Find("CONTROLS") : -1;

	if (text >= 0)
	{
		string value, line;
		r.At(text, value);
		istringstream lines(value);

		while (getline(lines, line) && mappings.size() < 128)
		{
			istringstream row(line);
			int number;

			if (!(row >> number) || number < 0 || number > 127)
				continue;

			string label;
			if (row.peek() == '|')
			{
				row.get();
				getline(row, label);
			}

			if (label.empty())
			{
				ostringstream name;
				name << "CC " << number;
				label = name.str();
			}

			mappings.push_back(make_pair(number, label));
		}
	}
	else if (version >= 2)
	{
		int count = 0;
		r.Count(m_Controls, count);
		if (r.Failed() || count < 0 || (!r.Named() && (size_t)count > r.Remaining() / 3))
		{
			r.Fail();
			return;
		}

		for (int i = 0; i < count && !r.Failed(); ++i)
		{
			int number = 0;
			string label;

			if (r.Named())
			{
				ostringstream key;
				key << "CONTROLS[" << i << "]";

				if (!r.At(r.Find(key.str() + "[0]"), number) || !r.At(r.Find(key.str() + "[1]"), label))
					return;
			}
			else
			{
				int length = 0;
				r.Value(number).Value(length).Value(label);
			}

			if (r.Failed() || number < 0 || number > 127)
			{
				r.Fail();
				return;
			}

			mappings.push_back(make_pair(number, label));
		}
	}

	MidiRoute route;
	if (r.Named() && r.Find("BACKEND") >= 0)
	{
		r.At(r.Find("BACKEND"), route.Backend);
		if (r.Find("SOURCE") >= 0)
			r.At(r.Find("SOURCE"), route.Source);
		if (r.Find("DESTINATION") >= 0)
			r.At(r.Find("DESTINATION"), route.Destination);
	}

	SetRoute(route);
	while (m_Controls.size() > mappings.size())
		DeleteControl();
	for (size_t i = 0; i < mappings.size(); ++i)
	{
		if (i == m_Controls.size())
			AddControl(mappings[i].first, mappings[i].second);
		else
		{
			Control(i).Value.AsSigned = mappings[i].first;
			ControlName(i).Value = mappings[i].second;
			m_PluginInfo.PortTips[m_PluginInfo.NumInputs + 6 + i] = mappings[i].second;
		}
	}

	UpdatePluginInfoWithHost();
	TellMapped();
}
