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
#include <sstream>
#include "MoogFilterPlugin.h"
#include "SpiralIcon.xpm"

#define PI 3.141592654

using namespace std;
using namespace Spiral::Core;

static const int GRANULARITY = 10;

// Allow 72 dB above full scale on TPT audio. Cutoff changes can amplify the
// stored integrator values and the highpass mix well beyond the cable amplitude.
static const float TPT_DRIVE_LIMIT = 4096.0f;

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
}

///////////////////////////////////////////////////////

static const NamedPropertyValue modeChoices[] = {{"Classic", DefaultUnsigned(0)}, {"TPT", DefaultUnsigned(1)}};

MoogFilterPlugin::ModeSelector::ModeSelector() :
	SetProperty(Property::WriteOnly, 0, NamedPropertySet(modeChoices, 2))
{
}

void MoogFilterPlugin::ModeSelector::CopyValue(const Property &source)
{
	// Old patches store an integer. Accept either integer tag and preserve the selector's type.
	const NumericProperty *property = dynamic_cast<const NumericProperty *>(&source);
	if (!property)
		return;

	const NumericPropertyValue &value = property->Value;
	if (value.Type == NumericPropertyValue::Unsigned && value.AsUnsigned <= 1)
		Value.AsUnsigned = value.AsUnsigned;
	else if (value.Type == NumericPropertyValue::Signed && value.AsSigned >= 0 && value.AsSigned <= 1)
		Value.AsUnsigned = static_cast<unsigned>(value.AsSigned);
}

bool MoogFilterPlugin::ModeSelector::Restore(Description::Reader &reader)
{
	std::string token;
	if (reader.Named())
	{
		const int at = reader.Find(GetKey());
		if (at < 0 || !reader.At(at, token))
			return true;
	}
	else if (reader.More())
		reader.Value(token);

	// Formatted integer extraction alone accepts the prefix of "1.5" or "0oops".
	std::istringstream text(token);
	int selection;
	if ((text >> selection) && (text >> std::ws).eof() && (selection == 0 || selection == 1))
		Value.AsUnsigned = static_cast<unsigned>(selection);

	return true;
}

MoogFilterPlugin::MoogFilterPlugin() :
m_TPTActive(false),
m_LastCutoff(0.5f),
m_LastResonance(0.0f),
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
tpt_s1(0.0f),
tpt_s2(0.0f),
tpt_s3(0.0f),
tpt_s4(0.0f),
tpt_y4(0.0f)
{
	m_PluginInfo.Name="Moog Filter";
	m_PluginInfo.Width=120;
	m_PluginInfo.Height=130;
	m_PluginInfo.NumInputs=3;
	m_PluginInfo.NumOutputs=3;
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("Cutoff CV");	
	m_PluginInfo.PortTips.push_back("Emphasis CV");	
	m_PluginInfo.PortTips.push_back("LowPass output");
	m_PluginInfo.PortTips.push_back("BandPass output");
	m_PluginInfo.PortTips.push_back("HighPass output");
	
	SetUnsigned(DeviceVersion, 1);

	Cutoff = FloatProperty(DefaultLinearFlags, m_LastCutoff, 0, 1, 0.0001, 0.001);
	Resonance = FloatProperty(DefaultLinearFlags, m_LastResonance, 0, 1, 0.00001, 0.0001);

	RegisterSharedProperty(Cutoff, "Cutoff", "Cutoff");
	RegisterSharedProperty(Resonance, "Resonance", "Resonance");
	RegisterSharedProperty(Mode, "Mode", "Mode");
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
	const unsigned requested = AsUnsigned(Mode);
	// Channel writes bypass the choice list. Reject without erasing a sounding ladder.
	if (requested > 1)
	{
		m_AudioCH->RejectIntEdit("Mode", static_cast<int>(requested), m_TPTActive);
		SetUnsigned(Mode, m_TPTActive);
	}

	const bool useTPT = AsUnsigned(Mode) == 1;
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
	// Control writes can bypass the knob's declared range. Restore rejected writes
	// to the shared property so readback and the ladder use the same setting.
	float ReadKnob(float &setting, float &lastAccepted)
	{
		const float value = setting;
		if (isfinite(value) && value >= 0.0f && value <= 1.0f)
			lastAccepted = value;
		else
			setting = lastAccepted;

		return lastAccepted;
	}

	struct ClassicStage
	{
		float p;
		float f;
		float previousInput;

		float Advance(float input, float &output)
		{
			const float previousOutput = output;
			output = (input + previousInput) * p - previousOutput * f;
			// The next stage needs this stage's output from the previous sample.
			previousInput = previousOutput;
			return output;
		}
	};

	// Overloaded cables contribute zero drive or modulation. Return accepted samples verbatim.
	float SanitizeInput(float input, float limit = 1.0e7f)
	{
		return isfinite(input) && fabsf(input) < limit ? input : 0.0f;
	}

	struct TPTStage
	{
		float gain;

		float Advance(float input, float &state) const
		{
			const float delta = (input - state) * gain;
			const float output = delta + state;
			state = output + delta;
			return output;
		}
	};

	struct LadderTaps
	{
		float first;
		float second;
		float third;
		float fourth;
	};

	template <class Stage>
	LadderTaps AdvanceLadder(Stage stage, float input, float &s1, float &s2, float &s3, float &s4)
	{
		LadderTaps taps;
		taps.first = stage.Advance(input, s1);
		taps.second = stage.Advance(taps.first, s2);
		taps.third = stage.Advance(taps.second, s3);
		taps.fourth = stage.Advance(taps.third, s4);
		return taps;
	}
}

void MoogFilterPlugin::ExecuteLegacy()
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
			const float cutoff = ReadKnob(AsFloat(Cutoff), m_LastCutoff);
			fc = (cutoff + SanitizeInput(GetInput(1,n))) * 0.25;
			// The cutoff knob and full-scale CV together reach 0.5 after scaling.
			// Ignore higher modulation before it can destabilize the cubic feedback.
			if (fc > 0.5f)
				fc = cutoff * 0.25;

			if (fc<0) fc=0;
			
			q = 1.0f - fc;
			p = fc + 0.8f * fc * q;
			f = p + p - 1.0f;
			const float resonance = ReadKnob(AsFloat(Resonance), m_LastResonance);
			Q = ((resonance+SanitizeInput(GetInput(2,n)))*6)-3.0f;
			q = Q + (1.0f + 0.5f * q * (1.0f - q + 5.6f * q * q));
		}

		in = SanitizeInput(GetInput(0,n));
		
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
									
			const ClassicStage stage = {p, f, b0};
			AdvanceLadder(stage, in, b1, b2, b3, b4);
			b4 = b4 - b4 * b4 * b4 * 0.166667f;
			
			b0 = in;	
			 
			SetOutput(0,n,b4);	 
			SetOutput(1,n,(in-b4));
			SetOutput(2,n,3.0f * (b3 - b4));	
		}
	}			
}

void MoogFilterPlugin::ExecuteTPT()
{
	// Zavalishin, The Art of VA Filter Design, ch. 5:
	// resolved zero-delay feedback around four TPT 1-poles,
	// with tanh in the feedback path (implicit, Newton).
	float G = 0.0f, Gall = 0.0f, k = 0.0f, tptg = 0.0f;
	const float ny = 0.49f * fs;
	const float minHz = 20.0f;
	const float ratio = (ny > minHz && fs > 0.0f) ? (ny / minHz) : 1.0f;

	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (n%GRANULARITY==0)
		{
			float cut = ReadKnob(AsFloat(Cutoff), m_LastCutoff) + SanitizeInput(GetInput(1,n));
			if (cut<0.0f) cut=0.0f;
			if (cut>1.0f) cut=1.0f;
			float hz = minHz * powf(ratio, cut);
			if (fs > 0.0f)
				tptg = tanf((float)PI * hz / fs);
			else
				tptg = 0.0f;
			if (tptg<0.0f) tptg=0.0f;
			G = tptg / (1.0f + tptg);
			Gall = G*G*G*G;
			float res = ReadKnob(AsFloat(Resonance), m_LastResonance) + SanitizeInput(GetInput(2,n));
			if (res<0.0f) res=0.0f;
			if (res>1.0f) res=1.0f;
			k = res * 4.05f;
		}

		float x = SanitizeInput(GetInput(0,n), TPT_DRIVE_LIMIT);
		float inv = 1.0f / (1.0f + tptg);
		float S1 = tpt_s1 * inv;
		float S2 = tpt_s2 * inv;
		float S3 = tpt_s3 * inv;
		float S4 = tpt_s4 * inv;
		float S = ((S1*G + S2)*G + S3)*G + S4;

		float y4 = tpt_y4;
		float denom = 1.0f + k*Gall;
		float lin = (denom != 0.0f) ? (Gall*x + S) / denom : S;
		if (y4 == 0.0f) y4 = lin;
		for (int i=0; i<4; i++)
		{
			float th = tanhf(y4);
			float F = y4 - Gall*(x - k*th) - S;
			float Fp = 1.0f + Gall*k*(1.0f - th*th);
			if (Fp != 0.0f) y4 -= F/Fp;
		}

		float x0 = x - k * tanhf(y4);

		const TPTStage stage = {G};
		LadderTaps taps = AdvanceLadder(stage, x0, tpt_s1, tpt_s2, tpt_s3, tpt_s4);
		tpt_y4 = taps.fourth;

		if (!isfinite(tpt_s1) || !isfinite(tpt_s2) ||
		    !isfinite(tpt_s3) || !isfinite(tpt_s4) ||
		    !isfinite(taps.fourth) || !isfinite(taps.third))
		{
			tpt_s1=tpt_s2=tpt_s3=tpt_s4=tpt_y4=0.0f;
			taps = LadderTaps();
			x0 = 0.0f;
		}
		else
		{
			if (tpt_s1!=0.0f && fabsf(tpt_s1)<1.0e-20f) tpt_s1=0.0f;
			if (tpt_s2!=0.0f && fabsf(tpt_s2)<1.0e-20f) tpt_s2=0.0f;
			if (tpt_s3!=0.0f && fabsf(tpt_s3)<1.0e-20f) tpt_s3=0.0f;
			if (tpt_s4!=0.0f && fabsf(tpt_s4)<1.0e-20f) tpt_s4=0.0f;
		}

		// In Zavalishin's multimode ladder (section 5.5), tap zero is the drive after feedback.
		const float bandpass = taps.second - 2.0 * taps.third + taps.fourth;
		const float highpass = x0 - 4.0 * taps.first + 6.0 * taps.second - 4.0 * taps.third + taps.fourth;

		SetOutput(0, n, taps.fourth);
		SetOutput(1, n, bandpass);
		SetOutput(2, n, highpass);
	}
}

void MoogFilterPlugin::Clear()
{
	b0 = 0.0f;
	b1 = 0.0f;
	b2 = 0.0f;
	b3 = 0.0f;
	b4 = 0.0f;
	tpt_s1 = 0.0f;
	tpt_s2 = 0.0f;
	tpt_s3 = 0.0f;
	tpt_s4 = 0.0f;
	tpt_y4 = 0.0f;
}

void MoogFilterPlugin::Randomise()
{
}
	
