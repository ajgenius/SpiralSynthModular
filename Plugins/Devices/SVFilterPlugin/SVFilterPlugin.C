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
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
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
}

///////////////////////////////////////////////////////

SVFilterPlugin::SVFilterPlugin() :
m_TPTActive(false),
m_LastCutoff(0.0f),
m_LastResonance(0.0f),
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
m_n(0.0f),
m_ic1(0.0f),
m_ic2(0.0f)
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
	SetUnsigned(DeviceVersion, 2);

	Cutoff = FloatProperty(DefaultLinearFlags, m_LastCutoff, 0, 1, 0.0001, 0.001);
	Resonance = FloatProperty(DefaultLinearFlags, m_LastResonance, 0, 1, 0.00001, 0.0001);

	RegisterSharedProperty(Cutoff, "Cutoff", "Cutoff");
	RegisterSharedProperty(Resonance, "Resonance", "Resonance");
	RegisterSharedProperty(Mode, "Mode", "Mode");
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
	const bool useTPT = Mode.ReadTPT(*m_AudioCH, m_TPTActive);
	if (useTPT != m_TPTActive)
	{
		Clear();
		m_TPTActive = useTPT;
	}

	if (useTPT)
	{
		ExecuteTPT();
		return;
	}
	ExecuteLegacy();
}

namespace
{
	float ReadKnob(float &setting, float &lastAccepted)
	{
		const float value = setting;
		if (isfinite(value) && value >= 0.0f && value <= 1.0f)
			lastAccepted = value;
		else
			setting = lastAccepted;

		return lastAccepted;
	}

	// A cable can carry a signaling NaN. Inspect the binary32 magnitude before any
	// floating-point comparison. 4096 is 72 dB above unit signal level.
	float ReadCable(float input)
	{
		uint32_t bits;
		memcpy(&bits, &input, sizeof(bits));
		if ((bits & 0x7fffffffu) >= 0x45800000u)
			bits = 0;

		memcpy(&input, &bits, sizeof(input));
		return input;
	}

	// The Chamberlin update has determinant 1 - f*q and trace 2 - f*q - f*f.
	// Test extended-range CV against its pole stability limits.
	bool StableClassic(double f, double damping)
	{
		const double loss = f * damping;
		return loss >= 0 && f * f + 2 * loss < 4;
	}
}

void SVFilterPlugin::ExecuteLegacy()
{
	float in;

    for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (n%GRANULARITY==0)
		{
			const float cut = ReadKnob(AsFloat(Cutoff), m_LastCutoff);
			const float res = ReadKnob(AsFloat(Resonance), m_LastResonance);
			const float cutCV = ReadCable(GetInput(1,n));
			const float resCV = ReadCable(GetInput(2,n));
			fc = 4000.0f*(cut+cutCV);
			q = 1-res+resCV;

			// Out-of-band cutoff aliases in the sine coefficient. Ignore that cable
			// before testing the damping against the effective cutoff.
			const bool extendedCut = fabsf(cutCV) > 1.0f;
			if (extendedCut && (fc < 0 || fc >= 0.5 * fs))
				fc = 4000.0f*cut;

			m_f = 2.0f*sin(PI*fc/fs);

			if (fabsf(resCV) > 1.0f && !StableClassic(m_f, q))
				q = 1-res;

			if (extendedCut && !StableClassic(m_f, q))
			{
				fc = 4000.0f*cut;
				m_f = 2.0f*sin(PI*fc/fs);
			}
		}

		in = ReadCable(GetInput(0,n));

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

			// A sustained unstable modulation can grow even with finite cable samples.
			// Clear the recurrence before a tap can overflow a float output.
			if (fabs(m_l) > FLT_MAX || fabs(m_b) > FLT_MAX || fabs(m_h) > FLT_MAX
			    || fabs(m_n) > FLT_MAX || fabs(m_p) > FLT_MAX)
				Clear();
		}
		
		SetOutput(0,n,m_l);
		SetOutput(1,n,m_b);
		SetOutput(2,n,m_h);
		SetOutput(3,n,m_n);
		SetOutput(4,n,m_p);
	}

}

// Zavalishin's TPT/ZDF state-variable filter (Simper's form). Cutoff is the
// same 4000*(knob+CV) Hz map as Classic, prewarped with g=tan(pi f/fs) and
// clamped below Nyquist. Damping k follows Classic's 1-resonance+CV.
void SVFilterPlugin::ExecuteTPT()
{
	const float cut = ReadKnob(AsFloat(Cutoff), m_LastCutoff);
	const float res = ReadKnob(AsFloat(Resonance), m_LastResonance);
	const double highest = fs * 0.49;
	double a1 = 0;
	double a2 = 0;
	double a3 = 0;
	double k = 1;

	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (n%GRANULARITY==0)
		{
			double frequency = 4000.0 * (cut + ReadCable(GetInput(1,n)));
			if (frequency < 0.0)
				frequency = 0.0;
			if (frequency > highest)
				frequency = highest;
			const double g = tan(PI * frequency / fs);

			k = 1.0 - res + ReadCable(GetInput(2,n));
			if (k < 0.0)
				k = 0.0;
			a1 = 1.0 / (1.0 + g * (g + k));
			a2 = g * a1;
			a3 = g * a2;
		}

		const float in = ReadCable(GetInput(0,n));
		const double v0 = 0.5 * in;
		const double v3 = v0 - m_ic2;
		const double v1 = a1 * m_ic1 + a2 * v3;
		const double v2 = m_ic2 + a2 * m_ic1 + a3 * v3;
		float low = v2;
		float band = v1;
		float high = v0 - k * v1 - v2;

		m_ic1 = 2 * v1 - m_ic1;
		m_ic2 = 2 * v2 - m_ic2;

		if (!isfinite(m_ic1) || !isfinite(m_ic2) || !isfinite(low)
		    || !isfinite(band) || !isfinite(high))
		{
			m_ic1 = 0;
			m_ic2 = 0;
			low = 0;
			band = 0;
			high = 0;
		}

		m_l = low;
		m_b = band;
		m_h = high;
		m_n = low + high;
		m_p = low - high;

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

void SVFilterPlugin::Clear()
{
	m_h=0.0f;
	m_b=0.0f;
	m_l=0.0f;
	m_p=0.0f;
	m_n=0.0f;
	m_ic1=0.0f;
	m_ic2=0.0f;
}

void SVFilterPlugin::Migrate(Spiral::Core::Description &d)
{
	if (d.Version() != 1)
		return;

	if (d.Values().size() == 3)
	{
		d.SetValue(1, AsFloat(Cutoff));
		d.SetValue(2, AsFloat(Resonance));
	}
	d.SetValue(0, 2);
}
