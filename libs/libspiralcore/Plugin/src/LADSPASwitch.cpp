// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>
#include "LADSPAPlugin.h"
#include "LADSPAInfo.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <sstream>

using namespace std;
using namespace Spiral::Core;

namespace
{
	const size_t NamesListed = 4;

	string WithoutRange(const string &name)
	{
		const size_t open = name.rfind('(');
		double low, high;
		char close = 0;

		if (open == string::npos || sscanf(name.c_str() + open, "(%lf - %lf%c", &low, &high, &close) != 3 || close != ')')
			return name;

		return name.substr(0, name.find_last_not_of(' ', open ? open - 1 : 0) + 1);
	}

	string Spelling(const string &name)
	{
		string spelling = WithoutRange(name);

		for (size_t i = 0; i < spelling.size(); ++i)
			spelling[i] = tolower((unsigned char)spelling[i]);

		return spelling;
	}

	struct Ports
	{
		vector<string> Names;
		vector<bool> Audio;
		vector<string> Spelled;

		Ports(const vector<string> *layout, const string &direction)
		{
			for (size_t p = 0; layout && p < layout->size(); ++p)
			{
				const string &port = (*layout)[p];

				if (port.compare(0, direction.size(), direction) != 0)
					continue;

				const size_t kind = direction.size(), name = port.find(' ', kind) + 1;
				Names.push_back(port.substr(name));
				Audio.push_back(port.compare(kind, 6, "audio ") == 0);
				Spelled.push_back(Spelling(Names.back()));
			}
		}
	};

	vector<int> Match(const Ports &from, const Ports &to, bool inOrder)
	{
		vector<int> moved(from.Names.size(), -1);
		vector<bool> taken(to.Names.size());

		for (int exact = 1; exact >= 0; --exact)
			for (size_t f = 0; f < moved.size(); ++f)
				for (size_t t = 0; moved[f] < 0 && t < taken.size(); ++t)
					if (!taken[t] && (exact ? from.Names[f] == to.Names[t] : from.Spelled[f] == to.Spelled[t]))
					{
						moved[f] = (int)t;
						taken[t] = true;
					}

		vector<int> left, room;

		for (size_t f = 0; f < moved.size(); ++f)
			if (moved[f] < 0 && from.Audio[f])
				left.push_back((int)f);

		for (size_t t = 0; t < taken.size(); ++t)
			if (!taken[t] && to.Audio[t])
				room.push_back((int)t);

		for (size_t n = 0; (inOrder || left.size() == room.size()) && n < min(left.size(), room.size()); ++n)
			moved[left[n]] = room[n];

		return moved;
	}

	void List(ostream &text, const char *heading, const vector<string> &names)
	{
		if (names.empty())
			return;

		text << "\n" << heading;

		for (size_t n = 0; n < names.size() && n < NamesListed; ++n)
			text << (n ? ", " : "") << names[n];

		if (names.size() > NamesListed)
			text << " and " << names.size() - NamesListed << " more";
	}
}

int LADSPAPlugin::MovedInput(int port) const
{
	return port >= 0 && port < (int)m_MovedInputs.size() ? m_MovedInputs[port] : -1;
}

int LADSPAPlugin::MovedOutput(int port) const
{
	return port >= 0 && port < (int)m_MovedOutputs.size() ? m_MovedOutputs[port] : -1;
}

vector<InputSetting> LADSPAPlugin::Settings()
{
	vector<InputSetting> settings(m_InputPortDefault.size());

	for (size_t p = 0; p < settings.size(); ++p)
	{
		settings[p].Min = m_InputPortMin[p];
		settings[p].Max = m_InputPortMax[p];
		settings[p].Default = m_InputPortDefault[p];
		settings[p].Clamp = m_InputPortClamp[p];
		settings[p].Limit = p < m_InputPortLimit.size() && m_InputPortLimit[p];
		settings[p].Enabled = p >= m_InputPortEnabled.size() || m_InputPortEnabled[p];
	}

	return settings;
}

void LADSPAPlugin::NoteStarts()
{
	const vector<InputSetting> now = Settings();
	m_Starts.resize(now.size());

	for (size_t p = 0; p < now.size(); ++p)
	{
		const unsigned kept = p < m_Kept.size() ? m_Kept[p] : 0;

		if (!(kept & 1u << Minimum))
			m_Starts[p].Min = now[p].Min;

		if (!(kept & 1u << Maximum))
			m_Starts[p].Max = now[p].Max;

		if (!(kept & 1u << ClampFlag))
			m_Starts[p].Clamp = now[p].Clamp;

		if (!(kept & 1u << DefaultValue))
			m_Starts[p].Default = now[p].Default;

		if (!(kept & 1u << LimitFlag))
			m_Starts[p].Limit = now[p].Limit;
	}
}

void LADSPAPlugin::LoadStarts(const vector<PortStart> &starts)
{
	m_Starts = Settings();

	for (size_t p = 0; m_HostInfo && p < m_Starts.size(); ++p)
		if (m_LADSPAInfo->InputRange(m_UniqueID, p, m_HostInfo->SAMPLERATE, m_Starts[p].Min, m_Starts[p].Max, m_Starts[p].Default))
			m_Starts[p].Clamp = true;

	for (size_t s = 0; s < starts.size(); ++s)
	{
		if (starts[s].Port < 0 || starts[s].Port >= (int)m_Starts.size())
			continue;

		InputSetting &start = m_Starts[starts[s].Port];

		if (starts[s].Field == Minimum)
			start.Min = starts[s].Value;
		else if (starts[s].Field == Maximum)
			start.Max = starts[s].Value;
		else if (starts[s].Field == ClampFlag)
			start.Clamp = starts[s].Value != 0;
		else if (starts[s].Field == DefaultValue)
			start.Default = starts[s].Value;
	}
}

unsigned LADSPAPlugin::Changed(size_t port)
{
	if (port >= m_Starts.size() || port >= m_InputPortDefault.size())
		return 0;

	const InputSetting now = Settings()[port], &start = m_Starts[port];

	return (now.Min != start.Min) << Minimum | (now.Max != start.Max) << Maximum
		| (now.Clamp != start.Clamp) << ClampFlag | (now.Default != start.Default) << DefaultValue
		| (now.Limit != start.Limit) << LimitFlag;
}

bool LADSPAPlugin::Takes(unsigned long id, int port, float value) const
{
	float low, high, start;

	return !m_LADSPAInfo->InputRange(id, port, m_HostInfo->SAMPLERATE, low, high, start) ||
		(value >= low && value <= high);
}

void LADSPAPlugin::MatchPorts(unsigned long id, vector<int> &inputs, vector<int> &outputs) const
{
	const vector<string> *from = m_LADSPAInfo->PortLayout(m_UniqueID), *to = m_LADSPAInfo->PortLayout(id);
	const bool related = find(m_Family.begin(), m_Family.end(), id) != m_Family.end();
	inputs = Match(Ports(from, "input "), Ports(to, "input "), related);
	outputs = Match(Ports(from, "output "), Ports(to, "output "), true);
}

string LADSPAPlugin::Losses(unsigned long id, bool wiresOnly)
{
	const vector<string> *layout = m_LADSPAInfo->PortLayout(m_UniqueID);
	const Ports from(layout, "input "), sent(layout, "output ");
	vector<string> wires, settings;
	vector<int> inputs, outputs;
	MatchPorts(id, inputs, outputs);

	for (size_t p = 0; p < inputs.size() && p < m_InputPortDefault.size(); ++p)
	{
		const unsigned changed = Changed(p);

		if (inputs[p] < 0 && GetInput(p))
			wires.push_back(from.Names[p]);
		else if (!wiresOnly && changed && !GetInput(p) && (inputs[p] < 0 || (changed & 1u << DefaultValue && !Takes(id, inputs[p], m_InputPortDefault[p]))))
			settings.push_back(from.Names[p]);
	}

	const unsigned wired = m_OutputsWired.load(SSMCompat::Relaxed);

	for (size_t p = 0; p < outputs.size() && p < 32; ++p)
		if (outputs[p] < 0 && wired & 1u << p)
			wires.push_back(sent.Names[p]);

	ostringstream text;
	List(text, "Wires: ", wires);
	List(text, "Settings: ", settings);

	return text.str();
}

void LADSPAPlugin::WordSwitch(const string &text)
{
	snprintf(m_SwitchWarning, sizeof(m_SwitchWarning), "%s", text.c_str());
}

void LADSPAPlugin::ConsiderPlugin(unsigned long id, bool wiresOnly)
{
	const string losses = m_PlugDesc && id != m_UniqueID ? Losses(id, wiresOnly) : string();
	const string name = id ? m_LADSPAInfo->GetPluginNameByID(id) : string();
	WordSwitch(losses.empty() ? losses
		: (id ? name + " has no place for these, so they will be lost:\n" : "These will be lost:\n") + losses);
}

void LADSPAPlugin::AddFamily(unsigned long id)
{
	if (!m_PlugDesc || find(m_Family.begin(), m_Family.end(), id) != m_Family.end())
		return;

	m_Family.push_back(id);
	vector<int> inputs, outputs;
	MatchPorts(id, inputs, outputs);

	m_FamilyReach.resize(inputs.size(), -numeric_limits<float>::max());

	for (size_t p = 0; p < inputs.size(); ++p)
	{
		float low, high, start;

		if (inputs[p] >= 0 && m_LADSPAInfo->InputRange(id, inputs[p], m_HostInfo->SAMPLERATE, low, high, start))
			m_FamilyReach[p] = max(m_FamilyReach[p], high);
	}
}

void LADSPAPlugin::SetFamily(const char *text)
{
	char *end = NULL;

	for (unsigned long id = strtoul(text, &end, 10); end != text; id = strtoul(text, &end, 10))
	{
		AddFamily(id);
		text = end;
	}
}

void LADSPAPlugin::ConsiderValue(int port, float value)
{
	float low, high = 0, start, most = 0;
	m_Reached = 0;
	WordSwitch("");

	if (!m_PlugDesc || !m_LADSPAInfo->InputRange(m_UniqueID, port, m_HostInfo->SAMPLERATE, low, high, start) || value <= high)
		return;

	for (size_t f = 0; f < m_Family.size(); ++f)
	{
		vector<int> inputs, outputs;
		MatchPorts(m_Family[f], inputs, outputs);

		if (port < 0 || port >= (int)inputs.size() || inputs[port] < 0)
			continue;

		float above;

		if (!m_LADSPAInfo->InputRange(m_Family[f], inputs[port], m_HostInfo->SAMPLERATE, low, above, start) ||
			above < value || (m_Reached && above >= most))
			continue;

		m_Reached = m_Family[f];
		most = above;
	}

	if (!m_Reached)
		return;

	const string losses = Losses(m_Reached, false);
	ostringstream text;
	text << m_LADSPAInfo->GetPluginNameByID(m_UniqueID) << " stops at " << high << ".\n\nChange it to "
		<< m_LADSPAInfo->GetPluginNameByID(m_Reached) << ", which goes up to " << most << "?\n";

	if (losses.empty())
		text << "Its wires and settings are kept.";
	else
		text << "These will be lost:\n" << losses;

	WordSwitch(text.str());
}

void LADSPAPlugin::SetReached(int port, float value)
{
	float low, high, start;

	if (m_Reached && port >= 0 && SwitchPlugin(m_Reached))
		port = port < (int)m_MovedInputs.size() ? m_MovedInputs[port] : -1;

	m_Reached = 0;

	if (port < 0 || port >= (int)m_InputPortDefault.size())
		return;

	if (m_LADSPAInfo->InputRange(m_UniqueID, port, m_HostInfo->SAMPLERATE, low, high, start))
		value = min(value, high);

	m_InputPortDefault[port] = value;

	if (m_PanelData.Picked && port < (int)m_Kept.size())
		m_Kept[port] |= 1u << DefaultValue;

	SetGUIExports();
}

void LADSPAPlugin::Keep(int port, unsigned fields, const InputSetting &setting)
{
	if (port < 0 || port >= (int)m_InputPortDefault.size())
		return;

	if (fields & 1u << DefaultValue && !Takes(m_UniqueID, port, setting.Default))
		fields &= ~(1u << DefaultValue);

	if (fields & 1u << Minimum)
		m_InputPortMin[port] = setting.Min;

	if (fields & 1u << Maximum)
		m_InputPortMax[port] = setting.Max;

	if (fields & 1u << ClampFlag)
		m_InputPortClamp[port] = setting.Clamp;

	if (fields & 1u << DefaultValue)
		m_InputPortDefault[port] = setting.Default;

	if (fields & 1u << LimitFlag)
		m_InputPortLimit[port] = setting.Limit;

	if (fields & 1u << EnabledFlag)
		m_InputPortEnabled[port] = setting.Enabled;

	if (port < (int)m_Kept.size())
		m_Kept[port] |= fields;
}

bool LADSPAPlugin::SwitchPlugin(unsigned long id)
{
	if (m_PlugDesc && id == m_UniqueID)
		return true;

	if (!m_PlugDesc || !m_LADSPAInfo->PortLayout(id))
		return UpdatePlugin(id);

	const bool related = find(m_Family.begin(), m_Family.end(), id) != m_Family.end();
	const vector<unsigned long> family = m_Family;
	const vector<InputSetting> held = Settings();
	const StepInputs steps = m_Steps;
	vector<unsigned> changed;
	vector<bool> heard, renamed;

	for (size_t p = 0; p < held.size(); ++p)
	{
		changed.push_back(Changed(p) | (related ? 1u << DefaultValue | 1u << EnabledFlag | 1u << LimitFlag : 0));
		heard.push_back(p < m_PortID.size() && LADSPA_IS_PORT_AUDIO(m_PlugDesc->PortDescriptors[m_PortID[p]]));
	}

	MatchPorts(id, m_MovedInputs, m_MovedOutputs);
	const Ports from(m_LADSPAInfo->PortLayout(m_UniqueID), "input "), to(m_LADSPAInfo->PortLayout(id), "input ");

	for (size_t p = 0; p < held.size() && p < m_MovedInputs.size(); ++p)
	{
		renamed.push_back(related && (m_MovedInputs[p] < 0 || from.Spelled[p] != to.Spelled[m_MovedInputs[p]]));

		if (renamed[p])
			m_Aside[from.Spelled[p]] = make_pair(changed[p], held[p]);
	}

	const map<string, pair<unsigned, InputSetting> > aside = m_Aside;
	m_KeepsWires = true;
	const bool switched = UpdatePlugin(id);
	m_KeepsWires = false;

	if (!switched)
		return false;

	for (size_t p = 0; related && p < m_InputPortEnabled.size() && p < m_PortID.size(); ++p)
		if (LADSPA_IS_PORT_CONTROL(m_PlugDesc->PortDescriptors[m_PortID[p]]))
			m_InputPortEnabled[p] = false;

	for (size_t p = 0; p < held.size() && p < m_MovedInputs.size(); ++p)
	{
		const int moved = m_MovedInputs[p];
		Keep(moved, renamed[p] ? changed[p] & 1u << EnabledFlag : changed[p], held[p]);

		if (changed[p] & 1u << EnabledFlag && !heard[p] && moved >= 0 && moved < (int)m_PortID.size() &&
			LADSPA_IS_PORT_AUDIO(m_PlugDesc->PortDescriptors[m_PortID[moved]]))
			m_InputPortEnabled[moved] = true;
	}

	for (size_t p = 0; related && p < to.Spelled.size(); ++p)
	{
		const map<string, pair<unsigned, InputSetting> >::const_iterator waiting = aside.find(to.Spelled[p]);
		const size_t source = find(m_MovedInputs.begin(), m_MovedInputs.end(), (int)p) - m_MovedInputs.begin();
		const bool wired = source < renamed.size();

		if (waiting != aside.end() && (!wired || renamed[source]))
			Keep((int)p, wired ? waiting->second.first & ~(1u << EnabledFlag) : waiting->second.first, waiting->second.second);
	}

	if (related)
	{
		m_Aside = aside;

		for (size_t f = 0; f < family.size(); ++f)
			AddFamily(family[f]);

		const int inputs = (int)m_MovedInputs.size();

		if (steps.Trigger >= 0 && steps.Trigger < inputs && steps.Gate >= 0 && steps.Gate < inputs &&
			steps.Length >= 0 && steps.Length < inputs)
		{
			const StepInputs moved = {m_MovedInputs[steps.Trigger], m_MovedInputs[steps.Gate], m_MovedInputs[steps.Length]};
			FollowSteps(moved);
		}
	}

	for (size_t p = 0; m_OutData.InputPortValues && p < m_InputPortDefault.size() && p < m_MaxInputPortCount; ++p)
	{
		m_OutData.InputPortValues[p].Connected = GetInput(p) != NULL;
		m_OutData.InputPortValues[p].Value = m_InputPortDefault[p];
	}

	SetGUIExports();
	RefreshPanelData();

	return true;
}
