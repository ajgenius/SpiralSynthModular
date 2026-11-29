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
#include "AnotherFilterPlugin.h"
#include "SpiralIcon.xpm"

#define PI 3.141592654

using namespace std;
using namespace Spiral::Core;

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
	return new AnotherFilterPlugin;
}

int SpiralPlugin_GetType()
{
	return SPIRAL_PLUGIN_TYPE_DEVICE;
}

const char** SpiralPlugin_GetIcon()
{
	return SpiralIcon_xpm;
}
}

///////////////////////////////////////////////////////

AnotherFilterPlugin::AnotherFilterPlugin() :
Cutoff(0, 0, 1, 0.0001f, 0.0001f),
Resonance(0, 0, 1, 0.00001f, 0.00001f),
m_TPTActive(false),
vibrapos(0.0f),
vibraspeed(0.0f)
{
	m_PluginInfo.Name="AnotherLPF";
	m_PluginInfo.Width=120;
	m_PluginInfo.Height=134;
	m_PluginInfo.NumInputs=3;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("Cutoff CV");	
	m_PluginInfo.PortTips.push_back("Emphasis CV");	
	m_PluginInfo.PortTips.push_back("LowPass output");
	
	SetUnsigned(DeviceVersion, 1);

	RegisterSharedProperty(Cutoff, "Cutoff", "Cutoff");
	RegisterSharedProperty(Resonance, "Resonance", "Resonance");
	RegisterSharedProperty(Mode, "Mode", "Filter topology");
}

AnotherFilterPlugin::~AnotherFilterPlugin()
{
}

PluginInfo &AnotherFilterPlugin::Initialise(const HostInfo *Host)
{	
	return SpiralPlugin::Initialise(Host);		
}

void AnotherFilterPlugin::Reset()
{
	ResetPorts();
	ClearFilter();
}

void AnotherFilterPlugin::ClearFilter()
{
	m_TPT = AnotherFilterTPT::State();
	vibrapos = 0.0f;
	vibraspeed = 0.0f;
}

void AnotherFilterPlugin::Execute()
{
	const bool useTPT = Mode.ReadTPT();
	if (useTPT != m_TPTActive)
	{
		ClearFilter();
		m_TPTActive = useTPT;
	}

	if (useTPT)
		ExecuteTPT();
	else
		ExecuteClassic();
}

void AnotherFilterPlugin::ExecuteClassic()
{
	const float cutoff = Cutoff.Read();
	const float resonance = Resonance.Read();
					
    for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (n%GRANULARITY==0)
		{
			const float cutCV = VAFilter::ReadCable(GetInput(1, n));
			const float resCV = VAFilter::ReadCable(GetInput(2, n));

			w = 2.0*PI*((cutoff+cutCV)*10000+1)/m_HostInfo->SAMPLERATE; // Pole angle
			q = 1.0-w/(2.0*(((resonance+resCV)*10+1)+0.5/(1.0+w))+w-2.0); // Pole magnitude
			r = q*q;
			c = r+1.0-2.0*cos(w)*q;
		}

		/* Accelerate vibra by signal-vibra, multiplied by lowpasscutoff */
		const float in = VAFilter::ReadCable(GetInput(0, n));
		vibraspeed += (in*0.3f - vibrapos) * c;

  		/* Add velocity to vibra's position */
  		vibrapos += vibraspeed;

  		/* Attenuate/amplify vibra's velocity by resonance */
  		vibraspeed *= r;

		// needs clipping :(
		if (vibrapos>1.0f) vibrapos=1.0f;
		if (vibrapos<-1.0f) vibrapos=-1.0f;

  		/* Store new value */
  		SetOutput(0,n,vibrapos);
	}
}
	
void AnotherFilterPlugin::Randomise()
{
}

void AnotherFilterPlugin::ExecuteTPT()
{
	const double cutoff = Cutoff.Read();
	const double resonance = Resonance.Read();
	AnotherFilterTPT::Coefficients coefficients;

	for (int n = 0; n < m_HostInfo->BUFSIZE; ++n)
	{
		if (n % GRANULARITY == 0)
		{
			const double cut = cutoff + VAFilter::ReadCable(GetInput(1, n));
			const double res = resonance + VAFilter::ReadCable(GetInput(2, n));
			coefficients.Set(cut, res, m_HostInfo->SAMPLERATE);
		}

		SetOutput(0, n, coefficients.Lowpass(GetInput(0, n), m_TPT));
	}
}
