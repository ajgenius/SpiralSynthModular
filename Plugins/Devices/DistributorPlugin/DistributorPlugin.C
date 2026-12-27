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

#include <string>
#include <iostream>
#include <stdio.h>

#include "DistributorPlugin.h"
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


SpiralPlugin* SpiralPlugin_CreateInstance() {
      return new DistributorPlugin;
}

int SpiralPlugin_GetType()
{
	return SPIRAL_PLUGIN_TYPE_DEVICE;
}


const char** SpiralPlugin_GetIcon() {
       return SpiralIcon_xpm;
}

int SpiralPlugin_GetID() {
    return 0x0056;
}

string SpiralPlugin_GetName()
{
	return "Distributor";
}

string SpiralPlugin_GetGroupName() {
       return "Control";
}

}

///////////////////////////////////////////////////////

DistributorPlugin::DistributorPlugin():
m_Triggered (false),
m_ChannelSelect (0),
m_TrigDelay (0)
{
	SetString(DeviceName, "Distributor");
	SetUnsigned(DeviceVersion, 2);

	m_ChannelCount = SignedProperty(Property::ForceUpdate|DefaultLinearFlags, 2, 1, 256, 1, 1);
	RegisterSharedProperty(m_ChannelCount, "Channels", "Channels");

	m_PluginInfo.Name = "Distributor";
	m_PluginInfo.Width=80;
	m_PluginInfo.Height=40;

	m_Version = 2;
	AsSigned(m_ChannelCount) = 2;
	CreatePorts ();

}

DistributorPlugin::~DistributorPlugin() 
{
}

void DistributorPlugin::CreatePorts (int n, bool AddPorts)
{
	int c;
	char t[256];
	
	m_PluginInfo.NumInputs = 3;
	m_PluginInfo.PortTips.push_back ("Stream");
	m_PluginInfo.PortTips.push_back ("Switcher");
	m_PluginInfo.PortTips.push_back ("Reset CV");

	m_PluginInfo.NumOutputs = n*2;
	for (c=1; c<=n; c++) {
		snprintf(t, sizeof(t), "Stream %d", c);
		m_PluginInfo.PortTips.push_back (t);

		snprintf(t, sizeof(t), "Switcher %d", c);
		m_PluginInfo.PortTips.push_back (t);
	}

	if (AddPorts) {
		for (int c=0; c<m_PluginInfo.NumInputs; c++) AddInput();
		for (int c=0; c<m_PluginInfo.NumOutputs; c++) AddOutput();
	}
}

void DistributorPlugin::SetChannelCount (int count) 
{
	AsSigned(m_ChannelCount) = count;
	if (m_ChannelSelect >= count * 2)
		m_ChannelSelect = 0;

	UpdatePluginInfoWithHost();

	RemoveAllInputs ();
	RemoveAllOutputs ();
	m_PluginInfo.NumInputs = 0;
	m_PluginInfo.NumOutputs = 0;
	m_PluginInfo.PortTips.clear ();

	CreatePorts (count, true);
	UpdatePluginInfoWithHost ();
}


PluginInfo &DistributorPlugin::Initialise (const HostInfo *Host) 
{
           return SpiralPlugin::Initialise (Host);
}



void DistributorPlugin::Reset()
{
	ResetPorts();
	m_Triggered = false;
	m_ChannelSelect = false;
	m_TrigDelay = 0;			
}


void DistributorPlugin::Execute() {
	const int Stream = 0;
	const int Switch = 1;
	const int Reset = 2;

	for (int n=0; n<m_HostInfo->BUFSIZE; n++) {
		float InpStream = InputExists (Stream) ? GetInput (Stream, n) : 0.0;
		float InpSwitch = InputExists (Switch) ? GetInput (Switch, n) : 0.0;
		float InpReset = InputExists (Reset) ? GetInput (Reset, n) : 0;
		
		if (InpReset) 
		{
			m_Triggered = false;
			m_ChannelSelect = false;
			m_TrigDelay = 0;			
		}

		if (InpSwitch <= 0.0) 
			m_Triggered = false;
		

		if (! m_Triggered && (InpSwitch > 0.0)) 
		{
			m_Triggered = true;
			m_ChannelSelect += 2;
			if (m_ChannelSelect >= (GetChannelCount()*2)) 
				m_ChannelSelect = 0;
				
			m_TrigDelay = 0;
		}

		// A fading voice needs its last pitch, even if the switch was mid-buffer.
		const int previous = n == 0 ? m_HostInfo->BUFSIZE - 1 : n - 1;
		for (int port = 0; port < m_PluginInfo.NumOutputs; port += 2)
		{
			const bool active = port == m_ChannelSelect;
			SetOutput(port + Stream, n, active ? InpStream : (*GetOutputBuf(port + Stream))[previous]);
			SetOutput(port + Switch, n, active && m_TrigDelay < 10 ? InpSwitch : 0.0f);
		}
		if (m_TrigDelay < 10)
			++m_TrigDelay;
	}
}

void DistributorPlugin::ExecuteCommands () 
{
	if (m_AudioCH->IsCommandWaiting ()) 
	{
		switch (m_AudioCH->GetCommand()) {
			case SETCHANNELCOUNT : 
			{
				SetChannelCount(GetChannelCount());
			}	
			break;
		}
	}
}

void DistributorPlugin::Describe(Spiral::Core::Description &d) 
{
	d.Value(m_Version).Separator(" ").Value(GetChannelCount()).Separator(" ");
}

void DistributorPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int Version;

	// an old patch has no state for it at all
	if (r.More())
	{
		r.Value(Version);
	}
	else
	{
		//No Version, so use Version 1
		Version = 1;
	}

	switch (Version)
	{
		case 2:
		{
			r.Value(AsSigned(m_ChannelCount));
			m_ChannelCount.Clamp();
			SetChannelCount (AsSigned(m_ChannelCount));
		}
		break;
		
		case 1:
		{
			//use original fixed defaults
			SetChannelCount (4);
		}
		break;
	}	
}
