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
#include <stdint.h>
#include <string.h>
#include "FormantFilterPlugin.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

/*
Public source code by alex@smartelectronix.com
Simple example of implementation of formant filter
Vowelnum can be 0,1,2,3,4 <=> A,E,I,O,U
Good for spectral rich input like saw or square
*/

//-------------------------------------------------------------VOWEL COEFFICIENTS
const double coeff[5][11]= {
{ 8.11044e-06,
8.943665402, -36.83889529, 92.01697887, -154.337906, 181.6233289,
-151.8651235,   89.09614114, -35.10298511, 8.388101016, -0.923313471  ///A
},
{4.36215e-06,
8.90438318, -36.55179099, 91.05750846, -152.422234, 179.1170248,  ///E
-149.6496211,87.78352223, -34.60687431, 8.282228154, -0.914150747
},
{ 3.33819e-06,
8.893102966, -36.49532826, 90.96543286, -152.4545478, 179.4835618,
-150.315433, 88.43409371, -34.98612086, 8.407803364, -0.932568035  ///I
},
{1.13572e-06,
8.994734087, -37.2084849, 93.22900521, -156.6929844, 184.596544,   ///O
-154.3755513, 90.49663749, -35.58964535, 8.478996281, -0.929252233
},
{4.09431e-07,
8.997322763, -37.20218544, 93.11385476, -156.2530937, 183.7080141,  ///U
-153.2631681, 89.59539726, -35.12454591, 8.338655623, -0.910251753
}
};
//---------------------------------------------------------------------------------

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
	return new FormantFilterPlugin;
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

FormantFilterPlugin::FormantFilterPlugin() :
m_TPTActive(false)
{
	Clear();

	m_PluginInfo.Name="FormantFilter";
	m_PluginInfo.Width=90;
	m_PluginInfo.Height=134;
	m_PluginInfo.NumInputs=2;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");
	m_PluginInfo.PortTips.push_back("Vowel CV");	
	m_PluginInfo.PortTips.push_back("Output");	
	
	SetUnsigned(DeviceVersion, 1);

	RegisterSharedProperty(m_Vowel, "Vowel", "Vowel");
	RegisterSharedProperty(Mode, "Mode", "Mode");

}

FormantFilterPlugin::~FormantFilterPlugin()
{
}

PluginInfo &FormantFilterPlugin::Initialise(const HostInfo *Host)
{	
	return SpiralPlugin::Initialise(Host);		
}

void FormantFilterPlugin::Reset()
{
	ResetPorts();
	Clear();
	
}

namespace
{

// Typical adult-male formant centers and bandwidths in Hz (Fant / Peterson
// & Barney style charts). Not from Zavalishin, and not the baked Classic
// coefficient tables, which almost certainly assume 44.1 kHz.
const double kFormantHz[5][3] = {
	{ 730.0, 1090.0, 2440.0 }, // A
	{ 530.0, 1840.0, 2480.0 }, // E
	{ 270.0, 2290.0, 3010.0 }, // I
	{ 570.0,  840.0, 2410.0 }, // O
	{ 300.0,  870.0, 2240.0 }  // U
};
const double kFormantBw[5][3] = {
	{ 90.0, 110.0, 140.0 },
	{ 70.0, 100.0, 120.0 },
	{ 50.0,  90.0, 120.0 },
	{ 80.0,  80.0, 120.0 },
	{ 50.0,  60.0, 110.0 }
};
const double kFormantAmp[5][3] = {
	{ 1.00, 0.70, 0.50 },
	{ 1.00, 0.70, 0.50 },
	{ 1.00, 0.70, 0.50 },
	{ 1.00, 0.70, 0.50 },
	{ 1.00, 0.70, 0.50 }
};
const double kPi = 3.14159265358979323846;

void MorphFormants(double pos, double fs,
                   double a1[3], double a2[3], double a3[3],
                   double k[3], double amp[3])
{
	if (pos < 0.0)
		pos = 0.0;
	if (pos > 4.0)
		pos = 4.0;

	unsigned left = (unsigned)pos;
	if (left > 3)
		left = 3;
	const double t = pos - (double)left;
	const unsigned right = left + 1;
	const double highest = fs * 0.49;

	for (unsigned b = 0; b < 3; ++b)
	{
		double freq = (1.0 - t) * kFormantHz[left][b] + t * kFormantHz[right][b];
		double bw = (1.0 - t) * kFormantBw[left][b] + t * kFormantBw[right][b];
		amp[b] = (1.0 - t) * kFormantAmp[left][b] + t * kFormantAmp[right][b];
		if (freq < 20.0)
			freq = 20.0;
		if (freq > highest)
			freq = highest;
		if (bw < 20.0)
			bw = 20.0;

		double q = freq / bw;
		if (q < 0.707)
			q = 0.707;
		if (q > 40.0)
			q = 40.0;

		const double g = tan(kPi * freq / fs);
		k[b] = 1.0 / q;
		a1[b] = 1.0 / (1.0 + g * (g + k[b]));
		a2[b] = g * a1[b];
		a3[b] = g * a2[b];
	}
}

// Band-pass tick, same structure as SVFilter Mode 1, without the 0.5 input
// scale that exists only to match Classic SVFilter. Peak ~Q, so the caller
// scales by k (=1/Q) to keep a unit sine near the formant amplitude.
double TickBand(double in, double a1, double a2, double a3,
                double &ic1, double &ic2)
{
	const double v3 = in - ic2;
	const double v1 = a1 * ic1 + a2 * v3;
	const double v2 = ic2 + a2 * ic1 + a3 * v3;
	ic1 = 2.0 * v1 - ic1;
	ic2 = 2.0 * v2 - ic2;
	return v1;
}

// Inspect binary32 before arithmetic so even signaling NaNs can be silenced safely.
// The magnitude cutoff is 4096, the same as the Moog and SVFilter cable inputs.
float ReadCable(float input)
{
	uint32_t bits;
	memcpy(&bits, &input, sizeof(bits));
	if ((bits & 0x7fffffffu) >= 0x45800000u)
		bits = 0;
	memcpy(&input, &bits, sizeof(input));
	return input;
}

}

void FormantFilterPlugin::VowelProperty::Store(float value)
{
	m_LastAccepted = value;
	Value = Spiral::Core::DefaultFloat(value);
	if (m_Channels)
		m_Channels->Set(GetLabel(), value);
}

float FormantFilterPlugin::VowelProperty::Read()
{
	if (Value.Type == Spiral::Core::NumericPropertyValue::Float && Contains(Value.AsFloat))
		m_LastAccepted = Value.AsFloat;
	else
		Value = Spiral::Core::DefaultFloat(m_LastAccepted);

	return m_LastAccepted;
}

void FormantFilterPlugin::VowelProperty::RegisterChannel(Spiral::Core::ChannelHandler &channels, std::string label)
{
	BoundedFloatProperty::RegisterChannel(channels, label);
	m_Channels = &channels;
}

// Mode 1 is a parallel bank of three TPT/ZDF state-variable band-passes
// (Simper/Zavalishin form, the same core as SVFilter Mode 1). The book is
// not a formant book: prewarped g=tan(pi f/fs), zero-delay integrators, and
// modulating resonator parameters (not direct-form coefficients) come from
// it. The F1/F2/F3 tables are typical adult-male averages, not from the
// book and not a fit of the classic 10-pole musicdsp coefficients.
void FormantFilterPlugin::Execute()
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

void FormantFilterPlugin::ExecuteTPT()
{
	const float knob = m_Vowel.Read();
	float vow = knob;
	double a1[3], a2[3], a3[3], k[3], amp[3];
	const double fs = m_HostInfo->SAMPLERATE;

	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (!InputExists(0))
		{
			Clear();
			SetOutput(0,n,0);
			continue;
		}

		if (InputExists(1))
		{
			vow = fabs(ReadCable(GetInput(1,n))) * 4.0f;
			if (vow > 4.0f)
				vow = 4.0f;
		}
		else
			vow = knob;

		MorphFormants(vow, fs, a1, a2, a3, k, amp);

		const float in = ReadCable(GetInput(0,n));
		double out = 0.0;
		bool bad = false;
		for (unsigned b = 0; b < 3; ++b)
		{
			const double band = TickBand(in, a1[b], a2[b], a3[b], m_ic[b][0], m_ic[b][1]);
			out += amp[b] * k[b] * band;
			if (!isfinite(m_ic[b][0]) || !isfinite(m_ic[b][1]))
				bad = true;
		}

		if (bad || !isfinite(out))
		{
			for (unsigned b = 0; b < 3; ++b)
			{
				m_ic[b][0] = 0;
				m_ic[b][1] = 0;
			}
			out = 0;
		}

		SetOutput(0,n, (float)out);
	}
}

void FormantFilterPlugin::ExecuteLegacy()
{
	// The vowel played: the knob's setting, or the Vowel CV while one is
	// wired. The CV used to be written over the setting itself, so a patch
	// saved whatever the CV happened to be when the audio last ran.
	float vowel = m_Vowel.Read();

	float res,o[5],out=0, in=0;
	
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{		
		//reset memory if disconnected, and skip out (prevents CPU spike)
		if (! InputExists(0)) 
		{	
			Clear();
			out = 0;	 
		}
		else
		{
			in = ReadCable(GetInput(0,n));
			
			// work around denormal calculation CPU spikes where in --> 0
			if ((in >= 0) && (in < 0.000000001))
				in += 0.000000001;
			else
				if ((in <= 0) && (in > -0.000000001))
					in -= 0.000000001;
  
			for (int v=0; v<5; v++)
			{
				res= (float) (coeff[v][0]*(in*0.1f) +
						  coeff[v][1]*memory[v][0] +  
						  coeff[v][2]*memory[v][1] +
						  coeff[v][3]*memory[v][2] +
						  coeff[v][4]*memory[v][3] +
						  coeff[v][5]*memory[v][4] +
						  coeff[v][6]*memory[v][5] +
						  coeff[v][7]*memory[v][6] +
						  coeff[v][8]*memory[v][7] +
						  coeff[v][9]*memory[v][8] +
						  coeff[v][10]*memory[v][9] );

				memory[v][9]=memory[v][8];
				memory[v][8]=memory[v][7];
				memory[v][7]=memory[v][6];
				memory[v][6]=memory[v][5];
				memory[v][5]=memory[v][4];
				memory[v][4]=memory[v][3];
				memory[v][3]=memory[v][2];
				memory[v][2]=memory[v][1];
				memory[v][1]=memory[v][0];
				memory[v][0]=(double) res;
			
				o[v]=res;
			}
			
			if (InputExists(1)) 
			{	
				vowel=fabs(ReadCable(GetInput(1,n)))*4.0f;
			}
		
			// mix between vowel sounds
			if (vowel<1) 
			{
				out=Linear(0,1,vowel,o[1],o[0]); 
			}	
			else 
				if (vowel>1 && vowel<2) 
				{
					out=Linear(0,1,vowel-1.0f,o[2],o[1]);
				}	
			else 
				if (vowel>2 && vowel<3) 
				{
					out=Linear(0,1,vowel-2.0f,o[3],o[2]);
				}	
			else 
				if (vowel>3 && vowel<4) 
				{
					out=Linear(0,1,vowel-3.0f,o[4],o[3]);
				}	
			else 
				if (vowel==4) 
				{
					out=o[4];
				}	
		}		
		SetOutput(0,n,out);	 
	}
		
}
	
void FormantFilterPlugin::Randomise()
{
}

void FormantFilterPlugin::Clear()
{
	for (int i = 0; i < 5; i++)
	{
		for (int j = 0; j < 10; j++)
		{
			memory[i][j] = 0;
		}
	}

	for (int b = 0; b < 3; b++)
	{
		m_ic[b][0] = 0;
		m_ic[b][1] = 0;
	}
}
	
