/*  SpiralSynthModular
 *  Copyleft (C) 2026 ajgenius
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
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include "LADSPAPlugin.h"
#include "JSON.h"
#include "ApplicationPaths.h"
#include "PanelFiles.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <unistd.h>

using namespace std;
using Spumoni::JSON;

namespace
{
	const int FrameX = 2, FrameY = 14;
	const int Pages = 3;
	enum { KnobsPage, SlidersPage, SetupPage };

	JSON *Number(double value)
	{
		char text[32];
		snprintf(text, sizeof(text), "%.9g", value);
		return JSON::MakeNumber(text);
	}

	JSON *Text(const string &text)
	{
		return JSON::MakeString(text);
	}

	JSON *Bounds(int x, int y, int w, int h)
	{
		JSON *bounds = JSON::MakeArray();
		bounds->AppendOwned(Number(x - FrameX));
		bounds->AppendOwned(Number(y - FrameY));
		bounds->AppendOwned(Number(w));
		bounds->AppendOwned(Number(h));

		return bounds;
	}

	string Indexed(const char *base, unsigned long index)
	{
		ostringstream name;
		name << base << index;
		return name.str();
	}

	JSON *Node(const string &type, const string &name, int x, int y, int w, int h, bool inContent = false)
	{
		JSON *node = JSON::MakeObject();
		const string prefix = type == "LCD" ? "Meters::" : type == "LEDButton" ? "Basic::" : "";
		node->SetOwned("type", Text(prefix + type));
		node->SetOwned("name", Text(name));
		node->SetOwned("bounds", inContent ? Bounds(x + FrameX, y + FrameY, w, h) : Bounds(x, y, w, h));

		return node;
	}

	JSON *Label(const string &name, int x, int y, int w, int h, const string &text, int size,
		const char *align = NULL, bool inContent = false)
	{
		JSON *node = Node("Label", name, x, y, w, h, inContent);
		node->SetOwned("text", Text(text));
		node->SetOwned("size", Number(size));
		if (align)
			node->SetOwned("align", Text(align));
		return node;
	}

	JSON *PortLabel(const string &name, int x, int y, int w, const char *port, bool slider)
	{
		size_t len = strlen(port);
		len = len > 24 ? 19 : len >= 5 ? len - 5 : len;
		if (slider && len > 11)
			len = 11;
		JSON *node = Label(name, x, y, w, 15, string(port, len), 9);
		node->SetOwned("clip", JSON::MakeBoolean(true));

		return node;
	}

	JSON *Property(const string &name, const string &type)
	{
		JSON *node = JSON::MakeObject();
		node->SetOwned("property", Text(name));
		node->SetOwned("type", Text(type));
		return node;
	}

	JSON *PortProperty(const string &base, unsigned long index, const string &type, bool readOnly = false)
	{
		JSON *node = Property(Indexed(base.c_str(), index), type);
		if (readOnly)
			node->SetOwned("read_only", JSON::MakeBoolean(true));
		return node;
	}

	JSON *Write(const char *command, long index = -1)
	{
		JSON *write = JSON::MakeObject();
		write->SetOwned("write", Text("COMMAND"));
		write->SetOwned("value", Text(command));
		JSON *with = JSON::MakeArray();

		if (index >= 0)
			with->AppendOwned(Number((double)index));
		with->AppendOwned(Text("value"));
		write->SetOwned("with", with);

		return write;
	}

	void Handles(JSON *node, JSON *writes)
	{
		JSON *handlers = JSON::MakeObject();
		handlers->SetOwned("value_changed", writes);
		node->SetOwned("on", handlers);
	}

	void Writes(JSON *node, const char *command, long index = -1)
	{
		JSON *writes = JSON::MakeArray();
		writes->AppendOwned(Write(command, index));
		Handles(node, writes);
	}

	void AsksFirst(JSON *node, const char *consider, const char *command)
	{
		JSON *ask = JSON::MakeObject();
		ask->SetOwned("warning", Text("SWITCHWARNING"));
		JSON *write = Write(command);
		write->SetOwned("ask", ask);
		JSON *writes = JSON::MakeArray();
		writes->AppendOwned(Write(consider));
		writes->AppendOwned(write);
		Handles(node, writes);
	}

	void Locked(JSON *node, unsigned long index)
	{
		JSON *when = JSON::MakeObject();
		when->SetOwned("property", Text(Indexed("CONNECTED", index)));
		when->SetOwned("equals", Number(0));
		node->SetOwned("enabled", when);
	}

	void Range(JSON *node, const PortSetting &setting, unsigned long index)
	{
		JSON *min = JSON::MakeObject();
		min->SetOwned("property", Text(Indexed("MIN", index)));
		JSON *max = JSON::MakeObject();
		max->SetOwned("property", Text(Indexed("MAX", index)));
		node->SetOwned("min", min);
		node->SetOwned("max", max);
		if (setting.Integer)
			node->SetOwned("step", Number(1));
		else if (setting.LogBase > 1.0f)
		{
			JSON *mapping = JSON::MakeObject();
			mapping->SetOwned("kind", Text("symmetric_log"));
			mapping->SetOwned("base", Number(setting.LogBase));
			node->SetOwned("mapping", mapping);
		}
	}

	JSON *PageButton(const string &name, int x, int y, const string &text, int page)
	{
		JSON *node = Node("Button", name, x, y, 50, 20);
		node->SetOwned("text", Text(text));
		node->SetOwned("property", Text("PAGE"));
		node->SetOwned("choice", Number(page));
		JSON *other = JSON::MakeObject();
		other->SetOwned("property", Text("PAGE"));
		other->SetOwned("not_equals", Number(page));
		node->SetOwned("enabled", other);

		return node;
	}

	void KnobGrid(unsigned long count, int &cols, int &rows, int &width, int &height)
	{
		float sqrcount = sqrtf((float)count);
		float fsqrcount = floorf(sqrcount);
		float diff = sqrcount - fsqrcount;
		cols = (int)fsqrcount;
		rows = (int)fsqrcount;
		rows += diff > 0.0f ? 1 : 0;
		cols += diff > 0.5f ? 1 : 0;
		if (count == 0)
		{
			width = 170;
			height = 80;
		}
		else if (count < 3)
		{
			cols = (int)count;
			rows = 1;
			width = 10 + (int)count * 100;
			height = 45 + 80;
		}
		else
		{
			width = 10 + cols * 100;
			height = 45 + rows * 80;
		}

		if (width < 170)
			width = 170;
	}

	void SliderGrid(unsigned long count, int &cols, int &rows, int &fullrows, int &width, int &height)
	{
		if (count < 9)
		{
			cols = (int)count;
			rows = 1;
			fullrows = 1;
		}
		else
		{
			float sqrcount = sqrtf((float)count);
			cols = (int)floorf(sqrcount * 2.0f);
			rows = (int)floorf(sqrcount * 0.5f);
			float aspect = (float)cols / (float)rows;
			int diff = cols * rows - (int)count;

			if (diff < 0)
			{
				if (aspect > 4.0f)
				{
					rows++;
					diff += cols;
				}

				if (diff > rows - 1)
					cols -= (int)floorf((float)diff / (float)rows);
				else if (diff < 0)
					cols += (int)ceilf(fabsf((float)diff) / (float)rows);
			}

			fullrows = rows - (cols * rows - (int)count);
		}

		if (cols < 1)
			cols = 1;
		if (count == 0)
		{
			width = 170;
			height = 80;
		}
		else if (count < 3)
		{
			width = 170;
			height = 45 + 140;
		}
		else if (count < 9)
		{
			width = 10 + (int)count * 60;
			height = 45 + 140;
		}
		else
		{
			width = 10 + cols * 60;
			height = 45 + rows * 140;
		}

		if (width < 170)
			width = 170;
	}
}

static JSON *Modes()
{
	JSON *modes = JSON::MakeArray();
	const char *names[] = {"Generic", "Panel"};

	for (int mode = 0; mode < 2; ++mode)
	{
		JSON *entry = JSON::MakeObject();
		entry->SetOwned("name", Text(names[mode]));
		entry->SetOwned("property", Text("PANELMODE"));
		entry->SetOwned("value", Number(mode));
		modes->AppendOwned(entry);
	}

	return modes;
}

unsigned LADSPAPlugin::PanelGeneration()
{
	int generation = 0, wiring = 0;
	m_AudioCH->GetData("GetPanelGeneration", &generation);
	m_AudioCH->GetData("GetPanelWiring", &wiring);
	return (unsigned)generation + (m_OwnPanel ? 0 : (unsigned)wiring);
}

bool LADSPAPlugin::DescribeHosted(vector<string> &lines)
{
	unsigned long id = 0;
	m_AudioCH->GetData("ActivePanelID", &id);
	return m_OwnPanel && m_LADSPAInfo->Describe(id, m_Collection, lines);
}

static JSON *FindPanel(unsigned long uniqueID, const vector<string> *ports, string *path = NULL)
{
	if (!ports)
		return NULL;

	Spiral::Core::ApplicationPaths *paths = Spiral::Core::ApplicationPaths::Get();

	return Spiral::Core::PanelFiles(paths->For(Spiral::Core::ApplicationPaths::Panels), ports).Read("ladspa", uniqueID, path);
}

static void SendFamily(ChannelHandler &channels, unsigned long panelID, const string &path, const LADSPAInfo &info)
{
	Spumoni::JSONOwner document(Spumoni::ParseJSON(path.c_str()));
	const JSON *targets = document.get() && document->GetType() == JSON::Object ? document->Get("for") : NULL;
	ostringstream family;

	for (size_t t = 0; targets && targets->GetType() == JSON::Array && t < targets->Size(); ++t)
	{
		const JSON *target = targets->At(t), *id = target->GetType() == JSON::Object ? target->Get("ladspa") : NULL;
		const int plugin = id && id->GetType() == JSON::Number ? atoi(id->Text().c_str()) : 0;
		const vector<string> *ports = plugin ? info.PortLayout(plugin) : NULL;

		if (ports && Spiral::Core::PanelFiles::SamePorts(target->Get("ports"), *ports))
			family << plugin << ' ';
	}

	const int owner = (int)panelID;
	string data((const char *)&owner, sizeof(owner));
	data += family.str();

	if (!family.str().empty())
		channels.SendCommand(CommandRingBuffer::Command("SETFAMILY", "is", data.c_str(), data.size() + 1));
}

static const JSON *InputRules(const JSON *document)
{
	const JSON *panel = document ? document->Get("panel") : NULL;
	const JSON *rules = panel && panel->GetType() == JSON::Object ? panel->Get("inputs") : NULL;

	return rules && rules->GetType() == JSON::Array ? rules : NULL;
}

static int StepInput(const JSON &steps, const char *name)
{
	const JSON *input = steps.Get(name);
	return input && input->GetType() == JSON::Number ? atoi(input->Text().c_str()) : -1;
}

static bool FindSteps(const JSON *document, StepInputs &inputs)
{
	const JSON *panel = document ? document->Get("panel") : NULL;
	const JSON *steps = panel && panel->GetType() == JSON::Object ? panel->Get("steps") : NULL;

	if (!steps || steps->GetType() != JSON::Object)
		return false;

	inputs.Trigger = StepInput(*steps, "trigger");
	inputs.Gate = StepInput(*steps, "gate");
	inputs.Length = StepInput(*steps, "length");

	return true;
}

static bool AlwaysOffered(const JSON &rule)
{
	const JSON *port = rule.Get("port");
	return port && port->GetType() == JSON::String && port->Text() == "always";
}

static bool AlwaysOffered(const JSON *rules, unsigned long port)
{
	for (size_t n = 0; rules && n < rules->Size(); ++n)
	{
		const JSON *input = rules->At(n)->Get("input");
		if (input && input->GetType() == JSON::Number && (unsigned long)atoi(input->Text().c_str()) == port)
			return AlwaysOffered(*rules->At(n));
	}

	return false;
}

static bool IsKept(const vector<unsigned> &kept, int port, PortField field)
{
	return port >= 0 && port < (int)kept.size() && kept[port] & 1u << field;
}

static void SendOffered(ChannelHandler &channels, const JSON *rules, const vector<unsigned> &kept)
{
	for (size_t n = 0; rules && n < rules->Size(); ++n)
	{
		const JSON *input = rules->At(n)->Get("input"), *starts = rules->At(n)->Get("default");
		const bool always = AlwaysOffered(*rules->At(n));
		if (!input || input->GetType() != JSON::Number || (!always && !(starts && starts->GetType() == JSON::Boolean)))
			continue;

		const int args[] = {atoi(input->Text().c_str()), always || starts->AsBool()};

		if (IsKept(kept, args[0], EnabledFlag) && !AlwaysOffered(*rules->At(n)))
			continue;

		channels.SendCommand(CommandRingBuffer::Command("SETPORTENABLED", "ii", (const char *)args, sizeof(args)));
	}
}

static vector<PortStart> ReadDefaults(const JSON *properties)
{
	static const struct
	{
		const char *Name;
		PortField Field;
	} fields[] = {{"DEFAULT", DefaultValue}, {"MIN", Minimum}, {"MAX", Maximum}, {"CLAMP", ClampFlag}, {"LIMIT", LimitFlag}};
	vector<PortStart> starts;

	for (size_t n = 0; properties && properties->GetType() == JSON::Array && n < properties->Size(); ++n)
	{
		const JSON *name = properties->At(n)->Get("property"), *value = properties->At(n)->Get("default");

		if (!name || name->GetType() != JSON::String || !value)
			continue;

		const string key = name->Text();
		const size_t digits = key.find_first_of("0123456789");

		for (size_t f = 0; digits != string::npos && f < sizeof(fields) / sizeof(fields[0]); ++f)
		{
			if (key.compare(0, digits, fields[f].Name) != 0)
				continue;

			PortStart start = {fields[f].Field, atoi(key.c_str() + digits), 0};

			if (start.Field == ClampFlag || start.Field == LimitFlag)
				start.Value = value->GetType() == JSON::Boolean && value->AsBool();
			else if (!(istringstream(value->Text()) >> start.Value))
				continue;

			starts.push_back(start);
		}
	}

	return starts;
}

static void SendDefaults(ChannelHandler &channels, const vector<PortStart> &starts, const vector<unsigned> &kept)
{
	for (size_t n = 0; n < starts.size(); ++n)
	{
		if (IsKept(kept, starts[n].Port, starts[n].Field))
			continue;

		const char *command = starts[n].Field == DefaultValue ? "SETDEFAULT" : starts[n].Field == Minimum ? "SETMIN"
			: starts[n].Field == Maximum ? "SETMAX" : starts[n].Field == ClampFlag ? "SETCLAMP" : "SETLIMIT";
		const bool flag = starts[n].Field == ClampFlag || starts[n].Field == LimitFlag;

		struct
		{
			int Port;
			union
			{
				int Flag;
				float Number;
			};
		} args;
		args.Port = starts[n].Port;

		if (flag)
			args.Flag = starts[n].Value != 0;
		else
			args.Number = starts[n].Value;

		channels.SendCommand(CommandRingBuffer::Command(command, flag ? "ii" : "if", (const char *)&args, sizeof(args)));
	}
}

void LADSPAPlugin::LoadPanelRules()
{
	Spumoni::JSONOwner custom(FindPanel(m_PanelData.PanelID, m_LADSPAInfo->PortLayout(m_PanelData.PanelID)));
	StepInputs inputs;

	if (FindSteps(custom.get(), inputs))
		FollowSteps(inputs);

	LoadStarts(ReadDefaults(custom.get() ? custom->Get("properties") : NULL));
}

bool LADSPAPlugin::GeneratePanel(string &Document)
{
	unsigned long count = 0;
	int page = SetupPage, mode = 0;
	unsigned long panelID = 0;
	char name[256] = {0}, maker[256] = {0};
	m_AudioCH->GetData("Ports", &count);
	m_AudioCH->Peek("Page", 0, &page, sizeof(page));
	m_AudioCH->Peek("PanelMode", 0, &mode, sizeof(mode));
	m_AudioCH->GetData("ActivePanelID", &panelID);
	m_AudioCH->GetData("PluginName", name);
	m_AudioCH->GetData("Maker", maker);

	if (count > m_MaxInputPortCount)
		count = m_MaxInputPortCount;
	vector<char> names(256 * m_MaxInputPortCount);
	vector<PortSetting> settings(m_MaxInputPortCount);
	vector<char> connected(m_MaxInputPortCount);
	m_AudioCH->GetData("PortName", &names[0]);
	m_AudioCH->GetData("GetInputPortSettings", &settings[0]);
	m_AudioCH->GetData("Connected", &connected[0]);

	string path;
	Spumoni::JSONOwner custom(FindPanel(panelID, m_LADSPAInfo->PortLayout(panelID), &path));

	if (custom.get())
		SendFamily(*m_AudioCH, panelID, path, *m_LADSPAInfo);

	bool picked = false;
	vector<unsigned> kept(m_MaxInputPortCount);
	m_AudioCH->GetData("Picked", &picked);
	m_AudioCH->GetData("Kept", &kept[0]);
	if (picked)
	{
		const int offered = !custom.get();
		m_AudioCH->SendCommand(CommandRingBuffer::Command("OFFERCONTROLS", "i", (const char *)&offered, sizeof(offered)));
		if (custom.get())
			SendDefaults(*m_AudioCH, ReadDefaults(custom->Get("properties")), kept);
		SendOffered(*m_AudioCH, InputRules(custom.get()), kept);
		m_AudioCH->SendCommand(CommandRingBuffer::Command("STARTED", "", "", 0));
	}

	if (page < 0 || page >= Pages)
		page = SetupPage;
	const bool own =
		custom.get() && mode == 1 && custom->Get("panel") && custom->Get("panel")->GetType() == JSON::Object;

	const JSON *collection = own ? custom->Get("panel")->Get("collection") : NULL;

	m_OwnPanel = own;
	m_Collection = collection && collection->GetType() == JSON::String ? collection->Text() : "";

	JSON *root = JSON::MakeObject();
	root->SetOwned("schema_version", Number(1));
	root->SetOwned("plugin_id", Number(Class().ID));
	JSON *contracts = JSON::MakeObject();
	contracts->SetOwned("Controls", Number(1));
	contracts->SetOwned("Basic", Number(1));
	contracts->SetOwned("Meters", Number(1));
	root->SetOwned("control_contracts", contracts);
	root->SetOwned("generated", JSON::MakeBoolean(true));

	JSON *properties = JSON::MakeArray();
	{
		JSON *command = Property("COMMAND", "string");
		command->SetOwned("internal", JSON::MakeBoolean(true));
		properties->AppendOwned(command);
		JSON *unique = Property("UNIQUEID", "integer");
		unique->SetOwned("read_only", JSON::MakeBoolean(true));
		properties->AppendOwned(unique);
		properties->AppendOwned(Property("PAGE", "integer"));
		JSON *panelMode = Property("PANELMODE", "integer");
		panelMode->SetOwned("internal", JSON::MakeBoolean(true));
		properties->AppendOwned(panelMode);
		properties->AppendOwned(Property("UPDATEINPUTS", "boolean"));
		JSON *pluginName = Property("PLUGINNAME", "string");
		pluginName->SetOwned("read_only", JSON::MakeBoolean(true));
		properties->AppendOwned(pluginName);
		JSON *pluginMaker = Property("MAKER", "string");
		pluginMaker->SetOwned("read_only", JSON::MakeBoolean(true));
		properties->AppendOwned(pluginMaker);
		JSON *step = Property("STEP", "integer");
		step->SetOwned("read_only", JSON::MakeBoolean(true));
		properties->AppendOwned(step);
		JSON *warning = Property("SWITCHWARNING", "string");
		warning->SetOwned("read_only", JSON::MakeBoolean(true));
		properties->AppendOwned(warning);
	}

	for (unsigned long p = 0; p < count; p++)
	{
		properties->AppendOwned(PortProperty("DEFAULT", p, "number", true));
		properties->AppendOwned(PortProperty("MIN", p, "number", true));
		properties->AppendOwned(PortProperty("MAX", p, "number", true));
		properties->AppendOwned(PortProperty("CLAMP", p, "boolean", true));
		properties->AppendOwned(PortProperty("VALUE", p, "number", true));
		properties->AppendOwned(PortProperty("CONNECTED", p, "boolean", true));
		properties->AppendOwned(PortProperty("ENABLED", p, "boolean", true));
		properties->AppendOwned(PortProperty("LIMIT", p, "boolean", true));
		properties->AppendOwned(PortProperty("REACH", p, "number", true));
	}

	root->SetOwned("properties", properties);

	JSON *children = JSON::MakeArray();
	int width = 540, height = 320;
	unsigned long unconnected = 0;

	for (unsigned long p = 0; p < count; p++)
		if (!connected[p])
			unconnected++;

	if (own)
	{
		StepInputs steps;

		if (FindSteps(custom.get(), steps))
			m_AudioCH->SendCommand(CommandRingBuffer::Command("FOLLOWSTEPS", "iii", (const char *)&steps, sizeof(steps)));

		JSON *panel = custom->Get("panel")->Duplicate();
		panel->SetOwned("modes", Modes());
		root->SetOwned("panel", panel);

		if (const JSON *state = custom->Get("state"))
			root->SetOwned("state", state->Duplicate());

		delete children;
		Document = root->Stringify(false);
		delete root;
		return true;
	}

	if (page == KnobsPage)
	{
		int cols, rows;
		KnobGrid(unconnected, cols, rows, width, height);
		int column = 0, row = 0;

		for (unsigned long p = 0; p < count; p++)
		{
			if (connected[p])
				continue;

			int kx, dx, lx, y = 45 + row * 80;
			if (unconnected == 1)
			{
				kx = 35 + 30;
				dx = 35 + 20;
				lx = 5 + 30;
			}
			else
			{
				kx = 35 + column * 100;
				dx = 25 + column * 100;
				lx = 5 + column * 100;
			}

			JSON *knob = Node("Knob", Indexed("knob-", p), kx, y, 40, 40);
			knob->SetOwned("property", Text(Indexed("DEFAULT", p)));
			Writes(knob, "SETDEFAULT", (long)p);
			Locked(knob, p);
			Range(knob, settings[p], p);

			if (settings[p].Integer)
			{
				const double steps = std::floor(settings[p].Max + 0.5) - std::floor(settings[p].Min + 0.5);
				knob->SetOwned("scale_ticks", Number(std::min(31.0, std::max(0.0, steps))));
			}

			children->AppendOwned(knob);
			JSON *entry = Node("TextEntry", Indexed("knob-value-", p), dx, y + 40, 60, 16);
			entry->SetOwned("property", Text(Indexed("DEFAULT", p)));
			Writes(entry, "SETDEFAULT", (long)p);
			Locked(entry, p);
			entry->SetOwned("format", Text("%.4f"));
			children->AppendOwned(entry);
			children->AppendOwned(PortLabel(Indexed("knob-label-", p), lx, y + 55, 100, &names[p * 256], false));

			if (++column == cols)
			{
				column = 0;
				row++;
			}
		}
	}
	else if (page == SlidersPage)
	{
		int cols, rows, fullrows;
		SliderGrid(unconnected, cols, rows, fullrows, width, height);
		int column = 0, row = 0;

		for (unsigned long p = 0; p < count; p++)
		{
			if (connected[p])
				continue;

			const int offset = unconnected < 3 ? (160 - (int)unconnected * 60) / 2 : 0;
			int sx = 25 + offset + column * 60, y = 45 + row * 140;
			JSON *slider = Node("Slider", Indexed("slider-", p), sx, y, 20, 100);
			slider->SetOwned("property", Text(Indexed("DEFAULT", p)));
			Writes(slider, "SETDEFAULT", (long)p);
			Locked(slider, p);
			slider->SetOwned("vertical", JSON::MakeBoolean(true));
			Range(slider, settings[p], p);
			children->AppendOwned(slider);
			JSON *entry = Node("TextEntry", Indexed("slider-value-", p), sx - 18, y + 101, 56, 16);
			entry->SetOwned("property", Text(Indexed("DEFAULT", p)));
			Writes(entry, "SETDEFAULT", (long)p);
			Locked(entry, p);
			entry->SetOwned("format", Text("%.4f"));
			children->AppendOwned(entry);
			children->AppendOwned(PortLabel(Indexed("slider-label-", p), sx - 20, y + 116, 60, &names[p * 256], true));

			if (++column == cols - (row < fullrows ? 0 : 1))
			{
				column = 0;
				row++;
			}
		}
	}
	else if (page == SetupPage)
	{
		children->AppendOwned(Label("name", 10, 45, 520, 15, panelID ? name : "", 12, "left"));
		string makerLabel(panelID ? maker : "");

		for (size_t i = 0; i < makerLabel.size(); ++i)
			if (makerLabel[i] == '@')
				makerLabel.insert(i++, 1, '@');
		JSON *author = Label("maker", 10, 65, 520, 15, makerLabel, 12, "left");
		author->SetOwned("clip", JSON::MakeBoolean(true));
		children->AppendOwned(author);
		children->AppendOwned(Label("plugin-label", 10, 90, 40, 22, "Plugin:", 12, "right"));
		JSON *chooser = Node("Choice", "plugin", 50, 90, 480, 22);
		chooser->SetOwned("property", Text("UNIQUEID"));
		AsksFirst(chooser, "CONSIDERPLUGIN", "SELECTPLUGIN");
		chooser->SetOwned("size", Number(12));

		JSON *items = JSON::MakeArray();
		{
			JSON *none = JSON::MakeObject();
			none->SetOwned("text", Text("(None)"));
			none->SetOwned("value", Number(0));
			items->AppendOwned(none);
		}

		const vector<LADSPAInfo::PluginEntry> &menu = m_LADSPAInfo->GetMenuList();
		for (vector<LADSPAInfo::PluginEntry>::const_iterator i = menu.begin(); i != menu.end(); ++i)
		{
			JSON *item = JSON::MakeObject();
			item->SetOwned("text", Text(i->Name));
			item->SetOwned("value", Number((double)i->UniqueID));
			items->AppendOwned(item);
		}

		chooser->SetOwned("items", items);
		children->AppendOwned(chooser);

		children->AppendOwned(Label("value-label", 15, 120, 60, 15, "Value", 12, "left"));
		children->AppendOwned(Label("default-label", 77, 120, 60, 15, "Default", 12, "left"));
		children->AppendOwned(Label("min-label", 139, 120, 60, 15, "Min", 12, "left"));
		children->AppendOwned(Label("max-label", 201, 120, 60, 15, "Max", 12, "left"));
		children->AppendOwned(Label("clamp-label", 275, 120, 60, 15, "Clamp?", 12, "left"));
		children->AppendOwned(Label("limit-label", 325, 120, 45, 15, "Limit?", 12, "left"));
		children->AppendOwned(Label("port-label", 375, 120, 60, 15, "Port Name", 12, "left"));
		children->AppendOwned(Label("wire-label", 485, 120, 40, 15, "Wire?", 10, "left"));

		JSON *rows = JSON::MakeArray();
		for (unsigned long p = 0; p < count; p++)
		{
			const int y = 5 + (int)p * 24;
			JSON *value = Node("LCD", Indexed("value-", p), 5, y, 60, 18, true);
			value->SetOwned("property", Text(Indexed("VALUE", p)));
			value->SetOwned("format", Text("%.4f"));
			value->SetOwned("size", Number(10));
			rows->AppendOwned(value);
			JSON *fallback = Node("TextEntry", Indexed("default-", p), 67, y, 60, 18, true);
			fallback->SetOwned("property", Text(Indexed("DEFAULT", p)));
			Writes(fallback, "SETDEFAULT", (long)p);
			Locked(fallback, p);
			fallback->SetOwned("format", Text("%.4f"));
			JSON *unwired = JSON::MakeObject();
			unwired->SetOwned("property", Text(Indexed("CONNECTED", p)));
			unwired->SetOwned("equals", Number(0));
			fallback->SetOwned("enabled", unwired);
			rows->AppendOwned(fallback);
			JSON *min = Node("TextEntry", Indexed("min-", p), 129, y, 60, 18, true);
			min->SetOwned("property", Text(Indexed("MIN", p)));
			Writes(min, "SETMIN", (long)p);
			min->SetOwned("format", Text("%.4f"));
			rows->AppendOwned(min);
			JSON *max = Node("TextEntry", Indexed("max-", p), 191, y, 60, 18, true);
			max->SetOwned("property", Text(Indexed("MAX", p)));
			Writes(max, "SETMAX", (long)p);
			max->SetOwned("format", Text("%.4f"));
			rows->AppendOwned(max);
			JSON *clamp = Node("CheckBox", Indexed("clamp-", p), 260, y, 18, 18, true);
			clamp->SetOwned("property", Text(Indexed("CLAMP", p)));
			Writes(clamp, "SETCLAMP", (long)p);
			clamp->SetOwned("size", Number(14));
			rows->AppendOwned(clamp);
			JSON *limit = Node("CheckBox", Indexed("limit-", p), 306, y, 18, 18, true);
			limit->SetOwned("property", Text(Indexed("LIMIT", p)));
			Writes(limit, "SETLIMIT", (long)p);
			limit->SetOwned("size", Number(14));
			rows->AppendOwned(limit);
			JSON *portName = Label(Indexed("port-name-", p), 328, y, 146, 18, &names[p * 256], 10, "left", true);
			portName->SetOwned("clip", JSON::MakeBoolean(true));
			portName->SetOwned("tooltip", Text(&names[p * 256]));
			rows->AppendOwned(portName);
			if (AlwaysOffered(InputRules(custom.get()), p))
				continue;

			JSON *wire = Node("CheckBox", Indexed("wire-", p), 477, y, 18, 18, true);
			wire->SetOwned("property", Text(Indexed("ENABLED", p)));
			Writes(wire, "SETPORTENABLED", (long)p);
			Locked(wire, p);
			wire->SetOwned("size", Number(14));
			rows->AppendOwned(wire);
		}

		JSON *scroll = Node("VirtualScrollArea", "inputs", 10, 135, 520, 145);
		scroll->SetOwned("children", rows);
		scroll->SetOwned("horizontal", JSON::MakeBoolean(false));
		scroll->SetOwned("vertical", JSON::MakeBoolean(true));
		scroll->SetOwned("always", JSON::MakeBoolean(true));
		JSON *content = JSON::MakeArray();
		content->AppendOwned(Number(495));
		content->AppendOwned(Number(5 + (int)count * 24));
		scroll->SetOwned("content_size", content);
		children->AppendOwned(scroll);

		JSON *update = Node("LEDButton", "update-inputs", 10, 282, 25, 25);
		update->SetOwned("property", Text("UPDATEINPUTS"));
		update->SetOwned("text", Text("Update input values?"));
		update->SetOwned("size", Number(12));
		children->AppendOwned(update);
	}

	children->AppendOwned(PageButton("knobs", 5, 15, "Knobs", KnobsPage));
	children->AppendOwned(PageButton("sliders", 60, 15, "Sliders", SlidersPage));
	children->AppendOwned(PageButton("setup", width - 55, 15, "Setup...", SetupPage));

	JSON *panel = JSON::MakeObject();
	panel->SetOwned("schema_version", Number(1));
	panel->SetOwned("width", Number(width - 2 * FrameX));
	panel->SetOwned("height", Number(height - FrameY - FrameX));
	panel->SetOwned("children", children);
	if (custom.get())
		panel->SetOwned("modes", Modes());
	if (InputRules(custom.get()))
		panel->SetOwned("inputs", InputRules(custom.get())->Duplicate());
	const JSON *title = own ? custom->Get("panel")->Get("title") : NULL;
	const JSON *help = own ? custom->Get("panel")->Get("help") : NULL;
	if (title)
		panel->SetOwned("title", title->Duplicate());
	panel->SetOwned("help", help ? help->Duplicate() :
		Text("A LADSPA plugin: pick one on the Setup page, where each input has its "
		"default (used while no wire feeds it), its range, whether a wire's "
		"signal is clamped to that range, and whether it is limited to never leave it. Knobs and Sliders show the unwired "
		"inputs' defaults to turn. A plugin with a panel written for it has a switch between that and these pages."));
	root->SetOwned("panel", panel);

	Document = root->Stringify(false);
	delete root;
	return true;
}
