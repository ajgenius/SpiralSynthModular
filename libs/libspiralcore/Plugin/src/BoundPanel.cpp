// SPDX-License-Identifier: GPL-2.0-or-later
#include "BoundPanel.h"
#include "JSON.h"
namespace {
	typedef Spumoni::JSON J;
	typedef Spumoni::JSONOwner Owner;
	J *Parse(const std::string &s)
	{
		return Spumoni::ParseJSONText(s);
	}
}
#include <algorithm>
#include <sstream>
#include <locale>
#include <limits>

namespace Spiral
{
	namespace
	{
		std::string Number(long value)
		{
			std::ostringstream text;
			text.imbue(std::locale::classic());
			text << value;
			return text.str();
		}

		long FirstRow(const J &children)
		{
			std::vector<std::pair<long, long> > occupied;
			for (size_t i = 0; i < children.Size(); ++i)
			{
				const J *bounds = children.At(i)->Get("bounds");
				long top, height;

				if (bounds && bounds->Size() == 4 && bounds->At(1) && bounds->At(3) &&
				    bounds->At(1)->Integer(top) && bounds->At(3)->Integer(height) &&
				    top >= 0 && top <= 32767 && height > 0 && height <= 32767)
					occupied.push_back(std::make_pair(top, top + height));
			}

			std::sort(occupied.begin(), occupied.end());
			long y = 4;

			for (size_t i = 0; i < occupied.size(); ++i)
			{
				if (y + 24 <= occupied[i].first)
					break;

				if (occupied[i].second > y)
					y = 4 + ((occupied[i].second + 27) / 32) * 32;
			}

			return y;
		}

		J *WithoutBinding(const J &children, const std::string &alias)
		{
			J *kept = J::MakeArray();
			for (size_t i = 0; i < children.Size(); ++i)
			{
				const J *node = children.At(i);
				const J *property = node->Get("property"), *name = node->Get("name");
				if ((property && property->Text() == alias) || (name && name->Text() == "caption-" + alias))
					continue;

				J *copy = node->Duplicate();
				const J *nested = node->Get("children");
				if (nested && nested->GetType() == J::Array)
					copy->SetOwned("children", WithoutBinding(*nested, alias));
				kept->AppendOwned(copy);
			}

			return kept;
		}

		J *RowBounds(long x, long y, long width)
		{
			J *bounds = J::MakeArray();
			const long rect[] = {x, y, width, 24};
			for (unsigned i = 0; i < 4; ++i)
				bounds->AppendOwned(J::MakeNumber(Number(rect[i])));
			return bounds;
		}

		J *Node(const std::string &type, const std::string &name, long x, long y, long width)
		{
			J *node = J::MakeObject();
			node->SetOwned("type", J::MakeString(type));
			node->SetOwned("name", J::MakeString(name));
			node->SetOwned("bounds", RowBounds(x, y, width));

			return node;
		}

		bool GridRow(const J *node, long x, long width, long &y)
		{
			const J *bounds = node->Get("bounds");
			long left, w, h;
			return bounds && bounds->GetType() == J::Array && bounds->Size() == 4
				   && bounds->At(0)->Integer(left) && left == x &&
			       bounds->At(1)->Integer(y) && y >= 4 && (y - 4) % 32 == 0 &&
			       bounds->At(2)->Integer(w) && w == width && bounds->At(3)->Integer(h) && h == 24;
		}

		void ReorderGrid(std::string &layout, const std::vector<std::string> &rows)
		{
			Owner panel(Parse(layout));
			const J *items = panel.get() ? panel->Get("children") : NULL;

			if (!items || items->GetType() != J::Array || items->Size() != rows.size() * 2)
				return;

			std::map<std::string, size_t> pairs;
			std::vector<long> slots;

			for (size_t i = 0; i < items->Size(); i += 2)
			{
				const J *caption = items->At(i), *widget = items->At(i + 1);
				const J *alias = widget->Get("property"), *name = widget->Get("name"), *label = caption->Get("name");
				long y, captionY;

				if (!alias || !name || !label || !caption->Get("type") || caption->Get("type")->Text() != "Label" ||
				    name->Text() != "bound-" + alias->Text() || label->Text() != "caption-" + alias->Text() ||
				    !GridRow(caption, 4, 134, captionY) || !GridRow(widget, 142, widget->Get("glyph") ? 44 : 172, y) ||
				    y != captionY)
					return;

				pairs[alias->Text()] = i;
				slots.push_back(y);
			}

			std::sort(slots.begin(), slots.end());
			if (std::adjacent_find(slots.begin(), slots.end()) != slots.end())
				return;

			Owner arranged(J::MakeArray());
			for (size_t i = 0; i < rows.size(); ++i)
			{
				std::map<std::string, size_t>::const_iterator pair = pairs.find(rows[i]);
				if (pair == pairs.end())
					return;

				J *caption = items->At(pair->second)->Duplicate(), *widget = items->At(pair->second + 1)->Duplicate();
				caption->SetOwned("bounds", RowBounds(4, slots[i], 134));
				widget->SetOwned("bounds", RowBounds(142, slots[i], widget->Get("glyph") ? 44 : 172));
				arranged->AppendOwned(caption);
				arranged->AppendOwned(widget);
			}

			panel->SetOwned("children", arranged->Duplicate());
			layout = panel->Stringify(false);
		}
	}

	bool BoundPanel::Add(const std::string &device, const std::string &property, const std::string &widget,
	                     const std::string &label, const std::vector<double> &choices)
	{
		return AddControl(device, property, "", widget, label, choices, NULL);
	}

	bool BoundPanel::Contains(const std::string &device, const std::string &property, const std::string &control) const
	{
		for (Targets::const_iterator it = Bindings.begin(); it != Bindings.end(); ++it)
			if (it->second.Device == device && it->second.Property == property &&
			    (it->second.Control.empty() || control.empty() || it->second.Control == control))
				return true;
		return false;
	}

	std::vector<std::string> BoundPanel::Rows() const
	{
		typedef std::pair<long, std::string> Row;
		std::vector<Row> sorted;
		for (Targets::const_iterator it = Bindings.begin(); it != Bindings.end(); ++it)
			sorted.push_back(Row(it->second.Order, it->first));
		std::sort(sorted.begin(), sorted.end());
		std::vector<std::string> aliases;

		for (size_t i = 0; i < sorted.size(); ++i)
			aliases.push_back(sorted[i].second);
		return aliases;
	}

	bool BoundPanel::Move(const std::string &alias, size_t to)
	{
		std::vector<std::string> rows = Rows();
		std::vector<std::string>::iterator from = std::find(rows.begin(), rows.end(), alias);
		if (to >= rows.size() || from == rows.end() || rows[to] == alias)
			return false;

		rows.erase(from);
		rows.insert(rows.begin() + to, alias);
		ReorderGrid(Layout, rows);
		for (size_t i = 0; i < rows.size(); ++i)
			Bindings[rows[i]].Order = long(i);
		return true;
	}

	bool BoundPanel::AddControl(const std::string &device, const std::string &property, const std::string &controlName,
	                            const std::string &widget, const std::string &label,
	                            const std::vector<double> &choices, const BoundRadio *radio)
	{
		if (device.empty() || property.empty() || Contains(device, property, controlName))
			return false;

		const std::string base = radio && !label.empty() ? property + " - " + label : property;
		std::string alias = base;
		for (unsigned i = 2; Bindings.count(alias); ++i)
			alias = base + " " + Number(i);

		Owner panel(Layout.empty() ? J::MakeObject() : Parse(Layout));
		if (!panel.get() || panel->GetType() != J::Object)
			return false;

		if (Layout.empty())
		{
			panel->SetOwned("schema_version", J::MakeNumber(Number(1)));
			panel->SetOwned("width", J::MakeNumber(Number(320)));
			panel->SetOwned("height", J::MakeNumber(Number(0)));
			panel->SetOwned("children", J::MakeArray());
		}

		const J *children = panel->Get("children");
		long height = 0, width = 0;

		if (!children || children->GetType() != J::Array || !panel->Get("height") ||
		    !panel->Get("height")->Integer(height) || height < 0 || height > 32767 ||
		    !panel->Get("width") || !panel->Get("width")->Integer(width))
			return false;

		const long y = FirstRow(*children);
		if (y > 32739)
			return false;

		J *items = children->Duplicate();
		J *caption = Node("Label", "caption-" + alias, 4, y, 134);
		caption->SetOwned("text", J::MakeString(label));
		items->AppendOwned(caption);
		J *control = Node(radio ? "RadioButton" : widget, "bound-" + alias, 142, y,
			radio && !radio->Glyph.empty() ? 44 : 172);
		control->SetOwned("property", J::MakeString(alias));

		if (radio)
		{
			std::ostringstream value;
			value.imbue(std::locale::classic());
			value.precision(std::numeric_limits<double>::digits10 + 2);
			value << radio->Choice;
			control->SetOwned("choice", J::MakeNumber(value.str()));
			control->SetOwned("tooltip", J::MakeString(label));

			if (!radio->Glyph.empty())
				control->SetOwned("glyph", J::MakeString(radio->Glyph));
			else
				control->SetOwned("text", J::MakeString(radio->Text.empty() ? label : radio->Text));
		}
		else if (!choices.empty())
		{
			J *options = J::MakeArray();
			for (size_t i = 0; i < choices.size(); ++i)
			{
				std::ostringstream number;
				number.imbue(std::locale::classic());
				number.precision(std::numeric_limits<double>::digits10 + 2);
				number << choices[i];
				J *option = J::MakeObject();
				option->SetOwned("value", J::MakeNumber(number.str()));
				option->SetOwned("text", J::MakeString(number.str()));
				options->AppendOwned(option);
			}

			control->SetOwned("items", options);
		}

		items->AppendOwned(control);
		panel->SetOwned("children", items);
		panel->SetOwned("width", J::MakeNumber(Number(std::max(320L, width))));
		panel->SetOwned("height", J::MakeNumber(Number(std::max(height, y + 28))));
		Layout = panel->Stringify(false);
		std::vector<std::string> rows = Rows();

		for (size_t i = 0; i < rows.size(); ++i)
			Bindings[rows[i]].Order = long(i);
		ControlTarget target(device, property);
		target.Control = controlName;
		target.Order = long(rows.size());
		Bindings[alias] = target;

		return true;
	}

	bool BoundPanel::Remove(const std::string &alias)
	{
		if (!Bindings.count(alias))
			return false;

		Owner panel(Parse(Layout));
		const J *children = panel.get() ? panel->Get("children") : NULL;
		if (children && children->GetType() == J::Array)
		{
			J *kept = WithoutBinding(*children, alias);
			panel->SetOwned("children", kept);
			Layout = kept->Size() ? panel->Stringify(false) : std::string();
		}

		Bindings.erase(alias);
		return true;
	}

	void BoundPanel::RemoveDevice(const std::string &id)
	{
		for (Targets::iterator it = Bindings.begin(); it != Bindings.end();)
		{
			Targets::iterator current = it++;
			if (current->second.Device == id)
				Remove(current->first);
		}
	}

	void BoundPanel::RenameDevice(const std::string &from, const std::string &to)
	{
		for (Targets::iterator it = Bindings.begin(); it != Bindings.end(); ++it)
			if (it->second.Device == from)
				it->second.Device = to;
	}
}
