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
#include <stdlib.h>
#include "SVFilterPlugin.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

static const double PI = 3.141592654;
static const int GRANULARITY = 10;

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
	return new SVFilterPlugin;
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
	return 0x000c;
}

string SpiralPlugin_GetName()
{
	return "SVF";
}

string SpiralPlugin_GetGroupName()
{
	return "Filters/FX";
}
}

///////////////////////////////////////////////////////

SVFilterPlugin::SVFilterPlugin() :
fs(44100.0f),
fc(1000.0f),
q(1.0f),
m_f(0.0f),
m_q(0.0f),
m_qnrm(0.0f),
m_h(0.0f),
m_b(0.0f), 
m_l(0.0f),
m_p(0.0f),
m_n(0.0f)
{
        m_Version = 2;
        m_PluginInfo.Name="SVF";
	m_PluginInfo.Width=120;
	m_PluginInfo.Height=110;
	m_PluginInfo.NumInputs=3;
	m_PluginInfo.NumOutputs=5;
	m_PluginInfo.PortTips.push_back("Input");
	m_PluginInfo.PortTips.push_back("Cutoff CV");
	m_PluginInfo.PortTips.push_back("Emphasis CV");
	m_PluginInfo.PortTips.push_back("LowPass output");
	m_PluginInfo.PortTips.push_back("BandPass output");
	m_PluginInfo.PortTips.push_back("HighPass output");
	m_PluginInfo.PortTips.push_back("Notch output");
	m_PluginInfo.PortTips.push_back("Peaking output");
	SetString(DeviceName, "SVF");
	SetUnsigned(DeviceVersion, 1);

	Cutoff = FloatProperty(DefaultLinearFlags, 0.0f, 0, 1, 0.0001, 0.001);
	Resonance = FloatProperty(DefaultLinearFlags, 0.0f, 0, 1, 0.00001, 0.0001);

	RegisterSharedProperty(Cutoff, "Cutoff", "Cutoff");
	RegisterSharedProperty(Resonance, "Resonance", "Resonance");


}

SVFilterPlugin::~SVFilterPlugin()
{
}

PluginInfo &SVFilterPlugin::Initialise(const HostInfo *Host)
{
	PluginInfo& Info = SpiralPlugin::Initialise(Host);
	fs = m_HostInfo->SAMPLERATE;
	return Info;
}



void SVFilterPlugin::Reset()
{
	ResetPorts();
	fs = m_HostInfo->SAMPLERATE;
	Clear();
}

void SVFilterPlugin::Execute()
{
	float in;

    for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (n%GRANULARITY==0)
		{
			fc = 4000.0f*(AsFloat(Cutoff)+GetInput(1,n));
			q  = 1-AsFloat(Resonance)+GetInput(2,n);
			m_f = 2.0f*sin(PI*fc/fs);
		}

		in = GetInput(0,n);

		if (in == 0)
			Clear();	 
		else 
		{				
			float scale=0.5f;

			m_l = m_l + m_f*m_b;
			m_h = scale*in - m_l - q*m_b;
			m_b = m_b + m_f*m_h;
			m_n = m_l + m_h;
			m_p = m_l - m_h;
		}
		
		SetOutput(0,n,m_l);
		SetOutput(1,n,m_b);
		SetOutput(2,n,m_h);
		SetOutput(3,n,m_n);
		SetOutput(4,n,m_p);
	}

}

void SVFilterPlugin::Randomise()
{
}

void SVFilterPlugin::Describe(Spiral::Core::Description &d) {
     d.Value(m_Version).Separator(" ").Value(AsFloat(Cutoff)).Separator(" ").Value(AsFloat(Resonance)).Separator(" ");
}

void SVFilterPlugin::Apply(Spiral::Core::Description::Reader &r) {
     int version;
     double dummy;
     r.Value(version);
     switch (version) {
       case 1: // r.Value(fc).Value(q);
               r.Value(dummy).Value(dummy);
               break;
       case 2:
		   r.Value(AsFloat(Cutoff)).Value(AsFloat(Resonance));
               break;
     }
}

void SVFilterPlugin::Clear()
{
	m_h=0.0f;
	m_b=0.0f;
	m_l=0.0f;
	m_p=0.0f;
	m_n=0.0f;
}

void SVFilterPlugin::Migrate(Spiral::Core::Description &d)
{
	if (d.Version() != 1)
		return;

	if (d.Values().size() == 3)
	{
		double fc = atof(d.Values()[1].c_str());
		double q = atof(d.Values()[2].c_str());
		d.SetValue(1, (float)(fc / 4000.0));
		d.SetValue(2, (float)(1.0 - q));
	}

	d.SetValue(0, 2);
}
