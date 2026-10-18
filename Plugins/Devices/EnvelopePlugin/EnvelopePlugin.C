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
#include "EnvelopePlugin.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

static const FloatType TIMED_SLIDER_MAX = 3.0f;

// a bit of a crap filter to smooth clicks
static float SMOOTH = 0.99;
static float ONEMINUS_SMOOTH = 1-SMOOTH;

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
	return new EnvelopePlugin;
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
	return 0x0005;
}

string SpiralPlugin_GetName()
{
	return "Envelope";
}

string SpiralPlugin_GetGroupName()
{
	return "Control";
}
}

///////////////////////////////////////////////////////

EnvelopePlugin::EnvelopePlugin() :
m_Trigger(false),
m_t(-1.0f),
m_Current(0)
{
	m_PluginInfo.Name="Envelope";
	m_PluginInfo.Width=142;
	m_PluginInfo.Height=132;
	m_PluginInfo.NumInputs=2;
	m_PluginInfo.NumOutputs=2;
	m_PluginInfo.PortTips.push_back("Trigger CV");	
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("CV");	
	m_PluginInfo.PortTips.push_back("Output");
	
	SetString(DeviceName, "Envelope");
	SetUnsigned(DeviceVersion, 1);

	m_Attack = FloatProperty(DefaultLinearFlags, 0.0, 0, TIMED_SLIDER_MAX, 0.0001, 0.001);
	m_Decay = FloatProperty(DefaultLinearFlags, 0.5, 0, TIMED_SLIDER_MAX, 0.0001, 0.001);
	m_Sustain = FloatProperty(DefaultLinearFlags, 1.0, 0, 1, 0.0001, 0.001);
	m_Release = FloatProperty(DefaultLinearFlags, 1.0, 0, TIMED_SLIDER_MAX, 0.0001, 0.001);
	m_TrigThresh = FloatProperty(DefaultLinearFlags, 0.01, 0, 1, 0.0001, 0.001);
	m_Volume = FloatProperty(DefaultLinearFlags, 0.5, 0, 1, 0.0001, 0.001);

	RegisterSharedProperty(m_Attack, "Attack", "Attack");
	RegisterSharedProperty(m_Decay, "Decay", "Decay");
	RegisterSharedProperty(m_Sustain, "Sustain", "Sustain");
	RegisterSharedProperty(m_Release, "Release", "Release");
	RegisterSharedProperty(m_TrigThresh, "Threshold", "Threshold");
	RegisterSharedProperty(m_Volume, "Volume", "Volume");






}

EnvelopePlugin::~EnvelopePlugin()
{
}

PluginInfo &EnvelopePlugin::Initialise(const HostInfo *Host)
{	
	PluginInfo& Info = SpiralPlugin::Initialise(Host);
	m_SampleTime=1.0/(float)(m_HostInfo->SAMPLERATE);
	return Info;
}

void EnvelopePlugin::Reset()
{
	ResetPorts();
	m_SampleTime=1.0/(float)(m_HostInfo->SAMPLERATE);
	m_Trigger = false;
	m_t = -1.0f;
}



void EnvelopePlugin::Execute()
{
	float temp=0;
	bool Freeze=false;
	
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{	
		// Check the trigger CV values
		if (GetInput(0,n)>AsFloat(m_TrigThresh))
		{
			if (m_Trigger==false) 
			{
				m_t=0.0f; 
				m_Trigger=true;
			}
		}
		else
		{	
			m_Trigger=false;
		}

		// if we are in the envelope...
		if (m_t>=0 && m_t<AsFloat(m_Attack)+AsFloat(m_Decay)+AsFloat(m_Release))
		{
			// find out what part of the envelope we are in	
			// in the attack
			if (m_t<AsFloat(m_Attack))
			{
				// get normalised position to
				// get the volume between 0 and 1
				temp=m_t/AsFloat(m_Attack);
			}
			else
			// in the decay
			if (m_t<AsFloat(m_Attack)+AsFloat(m_Decay))
			{
				//if (n==0) cerr<<"in decay"<<endl;
				// normalised position in m_Attack->m_Decay range
				float nt=(m_t-AsFloat(m_Attack))/AsFloat(m_Decay);
				
				// volume between 1 and m_Sustain
				temp=(1-nt)+(AsFloat(m_Sustain)*nt);
			}
			else
			// in the release
			{
				//if (n==0) cerr<<"in release"<<endl;
				// normalised position in m_Decay->m_Release range
				float nt=(m_t-(AsFloat(m_Attack)+AsFloat(m_Decay)))/AsFloat(m_Release);
				
				// volume between m_Sustain and 0
				temp=AsFloat(m_Sustain)*(1-nt);
				
				if (AsFloat(m_Release)<0.2f)
				{
					temp=AsFloat(m_Sustain);
				}
				
				if (m_Trigger) Freeze=true;
			}
			
			temp*=AsFloat(m_Volume);
			
			if (!feq(temp,m_Current,0.01))
			{
				// only filter if necc
				temp=(temp*ONEMINUS_SMOOTH+m_Current*SMOOTH);
			}
			
			SetOutput(0,n,temp);
			SetOutput(1,n,GetInput(1,n)*temp); 
			m_Current=temp;
				
			if (!Freeze) m_t+=m_SampleTime;
		}
		else
		{
			if (!feq(temp,m_Current,0.01)) 
			{
				temp=m_Current*SMOOTH;
			}
			
			SetOutput(0,n,temp);
			SetOutput(1,n,GetInput(1,n)*temp); 
			m_Current=temp;
			
			// if we've run off the end
			if (m_t>AsFloat(m_Attack)+AsFloat(m_Decay)+AsFloat(m_Release))
			{
				m_t=-1;
				return;
			}

		}
	} 	
}

void EnvelopePlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(m_Version)
		.Separator(" ")
		.Value(AsFloat(m_Attack))
		.Separator(" ")
		.Value(AsFloat(m_Decay))
		.Separator(" ")
		.Value(AsFloat(m_Sustain))
		.Separator(" ")
	.Value(AsFloat(m_Release)).Separator(" ").Value(AsFloat(m_Volume)).Separator(" ").Value(AsFloat(m_TrigThresh));
}

void EnvelopePlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int version;
	r.Value(version);
	r.Value(AsFloat(m_Attack))
		.Value(AsFloat(m_Decay))
		.Value(AsFloat(m_Sustain))
		.Value(AsFloat(m_Release))
		.Value(AsFloat(m_Volume))
		.Value(AsFloat(m_TrigThresh));
}
