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
#include "StereoMixerPlugin.h"
#include "Finite.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

#include <config.h>
#include <cstdio>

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
	return new StereoMixerPlugin;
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
	return 0x0008;
}

string SpiralPlugin_GetName()
{
	return "Stereo Mixer";
}

string SpiralPlugin_GetGroupName()
{
	return "Amps/Mixers";
}
}

///////////////////////////////////////////////////////

StereoMixerPlugin::StereoMixerPlugin()
{
	m_PluginInfo.Name="Stereo Mixer";
	m_PluginInfo.Width=190;
	m_PluginInfo.Height=175;
	m_PluginInfo.NumInputs=8;
	m_PluginInfo.NumOutputs=2;
	m_PluginInfo.PortTips.push_back("Input one");	
	m_PluginInfo.PortTips.push_back("Input two");	
	m_PluginInfo.PortTips.push_back("Input three");	
	m_PluginInfo.PortTips.push_back("Input four");	
	m_PluginInfo.PortTips.push_back("Pan CV one");	
	m_PluginInfo.PortTips.push_back("Pan CV two");	
	m_PluginInfo.PortTips.push_back("Pan CV three");	
	m_PluginInfo.PortTips.push_back("Pan CV four");	
	m_PluginInfo.PortTips.push_back("Output left");
	m_PluginInfo.PortTips.push_back("Output right");
	
	m_NumChannels = UnsignedProperty(DefaultLinearFlags | Property::ForceUpdate, NUM_CHANNELS, 2, 256, 1, 1);
	RegisterSharedProperty(m_NumChannels, "Channels", "Channels");

	SetString(DeviceName, "Stereo Mixer");
	SetUnsigned(DeviceVersion, 2);

	EnsureChannelProperties();
	
	m_AudioCH->Register("Num",&m_GUIArgs.Num);
	m_AudioCH->Register("Value",&m_GUIArgs.Value);
}

StereoMixerPlugin::~StereoMixerPlugin()
{
}

PluginInfo &StereoMixerPlugin::Initialise(const HostInfo *Host)
{		
	return SpiralPlugin::Initialise(Host);
}



void StereoMixerPlugin::EnsureChannelProperties()
{
	unsigned int num = AsUnsigned(m_NumChannels);
	char name[256];

	/* Remove Associated Value Properties */
	while (m_Volume.size() > num)
	{
		sprintf(name, "Volume%d", (int)m_Volume.size() - 1);
		UnregisterSharedProperty(name);
		delete m_Volume.back();
		m_Volume.pop_back();

		sprintf(name, "Pan%d", (int)m_Pan.size() - 1);
		UnregisterSharedProperty(name);
		delete m_Pan.back();
		m_Pan.pop_back();
	}

	/* Add Associated Value Properties */
	while (m_Volume.size() < num)
	{
		sprintf(name, "Volume%d", (int)m_Volume.size());
		m_Volume.push_back(new FloatProperty(DefaultLinearFlags, 1.0, 0.0, 2.0, 0.001, 0.01));
		RegisterSharedProperty(*m_Volume.back(), name, name);

		sprintf(name, "Pan%d", (int)m_Pan.size());
		m_Pan.push_back(new FloatProperty(DefaultLinearFlags, 0.5, 0.0, 1.0, 0.001, 0.01));
		RegisterSharedProperty(*m_Pan.back(), name, name);
	}
}

void StereoMixerPlugin::Execute()
{
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		float left = 0.0f, right = 0.0f;
		for (int c=0; c<NUM_CHANNELS; c++)
		{
			const float volume = m_Volume[c]->Value.AsFloat;
			if (volume == 0.0f || !Spiral::Core::IsFinite(volume)) continue;
			const float in = GetInput(c,n);
			float pan = m_Pan[c]->Value.AsFloat;
			if (!Spiral::Core::IsFinite(in) || !Spiral::Core::IsFinite(pan)) continue;
			if (InputExists(c))
			{
				const float cv = GetInput(c+4,n);
				// Invalid CV leaves the channel at its base pan.
				if (Spiral::Core::IsFinite(cv)) pan += cv * 0.5;
			}
			const float channelLeft = (in * volume) * pan;
			const float channelRight = (in * volume) * (1 - pan);
			const float mixedLeft = left + channelLeft;
			const float mixedRight = right + channelRight;
			// Keep both sides together, retaining the other healthy channels.
			if (Spiral::Core::IsFinite(channelLeft) && Spiral::Core::IsFinite(channelRight) &&
			    Spiral::Core::IsFinite(mixedLeft) && Spiral::Core::IsFinite(mixedRight))
			{
				left = mixedLeft;
				right = mixedRight;
			}
		}
		SetOutput(0,n,left);
		SetOutput(1,n,right);
	}
}

void StereoMixerPlugin::ExecuteCommands()
{
	if (m_AudioCH->IsCommandWaiting())
	{
		switch (m_AudioCH->GetCommand())
		{
			case (SETCH) : SetChannel(m_GUIArgs.Num,m_GUIArgs.Value); break;
			case (SETPAN) : SetPan(m_GUIArgs.Num,m_GUIArgs.Value); break;		
		}
	}
}

void StereoMixerPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(m_Version).Separator(" ");
	for (int n=0; n<NUM_CHANNELS; n++)
	{
		d.Value(m_Volume[n]->Value.AsFloat).Separator(" ").Value(m_Pan[n]->Value.AsFloat).Separator(" ");
	}
}

void StereoMixerPlugin::Apply(Spiral::Core::Description::Reader &r)
{	
	int version;
	r.Value(version);
	for (int n=0; n<NUM_CHANNELS; n++)
	{
		r.Value(m_Volume[n]->Value.AsFloat).Value(m_Pan[n]->Value.AsFloat);
	}
}


