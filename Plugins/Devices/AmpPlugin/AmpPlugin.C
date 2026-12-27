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
#include <iomanip>
#include <sstream>
#include "AmpPlugin.h"
#include "SpiralIcon.xpm"

#define PI 3.141592654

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
	return new AmpPlugin;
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
	return 0x0009;
}

string SpiralPlugin_GetName()
{
	return "Amp";
}

string SpiralPlugin_GetGroupName()
{
	return "Amps/Mixers";
}
}

///////////////////////////////////////////////////////

AmpPlugin::AmpPlugin()
{
	m_PluginInfo.Name="Amp";
	m_PluginInfo.Width = 120;
	m_PluginInfo.Height = 140;
	m_PluginInfo.NumInputs=3;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");
	m_PluginInfo.PortTips.push_back("Gain CV");
	m_PluginInfo.PortTips.push_back("DC Offset CV");
	m_PluginInfo.PortTips.push_back("Output");
	SetString(DeviceName, "Amp");
	SetUnsigned(DeviceVersion, 1);

	m_Gain = FloatProperty(DefaultLinearFlags, 1.0, -2.0, 2.0, 0.001, 0.1);
	m_DC = FloatProperty(DefaultLinearFlags, 0.0, -2.0, 2.0, 0.001, 0.1);

	RegisterSharedProperty(m_Gain, "Gain", "Gain");
	RegisterSharedProperty(m_DC, "DC", "DC");
}

AmpPlugin::~AmpPlugin()
{
}

PluginInfo &AmpPlugin::Initialise(const HostInfo *Host)
{
	return SpiralPlugin::Initialise(Host);
}



void AmpPlugin::Execute()
{
	float in;
	
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		in = GetInput(0,n);
		in *= AsFloat(m_Gain)+GetInput(1,n);
		in += (-AsFloat(m_DC))+GetInput(2,n);
		SetOutput(0,n,in);
                //cerr << m_Gain << " ";	 
	}		
}
	
void AmpPlugin::Randomise()
{
}
	
void AmpPlugin::Describe(Spiral::Core::Description &d)
{
	const float gain = AsFloat(m_Gain);
	stringstream text;
	text << gain;
	float restored;

	if (!(text >> restored) || restored != gain)
	{
		text.clear();
		text.str("");
		text << setprecision(9) << gain;
	}

	d.Value(m_Version).Separator(" ").Value(text.str()).Separator(" ").Value(AsFloat(m_DC)).Separator(" ");
}

void AmpPlugin::Apply(Spiral::Core::Description::Reader &r)
{	
	int version;
	r.Value(version);
	r.Value(AsFloat(m_Gain)).Value(AsFloat(m_DC));
}
