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

#include <algorithm>
#include "MidiPlugin.h"
#include "Compatibility.h"
#include "NoteTable.h"
#include "Midi.h"
using Spiral::Core::MidiDevice;
using Spiral::Core::MidiEvent;
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

int MidiPlugin::m_RefCount = 0;

#include <config.h>

extern "C" {
const char *SpiralPlugin_GetHostVersion()
{
	return PACKAGE_VERSION;
}

const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

SpiralPlugin* SpiralPlugin_CreateInstance()
{
	return new MidiPlugin;
}

int SpiralPlugin_GetType()
{
	return SPIRAL_PLUGIN_TYPE_DEVICE;
}


const char** SpiralPlugin_GetIcon()
{
	return SpiralIcon_xpm;
}

int SpiralPlugin_GetID()
{
	return 0x0002;
}

string SpiralPlugin_GetName()
{
	return "Midi";
}

string SpiralPlugin_GetGroupName()
{
	return "InputOutput";
}
}

///////////////////////////////////////////////////////

MidiPlugin::MidiPlugin() :
m_NoteLevel(0),
m_TriggerLevel(0),
m_PitchBendLevel(0),
m_ChannelPressureLevel(0),
m_AfterTouchLevel(0),
m_CurrentNote(0),
m_OutNote(-1),
m_OutChannel(0)
{
	m_Version=2;

	if (m_RefCount==0)
	{
		MidiDevice::Init("SpiralModular",MidiDevice::READ);
	}

	m_RefCount++;

	m_PluginInfo.Name="Midi";
	m_PluginInfo.Width=80;
	m_PluginInfo.Height=140;
	m_PluginInfo.NumInputs=2;
	m_PluginInfo.NumOutputs=6;
	m_PluginInfo.PortTips.push_back("Note CV");
	m_PluginInfo.PortTips.push_back("Trigger CV");
	m_PluginInfo.PortTips.push_back("Note CV");
	m_PluginInfo.PortTips.push_back("Trigger CV");
	m_PluginInfo.PortTips.push_back("PitchBend CV");
	m_PluginInfo.PortTips.push_back("ChannelPressure CV");
	m_PluginInfo.PortTips.push_back("Aftertouch CV");
	m_PluginInfo.PortTips.push_back("Clock CV");

	for (int n=0; n<128; n++) m_ControlLevel[n]=0;

	SetString(DeviceName, "Midi");
	SetUnsigned(DeviceVersion, 2);

	m_DeviceNum = SignedProperty(DefaultLinearFlags, 0, 0, 15, 1, 1);
	m_NoteCut = ToggleProperty(Property::WriteOnly, false);
	m_ContinuousNotes = ToggleProperty(Property::WriteOnly, false);

	RegisterSharedProperty(m_DeviceNum, "DeviceNum", "MIDI device number");
	RegisterSharedProperty(m_NoteCut, "NoteCut", "Clear pitch on note release");
	RegisterSharedProperty(m_ContinuousNotes, "ContinuousNotes", "Keep the trigger up between notes");
	m_Controls = VectorProperty(Property::WriteOnly);
	RegisterSharedPropertyWithKey(m_Controls, "CONTROLS", "Controls", "Controller output mappings");
	m_AudioCH->Register("CC",&m_GUIArgs.s);
	m_AudioCH->RegisterData("Name",ChannelHandler::INPUT,
		&m_GUIArgs.Name,sizeof(m_GUIArgs.Name));
}

MidiPlugin::~MidiPlugin()
{
	ReleaseOutputNote();
        m_RefCount--;
	if (m_RefCount==0) MidiDevice::PackUpAndGoHome();
}

PluginInfo &MidiPlugin::Initialise(const HostInfo *Host)
{
	PluginInfo& Info= SpiralPlugin::Initialise(Host);
	MidiDevice::SetDeviceName(Host->MIDIFILE);

	return Info;
}

void MidiPlugin::Reset()
{
	ReleaseOutputNote();
	SpiralPlugin::Reset();
}

void MidiPlugin::ReleaseOutputNote()
{
	if (m_OutNote >= 0 && MidiDevice::Get())
		MidiDevice::Get()->SendEvent(m_OutChannel, MidiEvent(MidiEvent::OFF, m_OutNote, 0));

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
		MidiDevice::Get()->SendEvent(channel, MidiEvent(MidiEvent::ON, m_OutNote, velocity));
	}
}

void MidiPlugin::Execute()
{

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

	// midi output
	ProcessCVOutput(AsSigned(m_DeviceNum));

	MidiEvent Event=MidiDevice::Get()->GetEvent(AsSigned(m_DeviceNum));
	// get all the midi events since the last check
	while(Event.GetType()!=MidiEvent::NONE)
	{
		if (Event.GetType()==MidiEvent::ON)
		{
			Triggered=true;
			m_CurrentNote=Event.GetNote();
			m_NoteLevel=NoteTable[m_CurrentNote];
			m_TriggerLevel=Event.GetVolume()/127.0f;
		}

		if (Event.GetType()==MidiEvent::OFF)
		{
			if (Event.GetNote()==m_CurrentNote)
			{
				m_TriggerLevel=0;
				if (AsBoolean(m_NoteCut))
					m_NoteLevel = 0;
			}
		}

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

		Event=MidiDevice::Get()->GetEvent(AsSigned(m_DeviceNum));
	}

	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		SetOutputPitch(0,n,m_NoteLevel);
		SetOutput(1,n,m_TriggerLevel);
		SetOutput(2,n,m_PitchBendLevel);
		SetOutput(3,n,m_ChannelPressureLevel);
		SetOutput(4,n,m_AfterTouchLevel);
		SetOutput(5,n,MidiDevice::Get()->GetClock());
	}

	for (unsigned int c=0; c<m_Controls.size(); c++)
	{
		GetOutputBuf(c+6)->Set(m_ControlLevel[AsSigned(Control(c))]);
	}

	// make sure the trigger is registered if it's 
	// note is pressed before releasing the previous one.
	if (Triggered && !AsBoolean(m_ContinuousNotes))
		SetOutput(1, 0, 0);
}

void  MidiPlugin::ExecuteCommands()
{
	// Process any commands from the GUI
	if (m_AudioCH->IsCommandWaiting())
	{
		switch (m_AudioCH->GetCommand())
		{
			case (ADDCONTROL) : AddControl(m_GUIArgs.s,m_GUIArgs.Name); break;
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
	AddOutput();
	m_PluginInfo.NumOutputs++;
	m_PluginInfo.PortTips.push_back(Name);
	UpdatePluginInfoWithHost();
}

void MidiPlugin::DeleteControl()
{
	if (m_Controls.size() == 0)
		return;

	m_Controls.RemoveLast();
	RemoveOutput();
	m_PluginInfo.NumOutputs--;
	m_PluginInfo.PortTips.pop_back();
	UpdatePluginInfoWithHost();
}

void MidiPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(AsUnsigned(DeviceVersion))
		.Separator(" ")
		.Value(AsSigned(m_DeviceNum))
		.Separator(" ")
		.Value(AsBoolean(m_NoteCut))
		.Separator(" ");
	d.Value(m_Controls.size()).Line();
	for (unsigned int n=0; n<m_Controls.size(); n++)
	{
		const string &tip = ControlName(n).Value;
		d.Value(AsSigned(Control(n))).Separator(" ").Value(tip.size()).Separator(" ").Value(tip).Line();
	}

}

void MidiPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int version;
	r.Value(version);

	switch (version)
	{
		case 1:
			r.Value(AsSigned(m_DeviceNum)).Value(AsBoolean(m_NoteCut));
			break;

		case 2:
		{
			r.Value(AsSigned(m_DeviceNum)).Value(AsBoolean(m_NoteCut));

			int Num;
			r.Value(Num);

			for (int n=0; n<Num && r.More(); n++)
			{
				int number = 0, size;
				string name;
				r.Value(number).Value(size).Value(name);
				if (r.Failed() || number < 0 || number > 127)
				{
					r.Fail();
					return;
				}

				AddControl(number, name);
			}
		}
	}
}
