#include <stdint.h>
#include <string.h>
#include <math.h>
#include "VAFilterPlugin.h"
#include "SpiralIcon.xpm"
#include <config.h>

using namespace std;
using namespace Spiral::Core;

static const NamedPropertyValue TypeChoices[] = {
	{"1-Pole LP", DefaultUnsigned(VAFilter::TypeLP1)},
	{"1-Pole HP", DefaultUnsigned(VAFilter::TypeHP1)},
	{"1-Pole AP", DefaultUnsigned(VAFilter::TypeAP1)},
	{"LP", DefaultUnsigned(VAFilter::TypeLP)},
	{"HP", DefaultUnsigned(VAFilter::TypeHP)},
	{"BP", DefaultUnsigned(VAFilter::TypeBP)},
	{"Notch", DefaultUnsigned(VAFilter::TypeNotch)},
	{"Peak", DefaultUnsigned(VAFilter::TypePeak)},
	{"AP", DefaultUnsigned(VAFilter::TypeAP)},
	{"Low Shelf", DefaultUnsigned(VAFilter::TypeLowShelf)},
	{"High Shelf", DefaultUnsigned(VAFilter::TypeHighShelf)},
	{"Ladder LP", DefaultUnsigned(VAFilter::TypeLadderLP)}
};

static const NamedPropertyValue SlopeChoices[] = {
	{"12 dB", DefaultUnsigned(VAFilter::Slope12)},
	{"24 dB", DefaultUnsigned(VAFilter::Slope24)}
};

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
	return new VAFilterPlugin;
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

VAFilterPlugin::VAFilterPlugin() :
Type(Property::WriteOnly, VAFilter::TypeLP,
	NamedPropertySet(TypeChoices, sizeof(TypeChoices) / sizeof(TypeChoices[0]))),
Slope(Property::WriteOnly, VAFilter::Slope12,
	NamedPropertySet(SlopeChoices, sizeof(SlopeChoices) / sizeof(SlopeChoices[0]))),
m_LastType(VAFilter::TypeLP),
m_LastSlope(VAFilter::Slope12),
m_UsedType(99),
m_UsedSlope(99),
m_LastCutoff(1000.0f),
m_LastQ(0.70710678f),
m_LastGain(0.0f),
m_LastDrive(0.0f)
{
	VAFilter::Wipe(m_State);

	m_PluginInfo.Name="VAFilter";
	m_PluginInfo.Width=164;
	m_PluginInfo.Height=110;
	m_PluginInfo.NumInputs=4;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");
	m_PluginInfo.PortTips.push_back("Cutoff CV");
	m_PluginInfo.PortTips.push_back("Resonance CV");
	m_PluginInfo.PortTips.push_back("Gain CV");
	m_PluginInfo.PortTips.push_back("Output");

	SetUnsigned(DeviceVersion, 1);

	Cutoff = FloatProperty(DefaultLinearFlags, 1000, 20, 20000, 0.1, 10);
	Resonance = FloatProperty(DefaultLinearFlags, 0.70710678f, 0.25, 40, 0.001, 0.01);
	Gain = FloatProperty(DefaultLinearFlags, 0, -24, 24, 0.01, 0.1);
	Drive = FloatProperty(DefaultLinearFlags, 0, 0, 8, 0.01, 0.1);

	RegisterSharedProperty(Type, "Type", "Response type");
	RegisterSharedProperty(Slope, "Slope", "12 or 24 dB cascade");
	RegisterSharedProperty(Cutoff, "Cutoff", "Cutoff in Hz, 20 to 20000");
	RegisterSharedProperty(Resonance, "Resonance", "Q, 0.25 to 40");
	RegisterSharedProperty(Gain, "Gain", "Shelf or peak gain in dB");
	RegisterSharedProperty(Drive, "Drive", "tanh drive, 0 is linear");
}

VAFilterPlugin::~VAFilterPlugin()
{
}

PluginInfo &VAFilterPlugin::Initialise(const HostInfo *Host)
{
	return SpiralPlugin::Initialise(Host);
}

void VAFilterPlugin::Reset()
{
	ResetPorts();
	ClearState();
}

void VAFilterPlugin::ClearState()
{
	VAFilter::Wipe(m_State);
}

namespace
{

float ReadFloat(float &setting, float &last, float lo, float hi)
{
	const float value = setting;
	if (value >= lo && value <= hi && isfinite(value))
		last = value;
	else
		setting = last;
	return last;
}

unsigned ReadChoice(unsigned v, unsigned &last, unsigned maxv)
{
	if (v <= maxv)
		last = v;
	return last;
}

}

void VAFilterPlugin::Execute()
{
	const unsigned type = ReadChoice(AsUnsigned(Type), m_LastType, (unsigned)VAFilter::TypeCount - 1);
	const unsigned slope = ReadChoice(AsUnsigned(Slope), m_LastSlope, 1);
	if (type != m_UsedType || slope != m_UsedSlope)
	{
		ClearState();
		m_UsedType = type;
		m_UsedSlope = slope;
	}

	const float cutoff = ReadFloat(AsFloat(Cutoff), m_LastCutoff, 20.0f, 20000.0f);
	const float qKnob = ReadFloat(AsFloat(Resonance), m_LastQ, 0.25f, 40.0f);
	const float gainDb = ReadFloat(AsFloat(Gain), m_LastGain, -24.0f, 24.0f);
	const float drive = ReadFloat(AsFloat(Drive), m_LastDrive, 0.0f, 8.0f);
	const double fs = m_HostInfo->SAMPLERATE;

	for (int n = 0; n < m_HostInfo->BUFSIZE; n++)
	{
		if (!InputExists(0))
		{
			SetOutput(0, n, 0);
			continue;
		}

		const float cvC = VAFilter::ReadCable(GetInput(1, n));
		const float cvQ = VAFilter::ReadCable(GetInput(2, n));
		const float cvG = VAFilter::ReadCable(GetInput(3, n));
		double hz = cutoff * pow(2.0, (double)cvC * 4.0);
		double q = qKnob * pow(2.0, (double)cvQ);
		double gdb = gainDb + cvG * 24.0;
		if (gdb < -24.0)
			gdb = -24.0;
		if (gdb > 24.0)
			gdb = 24.0;

		const float in = VAFilter::ReadCable(GetInput(0, n));
		double y = VAFilter::Tick(in, hz, fs, q, gdb, drive, type, slope, m_State);
		if (!VAFilter::FiniteState(m_State) || !isfinite(y))
		{
			ClearState();
			y = 0;
		}
		SetOutput(0, n, (float)y);
	}
}
