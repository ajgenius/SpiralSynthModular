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
#include "NoteSnapPlugin.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"
#include "NoteSnapMask.h"

using namespace std;
using namespace Spiral::Core;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new NoteSnapPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

static const Spiral::NoteSnapMask::PitchBoundaries keyboardPitches(NoteTable, MAX_FREQ);

NoteSnapPlugin::NoteSnapPlugin() :
m_Out(0),
m_LastFreq(-1),
m_LastNote(-1)
{
	for (int n=0; n<12; n++)
	{
		m_Filter[n] = ToggleProperty(Property::WriteOnly, true);
		const char *note = Spiral::NoteSnapMask::Notes[n];
		RegisterSharedProperty(m_Filter[n], note, note);
	}

	m_PluginInfo.Name="Note Snap";
	m_PluginInfo.Width=80;
	m_PluginInfo.Height=80;
	m_PluginInfo.NumInputs=1;
	m_PluginInfo.NumOutputs=2;
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("Output");
	m_PluginInfo.PortTips.push_back("Changed Trigger");
	
	SetUnsigned(DeviceVersion, Spiral::NoteSnapMask::KeyboardPitchVersion);
	
}

NoteSnapPlugin::~NoteSnapPlugin()
{
}

PluginInfo &NoteSnapPlugin::Initialise(const HostInfo *Host)
{	
	return SpiralPlugin::Initialise(Host);
}



void NoteSnapPlugin::Reset()
{
	ResetPorts();
	m_Out = 0;
	m_LastFreq = -1;
	m_LastNote = -1;
}

void NoteSnapPlugin::Execute()
{	
	const float *lower = AsUnsigned(DeviceVersion) >= Spiral::NoteSnapMask::KeyboardPitchVersion
		? keyboardPitches.Lower : NoteTable;
	float Freq=0;
	
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		Freq=GetInputPitch(0,n);
		
		SetOutput(1,n,0);	
		if (Freq!=m_LastFreq) // if it's changed
		{
			for (int i=0; i<128; i++)
			{
				if (GetFilter(i % 12) && Freq>=lower[i] && Freq<lower[i+1])
				{
					m_Out=NoteTable[i];
					if (i!=m_LastNote) 
					{
						SetOutput(1,n,1);
						m_LastNote=i;
					}
				}
			}
		}
		
		m_LastFreq=Freq;
		SetOutputPitch(0,n,m_Out);		
	}
}

void NoteSnapPlugin::ExecuteCommands()
{
}
	
void NoteSnapPlugin::Apply(Spiral::Core::Description::Reader &reader)
{
	int version = 0;
	if (reader.At(0, version))
		SetUnsigned(DeviceVersion, version >= int(Spiral::NoteSnapMask::KeyboardPitchVersion)
			? Spiral::NoteSnapMask::KeyboardPitchVersion : Spiral::NoteSnapMask::NamedMaskVersion);
	Device::Apply(reader);
}

// Pre-version 1 - no state
void NoteSnapPlugin::Migrate(Spiral::Core::Description &d)
{
	if (d.Version() >= int(Spiral::NoteSnapMask::NamedMaskVersion))
		return;

	Spiral::Core::Description upgraded;
	upgraded.Value(Spiral::NoteSnapMask::NamedMaskVersion);
	for (unsigned pitch = 0; pitch < 12; ++pitch)
	{
		const unsigned key = (pitch + 1) % 12;
		const int index = d.Field(key + 1, Spiral::NoteSnapMask::Notes[key]);
		if (index < 0)
			upgraded.Value(true);
		else
			upgraded.Value(d.Values()[index]);
	}

	d = upgraded;
}
