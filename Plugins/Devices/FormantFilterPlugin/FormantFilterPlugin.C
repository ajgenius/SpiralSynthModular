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
#include <algorithm>
#include <math.h>
#include "Compatibility.h"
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

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new FormantFilterPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

FormantFilterPlugin::FormantFilterPlugin()
{
	Clear();

	m_PluginInfo.Name="FormantFilter";
	m_PluginInfo.Width=90;
	m_PluginInfo.Height=110;
	m_PluginInfo.NumInputs=2;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");
	m_PluginInfo.PortTips.push_back("Vowel CV");	
	m_PluginInfo.PortTips.push_back("Output");
	SetUnsigned(DeviceVersion, 1);

	m_Vowel = FloatProperty(DefaultLinearFlags,0, 0, 4, 0.0001, 0.001);

	RegisterSharedProperty(m_Vowel, "Vowel", "Vowel");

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

static const double MaxSignalMagnitude = 1e7;

static bool InSignalRange(float sample)
{
	const float magnitude = fabsf(sample);
	return magnitude > 1e-17 && magnitude < MaxSignalMagnitude;
}

void FormantFilterPlugin::Execute()
{
	if (!InputExists(0))
	{
		Clear();
		if (OutputExists(0))
			GetOutputBuf(0)->Zero();
		return;
	}

	const float requested = AsFloat(m_Vowel);
	const float knob = SSMCompat::IsFinite(requested) ? CLAMP(requested, 0.f, 4.f) : 0.f;
	const bool hasVowelCV = InputExists(1);

	for (int n = 0; n < m_HostInfo->BUFSIZE; ++n)
	{
		const float sample = GetInput(0, n);
		const float input = InSignalRange(sample) ? sample : 0.f;
		float filtered[5];

		for (int v = 0; v < 5; ++v)
		{
			double *history = memory[v];
			const double result = coeff[v][0] * (input * 0.1f)
				+ coeff[v][1] * history[0] + coeff[v][2] * history[1]
				+ coeff[v][3] * history[2] + coeff[v][4] * history[3]
				+ coeff[v][5] * history[4] + coeff[v][6] * history[5]
				+ coeff[v][7] * history[6] + coeff[v][8] * history[7]
				+ coeff[v][9] * history[8] + coeff[v][10] * history[9];

			if (!SSMCompat::IsFinite(result) || fabs(result) >= MaxSignalMagnitude)
				{
				std::fill(history, history + 10, 0.0);
				filtered[v] = 0.f;
				continue;
				}

			std::copy_backward(history, history + 9, history + 10);
			history[0] = InSignalRange(static_cast<float>(result)) ? result : 0.0;
			filtered[v] = static_cast<float>(history[0]);
		}

		float vowel = knob;
		if (hasVowelCV)
		{
			const float cv = GetInput(1, n);
			if (SSMCompat::IsFinite(cv))
				vowel = std::min(fabsf(cv), 1.f) * 4.f;
		}

		const int lower = static_cast<int>(vowel);
		const float fraction = vowel - lower;
		float output = filtered[lower];

		if (fraction > 0.f)
			output = Linear(0.f, 1.f, fraction, filtered[lower + 1], filtered[lower]);
		SetOutput(0, n, output);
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
}
