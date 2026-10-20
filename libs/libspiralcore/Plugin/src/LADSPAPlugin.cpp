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

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cassert>
#include <iostream>

#include "LADSPAIcon.xpm"
#include "LADSPAPlugin.h"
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
	device.Create = CreateInstance;
	return device;
}

///////////////////////////////////////////////////////


/* Each port setting is a property of its own: Min0, Max0, Clamp0, Default0 ... */
void LADSPAPlugin::AddPortSetting(std::vector<FloatProperty*> &list, const char *prefix, float value)
{
	char name[256];
	sprintf(name, "%s%d", prefix, (int)list.size());
	list.push_back(new FloatProperty(DefaultLinearFlags, value, -0x7FFFFF, 0x7FFFFF, 0.0001, 0.01));
	RegisterSharedProperty(*list.back(), name, name);
}

void LADSPAPlugin::AddPortSetting(std::vector<ToggleProperty*> &list, const char *prefix, bool value)
{
	char name[256];
	sprintf(name, "%s%d", prefix, (int)list.size());
	list.push_back(new ToggleProperty(Property::WriteOnly, value));
	RegisterSharedProperty(*list.back(), name, name);
}

void LADSPAPlugin::ClearPortSettings(std::vector<FloatProperty*> &list, const char *prefix)
{
	char name[256];
	while (list.size())
	{
		sprintf(name, "%s%d", prefix, (int)list.size() - 1);
		UnregisterSharedProperty(name);
		delete list.back();
		list.pop_back();
	}
}

void LADSPAPlugin::ClearPortSettings(std::vector<ToggleProperty*> &list, const char *prefix)
{
	char name[256];
	while (list.size())
	{
		sprintf(name, "%s%d", prefix, (int)list.size() - 1);
		UnregisterSharedProperty(name);
		delete list.back();
		list.pop_back();
	}
}

LADSPAPlugin::LADSPAPlugin()
{
	InstanceCount++;
	m_LADSPAInfo = LADSPAInfo::Get();

	m_PlugDesc = NULL;
	m_PlugInstHandle = NULL;
	m_SSMPluginReset = false;
	m_PluginIndex = 0;
	m_Page = 2;
	m_UpdateInputs = true;
	m_InputPortCount = 0;
	m_UnconnectedInputs = 0;
	m_Version = 9;

	m_OutData.InputPortNames = NULL;
	m_OutData.InputPortSettings = NULL;
	m_OutData.InputPortValues = NULL;
	m_OutData.InputPortDefaults = NULL;

	memset(&m_InData, 0, sizeof(m_InData));
	strncpy(m_Name, "None", 5);
	strncpy(m_Maker, "None", 5);

	ClearPlugin();

	m_PluginInfo.Name="LADSPA";
	m_PluginInfo.Width=500;
	m_PluginInfo.Height=320;
	m_PluginInfo.NumInputs=0;
	m_PluginInfo.NumOutputs=0;

	m_MaxInputPortCount = m_LADSPAInfo->GetMaxInputPortCount();

	/* This is a strange one - foreign number - we have no idea what is valid
		not even for a set property, without loading other things first
		maybe we can do that though..... hmm.
	*/
	m_UniqueID = UnsignedProperty(DefaultLinearFlags | Property::ForceUpdate, 0, 0, 0, 0, 0);
	RegisterSharedProperty(m_UniqueID, "Unique ID", "LADSPA Plugin ID");

	SetString(DeviceName, "LADSPA");
	SetUnsigned(DeviceVersion, 9);

	if (m_MaxInputPortCount < 1)
		m_MaxInputPortCount = 1;
	if (m_MaxInputPortCount > 4096)
		m_MaxInputPortCount = 4096;

	m_AudioCH->RegisterData("SetUniqueID", ChannelHandler::INPUT,&(m_InData.UniqueID), sizeof(m_InData.UniqueID));
	m_AudioCH->RegisterData("SetPage", ChannelHandler::INPUT,&(m_InData.Page), sizeof(m_InData.Page));
	m_AudioCH->RegisterData("SetUpdateInputs", ChannelHandler::INPUT,&(m_InData.UpdateInputs),sizeof(m_InData.UpdateInputs));
	m_AudioCH->RegisterData("SetInputPortIndex", ChannelHandler::INPUT, &(m_InData.InputPortIndex), sizeof(m_InData.InputPortIndex));
	m_AudioCH->RegisterData("SetInputPortDefault", ChannelHandler::INPUT, &(m_InData.InputPortDefault), sizeof(m_InData.InputPortDefault));
	m_AudioCH->RegisterData("SetInputPortMin", ChannelHandler::INPUT, &(m_InData.InputPortMin), sizeof(m_InData.InputPortMin));
	m_AudioCH->RegisterData("SetInputPortMax", ChannelHandler::INPUT, &(m_InData.InputPortMax), sizeof(m_InData.InputPortMax));
	m_AudioCH->RegisterData("SetInputPortClamp", ChannelHandler::INPUT, &(m_InData.InputPortClamp), sizeof(m_InData.InputPortClamp));

	m_AudioCH->RegisterData("GetName",ChannelHandler::OUTPUT,m_Name,256);
	m_AudioCH->RegisterData("GetMaker",ChannelHandler::OUTPUT,m_Maker,256);
	m_AudioCH->RegisterData("GetMaxInputPortCount",ChannelHandler::OUTPUT,&(m_MaxInputPortCount),sizeof(m_MaxInputPortCount));
	m_AudioCH->RegisterData("GetInputPortCount",ChannelHandler::OUTPUT,&(m_InputPortCount),sizeof(m_InputPortCount));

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
		m_AudioCH->RegisterData("GetInputPortNames", ChannelHandler::OUTPUT, m_OutData.InputPortNames, 256 * m_MaxInputPortCount);
		m_AudioCH->RegisterData("GetInputPortSettings", ChannelHandler::OUTPUT, m_OutData.InputPortSettings, sizeof(PortSetting) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("GetInputPortValues", ChannelHandler::OUTPUT, m_OutData.InputPortValues, sizeof(PortValue) * m_MaxInputPortCount);
		m_AudioCH->RegisterData("GetInputPortDefaults", ChannelHandler::OUTPUT, m_OutData.InputPortDefaults, sizeof(float) * m_MaxInputPortCount);
	} else {
		cerr<<"LADSPA Plugin: Memory allocation error"<<endl;
	}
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
	UpdatePlugin(AsUnsigned(m_UniqueID));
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
			if (m_InputPortClamp[n]->Value.AsBoolean) {
				float Offset=m_InputPortMin[n]->Value.AsFloat;
				float Scale=m_InputPortMax[n]->Value.AsFloat-m_InputPortMin[n]->Value.AsFloat;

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
			if (m_OutData.InputPortValues && n < (int)m_MaxInputPortCount) {
				m_OutData.InputPortValues[n].Connected = true;
			}
			m_InputPortDefault[n]->Value.AsFloat = m_LADSPABufVec[n][0];
		}
		else
		{
			for (int i=0; i<m_HostInfo->BUFSIZE; i++) {
				m_LADSPABufVec[n][i]=m_InputPortDefault[n]->Value.AsFloat;
			}
			if (m_OutData.InputPortValues && n < (int)m_MaxInputPortCount) {
				if (m_OutData.InputPortValues[n].Connected) {
					m_OutData.InputPortValues[n].Connected = false;
					m_InputPortDefault[n]->Value.AsFloat = m_OutData.InputPortValues[n].Value;
				}
			}
		}
		if (m_OutData.InputPortValues && n < (int)m_MaxInputPortCount) {
			m_OutData.InputPortValues[n].Value = m_LADSPABufVec[n][0];
		}
		if (m_OutData.InputPortDefaults && n < (int)m_MaxInputPortCount) {
			m_OutData.InputPortDefaults[n] = m_InputPortDefault[n]->Value.AsFloat;
		}
	}

	m_PlugDesc->run(m_PlugInstHandle,m_HostInfo->BUFSIZE);

	for (int n=0; n<nOutputs; n++)
	{
		if (!m_LADSPABufVec[n+nInputs])
			continue;
		for (int i=0; i<m_HostInfo->BUFSIZE; i++)
		{
			SetOutput(n,i,m_LADSPABufVec[n+nInputs][i]);
		}
	}
}

void LADSPAPlugin::ExecuteCommands()
{
	if (m_AudioCH->IsCommandWaiting())
	{
		switch(m_AudioCH->GetCommand())
		{
			case (SETPAGE):
			{
				m_Page = m_InData.Page;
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
				m_UpdateInputs = m_InData.UpdateInputs;
			}
			break;
			case (SETDEFAULT):
			{
				if (m_InData.InputPortIndex < m_InputPortDefault.size() &&
				    m_OutData.InputPortDefaults &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortDefault[m_InData.InputPortIndex]->Value.AsFloat = m_InData.InputPortDefault;
					m_OutData.InputPortDefaults[m_InData.InputPortIndex] = m_InData.InputPortDefault;
				}
			}
			break;
			case (SETMIN):
			{
				if (m_InData.InputPortIndex < m_InputPortMin.size() &&
				    m_OutData.InputPortSettings &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortMin[m_InData.InputPortIndex]->Value.AsFloat = m_InData.InputPortMin;
					m_OutData.InputPortSettings[m_InData.InputPortIndex].Min = m_InData.InputPortMin;
				}
			}
			break;
			case (SETMAX):
			{
				if (m_InData.InputPortIndex < m_InputPortMax.size() &&
				    m_OutData.InputPortSettings &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortMax[m_InData.InputPortIndex]->Value.AsFloat = m_InData.InputPortMax;
					m_OutData.InputPortSettings[m_InData.InputPortIndex].Max = m_InData.InputPortMax;
				}
			}
			break;
			case (SETCLAMP):
			{
				if (m_InData.InputPortIndex < m_InputPortClamp.size() &&
				    m_OutData.InputPortSettings &&
				    m_InData.InputPortIndex < m_MaxInputPortCount) {
					m_InputPortClamp[m_InData.InputPortIndex]->Value.AsBoolean = m_InData.InputPortClamp;
					m_OutData.InputPortSettings[m_InData.InputPortIndex].Clamp = m_InData.InputPortClamp;
				}
			}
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
}

void LADSPAPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(m_Version).Separator(" ");

	switch (m_Version)
	{
		case 9:
		{
			m_UnconnectedInputs = m_PluginInfo.NumInputs;
			if (m_OutData.InputPortValues) {
				for (int p = 0; p < m_PluginInfo.NumInputs; p++) {
					if (p < (int)m_MaxInputPortCount &&
					    m_OutData.InputPortValues[p].Connected)
						m_UnconnectedInputs--;
				}
			}

			d.Value(m_Page).Separator(" ");
			d.Value(m_UpdateInputs).Separator(" ");
			d.Value(AsUnsigned(m_UniqueID)).Separator(" ");
			d.Value(m_InputPortMin.size()).Separator(" ");
			d.Value(m_UnconnectedInputs).Separator(" ");
			assert(m_InputPortMin.size()==m_InputPortMax.size());
			assert(m_InputPortMin.size()==m_InputPortClamp.size());
			assert(m_InputPortMin.size()==m_InputPortDefault.size());
			for (vector<FloatProperty*>::iterator i=m_InputPortMin.begin();
			     i!=m_InputPortMin.end(); i++)
			{
				float f = ssm_finite((*i)->Value.AsFloat)?((*i)->Value.AsFloat):0.0f;
				d.Value(f).Separator(" ");
			}
			for (vector<FloatProperty*>::iterator i=m_InputPortMax.begin();
			     i!=m_InputPortMax.end(); i++)
			{
				float f = ssm_finite((*i)->Value.AsFloat)?((*i)->Value.AsFloat):0.0f;
				d.Value(f).Separator(" ");
			}
			for (vector<ToggleProperty*>::iterator i=m_InputPortClamp.begin();
			     i!=m_InputPortClamp.end(); i++)
			{
				d.Value((int)((*i)->Value.AsBoolean)).Separator(" ");
			}
			for (vector<FloatProperty*>::iterator i=m_InputPortDefault.begin();
			     i!=m_InputPortDefault.end(); i++)
			{
				float f = ssm_finite((*i)->Value.AsFloat)?((*i)->Value.AsFloat):0.0f;
				d.Value(f).Separator(" ");
			}
		}
		break;
		default:
			break;
	}
}

void LADSPAPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int Version = 0;
	float Gain = 0.0f;
	unsigned long UniqueID = 0;
	int PortCount = 0;
	float Min, Max;
	bool Clamp;
	float Default;

	ClearPlugin();

	r.Value(Version);

	switch (Version)
	{
		case 9:
		{
			r.Value(m_Page);
			r.Value(m_UpdateInputs);
			r.Value(UniqueID);
			r.Value(PortCount);
			r.Value(m_UnconnectedInputs);

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				AddPortSetting(m_InputPortClamp, "Clamp", Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				AddPortSetting(m_InputPortDefault, "Default", Default);
			}
		}
		break;
		case 8:
		{
			r.Value(m_Page);
			r.Value(m_UpdateInputs);
			r.Value(UniqueID);
			r.Value(PortCount);

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				AddPortSetting(m_InputPortClamp, "Clamp", Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				AddPortSetting(m_InputPortDefault, "Default", Default);
			}
		}
		break;
		case 7:
		{
			r.Value(m_Page);
			r.Value(UniqueID);
			r.Value(PortCount);

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				AddPortSetting(m_InputPortClamp, "Clamp", Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				AddPortSetting(m_InputPortDefault, "Default", Default);
			}
		}
		break;
		case 6:
		{
			r.Value(UniqueID);
			r.Value(PortCount);

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				AddPortSetting(m_InputPortClamp, "Clamp", Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				AddPortSetting(m_InputPortDefault, "Default", Default);
			}
		}
		break;
		case 5:
		{
			r.Value(Gain);
			r.Value(UniqueID);
			r.Value(PortCount);

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				AddPortSetting(m_InputPortClamp, "Clamp", Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Default);
				AddPortSetting(m_InputPortDefault, "Default", Default);
			}
		}
		break;
		case 4:
		{
			r.Value(Gain);
			r.Value(UniqueID);
			r.Value(PortCount);

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				AddPortSetting(m_InputPortClamp, "Clamp", Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				AddPortSetting(m_InputPortDefault, "Default", 0.0f);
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

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Clamp);
				AddPortSetting(m_InputPortClamp, "Clamp", Clamp);
			}

			for (int n=0; n<PortCount; n++)
			{
				AddPortSetting(m_InputPortDefault, "Default", 0.0f);
			}

			if (Filename!="None")
			{
				UniqueID = m_LADSPAInfo->GetIDFromFilenameAndLabel(Filename, Label);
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

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Min);
				AddPortSetting(m_InputPortMin, "Min", Min);
			}

			for (int n=0; n<PortCount; n++)
			{
				r.Value(Max);
				AddPortSetting(m_InputPortMax, "Max", Max);
			}

			for (int n=0; n<PortCount; n++)
			{
				AddPortSetting(m_InputPortClamp, "Clamp", true);
			}

			for (int n=0; n<PortCount; n++)
			{
				AddPortSetting(m_InputPortDefault, "Default", 0.0f);
			}

			if (Filename!="None")
			{
				UniqueID = m_LADSPAInfo->GetIDFromFilenameAndLabel(Filename, Label);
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
			}
		}
		break;
	}

	if (Version == 1) {
		UpdatePlugin(UniqueID);
	} else {
		if (Version < 9 && m_Page == 1) m_Page = 2;

		if (SelectPlugin(UniqueID)) {
			if (Version < 9) m_UnconnectedInputs = m_InputPortCount;
			SetGUIExports();
		} else {
			AsUnsigned(m_UniqueID) = UniqueID;
			if (UniqueID)
				cerr << "Error loading LADSPA Plugin " << UniqueID << ".\n";
			strncpy(m_Name, "Missing LADSPA plugin", 255);
			strncpy(m_Maker, "Install the plugin and reload the patch", 255);
			m_Name[255] = '\0';
			m_Maker[255] = '\0';
		}
	}
}

bool LADSPAPlugin::UpdatePlugin(unsigned long UniqueID)
{
	ClearPlugin();
	if (SelectPlugin(UniqueID)) {
		if (m_SSMPluginReset)
		{
			ClearPortSettings(m_InputPortMin, "Min");
			ClearPortSettings(m_InputPortMax, "Max");
			ClearPortSettings(m_InputPortClamp, "Clamp");
		}
		ResetPortSettings();
		SetGUIExports();
		return true;
	}

	m_SSMPluginReset = false;
	if (UniqueID)
	{
		AsUnsigned(m_UniqueID) = UniqueID;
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
				LADSPA_Data *NewPort = new LADSPA_Data[m_HostInfo->BUFSIZE];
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
				LADSPA_Data *NewPort = new LADSPA_Data[m_HostInfo->BUFSIZE];
				m_LADSPABufVec.push_back(NewPort);
				m_PlugDesc->connect_port(m_PlugInstHandle, n, m_LADSPABufVec[c]);
				m_PortID.push_back(n);
				c++;
			}
		}

		if (m_PlugDesc->activate)
			m_PlugDesc->activate(m_PlugInstHandle);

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

			AsUnsigned(m_UniqueID) = m_PlugDesc->UniqueID;

			m_InputPortCount = m_PluginInfo.NumInputs;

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

void LADSPAPlugin::ClearPlugin(void)
{
	if (m_PlugDesc) {
		if (m_PlugDesc->deactivate) m_PlugDesc->deactivate(m_PlugInstHandle);
		if (m_PlugDesc->cleanup) m_PlugDesc->cleanup(m_PlugInstHandle);
		m_PlugDesc = NULL;
		m_PlugInstHandle = NULL;

		m_LADSPAInfo->DiscardDescriptorByID(AsUnsigned(m_UniqueID));
	}

	if (! m_SSMPluginReset)
	{
		m_Page = 2;
		m_UpdateInputs = true;
		AsUnsigned(m_UniqueID) = 0;
		m_InputPortCount = 0;
		m_UnconnectedInputs = 0;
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

	if (! m_SSMPluginReset)
	{
		ClearPortSettings(m_InputPortMin, "Min");
		ClearPortSettings(m_InputPortMax, "Max");
		ClearPortSettings(m_InputPortClamp, "Clamp");
		ClearPortSettings(m_InputPortDefault, "Default");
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

	// Reset keeps saved defaults for surviving ports. A different installed
	// descriptor can add or remove inputs; all four setting vectors must agree.
	if (m_SSMPluginReset && m_InputPortDefault.size() > (size_t)m_PluginInfo.NumInputs)
	{
		char name[256];
		while (m_InputPortDefault.size() > (size_t)m_PluginInfo.NumInputs)
		{
			sprintf(name, "Default%d", (int)m_InputPortDefault.size() - 1);
			UnregisterSharedProperty(name);
			delete m_InputPortDefault.back();
			m_InputPortDefault.pop_back();
		}
	}

	for (int n=0; n<m_PluginInfo.NumInputs; n++)
	{
		if (n >= (int)m_PortID.size())
			break;

		float Max=1.0f, Min=-1.0f, Default=0.0f;
		int Port=m_PortID[n];

		if (!m_PlugDesc->PortRangeHints)
		{
			AddPortSetting(m_InputPortMin, "Min", Min);
			AddPortSetting(m_InputPortMax, "Max", Max);
			AddPortSetting(m_InputPortClamp, "Clamp", true);

			if (!m_SSMPluginReset || (size_t)n >= m_InputPortDefault.size())
				AddPortSetting(m_InputPortDefault, "Default", Default);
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

		AddPortSetting(m_InputPortMin, "Min", Min);
		AddPortSetting(m_InputPortMax, "Max", Max);
		AddPortSetting(m_InputPortClamp, "Clamp", true);

		if (!m_SSMPluginReset || (size_t)n >= m_InputPortDefault.size())
		{
			AddPortSetting(m_InputPortDefault, "Default", Default);
		}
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

		m_OutData.InputPortSettings[p].Min = m_InputPortMin[p]->Value.AsFloat;
		m_OutData.InputPortSettings[p].Max = m_InputPortMax[p]->Value.AsFloat;
		m_OutData.InputPortSettings[p].Clamp = m_InputPortClamp[p]->Value.AsBoolean ? true : false;
		m_OutData.InputPortDefaults[p] = m_InputPortDefault[p]->Value.AsFloat;
	}
}
