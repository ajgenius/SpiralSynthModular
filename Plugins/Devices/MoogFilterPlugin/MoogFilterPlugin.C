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
#include "Finite.h"
#include "MoogFilterPlugin.h"
#include "SpiralIcon.xpm"

#define PI 3.141592654

using namespace std;
using namespace Spiral::Core;

static const int GRANULARITY = 10;

static float FiniteInputOrZero(float value)
{
	return IsFinite(value) ? value : 0.0f;
}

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
	return new MoogFilterPlugin;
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
	return 0x000d;
}

string SpiralPlugin_GetName()
{
	return "Moog Filter";
}

string SpiralPlugin_GetGroupName()
{
	return "Filters/FX";
}
}

///////////////////////////////////////////////////////

MoogFilterPlugin::MoogFilterPlugin() :
fs(44100.0f),
fc(1000.0f),
f(0.0f),
p(0.0f),
q(0.0f),
b0(0.1f),
b1(0.0f),
b2(0.0f),
b3(0.0f),
b4(0.0f),
t1(0.0f),
t2(0.0f)
{
	m_PluginInfo.Name="Moog Filter";
	m_PluginInfo.Width=120;
	m_PluginInfo.Height=110;
	m_PluginInfo.NumInputs=3;
	m_PluginInfo.NumOutputs=3;
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("Cutoff CV");	
	m_PluginInfo.PortTips.push_back("Emphasis CV");	
	m_PluginInfo.PortTips.push_back("LowPass output");
	m_PluginInfo.PortTips.push_back("BandPass output");
	m_PluginInfo.PortTips.push_back("HighPass output");
	
	SetString(DeviceName, "Moog Filter");
	SetUnsigned(DeviceVersion, 1);

	Cutoff = FloatProperty(DefaultLinearFlags,0.5f, 0, 1, 0.0001, 0.001);
	Resonance = FloatProperty(DefaultLinearFlags,0.0f, 0, 1, 0.00001, 0.0001);

	RegisterSharedProperty(Cutoff, "Cutoff", "Cutoff");
	RegisterSharedProperty(Resonance, "Resonance", "Resonance");


}

MoogFilterPlugin::~MoogFilterPlugin()
{
}

PluginInfo &MoogFilterPlugin::Initialise(const HostInfo *Host)
{	
	PluginInfo& Info = SpiralPlugin::Initialise(Host);
	fs = m_HostInfo->SAMPLERATE;
	return Info;
}



void MoogFilterPlugin::Reset()
{
	ResetPorts();
	fs = m_HostInfo->SAMPLERATE;
	Clear();
}

void MoogFilterPlugin::Execute()
{
	float in, Q;
	
	// Early out?	
	// We don't want to early out if the resonance is set to
	// self oscillation, as this turns into an generator
	// in it's own right...
	/*if (Resonance<0.5 && !GetInput(2))
	{
		if (!m_Input[0] || m_Input[0]->IsEmpty())
		{
			cerr<<"moog early out"<<endl;
		
			m_Output[0]->Zero();
			m_Output[1]->Zero();	
			m_Output[2]->Zero();				
			return;
		}
	}*/
	
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (n%GRANULARITY==0)
		{
			fc = (AsFloat(Cutoff)+FiniteInputOrZero(GetInput(1,n)))*0.25;
			if (fc<0) fc=0;
			if (fc > 0.75f)
				fc = 0.75f;
			
			q = 1.0f - fc;
			p = fc + 0.8f * fc * q;
			f = p + p - 1.0f;
			Q = ((AsFloat(Resonance)+FiniteInputOrZero(GetInput(2,n)))*6)-3.0f;
			q = Q + (1.0f + 0.5f * q * (1.0f - q + 5.6f * q * q));
		}

		in = FiniteInputOrZero(GetInput(0,n));
		
		if (in == 0)
		{
			Clear();
			SetOutput(0,n,0);	 
	  		SetOutput(1,n,0);
			SetOutput(2,n,0);	
		} else {				
			in -= q * b4;
			
			if (in>1) in=1;
			if (in<-1) in=-1;
									
			t1 = b1; b1 = (in + b0) * p - b1 * f;
			t2 = b2; b2 = (b1 + t1) * p - b2 * f;
			t1 = b3; b3 = (b2 + t2) * p - b3 * f;		
     			     b4 = (b3 + t1) * p - b4 * f;	
			b4 = b4 - b4 * b4 * b4 * 0.166667f;
			
			b0 = in;	
			 
			const float difference = in - b4;
			const float band = 3.0f * (b3 - b4);
			if (!IsFinite(b1) || !IsFinite(b2) || !IsFinite(b3) ||
			    !IsFinite(b4) || !IsFinite(difference) || !IsFinite(band))
			{
				Clear();
				SetOutput(0,n,0);
				SetOutput(1,n,0);
				SetOutput(2,n,0);
				continue;
			}
			SetOutput(0,n,b4);	 
			SetOutput(1,n,difference);
			SetOutput(2,n,band);
		}
	}			
}

void MoogFilterPlugin::Clear()
{
	b0 = 0.0f;
	b1 = 0.0f;
	b2 = 0.0f;
	b3 = 0.0f;
	b4 = 0.0f;
	t1 = 0.0f;
	t2 = 0.0f;
}

void MoogFilterPlugin::Randomise()
{
}
	
void MoogFilterPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(m_Version).Separator(" ").Value(AsFloat(Cutoff)).Separator(" ").Value(AsFloat(Resonance)).Separator(" ");
}

void MoogFilterPlugin::Apply(Spiral::Core::Description::Reader &r)
{	
	int version;
	r.Value(version);
	r.Value(AsFloat(Cutoff)).Value(AsFloat(Resonance));
}
