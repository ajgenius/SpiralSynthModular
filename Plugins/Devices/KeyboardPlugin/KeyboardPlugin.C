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

#include "KeyboardPlugin.h"
#include "NoteTable.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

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
	return new KeyboardPlugin;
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
	return 40;
}

string SpiralPlugin_GetName()
{
	return "Keyboard";
}

string SpiralPlugin_GetGroupName()
{
	return "InputOutput";
}
}

///////////////////////////////////////////////////////

KeyboardPlugin::KeyboardPlugin() :
m_NoteLevel(0),
m_PreviousNoteLevel(0),
m_TriggerLevel(0),
m_Retrigger(false)
{
	m_Note = SignedProperty(DefaultLinearFlags, 0, 0, 127, 1, 1);
	RegisterSharedProperty(m_Note, "Note", "Note being played");
	m_Version=0;

	m_PluginInfo.Name="Keyboard";
	m_PluginInfo.Width=300;
	m_PluginInfo.Height=90;
	m_PluginInfo.NumInputs=0;
	m_PluginInfo.NumOutputs=2;
	m_PluginInfo.PortTips.push_back("Note CV");
	m_PluginInfo.PortTips.push_back("Trigger CV");
		
}

KeyboardPlugin::~KeyboardPlugin()
{
}



void KeyboardPlugin::Execute()
{
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		// A distributor still routes the low sample to the previous voice.
		const bool gap = m_Retrigger && n == 0;
		SetOutputPitch(0,n,gap ? m_PreviousNoteLevel : m_NoteLevel);
		SetOutput(1,n,gap ? 0.0f : m_TriggerLevel);
	}

	m_Retrigger=false;
}

void  KeyboardPlugin::ExecuteCommands()
{
	// Process any commands from the GUI
	if (m_AudioCH->IsCommandWaiting())
	{
		switch (m_AudioCH->GetCommand())
		{
			case NOTE_ON:
				if (AsSigned(m_Note) < 0 || AsSigned(m_Note) > 127)
					break;

				m_Retrigger=m_TriggerLevel>0.0f;
				m_PreviousNoteLevel=m_NoteLevel;
				m_NoteLevel=NoteTable[AsSigned(m_Note)];
				m_TriggerLevel=1.0f;
				break;
			case NOTE_OFF:
				m_Retrigger=false;
				m_TriggerLevel=0.0f;
				break;
		};
	}
}

void KeyboardPlugin::Describe(Spiral::Core::Description &d) 
{
	d.Value(m_Version).Line();
}

void KeyboardPlugin::Apply(Spiral::Core::Description::Reader &r) 
{
	int version;
	r.Value(version);
}

