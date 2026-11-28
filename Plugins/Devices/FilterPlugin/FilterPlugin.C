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
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "FilterPlugin.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

static const float MAX_RES = 10;
static const float MIN_RES = 1;
static const float MAX_CUTOFF = 3000;
static const float MIN_CUTOFF = 500;
static const int   FILTERGRAN = 50;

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
	return new FilterPlugin;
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

FilterPlugin::FilterPlugin() :
fs(0),     			// Sampling frequency
m_TPTActive(false),
m_LastFC(100),
m_LastQ(1),
k(1.0)               // Set overall filter gain
{
	m_ic[0][0] = m_ic[0][1] = m_ic[1][0] = m_ic[1][1] = 0;

	m_PluginInfo.Name="Filter";
	m_PluginInfo.Width=120;
	m_PluginInfo.Height=134;
	m_PluginInfo.NumInputs=3;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("Cutoff CV");	
	m_PluginInfo.PortTips.push_back("Emphasis CV");	
	m_PluginInfo.PortTips.push_back("Output");
	
	SetUnsigned(DeviceVersion, 2);

	// The original editor's cutoff slider ran 0 to 100 and stored its
	// square plus 10, and its resonance knob ran 0 to 10 and stored one
	// more: these are the ranges of the values kept, not of the controls.
	fc = FloatProperty(DefaultLinearFlags, 100, 10, 10010, 0.01,  1);
	Q = FloatProperty(DefaultLinearFlags, 1, 1, 11, 0.01, 0.1);

	RegisterSharedProperty(fc, "Cutoff", "Cutoff in Hz, 10 to 10010");
	RegisterSharedProperty(Q, "Resonance", "Resonance, 1 to 11");

	m_RevCutoffMod = ToggleProperty(Property::WriteOnly, false);
	m_RevResonanceMod = ToggleProperty(Property::WriteOnly, false);
	RegisterSharedProperty(m_RevCutoffMod, "RevC", "Reverse cutoff CV");
	RegisterSharedProperty(m_RevResonanceMod, "RevR", "Reverse resonance CV");
	RegisterSharedProperty(Mode, "Mode", "Mode");
	
}

FilterPlugin::~FilterPlugin()
{
}

PluginInfo &FilterPlugin::Initialise(const HostInfo *Host)
{	
	PluginInfo& Info = SpiralPlugin::Initialise(Host);
	
	fs=m_HostInfo->SAMPLERATE;
	
	SetupCoeffs();
	
    iir.length = FILTER_SECTIONS;         	
    iir.coef = (float *) calloc(4 * iir.length + 1 , sizeof(float)); 
	
	if (!iir.coef) 
    { 
         printf("Unable to allocate coef array, exiting\n"); 
         exit(1); 
    } 		
	
	return Info;
}

void FilterPlugin::Reset()
{
	ResetPorts();

	fs=m_HostInfo->SAMPLERATE;
	SetupCoeffs();
	ClearTPT();
}

namespace
{

const double kPi = 3.14159265358979323846;
const double kButterQ[2] = { 1.3065629648763766, 0.5411961001461970 };
const float kKnobMin = 10.0f;
const float kKnobMax = 10010.0f;

// Reject nonfinite samples and magnitudes >= 4096 before any floating-point operation.
float ReadCable(float input)
{
	uint32_t bits;
	memcpy(&bits, &input, sizeof(bits));
	if ((bits & 0x7fffffffu) >= 0x45800000u)
		bits = 0;
	memcpy(&input, &bits, sizeof(input));
	return input;
}

void TPTCoeffs(double hz, double fs, double q, double &a1, double &a2, double &a3, double &k)
{
	double highest = fs * 0.49;
	if (hz < 20.0)
		hz = 20.0;
	if (hz > highest)
		hz = highest;
	if (q < 0.5)
		q = 0.5;
	if (q > 40.0)
		q = 40.0;

	const double g = tan(kPi * hz / fs);
	k = 1.0 / q;
	a1 = 1.0 / (1.0 + g * (g + k));
	a2 = g * a1;
	a3 = g * a2;
}

double TickLP(double in, double a1, double a2, double a3, double &ic1, double &ic2)
{
	const double v3 = in - ic2;
	const double v1 = a1 * ic1 + a2 * v3;
	const double v2 = ic2 + a2 * ic1 + a3 * v3;
	ic1 = 2.0 * v1 - ic1;
	ic2 = 2.0 * v2 - ic2;
	return v2;
}

double MapTPTCutoff(double knob, double cv, double fs)
{
	double raw = knob + cv * 1000.0;
	double t = (raw - kKnobMin) / (kKnobMax - kKnobMin);
	if (t < 0.0)
		t = 0.0;
	if (t > 1.0)
		t = 1.0;
	const double ny = fs * 0.49;
	const double lo = 20.0;
	if (ny <= lo)
		return lo;
	return lo * pow(ny / lo, t);
}

float ReadCutoffKnob(float &setting, float &lastAccepted)
{
	const float value = setting;
	if (isfinite(value) && value >= kKnobMin && value <= kKnobMax)
		lastAccepted = value;
	else
		setting = lastAccepted;
	return lastAccepted;
}

float ReadResonanceKnob(float &setting, float &lastAccepted)
{
	const float value = setting;
	if (isfinite(value) && value >= 1.0f && value <= 11.0f)
		lastAccepted = value;
	else
		setting = lastAccepted;
	return lastAccepted;
}
}

// Mode 1 is a 4-pole Butterworth low-pass made of two cascaded TPT/ZDF
// SVF sections (the same Simper/Zavalishin core as SVFilter Mode 1).
// Cutoff is an exponential 20 Hz to 0.49*fs map of the existing knob
// and CV. Resonance scales the Butterworth Qs. Parameters update every
// sample so sweeps do not zipper the way Classic's 50-sample updates do.
void FilterPlugin::Execute()
{
	const bool useTPT = Mode.ReadTPT(*m_AudioCH, m_TPTActive);
	if (useTPT != m_TPTActive)
	{
		ClearTPT();
		if (iir.history)
		{
			const unsigned bytes = 2 * iir.length * sizeof(float);
			memset(iir.history, 0, bytes);
		}
		m_TPTActive = useTPT;
	}

	if (useTPT)
	{
		ExecuteTPT();
		return;
	}
	ExecuteLegacy();
}

void FilterPlugin::ClearTPT()
{
	m_ic[0][0] = m_ic[0][1] = m_ic[1][0] = m_ic[1][1] = 0;
}

void FilterPlugin::ExecuteTPT()
{
	const float knob = ReadCutoffKnob(AsFloat(fc), m_LastFC);
	const float resKnob = ReadResonanceKnob(AsFloat(Q), m_LastQ);
	const double rate = fs;

	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (!InputExists(0))
		{
			SetOutput(0,n,0);
			continue;
		}

		const float cv1 = ReadCable(GetInput(1,n));
		const float cv2 = ReadCable(GetInput(2,n));
		const float cutCV = AsBoolean(m_RevCutoffMod) ? -cv1 : cv1;
		const float resCV = AsBoolean(m_RevResonanceMod) ? -cv2 : cv2;
		const double hz = MapTPTCutoff(knob, cutCV, rate);
		double resonance = resKnob + resCV;
		if (resonance < 1.0)
			resonance = 1.0;
		if (resonance > 11.0)
			resonance = 11.0;

		double a1[2], a2[2], a3[2], kq[2];
		for (unsigned s = 0; s < 2; ++s)
			TPTCoeffs(hz, rate, kButterQ[s] * resonance, a1[s], a2[s], a3[s], kq[s]);

		const float in = ReadCable(GetInput(0,n));
		double y = TickLP(in, a1[0], a2[0], a3[0], m_ic[0][0], m_ic[0][1]);
		y = TickLP(y, a1[1], a2[1], a3[1], m_ic[1][0], m_ic[1][1]);

		if (!isfinite(y) || !isfinite(m_ic[0][0]) || !isfinite(m_ic[0][1])
		    || !isfinite(m_ic[1][0]) || !isfinite(m_ic[1][1]))
		{
			ClearTPT();
			y = 0;
		}

		SetOutput(0,n, (float)y);
	}
}

void FilterPlugin::ExecuteLegacy()
{
	float Cutoff;
	float Resonance;
	float out, in;

	if (AsFloat(fc)<0) return;
   
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{

		//reset memory if disconnected, and skip out (prevents CPU spike)
		if (! InputExists(0)) 
		{	
			out = 0;	 
		}
		else
		{
			in = ReadCable(GetInput(0, n));
			
			// work around denormal calculation CPU spikes where in --> 0
			if ((in >= 0) && (in < 0.000000001))
				in += 0.000000001;
			else
				if ((in <= 0) && (in > -0.000000001))
					in -= 0.000000001;

			coef = iir.coef + 1;     /* Skip k, or gain */ 
			k=0.25;
	
			const float cutCV = ReadCable(GetInput(1, n));
			const float resCV = ReadCable(GetInput(2, n));
			Cutoff = AsFloat(fc) + (AsBoolean(m_RevCutoffMod) ? -cutCV : cutCV) * 1000;
			Resonance = AsFloat(Q) + (AsBoolean(m_RevResonanceMod) ? -resCV : resCV);
	 	
			Cutoff/=2;
	 
			if (Resonance>MAX_RES) Resonance=MAX_RES; 
			if (Cutoff>MAX_CUTOFF) Cutoff=MAX_CUTOFF; 
			if (Resonance<MIN_RES) Resonance=MIN_RES; 
			if (Cutoff<MIN_CUTOFF) Cutoff=MIN_CUTOFF; 
	 
			if (n%FILTERGRAN==0)
			{
				for (nInd = 0; nInd < iir.length; nInd++) 
				{
					a2 = ProtoCoef[nInd].a2; 
		
					a0 = ProtoCoef[nInd].a0; 
					a1 = ProtoCoef[nInd].a1; 
	          
					b0 = ProtoCoef[nInd].b0; 
					b1 = ProtoCoef[nInd].b1 / Resonance;      
					b2 = ProtoCoef[nInd].b2; 	
					szxform(&a0, &a1, &a2, &b0, &b1, &b2, Cutoff*(Cutoff/1000.0f), fs, &k, coef); 
					coef += 4;                       

					iir.coef[0] = k; 
				
					m_LastQ=AsFloat(Q);
					m_LastFC=AsFloat(fc);			
				}
			}		  
		 		 
		 	out = iir_filter(in/0.5f,&iir);
		}	 

	 	SetOutput(0,n,out);
	}		
}
	
void FilterPlugin::Migrate(Spiral::Core::Description &d)
{
	if (d.Version() != 1)
		return;

	const int revc = d.Field(3, "RevC"), revr = d.Field(4, "RevR");
	if (revc >= 0) d.SetValue(revc, false);
	if (revr >= 0) d.SetValue(revr, false);
	d.SetValue(0, 2);
}

void FilterPlugin::SetupCoeffs()
{
	ProtoCoef[0].a0 = 1.0; 
	ProtoCoef[0].a1 = 0; 
	ProtoCoef[0].a2 = 0; 
	ProtoCoef[0].b0 = 1.0; 
	ProtoCoef[0].b1 = 0.765367; 
	ProtoCoef[0].b2 = 1.0; 

	ProtoCoef[1].a0 = 1.0; 
	ProtoCoef[1].a1 = 0; 
	ProtoCoef[1].a2 = 0; 
	ProtoCoef[1].b0 = 1.0; 
	ProtoCoef[1].b1 = 1.847759; 
	ProtoCoef[1].b2 = 1.0; 
} 
