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
#include "BeatMatchPlugin.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"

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
	return new BeatMatchPlugin;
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
	return 48;
}

string SpiralPlugin_GetName()
{
	return "BeatMatch";
}

string SpiralPlugin_GetGroupName()
{
	return "Maths/Logic";
}
}

///////////////////////////////////////////////////////

BeatMatchPlugin::BeatMatchPlugin() :
m_Triggered(false),
m_EstimatedDuration(100),
m_BeatTime(100),
m_NextBeat(100),
m_OutputLevel(1.0f)
{
	m_PluginInfo.Name="BeatMatch";
	m_PluginInfo.Width=80;
	m_PluginInfo.Height=80;
	m_PluginInfo.NumInputs=1;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("Output");
	
	SetString(DeviceName, "BeatMatch");
	SetUnsigned(DeviceVersion, 1);

	m_Sensitivity = FloatProperty(DefaultLinearFlags, 0.5, 0.0, 1.0, 0.0001, 0.01);
	RegisterSharedProperty(m_Sensitivity, "Sensitivity", "Sensitivity");
}

BeatMatchPlugin::~BeatMatchPlugin()
{
}

PluginInfo &BeatMatchPlugin::Initialise(const HostInfo *Host)
{	
	return SpiralPlugin::Initialise(Host);
}



void BeatMatchPlugin::Reset()
{
	ResetPorts();
	m_Triggered = false;
	m_EstimatedDuration = 100;
	m_BeatTime = 100;
	m_NextBeat = 100;
	m_OutputLevel = 1.0f;
}

void BeatMatchPlugin::Execute()
{	
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		bool Triggered=false;
		if (GetInput(0,n)>0)
		{
			if(!m_Triggered)
			{
				m_Triggered=true;
				Triggered=true;
			}
		}
		else
		{
			if (m_Triggered)
			{
				m_Triggered=false;
				Triggered=true;
			}
		}
		
		if (Triggered)
		{
			// adjust estimated duration
			// error = m_BeatTime
			m_EstimatedDuration-=(int)(m_BeatTime*AsFloat(m_Sensitivity));
			m_BeatTime=m_EstimatedDuration;
			
			// push the sync closer
			int HalfBeat = m_EstimatedDuration/2;
			if (m_NextBeat < HalfBeat)
				m_NextBeat -= (int)(HalfBeat * AsFloat(m_Sensitivity));
			else
				m_NextBeat += (int)(HalfBeat * AsFloat(m_Sensitivity));
		}
		
		if (m_NextBeat<=0)
		{
			m_NextBeat=m_EstimatedDuration;
			m_OutputLevel=-m_OutputLevel;
		}
		
		m_NextBeat--;
		m_BeatTime--;
		
		SetOutput(0,n,m_OutputLevel);
	}
}

void BeatMatchPlugin::ExecuteCommands()
{
}
	
void BeatMatchPlugin::Describe(Spiral::Core::Description &d) 
{
	d.Value(m_Version).Line();
	d.Value(AsFloat(m_Sensitivity)).Separator(" ");
}

void BeatMatchPlugin::Apply(Spiral::Core::Description::Reader &r) 
{
	int version;
	r.Value(version);
	r.Value(AsFloat(m_Sensitivity));
}
