/*  LADSPAPlugin.C
 *  Copyleft (C) 2001 David Griffiths <dave@pawfal.org>
 *  LADSPA Plugin by Nicolas Noble <nicolas@nobis-crew.org>
 *  Modified by Mike Rawes <myk@waxfrenzy.org>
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
#include <config.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cassert>
#include <iostream>

#include "LADSPAIcon.xpm"
#include "Finite.h"
#include "LADSPAPlugin.h"
#include <algorithm>
#include "LADSPAInfo.h"

using namespace std;
using namespace Spiral::Core;

LADSPAInfo * LADSPAPlugin::m_LADSPAInfo= NULL;
int LADSPAPlugin::InstanceCount=0;

static bool ssm_finite(float f)
{
	return (f == f) && (f < 1e30f) && (f > -1e30f);
}

static float ssm_sanitize(float in, float replacement)
{
	if (!ssm_finite(in))
		return replacement;
	return in;
}

////////////////////////////////////////////////////

// Built into the host like Output: the LADSPA plugins it hosts stay
// external, under <plugins>/ladspa and the LADSPA_PATH LADSPAInfo scans.
static SpiralPlugin *CreateInstance() { return new LADSPAPlugin; }

const Spiral::Core::DeviceClass &LADSPAPlugin::Class()
{
	static Spiral::Core::DeviceClass device;
	device.ID = 0x0016;
	device.Name = "LADSPA";
	device.Category = "Filters/FX";
	device.Icon = SpiralIcon_xpm;
	device.IconName = "LADSPAPlugin";
	device.Create = CreateInstance;
	device.PanelGenerated = true;

	return device;
}

static const Spiral::Core::BuiltinDevice Registration(LADSPAPlugin::Class);

///////////////////////////////////////////////////////


static const unsigned long MaxInputPorts = 4096;

LADSPAPlugin::LADSPAPlugin()
{
	InstanceCount++;
	m_LADSPAInfo = LADSPAInfo::Get();

	m_PlugDesc = NULL;
	m_PlugInstHandle = NULL;
	m_SSMPluginReset = false;
	m_PluginIndex = 0;
	m_UniqueID = 0;
	m_UniqueIDShown = UnsignedProperty(Property::ReadOnly, 0, 0, 0, 0, 0);
	RegisterSharedProperty(m_UniqueIDShown, "UniqueID", "LADSPA Plugin ID");
	m_InputPortCount = 0;
	m_Version = 10;
	SetUnsigned(DeviceVersion, 10);

	m_Page = SignedProperty(DefaultLinearFlags, 2, 0, 16, 1, 1);
	m_UpdateInputs = ToggleProperty(Property::WriteOnly, true);
	m_UnconnectedInputs = UnsignedProperty(DefaultLinearFlags, 0, 0, 0, 0, 0);
	RegisterSharedProperty(m_Page, "Page", "Panel page");
	m_PanelMode = SignedProperty(DefaultLinearFlags, 0, 0, 1, 1, 1);
	RegisterSharedProperty(m_PanelMode, "PanelMode", "The generic panel, or the plugin's own");
	RegisterSharedProperty(m_UpdateInputs, "UpdateInputs", "Update inputs");
	RegisterSharedProperty(m_UnconnectedInputs, "UnconnectedInputs", "Unconnected inputs");
	m_InputPortMin.List = VectorProperty(Property::WriteOnly);
	m_InputPortMax.List = VectorProperty(Property::WriteOnly);
	m_InputPortClamp.List = VectorProperty(Property::WriteOnly);
	m_InputPortLimit.List = VectorProperty(Property::WriteOnly);
	m_InputPortDefault.List = VectorProperty(Property::WriteOnly);
	m_InputPortEnabled.List = VectorProperty(Property::WriteOnly);
	RegisterSharedProperty(m_InputPortMin.List, "Min", "Port minimums");
	RegisterSharedProperty(m_InputPortMax.List, "Max", "Port maximums");
	RegisterSharedProperty(m_InputPortClamp.List, "Clamp", "Port clamping");
	RegisterSharedProperty(m_InputPortDefault.List, "Default", "Port defaults");
	RegisterSharedProperty(m_InputPortEnabled.List, "Enabled", "Ports offered for wiring");
	RegisterSharedProperty(m_InputPortLimit.List, "Limit", "Ports held to their range");

	m_OutData.InputPortNames = NULL;
	m_OutData.InputPortSettings = NULL;
	m_OutData.InputPortValues = NULL;
	m_OutData.InputPortDefaults = NULL;
	memset(&m_PanelData, 0, sizeof(m_PanelData));
	m_OwnPanel = false;

	memset(&m_InData, 0, sizeof(m_InData));
	strncpy(m_Name, "None", 5);
	strncpy(m_Maker, "None", 5);

	ClearPlugin();

	m_PluginInfo.Name="LADSPA";
	m_PluginInfo.Width=540;
	m_PluginInfo.Height=320;
	m_PluginInfo.NumInputs=0;
	m_PluginInfo.NumOutputs=0;

	m_MaxInputPortCount = m_LADSPAInfo->GetMaxInputPortCount();
	if (m_MaxInputPortCount < 1)
		m_MaxInputPortCount = 1;
	if (m_MaxInputPortCount > MaxInputPorts)
		m_MaxInputPortCount = MaxInputPorts;

	m_AudioCH->RegisterData("SetUniqueID", ChannelHandler::INPUT,&(m_InData.UniqueID), sizeof(m_InData.UniqueID));
	m_AudioCH->RegisterData("SetPage", ChannelHandler::INPUT,&(m_InData.Page), sizeof(m_InData.Page));
	m_AudioCH->RegisterData("SetUpdateInputs", ChannelHandler::INPUT,&(m_InData.UpdateInputs),sizeof(m_InData.UpdateInputs));
	m_AudioCH->RegisterData("SetInputPortIndex", ChannelHandler::INPUT, &(m_InData.InputPortIndex), sizeof(m_InData.InputPortIndex));
	m_AudioCH->RegisterData("SetInputPortDefault", ChannelHandler::INPUT, &(m_InData.InputPortDefault), sizeof(m_InData.InputPortDefault));
	m_AudioCH->RegisterData("SetInputPortMin", ChannelHandler::INPUT, &(m_InData.InputPortMin), sizeof(m_InData.InputPortMin));
	m_AudioCH->RegisterData("SetInputPortMax", ChannelHandler::INPUT, &(m_InData.InputPortMax), sizeof(m_InData.InputPortMax));
	m_AudioCH->RegisterData("SetInputPortClamp", ChannelHandler::INPUT, &(m_InData.InputPortClamp), sizeof(m_InData.InputPortClamp));
	m_AudioCH->RegisterData("SetInputPortLimit", ChannelHandler::INPUT, &(m_InData.InputPortLimit), sizeof(m_InData.InputPortLimit));
	m_AudioCH->RegisterData("SetInputPortEnabled", ChannelHandler::INPUT, &(m_InData.InputPortEnabled),
		sizeof(m_InData.InputPortEnabled));
	m_AudioCH->RegisterData("SetStepTrigger", ChannelHandler::INPUT, &(m_InData.Steps.Trigger), sizeof(m_InData.Steps.Trigger));
	m_AudioCH->RegisterData("SetStepGate", ChannelHandler::INPUT, &(m_InData.Steps.Gate), sizeof(m_InData.Steps.Gate));
	m_AudioCH->RegisterData("SetStepLength", ChannelHandler::INPUT, &(m_InData.Steps.Length), sizeof(m_InData.Steps.Length));

	{
		std::vector<std::string> none, args;
		m_AudioCH->ReserveCommands(80);
		m_AudioCH->RegisterCommand("CLEARPLUGIN", CLEARPLUGIN, none);
		args.clear();
		args.push_back("SetUniqueID");
		m_AudioCH->RegisterCommand("SELECTPLUGIN", SELECTPLUGIN, args, "i");
		args.clear();
		args.push_back("SetPage");
		m_AudioCH->RegisterCommand("SETPAGE", SETPAGE, args, "i");
		args.clear();
		args.push_back("SetUpdateInputs");
		m_AudioCH->RegisterCommand("SETUPDATEINPUTS", SETUPDATEINPUTS, args, "i");
		args.clear();
		args.push_back("SetInputPortIndex");
		args.push_back("SetInputPortDefault");
		m_AudioCH->RegisterCommand("SETDEFAULT", SETDEFAULT, args, "if");
		args.clear();
		args.push_back("SetInputPortIndex");
		args.push_back("SetInputPortMin");
		m_AudioCH->RegisterCommand("SETMIN", SETMIN, args, "if");
		args.clear();
		args.push_back("SetInputPortIndex");
		args.push_back("SetInputPortMax");
		m_AudioCH->RegisterCommand("SETMAX", SETMAX, args, "if");
		args.clear();
		args.push_back("SetInputPortIndex");
		args.push_back("SetInputPortClamp");
		m_AudioCH->RegisterCommand("SETCLAMP", SETCLAMP, args, "ii");
		args.clear();
		args.push_back("SetInputPortIndex");
		args.push_back("SetInputPortLimit");
		m_AudioCH->RegisterCommand("SETLIMIT", SETLIMIT, args, "ii");
		args.clear();
		args.push_back("SetInputPortIndex");
		args.push_back("SetInputPortEnabled");
		m_AudioCH->RegisterCommand("SETPORTENABLED", SETPORTENABLED, args, "ii");
		args.clear();
		args.push_back("SetInputPortEnabled");
		m_AudioCH->RegisterCommand("OFFERCONTROLS", OFFERCONTROLS, args, "i");
		args.clear();
		args.push_back("SetStepTrigger");
		args.push_back("SetStepGate");
		args.push_back("SetStepLength");
		m_AudioCH->RegisterCommand("FOLLOWSTEPS", FOLLOWSTEPS, args, "iii");
	}

	m_AudioCH->RegisterData("PluginName",ChannelHandler::OUTPUT,m_Name,256);
	m_AudioCH->RegisterData("Maker",ChannelHandler::OUTPUT,m_Maker,256);
	m_AudioCH->RegisterData("MaxPorts",ChannelHandler::OUTPUT,&(m_MaxInputPortCount),sizeof(m_MaxInputPortCount));
	m_AudioCH->RegisterData("Ports",ChannelHandler::OUTPUT,&(m_InputPortCount),sizeof(m_InputPortCount));

	m_OutData.InputPortNames = (char *)malloc(256 * m_MaxInputPortCount);
	m_OutData.InputPortSettings = (PortSetting *)malloc(sizeof(PortSetting) * m_MaxInputPortCount);
	m_OutData.InputPortValues = (PortValue *)calloc(m_MaxInputPortCount, sizeof(PortValue));
	m_OutData.InputPortDefaults = (float *)calloc(m_MaxInputPortCount, sizeof(float));

	if (m_OutData.InputPortNames &&
	    m_OutData.InputPortSettings &&
	    m_OutData.InputPortValues &&
	    m_OutData.InputPortDefaults)
	{
		memset(m_OutData.InputPortNames, 0, 256 * m_MaxInputPortCount);
		memset(m_OutData.InputPortSettings, 0, sizeof(PortSetting) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("PortName", ChannelHandler::OUTPUT, m_OutData.InputPortNames,
			256 * m_MaxInputPortCount);
		m_AudioCH->RegisterData("GetInputPortSettings", ChannelHandler::OUTPUT, m_OutData.InputPortSettings, sizeof(PortSetting) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("GetInputPortValues", ChannelHandler::OUTPUT, m_OutData.InputPortValues, sizeof(PortValue) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("Default", ChannelHandler::OUTPUT, m_OutData.InputPortDefaults,
			sizeof(float) * m_MaxInputPortCount);
	} else {
		cerr<<"LADSPA Plugin: Memory allocation error"<<endl;
	}

	m_PanelData.Mins = (float *)calloc(m_MaxInputPortCount, sizeof(float));
	m_PanelData.Maxs = (float *)calloc(m_MaxInputPortCount, sizeof(float));
	m_PanelData.Clamps = (bool *)calloc(m_MaxInputPortCount, sizeof(bool));
	m_PanelData.Limits = (bool *)calloc(m_MaxInputPortCount, sizeof(bool));
	m_PanelData.Values = (float *)calloc(m_MaxInputPortCount, sizeof(float));
	m_PanelData.Connected = (bool *)calloc(m_MaxInputPortCount, sizeof(bool));
	m_PanelData.Enabled = (bool *)calloc(m_MaxInputPortCount, sizeof(bool));

	if (m_PanelData.Mins && m_PanelData.Maxs && m_PanelData.Clamps && m_PanelData.Values
		&& m_PanelData.Limits && m_PanelData.Connected && m_PanelData.Enabled)
	{
		std::fill(m_PanelData.Enabled, m_PanelData.Enabled + m_MaxInputPortCount, true);

		m_AudioCH->RegisterData("Min", ChannelHandler::OUTPUT, m_PanelData.Mins, sizeof(float) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("Max", ChannelHandler::OUTPUT, m_PanelData.Maxs, sizeof(float) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("Clamp", ChannelHandler::OUTPUT, m_PanelData.Clamps,
			sizeof(bool) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("Limit", ChannelHandler::OUTPUT, m_PanelData.Limits,
			sizeof(bool) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("Value", ChannelHandler::OUTPUT, m_PanelData.Values,
			sizeof(float) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("Connected", ChannelHandler::OUTPUT, m_PanelData.Connected,
			sizeof(bool) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("Enabled", ChannelHandler::OUTPUT, m_PanelData.Enabled,
			sizeof(bool) * m_MaxInputPortCount);
	}

	m_AudioCH->RegisterData("ActivePanelID", ChannelHandler::OUTPUT, &m_PanelData.PanelID, sizeof(m_PanelData.PanelID));
	m_AudioCH->RegisterData("Picked", ChannelHandler::OUTPUT, &m_PanelData.Picked, sizeof(m_PanelData.Picked));
	m_AudioCH->RegisterData("Step", ChannelHandler::OUTPUT, &m_PanelData.Step, sizeof(m_PanelData.Step));
	m_AudioCH->Register("GetPanelGeneration", (int *)&m_PanelData.Generation, ChannelHandler::OUTPUT);
	m_AudioCH->Register("GetPanelWiring", (int *)&m_PanelData.Wiring, ChannelHandler::OUTPUT);
	UsePorts();
	RefreshPanelData();
}

void LADSPAPlugin::UsePorts()
{
	const unsigned long n = m_InputPortCount < m_MaxInputPortCount ? m_InputPortCount : m_MaxInputPortCount;
	m_AudioCH->SetUsed("PortName", (int)(256 * n));
	m_AudioCH->SetUsed("GetInputPortSettings", (int)(sizeof(PortSetting) * n));
	m_AudioCH->SetUsed("GetInputPortValues", (int)(sizeof(PortValue) * n));
	m_AudioCH->SetUsed("Default", (int)(sizeof(float) * n));
	m_AudioCH->SetUsed("Min", (int)(sizeof(float) * n));
	m_AudioCH->SetUsed("Max", (int)(sizeof(float) * n));
	m_AudioCH->SetUsed("Clamp", (int)(sizeof(bool) * n));
	m_AudioCH->SetUsed("Limit", (int)(sizeof(bool) * n));
	m_AudioCH->SetUsed("Value", (int)(sizeof(float) * n));
	m_AudioCH->SetUsed("Connected", (int)(sizeof(bool) * n));
	m_AudioCH->SetUsed("Enabled", (int)(sizeof(bool) * n));
}

void LADSPAPlugin::RefreshPanelData()
{
	AsUnsigned(m_UniqueIDShown) = (UnsignedType)m_UniqueID;
	if (!m_PanelData.Mins || !m_OutData.InputPortSettings || !m_OutData.InputPortValues || !m_OutData.InputPortDefaults)
		return;

	for (unsigned long p = 0; p < m_InputPortCount && p < m_MaxInputPortCount; p++)
	{
		m_PanelData.Mins[p] = m_OutData.InputPortSettings[p].Min;
		m_PanelData.Maxs[p] = m_OutData.InputPortSettings[p].Max;
		m_PanelData.Clamps[p] = m_OutData.InputPortSettings[p].Clamp;
		m_PanelData.Limits[p] = p < m_InputPortLimit.size() && m_InputPortLimit[p];
		m_PanelData.Values[p] = m_OutData.InputPortValues[p].Connected
			? m_OutData.InputPortValues[p].Value : m_OutData.InputPortDefaults[p];
		if (m_PanelData.Connected[p] != m_OutData.InputPortValues[p].Connected)
		{
			m_PanelData.Connected[p] = m_OutData.InputPortValues[p].Connected;
			m_PanelData.Wiring++;
		}

		const bool offered = p >= (int)m_InputPortEnabled.size() || m_InputPortEnabled[p];
		if (m_PanelData.Enabled[p] != offered)
		{
			m_PanelData.Enabled[p] = offered;
			m_PanelData.Wiring++;
		}
	}

	if (m_PanelData.Page != AsSigned(m_Page))
	{
		m_PanelData.Page = AsSigned(m_Page);
		PanelChanged();
	}

	if (m_PanelData.Mode != AsSigned(m_PanelMode))
	{
		m_PanelData.Mode = AsSigned(m_PanelMode);
		PanelChanged();
	}
}

bool LADSPAPlugin::InputOffered(int port)
{
	bool offered = true;

	if (port >= 0)
		m_AudioCH->Peek("Enabled", port * (int)sizeof(offered), &offered, sizeof(offered));

	return offered;
}

LADSPAPlugin::~LADSPAPlugin()
{
	ClearPlugin();

	if (m_OutData.InputPortNames)  free(m_OutData.InputPortNames);
	if (m_OutData.InputPortSettings) free(m_OutData.InputPortSettings);
	if (m_OutData.InputPortValues) free(m_OutData.InputPortValues);
	if (m_OutData.InputPortDefaults) free(m_OutData.InputPortDefaults);

	InstanceCount--;
	if (m_LADSPAInfo && InstanceCount<=0)
	{
		LADSPAInfo::PackUpAndGoHome();
		m_LADSPAInfo = NULL;
	}
}

PluginInfo &LADSPAPlugin::Initialise(const HostInfo *Host)
{
	PluginInfo& Info = SpiralPlugin::Initialise(Host);
	SyncPortTypes();
	return Info;
}

const std::vector<LADSPAInfo::PluginEntry> &LADSPAPlugin::GetMenuList() const
{
	return m_LADSPAInfo->GetMenuList();
}



void LADSPAPlugin::Reset()
{
	ResetPorts();

	m_SSMPluginReset = true;
	UpdatePlugin(m_UniqueID);
	m_SSMPluginReset = false;
}

void LADSPAPlugin::Execute()
{
	if (!m_PlugDesc || !m_PlugInstHandle || !m_HostInfo)
		return;

	int nInputs = m_PluginInfo.NumInputs;
	int nOutputs = m_PluginInfo.NumOutputs;
	if ((int)m_LADSPABufVec.size() < nInputs + nOutputs)
		return;
	if ((int)m_InputPortClamp.size() < nInputs ||
	    (int)m_InputPortMin.size() < nInputs ||
	    (int)m_InputPortMax.size() < nInputs ||
	    (int)m_InputPortDefault.size() < nInputs)
		return;

	for (int n=0; n<nInputs; n++)
	{
		if (!m_LADSPABufVec[n])
			continue;

		if (GetInput(n))
		{
			if (m_InputPortClamp[n]) {
				float Offset=m_InputPortMin[n];
				float Scale=m_InputPortMax[n]-m_InputPortMin[n];

				for (int i=0; i<m_HostInfo->BUFSIZE; i++)
				{
					float in = ssm_sanitize(GetInput(n,i), 0.0f);
					m_LADSPABufVec[n][i]=Offset+(in*0.5f+0.5f)*Scale;
				}
			} else {
				for (int i=0; i<m_HostInfo->BUFSIZE; i++)
				{
					m_LADSPABufVec[n][i]=ssm_sanitize(GetInput(n,i), 0.0f);
				}
			}
			if (n < (int)m_InputPortLimit.size() && m_InputPortLimit[n])
			{
				const float Low = std::min(m_InputPortMin[n], m_InputPortMax[n]);
				const float High = std::max(m_InputPortMin[n], m_InputPortMax[n]);

				for (int i=0; i<m_HostInfo->BUFSIZE; i++)
					m_LADSPABufVec[n][i] = std::max(Low, std::min(High, m_LADSPABufVec[n][i]));
			}
			if (m_OutData.InputPortValues && n < (int)m_MaxInputPortCount) {
				m_OutData.InputPortValues[n].Connected = true;
			}

			if (n < (int)m_InputPortEnabled.size() && !m_InputPortEnabled[n])
				m_InputPortEnabled[n] = true;
			m_InputPortDefault[n] = m_LADSPABufVec[n][0];
		}
		else
		{
			for (int i=0; i<m_HostInfo->BUFSIZE; i++) {
				m_LADSPABufVec[n][i]=m_InputPortDefault[n];
			}
			if (m_OutData.InputPortValues && n < (int)m_MaxInputPortCount) {
				if (m_OutData.InputPortValues[n].Connected) {
					m_OutData.InputPortValues[n].Connected = false;
					m_InputPortDefault[n] = m_OutData.InputPortValues[n].Value;
				}
			}
		}
		if (m_OutData.InputPortValues && n < (int)m_MaxInputPortCount) {
			m_OutData.InputPortValues[n].Value = m_LADSPABufVec[n][0];
		}
		if (m_OutData.InputPortDefaults && n < (int)m_MaxInputPortCount) {
			m_OutData.InputPortDefaults[n] = m_InputPortDefault[n];
		}
	}

	CountSteps();
	m_PlugDesc->run(m_PlugInstHandle,m_HostInfo->BUFSIZE);

	for (int n=0; n<nOutputs; n++)
	{
		if (!m_LADSPABufVec[n+nInputs])
			continue;
		const bool Control = n+nInputs < (int)m_PortID.size() &&
			LADSPA_IS_PORT_CONTROL(m_PlugDesc->PortDescriptors[m_PortID[n+nInputs]]);
		for (int i=0; i<m_HostInfo->BUFSIZE; i++)
		{
			const float sample = m_LADSPABufVec[n+nInputs][Control ? 0 : i] * m_LegacyGain;
			const bool fine = IsFinite(sample);
			SetOutput(n, i, fine ? sample : 0.0f);
			if (!fine) NoteBroken();
		}
	}
}

class LADSPAPlugin::Revival : public SpiralPlugin::Repair
{
public:
	Revival(LADSPAPlugin &plugin, const LADSPA_Descriptor *descriptor) :
		m_Plugin(plugin),
		m_Descriptor(descriptor),
		m_ID(plugin.m_UniqueID),
		m_Old(plugin.m_PlugInstHandle),
		m_Handle(NULL),
		m_Frames(plugin.m_HostInfo->BUFSIZE),
		m_Rate(plugin.m_HostInfo->SAMPLERATE),
		m_Ports(plugin.m_PortID)
	{
	}

	virtual ~Revival()
	{
		LADSPAPlugin::m_LADSPAInfo->DiscardDescriptorByID(m_ID);
	}

	virtual void Build()
	{
		m_Handle = m_Descriptor->instantiate(m_Descriptor, m_Rate);
		if (!m_Handle)
			return;

		for (size_t n = 0; n < m_Ports.size(); ++n)
		{
			m_Buffers.push_back(new LADSPA_Data[m_Frames]());
			m_Descriptor->connect_port(m_Handle, m_Ports[n], m_Buffers[n]);
		}

		if (m_Descriptor->activate)
			m_Descriptor->activate(m_Handle);
	}

	virtual bool Fit()
	{
		if (!m_Handle || m_Plugin.m_PlugInstHandle != m_Old || m_Plugin.m_PlugDesc != m_Descriptor ||
		    m_Plugin.m_LADSPABufVec.size() != m_Buffers.size() ||
		    m_Plugin.m_HostInfo->BUFSIZE != m_Frames || m_Plugin.m_HostInfo->SAMPLERATE != m_Rate)
			return false;

		std::swap(m_Plugin.m_PlugInstHandle, m_Handle);
		m_Plugin.FollowSteps(m_Plugin.m_Steps);
		m_Plugin.m_LADSPABufVec.swap(m_Buffers);

		return true;
	}

	virtual void Discard()
	{
		if (m_Handle)
		{
			if (m_Descriptor->deactivate) m_Descriptor->deactivate(m_Handle);
			if (m_Descriptor->cleanup) m_Descriptor->cleanup(m_Handle);
		}

		for (size_t n = 0; n < m_Buffers.size(); ++n)
			delete[] m_Buffers[n];
	}

private:
	LADSPAPlugin &m_Plugin;
	const LADSPA_Descriptor *m_Descriptor;
	unsigned long m_ID;
	LADSPA_Handle m_Old, m_Handle;
	int m_Frames, m_Rate;
	std::vector<int> m_Ports;
	std::vector<LADSPA_Data *> m_Buffers;
};

bool LADSPAPlugin::Forget()
{
	if (!m_PlugDesc || !m_PlugInstHandle)
		return false;

	AskToMend();

	return true;
}

SpiralPlugin::Repair *LADSPAPlugin::StartRepair()
{
	if (!m_PlugDesc || !m_PlugInstHandle)
		return NULL;

	const LADSPA_Descriptor *descriptor = m_LADSPAInfo->GetDescriptorByID(m_UniqueID);

	return descriptor ? new Revival(*this, descriptor) : NULL;
}

void LADSPAPlugin::FollowSteps(const StepInputs &inputs)
{
	m_Steps = inputs;
	m_Step = 0;
	m_GateOpen = false;
	m_TriggerHigh = false;
	m_PanelData.Step = -1;
}

void LADSPAPlugin::CountSteps()
{
	const int inputs = m_PluginInfo.NumInputs;

	if (m_Steps.Trigger < 0 || m_Steps.Gate < 0 || m_Steps.Length < 0 ||
	    m_Steps.Trigger >= inputs || m_Steps.Gate >= inputs || m_Steps.Length >= inputs)
		return;

	const float *trigger = m_LADSPABufVec[m_Steps.Trigger], *gate = m_LADSPABufVec[m_Steps.Gate];
	const float *length = m_LADSPABufVec[m_Steps.Length];

	if (!trigger || !gate || !length)
		return;

	const long most = std::max(1L, lrintf(length[0]));

	for (int i = 0; i < m_HostInfo->BUFSIZE; ++i)
	{
		const bool open = gate[i] > 0.0f, high = trigger[i] > 0.0f;

		if (!open || !m_GateOpen)
			m_Step = 0;
		else if (high && !m_TriggerHigh)
			m_Step = m_Step + 1 < most ? m_Step + 1 : 0;

		m_GateOpen = open;
		m_TriggerHigh = high;
	}

	m_PanelData.Step = m_GateOpen ? m_Step : -1;
}

void LADSPAPlugin::ExecuteCommands()
{
	if (m_AudioCH->IsCommandWaiting())
	{
		switch(m_AudioCH->GetCommand())
		{
			case (SETPAGE):
			{
				AsSigned(m_Page) = m_InData.Page;
				PanelChanged();
			}
			break;
			case (SELECTPLUGIN):
			{
				UpdatePlugin(m_InData.UniqueID);
			}
			break;
			case (CLEARPLUGIN):
			{
				ClearPlugin();
				UpdatePluginInfoWithHost();
			}
			break;
			case (SETUPDATEINPUTS):
			{
				AsBoolean(m_UpdateInputs) = m_InData.UpdateInputs;
			}
			break;
			case (SETDEFAULT):
			{
				if (m_InData.InputPortIndex < m_InputPortDefault.size() &&
				    m_OutData.InputPortDefaults &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortDefault[m_InData.InputPortIndex] = m_InData.InputPortDefault;
					m_OutData.InputPortDefaults[m_InData.InputPortIndex] = m_InData.InputPortDefault;
				}
			}
			break;
			case (SETMIN):
			{
				if (m_InData.InputPortIndex < m_InputPortMin.size() &&
				    m_OutData.InputPortSettings &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortMin[m_InData.InputPortIndex] = m_InData.InputPortMin;
					m_OutData.InputPortSettings[m_InData.InputPortIndex].Min = m_InData.InputPortMin;
				}
			}
			break;
			case (SETMAX):
			{
				if (m_InData.InputPortIndex < m_InputPortMax.size() &&
				    m_OutData.InputPortSettings &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortMax[m_InData.InputPortIndex] = m_InData.InputPortMax;
					m_OutData.InputPortSettings[m_InData.InputPortIndex].Max = m_InData.InputPortMax;
				}
			}
			break;
			case (SETCLAMP):
			{
				if (m_InData.InputPortIndex < m_InputPortClamp.size() &&
				    m_OutData.InputPortSettings &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortClamp[m_InData.InputPortIndex] = m_InData.InputPortClamp;
					m_OutData.InputPortSettings[m_InData.InputPortIndex].Clamp = m_InData.InputPortClamp;
				}
			}
			break;
			case (SETLIMIT):
			{
				if (m_InData.InputPortIndex < m_InputPortLimit.size())
					m_InputPortLimit[m_InData.InputPortIndex] = m_InData.InputPortLimit;
			}
			break;
			case (SETPORTENABLED):
			{
				if (m_InData.InputPortIndex < m_InputPortEnabled.size())
					m_InputPortEnabled[m_InData.InputPortIndex] = m_InData.InputPortEnabled;
			}
			break;
			case (OFFERCONTROLS):
			{
				for (size_t p = 0; m_PlugDesc && p < m_InputPortEnabled.size() && p < m_PortID.size(); ++p)
					if (LADSPA_IS_PORT_CONTROL(m_PlugDesc->PortDescriptors[m_PortID[p]]) && !GetInput(p))
						m_InputPortEnabled[p] = m_InData.InputPortEnabled;

				m_PanelData.Picked = false;
			}
			break;
			case (FOLLOWSTEPS):
			{
				if (m_InData.Steps.Trigger != m_Steps.Trigger || m_InData.Steps.Gate != m_Steps.Gate ||
				    m_InData.Steps.Length != m_Steps.Length)
					FollowSteps(m_InData.Steps);
			}
			break;
		}
	}

	bool has_connection = false;
	for (int p = 0; p < m_PluginInfo.NumInputs && !has_connection; p++)
	{
		if (GetInput(p)) has_connection = true;
	}
	if (!has_connection && m_OutData.InputPortValues)
	{
		for (int p = 0; p < m_PluginInfo.NumInputs; p++)
		{
			if (p < (int)m_MaxInputPortCount)
				m_OutData.InputPortValues[p].Connected = false;
		}
	}

	RefreshPanelData();
}

enum PortField { Minimum, Maximum, ClampFlag, DefaultValue, EnabledFlag, LimitFlag };
static const char *const PortFields[] = { "MIN", "MAX", "CLAMP", "DEFAULT", "ENABLED", "LIMIT" };

static Property *SavedPortValue(FloatProperty &property)
{
	FloatProperty *copy = new FloatProperty(property);
	copy->Value.AsFloat = ssm_sanitize(copy->Value.AsFloat, 0.0f);
	return copy;
}

static Property *SavedPortValue(ToggleProperty &property)
{
	return property.Duplicate();
}

template<class Ports>
static void WritePortList(Description &d, Ports &ports, PortField field, const vector<unsigned> &missingFields)
{
	size_t count = ports.size();
	const unsigned bit = 1u << field;
	const bool sparse = !d.PositionalText() && !missingFields.empty();

	if (sparse)
		while (count && !(missingFields[count - 1] & bit))
			--count;
	if (!count)
		return;

	VectorProperty list(Property::WriteOnly);
	list.SetKey(ports.List.GetKey());
	for (size_t i = 0; i < count; ++i)
	{
		if (sparse && !(missingFields[i] & bit))
			list.Adopt(new VectorProperty(Property::WriteOnly));
		else
			list.Adopt(SavedPortValue(ports.At(i)));
	}

	list.Describe(d);
	d.Separator(" ");
}

void LADSPAPlugin::Describe(Spiral::Core::Description &d)
{
	if (!m_Unresolved.Values().empty())
	{
		d = m_Unresolved;
		return;
	}

	d.Value(m_Version).Separator(" ");
	if (m_LegacyGain != 1.0f)
		d.Value(m_LegacyGain).Key("LEGACY GAIN", "FloatProperty").Separator(" ");

	switch (m_Version)
	{
		case 10:
		case 9:
		{
			if (m_PlugDesc)
			{
				AsUnsigned(m_UnconnectedInputs) = 0;
				for (int p = 0; p < m_PluginInfo.NumInputs; p++)
					if (!GetInput(p))
						AsUnsigned(m_UnconnectedInputs)++;
			}

			d.Value(m_Page).Separator(" ");
			d.Value(m_UpdateInputs).Separator(" ");
			d.Value(m_UniqueID).Key("UNIQUE ID", "UnsignedProperty").Separator(" ");
			d.Value(m_InputPortMin.size()).Separator(" ");
			d.Value(m_UnconnectedInputs).Separator(" ");
			assert(m_InputPortMin.size()==m_InputPortMax.size());
			assert(m_InputPortMin.size()==m_InputPortClamp.size());
			assert(m_InputPortMin.size()==m_InputPortDefault.size());
			WritePortList(d, m_InputPortMin, Minimum, m_MissingFields);
			WritePortList(d, m_InputPortMax, Maximum, m_MissingFields);
			WritePortList(d, m_InputPortClamp, ClampFlag, m_MissingFields);
			WritePortList(d, m_InputPortDefault, DefaultValue, m_MissingFields);
			if (m_Version > 9)
			{
				WritePortList(d, m_InputPortEnabled, EnabledFlag, m_MissingFields);
				WritePortList(d, m_InputPortLimit, LimitFlag, m_MissingFields);
			}
		}
		break;
		default:
			break;
	}
}

static string UpperKey(string key)
{
	for (size_t i = 0; i < key.size(); ++i)
		key[i] = toupper((unsigned char)key[i]);
	return key;
}

static bool ParsePortField(const string &name, PortField &field, unsigned &port, bool &grouped)
{
	for (size_t f = 0; f < sizeof PortFields / sizeof PortFields[0]; ++f)
	{
		size_t pos = strlen(PortFields[f]);
		if (name.compare(0, pos, PortFields[f]) != 0)
			continue;

		grouped = pos < name.size() && name[pos] == '[';
		if (grouped)
			++pos;
		if (pos == name.size() || name[pos] < '0' || name[pos] > '9')
			return false;

		port = 0;
		while (pos < name.size() && name[pos] >= '0' && name[pos] <= '9')
		{
			port = 10 * port + (name[pos++] - '0');
			if (port >= MaxInputPorts)
				return false;
		}

		field = (PortField)f;
		return grouped ? pos + 1 == name.size() && name[pos] == ']' : pos == name.size();
	}

	return false;
}

bool LADSPAPlugin::IsSavedSetting(const string &key)
{
	const string name = UpperKey(key);
	if (name == "LEGACY GAIN" || name == "PAGE" || name == "UPDATEINPUTS" || name == "UNIQUE ID"
		|| name == "UNCONNECTEDINPUTS")
		return true;

	for (size_t i = 0; i < sizeof PortFields / sizeof PortFields[0]; ++i)
		if (name == PortFields[i])
			return true;

	PortField field;
	unsigned port;
	bool grouped;
	return ParsePortField(name, field, port, grouped);
}

void LADSPAPlugin::ReadNamedPorts(Description::Reader &r)
{
	ResetPortSettings();
	SyncPortFlags();
	Description saved;
	r.Rest(saved);
	Description::Reader values(saved);

	for (int pass = 0; pass < 2; ++pass)
		for (size_t i = 0; i < saved.Keys().size(); ++i)
		{
			PortField field;
			unsigned port;
			bool grouped;

			if (!ParsePortField(UpperKey(saved.Keys()[i]), field, port, grouped) || grouped != (pass == 1))
				continue;

			if (m_PlugDesc && port >= m_InputPortMin.size())
				continue;

			float value;
			if (field == ClampFlag || field == EnabledFlag || field == LimitFlag)
			{
				const string &flag = saved.Values()[i];
				if (flag == "1" || flag == "on" || flag == "true")
					value = 1;
				else if (flag == "0" || flag == "off" || flag == "false")
					value = 0;
				else
					continue;
			}
			else if (!values.At(i, value) || !ssm_finite(value))
				continue;

			while (m_InputPortMin.size() <= port)
			{
				m_InputPortMin.push_back(-1);
				m_InputPortMax.push_back(1);
				m_InputPortClamp.push_back(true);
				m_InputPortDefault.push_back(0);
				m_InputPortEnabled.push_back(true);
				m_InputPortLimit.push_back(false);
				m_MissingFields.push_back(0);
			}

			if (!m_PlugDesc)
				m_MissingFields[port] |= 1u << field;
			switch (field)
			{
				case Minimum:
					m_InputPortMin[port] = value;
					break;
				case Maximum:
					m_InputPortMax[port] = value;
					break;
				case ClampFlag:
					m_InputPortClamp[port] = value != 0;
					break;
				case DefaultValue:
					m_InputPortDefault[port] = value;
					break;
				case EnabledFlag:
					m_InputPortEnabled[port] = value != 0;
					break;
				case LimitFlag:
					m_InputPortLimit[port] = value != 0;
					break;
			}
		}
}

void LADSPAPlugin::Migrate(Spiral::Core::Description &d)
{
	const vector<string> v = d.Values();
	int version = d.Version();
	if (version < 1 || version > 3 || v.size() < 3 || v[2] != "None")
		return;

	size_t expected = 3;
	if (version > 1)
	{
		if (v.size() < 4)
			return;

		int ports = atoi(v[3].c_str());
		expected = 4 + (version == 3 ? 3 : 2) * (size_t)(ports < 0 ? 0 : ports);
	}

	if (v.size() != expected)
		return;

	Description full;
	full.SavedAs(d.SavedAs());
	for (size_t i = 0; i < v.size(); i++)
	{
		full.Value(v[i]);
		if (i == 2)
			full.Value(string());
	}

	d = full;
}

void LADSPAPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int Version = 0;
	float Gain = 1.0f;
	Spiral::Core::Description::Reader original(r);
	bool unresolved = false;
	unsigned long UniqueID = 0;
	int PortCount = 0;
	float Min = 0.0f, Max = 0.0f;
	bool Clamp = false;
	float Default = 0.0f;

	ClearPlugin();

	r.Value(Version);

	switch (Version)
	{
		case 10:
		case 9:
		{
			r.Value(m_Page);
			r.Value(m_UpdateInputs);
			if (r.Named())
			{
				r.At(r.Find("UNIQUE ID"), UniqueID);
				r.At(r.Find("LEGACY GAIN"), Gain);
				r.Value(m_UnconnectedInputs);
				break;
			}
			r.Value(UniqueID);
			r.Count(m_InputPortMin.List, PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;
			r.Value(m_UnconnectedInputs);

			for (int n = 0; n < PortCount; n++)
			{
				m_InputPortMin.push_back(n ? m_InputPortMin[n - 1] : 0);
				r.Value(m_InputPortMin.At(n));
			}

			for (int n = 0; n < PortCount; n++)
			{
				m_InputPortMax.push_back(n ? m_InputPortMax[n - 1] : 0);
				r.Value(m_InputPortMax.At(n));
			}

			for (int n = 0; n < PortCount; n++)
			{
				m_InputPortClamp.push_back(n ? m_InputPortClamp[n - 1] : false);
				r.Value(m_InputPortClamp.At(n));
			}

			for (int n = 0; n < PortCount; n++)
			{
				m_InputPortDefault.push_back(n ? m_InputPortDefault[n - 1] : 0);
				r.Value(m_InputPortDefault.At(n));
			}

			if (Version > 9)
				for (int n = 0; n < PortCount; n++)
				{
					m_InputPortEnabled.push_back(n ? m_InputPortEnabled[n - 1] : true);
					r.Value(m_InputPortEnabled.At(n));
				}

			for (int n = 0; Version > 9 && n < PortCount && r.More(); n++)
			{
				m_InputPortLimit.push_back(false);
				r.Value(m_InputPortLimit.At(n));
			}
		}
		break;
		case 8:
		{
			r.Value(m_Page);
			r.Value(m_UpdateInputs);
			r.Value(UniqueID);
			r.Value(PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				m_InputPortMin.push_back(Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				m_InputPortMax.push_back(Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				m_InputPortClamp.push_back(Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				m_InputPortDefault.push_back(Default);
			}
		}
		break;
		case 7:
		{
			r.Value(m_Page);
			r.Value(UniqueID);
			r.Value(PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				m_InputPortMin.push_back(Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				m_InputPortMax.push_back(Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				m_InputPortClamp.push_back(Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				m_InputPortDefault.push_back(Default);
			}
		}
		break;
		case 6:
		{
			r.Value(UniqueID);
			r.Value(PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				m_InputPortMin.push_back(Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				m_InputPortMax.push_back(Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				m_InputPortClamp.push_back(Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				m_InputPortDefault.push_back(Default);
			}
		}
		break;
		case 5:
		{
			r.Value(Gain);
			r.Value(UniqueID);
			r.Value(PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				m_InputPortMin.push_back(Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				m_InputPortMax.push_back(Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				m_InputPortClamp.push_back(Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				m_InputPortDefault.push_back(Default);
			}
		}
		break;
		case 4:
		{
			r.Value(Gain);
			r.Value(UniqueID);
			r.Value(PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				m_InputPortMin.push_back(Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				m_InputPortMax.push_back(Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				m_InputPortClamp.push_back(Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				m_InputPortDefault.push_back(0.0f);
			}
		}
		break;

		case 3:
		{
			string Filename,Label;

			r.Value(Gain);
			r.Value(Filename);
			r.Value(Label);
			r.Value(PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				m_InputPortMin.push_back(Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				m_InputPortMax.push_back(Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				m_InputPortClamp.push_back(Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				m_InputPortDefault.push_back(0.0f);
			}

			if (Filename!="None")
			{
				UniqueID = m_LADSPAInfo->GetIDFromFilenameAndLabel(Filename, Label);
				unresolved = !UniqueID;
			}
		}
		break;

		case 2:
		{
			string Filename, Label;

			r.Value(Gain);
			r.Value(Filename);
			r.Value(Label);
			r.Value(PortCount);
			if (PortCount > (int)MaxInputPorts)
				PortCount = MaxInputPorts;

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				m_InputPortMin.push_back(Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				m_InputPortMax.push_back(Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				m_InputPortClamp.push_back(true);
			}

			for (int n=0; n<PortCount; n++)
			{
				m_InputPortDefault.push_back(0.0f);
			}

			if (Filename!="None")
			{
				UniqueID = m_LADSPAInfo->GetIDFromFilenameAndLabel(Filename, Label);
				unresolved = !UniqueID;
			}
		}
		break;

		case 1:
		{
			string Filename, Label;

			r.Value(Gain);
			r.Value(Filename);
			r.Value(Label);

			if (Filename!="None")
			{
				UniqueID = m_LADSPAInfo->GetIDFromFilenameAndLabel(Filename, Label);
				unresolved = !UniqueID;
			}
		}
		break;
	}

	{
		int own = 1;
		AsSigned(m_PanelMode) = own;
		m_AudioCH->SetDataAt("PanelMode", 0, &own, sizeof(own));
	}

	if (Version == 1) {
		UpdatePlugin(UniqueID);
		m_PanelData.Picked = false;
		m_InputPortLimit.clear();
		SyncPortFlags();
	} else {
		if (Version < 9 && AsSigned(m_Page) == 1)
			AsSigned(m_Page) = 2;

		const bool available = SelectPlugin(UniqueID);
		if (r.Named() && (Version == 9 || Version == 10))
			ReadNamedPorts(r);
		else if (available)
			ResetPortSettings();
		if (available)
		{
			if (Version < 9)
				AsUnsigned(m_UnconnectedInputs) = m_InputPortCount;
			SyncPortFlags();
			SetGUIExports();
		} else {
			SyncPortFlags();
			m_UniqueID = UniqueID;

			if (UniqueID)
				cerr << "Error loading LADSPA Plugin " << UniqueID << ".\n";
			strncpy(m_Name, "Missing LADSPA plugin", 255);
			strncpy(m_Maker, "Install the plugin and reload the patch", 255);
			m_Name[255] = '\0';
			m_Maker[255] = '\0';
		}
	}

	LoadSteps();
	m_LegacyGain = ssm_sanitize(Gain, 1.0f);
	if (unresolved)
		original.Rest(m_Unresolved);
}

bool LADSPAPlugin::UpdatePlugin(unsigned long UniqueID)
{
	const bool retry = !m_PlugDesc && !m_MissingFields.empty() && m_UniqueID == UniqueID;
	Description saved;
	if (retry)
		Describe(saved);
	ClearPlugin();
	PanelChanged();
	if (SelectPlugin(UniqueID)) {
		if (retry)
		{
			ClearPortSettings();
			Description::Reader overrides(saved);
			ReadNamedPorts(overrides);
		}
		else
			ResetPortSettings();
		SyncPortFlags();
		SetGUIExports();
		RefreshPanelData();

		if (!retry && !m_SSMPluginReset)
		{
			LimitFixedRanges();
			m_PanelData.Picked = true;
		}

		return true;
	}

	if (retry && m_MissingFields.empty())
	{
		Description::Reader overrides(saved);
		ReadNamedPorts(overrides);
	}

	m_SSMPluginReset = false;

	if (!m_PluginInfo.NumInputs && !m_PluginInfo.NumOutputs)
		UpdatePluginInfoWithHost();

	if (UniqueID)
	{
		m_UniqueID = UniqueID;
		cerr << "Error loading LADSPA Plugin " << UniqueID << ".\n";
	}

	return false;
}

bool LADSPAPlugin::SelectPlugin(unsigned long UniqueID)
{
	if (UniqueID == 0) return false;
	if (!m_HostInfo) return false;

	m_PlugDesc = m_LADSPAInfo->GetDescriptorByID(UniqueID);

	if (m_PlugDesc) {
		if (!(m_PlugInstHandle = m_PlugDesc->instantiate(m_PlugDesc, m_HostInfo->SAMPLERATE))) {
			cerr << "WARNING: Could not instantiate plugin " << UniqueID << endl;
			m_LADSPAInfo->DiscardDescriptorByID(UniqueID);
			m_PlugDesc = 0;
			return false;
		}

		if (!m_PlugDesc->PortDescriptors || !m_PlugDesc->connect_port || !m_PlugDesc->run) {
			cerr << "WARNING: Plugin " << UniqueID << " is missing required LADSPA functions" << endl;
			if (m_PlugDesc->cleanup) m_PlugDesc->cleanup(m_PlugInstHandle);
			m_LADSPAInfo->DiscardDescriptorByID(UniqueID);
			m_PlugDesc = 0;
			m_PlugInstHandle = 0;
			return false;
		}

		if (! m_SSMPluginReset)
			for (unsigned long i = 0; i < m_PlugDesc->PortCount; i++) {
				if (LADSPA_IS_PORT_INPUT(m_PlugDesc->PortDescriptors[i])) {
					m_PluginInfo.NumInputs++;
				} else if (LADSPA_IS_PORT_OUTPUT(m_PlugDesc->PortDescriptors[i])) {
					m_PluginInfo.NumOutputs++;
				}
			}

		unsigned long c=0;
		for (unsigned int n=0; n<m_PlugDesc->PortCount; n++)
		{
			if (LADSPA_IS_PORT_INPUT(m_PlugDesc->PortDescriptors[n]))
			{
				LADSPA_Data *NewPort = new LADSPA_Data[m_HostInfo->BUFSIZE]();
				m_LADSPABufVec.push_back(NewPort);
				m_PlugDesc->connect_port(m_PlugInstHandle, n, m_LADSPABufVec[c]);
 				m_PortID.push_back(n);
				c++;
			}
		}

		for (unsigned int n=0; n<m_PlugDesc->PortCount; n++)
		{
			if (LADSPA_IS_PORT_OUTPUT(m_PlugDesc->PortDescriptors[n]))
			{
				LADSPA_Data *NewPort = new LADSPA_Data[m_HostInfo->BUFSIZE]();
				m_LADSPABufVec.push_back(NewPort);
				m_PlugDesc->connect_port(m_PlugInstHandle, n, m_LADSPABufVec[c]);
				m_PortID.push_back(n);
				c++;
			}
		}

		const vector<string> *ports = m_LADSPAInfo->PortLayout(UniqueID);
		m_PanelData.PanelID = ports && !ports->empty() && *ports == LADSPAInfo::PortLayout(*m_PlugDesc) ? UniqueID : 0;
		if (m_PlugDesc->activate)
			m_PlugDesc->activate(m_PlugInstHandle);
		FollowSteps(m_Steps);

		if (! m_SSMPluginReset)
		{
			for (int n=0; n<m_PluginInfo.NumInputs; n++) AddInput();
			for (int n=0; n<m_PluginInfo.NumOutputs; n++) AddOutput();
		}

		if (! m_SSMPluginReset)
		{
			string desc;
			c=0;

			for (unsigned int i = 0; i < m_PlugDesc->PortCount; i++)
			{
				if (LADSPA_IS_PORT_INPUT(m_PlugDesc->PortDescriptors[i]))
				{
					const char *pname = m_PlugDesc->PortNames && m_PlugDesc->PortNames[i]
						? m_PlugDesc->PortNames[i] : "in";
					desc = string(pname) +
						(LADSPA_IS_PORT_CONTROL(m_PlugDesc->PortDescriptors[i]) ? " (CV)" : " (AU)");

					m_PluginInfo.PortTips.push_back(desc.c_str());

					c++;
				}
			}

			for (unsigned int i = 0; i < m_PlugDesc->PortCount; i++)
			{
				if (LADSPA_IS_PORT_OUTPUT(m_PlugDesc->PortDescriptors[i])) {

					const char *pname = m_PlugDesc->PortNames && m_PlugDesc->PortNames[i]
						? m_PlugDesc->PortNames[i] : "out";
					desc = string(pname) +
						(LADSPA_IS_PORT_CONTROL(m_PlugDesc->PortDescriptors[i]) ? " (CV)" : " (AU)");

					m_PluginInfo.PortTips.push_back(desc.c_str());
				}
			}

			SyncPortTypes();
			UpdatePluginInfoWithHost();

			m_UniqueID = m_PlugDesc->UniqueID;

			m_InputPortCount = m_PluginInfo.NumInputs;
			UsePorts();

			size_t lbl_length;

			const char *nm = m_PlugDesc->Name ? m_PlugDesc->Name : "LADSPA";
			lbl_length = strlen(nm);
			lbl_length = lbl_length > 255 ? 255 : lbl_length;
			memcpy(m_Name, nm, lbl_length);
			m_Name[lbl_length] = '\0';

			const char *mk = m_PlugDesc->Maker ? m_PlugDesc->Maker : "";
			lbl_length = strlen(mk);
			lbl_length = lbl_length > 255 ? 255 : lbl_length;
			memcpy(m_Maker, mk, lbl_length);
			m_Maker[lbl_length] = '\0';
		}

		return true;
	}

	return false;
}

void LADSPAPlugin::RestoreUnavailablePorts(int inputs, int outputs)
{
	if (m_PlugDesc || !m_HostInfo)
		return;

	inputs = std::min(4096, std::max(inputs, m_PluginInfo.NumInputs));
	outputs = std::min(4096, std::max(outputs, m_PluginInfo.NumOutputs));

	if (inputs == m_PluginInfo.NumInputs && outputs == m_PluginInfo.NumOutputs)
		return;

	while (m_PluginInfo.NumInputs < inputs)
	{
		AddInput();
		m_PluginInfo.NumInputs++;
	}

	while (m_PluginInfo.NumOutputs < outputs)
	{
		AddOutput();
		m_PluginInfo.NumOutputs++;
	}

	m_PluginInfo.PortTips.clear();
	m_PluginInfo.PortTypes.clear();

	for (int n = 0; n < m_PluginInfo.NumInputs; n++)
		m_PluginInfo.PortTips.push_back("Unavailable effect input");
	for (int n = 0; n < m_PluginInfo.NumOutputs; n++)
		m_PluginInfo.PortTips.push_back("Unavailable effect output");
	for (int n = 0; n < m_PluginInfo.NumInputs + m_PluginInfo.NumOutputs; n++)
		m_PluginInfo.PortTypes.push_back(0);
	UpdatePluginInfoWithHost();
}

void LADSPAPlugin::ClearPlugin(void)
{
	if (m_PlugDesc) {
		if (m_PlugDesc->deactivate) m_PlugDesc->deactivate(m_PlugInstHandle);
		if (m_PlugDesc->cleanup) m_PlugDesc->cleanup(m_PlugInstHandle);
		m_PlugDesc = NULL;
		m_PlugInstHandle = NULL;

		m_PanelData.PanelID = 0;

		m_LADSPAInfo->DiscardDescriptorByID(m_UniqueID);
	}

	if (! m_SSMPluginReset)
	{
		m_LegacyGain = 1.0f;
		m_Unresolved = Spiral::Core::Description();
		AsSigned(m_Page) = 2;
		AsBoolean(m_UpdateInputs) = true;
		m_UniqueID = 0;
		m_PanelData.Picked = false;
		const StepInputs none = {-1, -1, -1};
		FollowSteps(none);
		m_InputPortCount = 0;
		UsePorts();
		AsUnsigned(m_UnconnectedInputs) = 0;
		strncpy(m_Name, "None", 5);
		strncpy(m_Maker, "None", 5);
		m_Name[4] = '\0';
		m_Maker[4] = '\0';
	}

	for(vector<LADSPA_Data*>::iterator i=m_LADSPABufVec.begin();
		i!=m_LADSPABufVec.end(); i++)
	{
		if (*i) delete[] (*i);
	}
	m_LADSPABufVec.clear();

	if (! m_SSMPluginReset)
	{
		RemoveAllInputs();
		RemoveAllOutputs();

		m_PluginInfo.NumInputs = 0;
		m_PluginInfo.NumOutputs = 0;
		m_PluginInfo.PortTips.clear();
		m_PluginInfo.PortTypes.clear();
	}

	m_PortID.clear();
	if (!m_SSMPluginReset)
		ClearPortSettings();
}

void LADSPAPlugin::ClearPortSettings()
{
	m_InputPortMin.clear();
	m_InputPortMax.clear();
	m_InputPortClamp.clear();
	m_InputPortEnabled.clear();
	m_InputPortLimit.clear();
	m_InputPortDefault.clear();
	m_MissingFields.clear();
}

void LADSPAPlugin::SyncPortFlags(void)
{
	while (m_InputPortEnabled.size() < m_InputPortMin.size())
		m_InputPortEnabled.push_back(true);
	m_InputPortEnabled.resize(m_InputPortMin.size());
	m_InputPortLimit.resize(m_InputPortMin.size());
}

void LADSPAPlugin::LimitFixedRanges()
{
	for (size_t p = 0; p < m_InputPortLimit.size() && p < m_PortID.size(); ++p)
	{
		const LADSPA_PortRangeHint *hint = m_PlugDesc->PortRangeHints ? m_PlugDesc->PortRangeHints + m_PortID[p] : NULL;

		m_InputPortLimit[p] = LADSPA_IS_PORT_CONTROL(m_PlugDesc->PortDescriptors[m_PortID[p]]) && hint &&
			(LADSPA_IS_HINT_TOGGLED(hint->HintDescriptor) ||
			 (LADSPA_IS_HINT_BOUNDED_BELOW(hint->HintDescriptor) && LADSPA_IS_HINT_BOUNDED_ABOVE(hint->HintDescriptor)));
	}
}

void LADSPAPlugin::SyncPortTypes(void)
{
	m_PluginInfo.PortTypes.clear();
	m_PluginInfo.PortTypes.resize(m_PluginInfo.NumInputs + m_PluginInfo.NumOutputs, 0);
}

void LADSPAPlugin::ResetPortSettings(void)
{
	if (!m_PlugDesc || !m_HostInfo)
		return;

	const size_t count = m_PluginInfo.NumInputs;
	if (m_InputPortMin.size() > count)
	{
		m_InputPortMin.resize(count);
		m_InputPortMax.resize(count);
		m_InputPortClamp.resize(count);
		m_InputPortDefault.resize(count);
	}
	// Reset keeps saved defaults for surviving ports. A different installed
	// descriptor can add or remove inputs; all four setting vectors must agree.

	for (int n=0; n<m_PluginInfo.NumInputs; n++)
	{
		if ((size_t)n < m_InputPortMin.size())
			continue;
		if (n >= (int)m_PortID.size())
			break;

		float Max=1.0f, Min=-1.0f, Default=0.0f;
		int Port=m_PortID[n];

		if (!m_PlugDesc->PortRangeHints)
		{
			m_InputPortMin.push_back(Min);
			m_InputPortMax.push_back(Max);
			m_InputPortClamp.push_back(true);
			m_InputPortDefault.push_back(Default);
			continue;
		}

		LADSPA_PortRangeHintDescriptor HintDesc=m_PlugDesc->PortRangeHints[Port].HintDescriptor;
		if (LADSPA_IS_HINT_BOUNDED_BELOW(HintDesc))
		{
			Min=m_PlugDesc->PortRangeHints[Port].LowerBound;
			if (LADSPA_IS_HINT_SAMPLE_RATE(HintDesc))
			{
				Min*=m_HostInfo->SAMPLERATE;
			}
		}
		if (LADSPA_IS_HINT_BOUNDED_ABOVE(HintDesc))
		{
			Max=m_PlugDesc->PortRangeHints[Port].UpperBound;
			if (LADSPA_IS_HINT_SAMPLE_RATE(HintDesc))
			{
				Max*=m_HostInfo->SAMPLERATE;
			}
		}

#ifdef LADSPA_VERSION
		if (LADSPA_IS_HINT_HAS_DEFAULT(HintDesc)) {
			if (LADSPA_IS_HINT_DEFAULT_1(HintDesc)) {
				Default = 1.0f;
			} else if (LADSPA_IS_HINT_DEFAULT_100(HintDesc)) {
				Default = 100.0f;
			} else if (LADSPA_IS_HINT_DEFAULT_440(HintDesc)) {
				Default = 440.0f;
			} else {
				if (LADSPA_IS_HINT_DEFAULT_MINIMUM(HintDesc) &&
				    LADSPA_IS_HINT_BOUNDED_BELOW(HintDesc)) {
					Default=m_PlugDesc->PortRangeHints[Port].LowerBound;
				} else if (LADSPA_IS_HINT_DEFAULT_MAXIMUM(HintDesc) &&
				           LADSPA_IS_HINT_BOUNDED_ABOVE(HintDesc)) {
					Default=m_PlugDesc->PortRangeHints[Port].UpperBound;
				} else if (LADSPA_IS_HINT_BOUNDED_BELOW(HintDesc) &&
				           LADSPA_IS_HINT_BOUNDED_ABOVE(HintDesc)) {
					float lp = 0.0f, up = 0.0f;
					float min = m_PlugDesc->PortRangeHints[Port].LowerBound;
					float max = m_PlugDesc->PortRangeHints[Port].UpperBound;
					if (LADSPA_IS_HINT_DEFAULT_LOW(HintDesc)) {
						lp = 0.75f;
						up = 0.25f;
					} else if (LADSPA_IS_HINT_DEFAULT_MIDDLE(HintDesc)) {
						lp = 0.5f;
						up = 0.5f;
					} else if (LADSPA_IS_HINT_DEFAULT_HIGH(HintDesc)) {
						lp = 0.25f;
						up = 0.75f;
					}

					if (LADSPA_IS_HINT_LOGARITHMIC(HintDesc)) {
						if (min==0.0f || max==0.0f) {
							Default = 0.0f;
						} else {
							bool neg_min = min < 0.0f ? true : false;
							bool neg_max = max < 0.0f ? true : false;

							if (!neg_min && !neg_max) {
								Default = exp(log(min) * lp + log(max) * up);
							} else if (neg_min && neg_max) {
								Default = -exp(log(-min) * lp + log(-max) * up);
							} else {
								Default = min * lp + max * up;
							}
						}
					} else {
						Default = min * lp + max * up;
					}
				}
				if (LADSPA_IS_HINT_SAMPLE_RATE(HintDesc)) {
					Default *= m_HostInfo->SAMPLERATE;
				}
				if (LADSPA_IS_HINT_INTEGER(HintDesc)) {
					Default = floorf(Default);
				}
			}
		}
#else
#warning ************************************
#warning Your LADSPA header is out of date!
#warning Please get the latest sdk from
#warning     www.ladspa.org
#warning Defaults will not be used.
#warning ************************************
		Default = 0.0f;
#endif

		m_InputPortMin.push_back(Min);
		m_InputPortMax.push_back(Max);
		m_InputPortClamp.push_back(true);

		m_InputPortDefault.push_back(Default);
	}
}

void LADSPAPlugin::SetGUIExports(void)
{
	if (!m_PlugDesc || !m_OutData.InputPortNames || !m_OutData.InputPortSettings)
		return;

	size_t lbl_length;
	char *lbl_start;

	lbl_start = m_OutData.InputPortNames;
	for (unsigned long p = 0; p < m_InputPortCount && p < m_MaxInputPortCount; p++) {
		if (p >= m_PortID.size() || p >= m_PluginInfo.PortTips.size() ||
		    p >= m_InputPortMin.size() || p >= m_InputPortMax.size() ||
		    p >= m_InputPortClamp.size() || p >= m_InputPortDefault.size())
			break;

		int Port = m_PortID[p];
		LADSPA_PortRangeHintDescriptor HintDesc = 0;
		if (m_PlugDesc->PortRangeHints)
			HintDesc = m_PlugDesc->PortRangeHints[Port].HintDescriptor;

		lbl_length = m_PluginInfo.PortTips[p].size();
		lbl_length = lbl_length > 255 ? 255 : lbl_length;
		strncpy(lbl_start, m_PluginInfo.PortTips[p].c_str(), lbl_length);
		lbl_start[lbl_length] = '\0';
		lbl_start += 256;

		m_OutData.InputPortSettings[p].Integer = LADSPA_IS_HINT_INTEGER(HintDesc);
		if (LADSPA_IS_HINT_LOGARITHMIC(HintDesc)) {
			if (LADSPA_IS_HINT_SAMPLE_RATE(HintDesc)) {
				m_OutData.InputPortSettings[p].LogBase = 2.0f;
			} else {
				m_OutData.InputPortSettings[p].LogBase = 10.0f;
			}
		} else {
			m_OutData.InputPortSettings[p].LogBase = 0.0f;
		}

		m_OutData.InputPortSettings[p].Min = m_InputPortMin[p];
		m_OutData.InputPortSettings[p].Max = m_InputPortMax[p];
		m_OutData.InputPortSettings[p].Clamp = m_InputPortClamp[p] ? true : false;
		m_OutData.InputPortDefaults[p] = m_InputPortDefault[p];
	}
}
