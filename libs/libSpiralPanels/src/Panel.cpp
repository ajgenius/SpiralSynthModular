// SPDX-License-Identifier: GPL-2.0-or-later
/*  SpiralSynthModular
 *  Copyright (C) 2026 ajgenius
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
#include "Panel.h"
#include "PanelControl.h"
#include "PanelControlRegistry.h"
#include "PanelProperty.h"
#include "PanelSource.h"
#include "JSON.h"
#include "PanelDocument.h"
#include "PanelNode.h"
#include "PanelRepeat.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <set>

namespace Spiral
{
	namespace Panels
	{
		using Spiral::Data::ControlValue;

		static void Offset(ControlView *view, int dx, int dy)
		{
			int x, y, w, h;
			view->GetBounds(x, y, w, h);
			view->SetBounds(x + dx, y + dy, w, h);
		}

		static void Follow(int &at, int &size, int grown, bool start, bool end)
		{
			if (start && end)
				size += grown;
			else if (end)
				at += grown;
		}

		using Spiral::Data::RangeConstraint;

		class ConstraintScope: public Spiral::Data::Handlers::Scope
		{
		public:
			explicit ConstraintScope(const Panel &panel): m_Panel(panel) {}
			bool HasField(const std::string &name) const
			{
				return m_Panel.FindProperty(name) != NULL;
			}

			bool HasControl(const std::string &) const { return false; }
			bool HasAttribute(const std::string &, const std::string &) const
			{
				return false;
			}

			bool CanSetAttribute(const std::string &, const std::string &) const
			{
				return false;
			}

			bool Event(const std::string &name, std::vector<std::string> &arguments) const
			{
				if (name != "value_changed")
					return false;

				arguments.clear();
				arguments.push_back("value");
				arguments.push_back("text");

				return true;
			}
		private:
			const Panel &m_Panel;
		};

		Panel::Panel(PanelHost &host, PanelSource *source):
			m_Sources(NULL),
			m_Host(host),
			m_Source(source),
			m_State(NULL),
			m_Loading(false),
			m_Patch(false),
			m_Width(1),
			m_Height(1),
			m_MinWidth(0),
			m_MinHeight(0),
			m_Padding(0),
			m_RepeatWidth(0),
			m_GrownWidth(0),
			m_GrownHeight(0),
			m_Arranged(false),
			m_InContainer(false),
			m_InSettings(false),
			m_Layout(0),
			m_Mode(0),
			m_AutoWidth(NULL),
			m_Building(false),
			m_PluginId(-1)
		{
			m_Source->Data().Observe(this);
		}

		Panel::~Panel()
		{
			Clear();
			m_Source->Data().Unobserve(this);
			delete m_Source;
		}

		void Panel::Clear()
		{
			m_Layouts.clear();
			m_Layout = 0;
			m_Binder.Clear();
			for (std::map<std::string, Spiral::Data::RowSource *>::iterator i = m_Rows.begin();
				i != m_Rows.end(); ++i)
				delete i->second;
			m_Rows.clear();
			m_RowFirst.clear();
			m_Sources = NULL;
			delete m_State;
			m_State = NULL;
			m_Unsaved.clear();
			for (size_t i = 0; i < m_Controls.size(); ++i)
				delete m_Controls[i];
			m_Controls.clear();
			m_Placed.clear();
			m_Arranged = false;
			for (std::map<std::string, PanelProperty *>::iterator i = m_Properties.begin();
				i != m_Properties.end(); ++i)
				delete i->second;
			m_Properties.clear();
			m_Repeats.clear();
			m_Inputs.clear();
			m_Ranges.clear();
			m_Choices.clear();
			for (size_t i = 0; i < m_Owned.size(); ++i)
				delete m_Owned[i];
			m_Owned.clear();
			m_Unsupported.clear();
			m_Unbound.clear();
			m_Host.ClearViews();
		}

		bool Panel::Build(const Spumoni::JSON &document, std::string *error)
		{
			Spiral::Panels::Document model;
			std::string problem;

			if (!model.Load(document, problem))
			{
				if (error)
					*error = problem;

				return false;
			}

			return Build(model, error);
		}

		bool Panel::Build(const Spiral::Panels::Document &model, std::string *error)
		{
			Clear();

			if (!model.PluginId(m_PluginId))
				m_PluginId = -1;

			Spumoni::JSON *root = model.ToJSON();
			m_Owned.push_back(root);
			const Spumoni::JSON &document = *root;
			const Spumoni::JSON *panel = document.Get("panel");
			if (!panel || panel->GetType() != Spumoni::JSON::Object)
			{
				if (error)
					*error = "no \"panel\" object";
				return false;
			}

			const Spumoni::JSON *properties = document.Get("properties");
			m_Source->Collect();
			m_Source->Describe(m_Properties);
			std::vector<std::string> identities;

			if (properties && properties->GetType() == Spumoni::JSON::Array)
			{
				for (size_t i = 0; i < properties->Size(); ++i)
				{
					PanelProperty *property = PanelProperty::FromJSON(*properties->At(i));
					if (!property)
						continue;

					if (!m_Properties.count(property->Name()))
					{
						m_Properties[property->Name()] = property;
						const bool identity = PanelControl::TextOf(properties->At(i)->Get("omitted")) == "identity";
						if (identity)
							identities.push_back(property->Name());
					}
					else
						delete property;
				}
			}

			const Spumoni::JSON *state = document.Get("state");
			if (state && state->GetType() == Spumoni::JSON::Array)
			{
				m_State = new Spiral::Data::MemorySource();
				std::vector<ControlValue> initial;

				for (size_t i = 0; i < state->Size(); ++i)
				{
					PanelProperty *property = PanelProperty::FromJSON(*state->At(i));
					if (!property)
						continue;

					if (m_Properties.count(property->Name()))
						delete m_Properties[property->Name()];
					m_Properties[property->Name()] = property;
					m_State->AddField(property->Name(), property->Type, false, property->Label);
					const Spumoni::JSON *saved = state->At(i)->Get("saved");

					if (saved && saved->GetType() == Spumoni::JSON::Boolean && !saved->AsBool())
						m_Unsaved.push_back(property->Name());
					ControlValue value(property->Default());

					if (property->Type == PanelProperty::String)
						value = ControlValue(std::string());
					else if (property->Type == PanelProperty::Boolean)
						value = ControlValue(property->Default() != 0);
					else
						value.type = property->Type;
					initial.push_back(value);
				}

				m_State->AddRow(initial);
				m_State->Seek(0);
				m_State->Observe(this);
			}

			for (std::map<std::string, PanelProperty *>::iterator i = m_Properties.begin();
				i != m_Properties.end(); ++i)
			{
				if (std::find(identities.begin(), identities.end(), i->first) != identities.end()
					|| IsState(*i->second))
					continue;

				if (!i->second->IsCommand() && m_Source->Data().FindField(i->first) < 0
					&& !m_Source->AddElement(*i->second))
					m_Unbound.push_back(i->first + ": no property named like it");
			}

			ReadConstraints(document.Get("constraints"));

			const bool padded = panel->Get("padding") != NULL;
			m_Padding = (int)PanelControl::NumberOf(panel->Get("padding"), 0);
			m_Width = (int)PanelControl::NumberOf(panel->Get("width"), padded ? 1 : 100);
			m_Height = (int)PanelControl::NumberOf(panel->Get("height"), padded ? 1 : 100);
			m_MinWidth = (int)PanelControl::NumberOf(panel->Get("min_width"), 0);
			m_MinHeight = (int)PanelControl::NumberOf(panel->Get("min_height"), 0);
			m_Host.Resize(m_Width, m_Height);
			m_Title = PanelControl::TextOf(panel->Get("title"));
			m_Icon = PanelControl::TextOf(panel->Get("icon"));
			m_Help = PanelControl::TextOf(panel->Get("help"));
			m_AutoWidth = panel->Get("auto_width");

			BuildSources(*panel);

			if (model.Panel() && model.Panel()->HasChildren())
			{
				int originX, originY;
				m_Host.Origin(originX, originY);
				m_Host.BeginBuild();
				m_Building = true;
				BuildNodes(model.Panel()->Children(), originX, originY);
				m_Building = false;
				for (size_t i = 0; i < m_Controls.size(); ++i)
					m_Controls[i]->VerifyBindings();

				for (size_t r = 0; r < m_Repeats.size(); ++r)
				{
					int middle;
					PanelControl *grid = m_Repeats[r].Along.empty() ? NULL : FindControl(m_Repeats[r].Along);

					if (grid && grid->View() && grid->ColumnMiddle(0, middle))
						m_Repeats[r].Grid = grid;
					else if (!m_Repeats[r].Along.empty())
						Report("along: no grid with columns named " + m_Repeats[r].Along);
				}

				m_Host.EndBuild();
			}

			m_Width = std::max(m_Width, m_Host.Width());
			m_Height = std::max(m_Height, m_Host.Height());

			for (size_t i = 0; padded && i < m_Placed.size(); ++i)
			{
				if (!m_Placed[i].Repeated)
					m_Width = std::max(m_Width, m_Placed[i].Drawn.X + m_Placed[i].Drawn.W + m_Padding);

				m_Height = std::max(m_Height, m_Placed[i].Drawn.Y + m_Placed[i].Drawn.H + m_Padding);
			}

			m_Host.Resize(m_Width, m_Height);
			ReadLayouts(*panel);
			ReadModes(*panel);
			ReadInputs(*panel);
			Bind();
			return true;
		}

		namespace
		{
			class ChannelTable: public Spiral::Data::TableFeed
			{
			public:
				ChannelTable(const PanelSource &source, const std::string &channel)
					: m_Source(source), m_Channel(channel), m_Revision(0)
				{
				}

				bool Cells(std::vector<double> &out) const
				{
					return m_Source.ReadTableSince(m_Channel, m_Revision, out);
				}

			private:
				const PanelSource &m_Source;
				std::string m_Channel;
				mutable unsigned long m_Revision;
			};
		}

		void Panel::BuildSources(const Spumoni::JSON &panel)
		{
			const Spumoni::JSON *sources = panel.Get("sources");

			m_Sources = sources;

			if (!sources || sources->GetType() != Spumoni::JSON::Object)
				return;

			const std::vector<std::string> names = sources->Keys();

			for (size_t i = 0; i < names.size(); ++i)
			{
				const Spumoni::JSON &written = *sources->Get(names[i]);
				const Spumoni::JSON *fields = written.Get("fields"), *count = written.Get("count");
				const long first = (long)PanelControl::NumberOf(written.Get("first"), 0);
				Spiral::Data::RowSource *rows = new Spiral::Data::RowSource(&m_Source->Data(), first);

				m_Rows[names[i]] = rows;
				m_RowFirst[names[i]] = first;

				const std::string table = PanelControl::TextOf(written.Get("table"));
				const bool named = fields && fields->GetType() == Spumoni::JSON::Array;

				if (!table.empty() && named)
				{
					std::vector<std::string> columns;

					for (size_t f = 0; f < fields->Size(); ++f)
						columns.push_back(PanelControl::TextOf(fields->At(f)));

					rows->TableFrom(new ChannelTable(*m_Source, table), columns);
				}
				else if (!table.empty())
					rows->TableFrom(new ChannelTable(*m_Source, table),
						(int)PanelControl::NumberOf(written.Get("columns"), 1));

				for (size_t f = 0; table.empty() && named && f < fields->Size(); ++f)
					if (rows->AddField(PanelControl::TextOf(fields->At(f))) < 0)
						Report(names[i] + "." + PanelControl::TextOf(fields->At(f)) + ": no row has such a property");

				if (count && count->GetType() == Spumoni::JSON::String)
				{
					if (!rows->CountFrom(count->Text()))
						Report(names[i] + ": no count property " + count->Text());
				}
				else if (count)
					rows->SetCount((long)PanelControl::NumberOf(count, 0));

				const std::string missing = rows->MissingField();

				if (!missing.empty())
					Report(names[i] + ": no property " + missing);

				const std::string position = PanelControl::TextOf(written.Get("position"));

				if (!position.empty() && !rows->PositionFrom(position))
					Report(names[i] + ": no position property " + position);

				rows->Observe(this);
			}
		}

		Spiral::Data::RowSource *Panel::Rows(const std::string &source) const
		{
			const std::map<std::string, Spiral::Data::RowSource *>::const_iterator found = m_Rows.find(source);

			return found == m_Rows.end() ? NULL : found->second;
		}

		unsigned Panel::PointColumns(const Spiral::Data::RowSource &rows, const Spumoni::JSON &binding,
			const char *const *names, int *fields, unsigned width, bool resize) const
		{
			const PanelProperty *count = FindProperty(rows.CountKey());

			if (!count || (resize && count->IsReadOnly()) || count->Type != PanelProperty::Integer ||
				count->Max() < (resize ? 2 : 1) || count->Max() > 64 || count->Max() != std::floor(count->Max()))
				return 0;

			const unsigned capacity = (unsigned)count->Max();
			std::set<int> used;

			for (unsigned i = 0; i < width; ++i)
			{
				const Spumoni::JSON *axis = binding.Get(names[i]);
				const Spumoni::JSON *key = axis ? axis->Get("property") : NULL;

				if (!key || axis->Size() != 1 || key->GetType() != Spumoni::JSON::String)
					return 0;

				fields[i] = rows.FindField(key->Text());

				if (fields[i] < 0 || !used.insert(fields[i]).second)
					return 0;
			}

			std::set<std::string> columns;

			for (int f = 0; f < rows.FieldCount(); ++f)
			{
				if (!columns.insert(rows.Field(f).Key).second)
					return 0;

				for (unsigned row = 0; row < capacity; ++row)
				{
					const std::string cell = rows.CellKey(row, f);

					if (cell.empty())
						return 0;

					if (!used.count(f))
						continue;

					const PanelProperty *p = FindProperty(cell);

					if (!p || p->IsReadOnly()
						|| (p->Type != PanelProperty::Number && p->Type != PanelProperty::Integer))
						return 0;
				}
			}

			return capacity;
		}

		long Panel::FirstRow(const std::string &source) const
		{
			const std::map<std::string, long>::const_iterator found = m_RowFirst.find(source);

			return found == m_RowFirst.end() ? 0 : found->second;
		}

		long Panel::RowNumber(const std::string &source) const
		{
			const Spiral::Data::RowSource *rows = Rows(source);

			return FirstRow(source) + (rows ? rows->Position() : 0);
		}

		const PanelProperty *Panel::FindOnRow(const std::string &source, const std::string &name) const
		{
			const Spiral::Data::RowSource *rows = source.empty() ? NULL : Rows(source);

			if (rows && rows->FindField(name) >= 0)
			{
				char number[32];

				snprintf(number, sizeof(number), "%ld", RowNumber(source));

				if (const PanelProperty *found = FindProperty(name + number))
					return found;
			}

			return FindProperty(name);
		}

		void Panel::FollowRows(Spiral::Data::DataSource &moved)
		{
			for (std::map<std::string, Spiral::Data::RowSource *>::iterator rows = m_Rows.begin();
				rows != m_Rows.end(); ++rows)
			{
				if (rows->second != &moved)
					continue;

				char number[32];

				snprintf(number, sizeof(number), "%ld", RowNumber(rows->first));

				const bool loading = m_Loading;

				m_Loading = true;

				for (size_t i = 0; i < m_Controls.size(); ++i)
				{
					PanelControl &control = *m_Controls[i];

					if (control.RowSourceName() != rows->first)
						continue;

					const PanelProperty *to =
						control.m_RowField.empty() ? NULL : FindProperty(control.m_RowField + number);

					if (to)
						control.m_Property = to;

					if (!control.m_MinName.empty())
						control.m_MinProperty = FindOnRow(rows->first, control.m_MinName);

					if (!control.m_MaxName.empty())
						control.m_MaxProperty = FindOnRow(rows->first, control.m_MaxName);

					if (!control.m_PowerName.empty())
						control.m_ScalePower = FindOnRow(rows->first, control.m_PowerName);

					control.RowMoved();

					if (!control.Bound())
						control.Load();
				}

				m_Loading = loading;
			}
		}

		void Panel::ReadConstraints(const Spumoni::JSON *constraints)
		{
			if (!constraints || constraints->GetType() != Spumoni::JSON::Array)
				return;

			const ConstraintScope scope(*this);

			for (size_t i = 0; i < constraints->Size(); ++i)
			{
				const Spumoni::JSON *node = constraints->At(i)->Get("range");
				Range range;
				std::string problem = "a constraint is a range";
				bool read = node && RangeConstraint::Parse(*node, scope, range.Rule, problem);

				for (int p = 0; read && p < RangeConstraint::Parts; ++p)
				{
					const RangeConstraint::Part part = (RangeConstraint::Part)p;
					range.Property[p] = range.Rule.Has(part) ? FindProperty(range.Rule.Property(part)) : NULL;
					read = range.Writes[p].Add("value_changed", range.Rule.Writes(part), scope, problem);
				}

				if (read)
					m_Ranges.push_back(range);
				else
					Report("constraints: " + problem);
			}
		}

		void Panel::Send(PanelControl &control, const Range &range, RangeConstraint::Part part, double value)
		{
			if (range.Writes[part].Empty())
				Write(*range.Property[part], value);
			else
				control.Send(range.Writes[part], value);
		}

		bool Panel::Constrain(PanelControl &control, const PanelProperty &property, double value)
		{
			for (size_t i = 0; i < m_Ranges.size(); ++i)
			{
				const Range &range = m_Ranges[i];
				RangeConstraint::Part part;

				if (!range.Rule.Names(property.Name(), part))
					continue;

				double held[RangeConstraint::Parts], values[RangeConstraint::Parts];

				for (int p = 0; p < RangeConstraint::Parts; ++p)
					held[p] = values[p] = range.Property[p] ? Read(*range.Property[p]) : 0;

				bool swapped;
				range.Rule.Apply(part, value, values, swapped);

				if (swapped)
				{
					std::vector<PanelControl *> low, high;

					for (size_t c = 0; c < m_Controls.size(); ++c)
					{
						if (m_Controls[c]->Property() == range.Property[RangeConstraint::Minimum])
							low.push_back(m_Controls[c]);
						else if (m_Controls[c]->Property() == range.Property[RangeConstraint::Maximum])
							high.push_back(m_Controls[c]);
					}

					for (size_t c = 0; c < low.size() && c < high.size(); ++c)
						low[c]->ExchangeShown(*high[c]);
				}

				static const RangeConstraint::Part limits[] = {RangeConstraint::Minimum, RangeConstraint::Maximum};

				for (int l = 0; l < 2; ++l)
				{
					if (limits[l] != part && values[limits[l]] != held[limits[l]])
						Send(control, range, limits[l], values[limits[l]]);
				}

				Send(control, range, part, values[part]);

				if (part != RangeConstraint::Value && range.Property[RangeConstraint::Value]
					&& values[RangeConstraint::Value] != held[RangeConstraint::Value])
					Send(control, range, RangeConstraint::Value, values[RangeConstraint::Value]);

				return true;
			}

			return false;
		}

		bool Panel::Select(const PanelProperty &property, double value, std::vector<PanelControl *> &released) const
		{
			for (size_t g = 0; g < m_Choices.size(); ++g)
			{
				const Choices &group = m_Choices[g];
				std::vector<PanelControl *> others;
				long before = 0, after = 0;

				for (size_t i = 0; i < group.Buttons.size(); ++i)
				{
					PanelControl *button = group.Buttons[i];
					const bool changes = button->Property() == &property;
					const bool was = button->Selects(Read(*button->Property()));
					const bool is = changes ? button->Selects(value) : was;
					before += was;
					after += is;

					if (is && !changes)
						others.push_back(button);
				}

				if (after < before && after < group.Minimum)
					return false;

				if (after <= before || after <= group.Maximum)
					continue;

				if (group.Maximum > 1)
					return false;

				released.insert(released.end(), others.begin(), others.end());
			}

			return true;
		}

		void Panel::Bind()
		{
			for (size_t i = 0; i < m_Controls.size(); ++i)
			{
				const PanelProperty *property = m_Controls[i]->Property();
				Spiral::Data::RowSource *rows = Rows(m_Controls[i]->RowSourceName());

				m_Controls[i]->BindAttributes(m_Binder, m_Source->Data(), m_State);

				if (rows && !m_Controls[i]->m_RowField.empty())
					m_Controls[i]->BindTo(m_Binder, *rows);
				else
					m_Controls[i]->BindTo(m_Binder, property ? SourceOf(*property) : m_Source->Data());
			}
		}

		bool Panel::IsState(const PanelProperty &property) const
		{
			return m_State && m_State->FindField(property.Name()) >= 0;
		}

		Spiral::Data::DataSource &Panel::SourceOf(const PanelProperty &property) const
		{
			if (IsState(property))
				return *m_State;
			return m_Source->Data();
		}

		void Panel::SaveState(std::map<std::string, ControlValue> &state) const
		{
			for (int i = 0; m_State && i < m_State->FieldCount(); ++i)
			{
				ControlValue value;

				if (std::find(m_Unsaved.begin(), m_Unsaved.end(), m_State->Field(i).Key) == m_Unsaved.end() &&
				    m_State->Get(i, value))
					state[m_State->Field(i).Key] = value;
			}
		}

		void Panel::LoadState(const std::map<std::string, ControlValue> &state)
		{
			for (std::map<std::string, ControlValue>::const_iterator i = state.begin(); i != state.end(); ++i)
			{
				const int field = m_State ? m_State->FindField(i->first) : -1;

				if (field < 0)
					continue;

				ControlValue value = i->second;

				if (value.type == ControlValue::Number && m_State->Field(field).Type == ControlValue::Integer)
					value.type = ControlValue::Integer;

				m_State->Set(field, value);
			}
		}

		void Panel::BuildChildren(const Spumoni::JSON &children, int originX, int originY)
		{
			if (children.GetType() != Spumoni::JSON::Array)
				return;

			std::vector<Spiral::Panels::Node *> nodes;

			for (size_t i = 0; i < children.Size(); ++i)
				nodes.push_back(Spiral::Panels::Node::FromJSON(*children.At(i)));

			const bool outside = m_InContainer;
			m_InContainer = true;
			BuildNodes(nodes, originX, originY);
			m_InContainer = outside;

			for (size_t i = 0; i < nodes.size(); ++i)
				delete nodes[i];
		}

		void Panel::BuildNodes(const std::vector<Spiral::Panels::Node *> &nodes, int originX, int originY)
		{
			for (size_t i = 0; i < nodes.size(); ++i)
			{
				const Spiral::Panels::Node &node = *nodes[i];
				std::string needed;

				if (node.String("if_property", needed) && !needed.empty() && !FindProperty(needed))
					continue;

				if (node.Has("source"))
				{
					const std::string &owner = node.HasName() ? node.Name() : node.Type();
					std::string source, field;
					const Spiral::Data::RowSource *rows = node.String("source", source) ? Rows(source) : NULL;

					if (!rows)
					{
						Report(owner + ".source: no row source named " + source);
						continue;
					}

					if (node.Has("property") &&
					    (!node.String("property", field) || field.empty() || rows->FindField(field) < 0))
					{
						Report(owner + ".property: no field '" + field + "' in row source " + source);
						continue;
					}
				}

				double expand = 0;

				if (node.Number("expand_height", expand) && (int)expand > m_Host.Height())
					m_Host.Resize(m_Host.Width(), (int)expand);

				if (node.Number("expand_width", expand) && (int)expand > m_Host.Width())
					m_Host.Resize((int)expand, m_Host.Height());

				if (node.ShortType() == "Settings" && node.HasBounds())
				{
					std::string title;
					node.String("text", title);
					if (m_Host.BeginSettings(title, node.GetBounds().W, node.GetBounds().H))
					{
						const size_t before = m_Controls.size();
						double padding = 0;
						int right = 0, bottom = 0;

						m_InSettings = true;
						BuildNodes(node.Children(), 0, 0);
						m_InSettings = false;

						for (size_t c = before; c < m_Controls.size(); ++c)
							if (m_Controls[c]->View())
							{
								int x, y, w, h;
								m_Controls[c]->View()->GetBounds(x, y, w, h);
								right = std::max(right, x + w);
								bottom = std::max(bottom, y + h);
							}

						if (node.Number("padding", padding))
							m_Host.FitSettings(right + (int)padding, bottom + (int)padding);

						m_Host.EndSettings();
					}
					else
						Report("cannot create settings window for " + node.Type());
					continue;
				}

				if (Spiral::Panels::Repeat::Is(node))
				{
					BuildRepeat(node, originX, originY);

					continue;
				}

				Spumoni::JSON *json = node.ToJSON();
				m_Owned.push_back(json);
				PanelControl *control = PanelControlRegistry::Get().Create(node.ShortType(), *this, *json);

				if (!control)
				{
					Report("cannot create control " + node.Type());

					continue;
				}

				if (control->View())
					Offset(control->View(), originX, originY);

				control->ReadHandlers();
				m_Controls.push_back(control);

				if (control->View() && !m_InContainer && !m_InSettings)
					Place(*control);
				else if (node.Has("anchors") || node.Has("fit"))
					Report(node.Name() + ": only a control directly on the panel can be anchored or fitted");
			}
		}

		void Panel::Place(PanelControl &control)
		{
			int originX, originY;
			m_Host.Origin(originX, originY);

			Placed placed;
			placed.Control = &control;
			control.View()->GetBounds(placed.Drawn.X, placed.Drawn.Y, placed.Drawn.W, placed.Drawn.H);
			placed.Drawn.X -= originX;
			placed.Drawn.Y -= originY;
			placed.Repeated = false;
			m_Placed.push_back(placed);

			int width = placed.Drawn.W, height = placed.Drawn.H;

			if (control.Fits() && !control.Wants(width, height))
				Report(control.Name() + ".fit: this control has no size of its own to fit");
		}

		void Panel::Arrange()
		{
			int wide = 0, tall = 0;
			bool fitted = false;

			for (size_t i = 0; i < m_Placed.size(); ++i)
			{
				PanelControl &control = *m_Placed[i].Control;
				const Bounds &drawn = m_Placed[i].Drawn;
				int width = drawn.W, height = drawn.H;

				if (!control.Fits() || !control.Wants(width, height))
					continue;

				wide = fitted ? std::max(wide, width - drawn.W) : width - drawn.W;
				tall = fitted ? std::max(tall, height - drawn.H) : height - drawn.H;
				fitted = true;
			}

			wide = std::max(std::max(m_Width + wide, m_RepeatWidth), m_MinWidth) - m_Width;
			tall = std::max(m_Height + tall, m_MinHeight) - m_Height;

			if (m_Arranged && wide == m_GrownWidth && tall == m_GrownHeight)
				return;

			m_Arranged = true;
			m_GrownWidth = wide;
			m_GrownHeight = tall;
			m_Host.Resize(m_Width + wide, m_Height + tall);

			int originX, originY;
			m_Host.Origin(originX, originY);

			for (size_t i = 0; i < m_Placed.size(); ++i)
			{
				const unsigned edges = m_Placed[i].Control->Anchors();

				if (!(edges & (PanelControl::RightEdge | PanelControl::BottomEdge)))
					continue;

				Bounds at = m_Placed[i].Drawn;
				Follow(at.X, at.W, wide, edges & PanelControl::LeftEdge, edges & PanelControl::RightEdge);
				Follow(at.Y, at.H, tall, edges & PanelControl::TopEdge, edges & PanelControl::BottomEdge);
				m_Placed[i].Control->View()->SetBounds(originX + at.X, originY + at.Y, at.W, at.H);
			}

			m_Host.Redraw();
		}

		static std::string Indexed(const std::string &name, long index)
		{
			char number[24];
			std::snprintf(number, sizeof(number), "%ld", index);

			const std::string text(number);
			std::string out = name;
			for (std::string::size_type at = out.find("{index}"); at != std::string::npos;
					at = out.find("{index}", at + text.size()))
				out.replace(at, 7, text);
			return out;
		}

		void Panel::BuildRepeat(const Spiral::Panels::Node &node, int originX, int originY)
		{
			const Spiral::Panels::Repeat model(node, m_Sources);
			Repeat repeat;
			repeat.Count = FindProperty(model.CountProperty());
			repeat.Shown = -1;
			repeat.Base = model.IndexBase();

			if (const Spumoni::JSON *start = node.Attribute("start"))
			{
				const std::vector<std::string> keys = start->Keys();

				for (size_t k = 0; k < keys.size(); ++k)
				{
					const Spumoni::JSON *value = start->Get(keys[k]);

					if (!FindProperty(Indexed(keys[k], repeat.Base)))
						m_Unbound.push_back(keys[k] + ": no property named like it");
					else if (value->GetType() == Spumoni::JSON::String)
						repeat.Start.push_back(std::make_pair(keys[k], ControlValue(value->Text())));
					else
						repeat.Start.push_back(std::make_pair(keys[k], ControlValue(std::atof(value->Text().c_str()))));
				}
			}

			repeat.StepX = (int)model.StepX();
			repeat.StepY = (int)model.StepY();
			repeat.AutoWidth = !m_InSettings && (m_AutoWidth ? m_AutoWidth->AsBool() : repeat.StepX > 0);
			repeat.HasCell = node.HasBounds();
			repeat.CellRight = 0;
			repeat.CellMiddle = 0;
			repeat.Along = PanelControl::TextOf(node.Attribute("along"));
			repeat.Grid = NULL;

			if (repeat.HasCell)
			{
				int hostX, hostY;
				m_Host.Origin(hostX, hostY);
				repeat.CellRight = originX + (int)node.GetBounds().X + (int)node.GetBounds().W - hostX;
				repeat.CellMiddle = repeat.CellRight - (int)node.GetBounds().W + (int)node.GetBounds().W / 2;
			}

			double most = repeat.Count && repeat.Count->HasRange() ? repeat.Count->Max() : 1;

			if (model.ByItems() || (!repeat.Count && !node.Has("max_count")))
				most = (double)model.DefaultCount();
			else
				node.Number("max_count", most);

			if (!node.HasChildren())
				return;

			const Spumoni::JSON *anchors = node.Attribute("anchors");
			const size_t placed = m_Placed.size();

			for (int i = 0; i < (int)most; ++i)
			{
				std::vector<Spiral::Panels::Node *> copy = model.Copy(i);
				long copyX, copyY;
				model.Origin(i, copyX, copyY);
				const size_t before = m_Controls.size();

				for (size_t c = 0; anchors && c < copy.size(); ++c)
					if (!copy[c]->Has("anchors"))
						copy[c]->SetAttribute("anchors", anchors->Duplicate());

				BuildNodes(copy, originX + (int)copyX, originY + (int)copyY);

				for (size_t c = 0; c < copy.size(); ++c)
					delete copy[c];

				std::vector<ControlView *> views;
				std::vector<PanelControl *> members;

				for (size_t c = before; c < m_Controls.size(); ++c)
				{
					if (node.Has("source") && !m_Controls[c]->Property())
					{
						const Spumoni::JSON *key = m_Controls[c]->m_Node->Get("property");

						if (key)
							Report(node.Name() + ".property: unknown property " + PanelControl::TextOf(key));
					}

					members.push_back(m_Controls[c]);

					if (m_Controls[c]->View())
						views.push_back(m_Controls[c]->View());
				}

				repeat.Copies.push_back(views);
				repeat.Members.push_back(members);
			}

			for (size_t i = placed; i < m_Placed.size(); ++i)
				m_Placed[i].Repeated = repeat.AutoWidth;

			repeat.Shifts.resize(repeat.Copies.size());
			m_Repeats.push_back(repeat);

			if (Spiral::Panels::Repeat::Chooses(node))
				BuildChoices(node, repeat.Members);
		}

		void Panel::BuildChoices(const Spiral::Panels::Node &node,
			const std::vector<std::vector<PanelControl *> > &choices)
		{
			const std::string owner = node.HasName() ? node.Name() : node.Type();
			const Spumoni::JSON *selected = node.Attribute("selected");
			const Spumoni::JSON *minimum = selected ? selected->Get("minimum") : NULL;
			const Spumoni::JSON *maximum = selected ? selected->Get("maximum") : NULL;
			Choices group;

			if (!minimum || !maximum || !minimum->Integer(group.Minimum) || !maximum->Integer(group.Maximum)
				|| group.Minimum < 0 || group.Maximum < 1 || group.Minimum > group.Maximum
				|| group.Minimum > (long)choices.size())
			{
				Report(owner + ".selected: expected whole numbers, minimum up to maximum");
				return;
			}

			for (size_t i = 0; i < choices.size(); ++i)
			{
				if (choices[i].empty() || !choices[i][0]->Chooses())
				{
					Report(owner + ".children: the first of each choice is a button with a property");
					return;
				}

				group.Buttons.push_back(choices[i][0]);
			}

			bool disable = false;
			node.Boolean("disable_unselected", disable);

			for (size_t i = 0; disable && i < choices.size(); ++i)
				for (size_t c = 1; c < choices[i].size(); ++c)
					if (!choices[i][c]->m_Chooser)
						choices[i][c]->m_Chooser = choices[i][0];

			m_Choices.push_back(group);
		}

		void Panel::ReadModes(const Spumoni::JSON &panel)
		{
			const Spumoni::JSON *modes = panel.Get("modes");
			if (!modes || modes->GetType() != Spumoni::JSON::Array)
				return;

			for (size_t i = 0; i < modes->Size(); ++i)
			{
				const Spumoni::JSON *node = modes->At(i);
				if (!node || node->GetType() != Spumoni::JSON::Object)
					continue;

				PanelMode mode;
				mode.Name = PanelControl::TextOf(node->Get("name"));
				mode.Property = PanelControl::TextOf(node->Get("property"));
				mode.Value = PanelControl::NumberOf(node->Get("value"), 0);
				m_Modes.push_back(mode);
				const PanelProperty *property = FindProperty(mode.Property);

				if (property && Read(*property) == mode.Value)
					m_Mode = m_Modes.size() - 1;
			}
		}

		void Panel::ReadInputs(const Spumoni::JSON &panel)
		{
			const Spumoni::JSON *inputs = panel.Get("inputs");
			if (!inputs || inputs->GetType() != Spumoni::JSON::Array)
				return;

			for (size_t i = 0; i < inputs->Size(); ++i)
			{
				const Spumoni::JSON *node = inputs->At(i);
				if (!node || node->GetType() != Spumoni::JSON::Object)
					continue;

				const std::string port = PanelControl::TextOf(node->Get("port"));
				const int number = (int)PanelControl::NumberOf(node->Get("input"), -1);
				if (number < 0 || (port != "always" && port != "optional"))
				{
					Report("input " + PanelControl::TextOf(node->Get("input")) + " has no port rule");
					continue;
				}

				const Spumoni::JSON *starts = node->Get("default");
				PanelInput input;
				input.Required = port == "always";
				input.Starts = starts && starts->GetType() == Spumoni::JSON::Boolean;
				input.Offered = input.Starts && starts->AsBool();
				input.Property = PanelControl::TextOf(node->Get("property"));

				if (!input.Property.empty() && !FindProperty(input.Property))
				{
					Report("input " + PanelControl::TextOf(node->Get("input")) + " names no property " + input.Property);
					input.Property.clear();
				}

				m_Inputs[number] = input;
			}
		}

		bool Panel::InputOffered(int port, bool offered) const
		{
			const std::map<int, PanelInput>::const_iterator input = m_Inputs.find(port);
			if (input == m_Inputs.end())
				return offered;

			if (input->second.Required)
				return true;

			const PanelProperty *property = input->second.Property.empty() ? NULL : FindProperty(input->second.Property);
			return property ? Read(*property) != 0 : offered;
		}

		bool Panel::OfferInput(int port, bool offered)
		{
			const std::map<int, PanelInput>::const_iterator input = m_Inputs.find(port);
			const PanelProperty *property =
				input == m_Inputs.end() || input->second.Property.empty() ? NULL : FindProperty(input->second.Property);

			return property && Write(*property, offered);
		}

		void Panel::StartInputs(std::map<int, bool> &device)
		{
			for (std::map<int, PanelInput>::const_iterator i = m_Inputs.begin(); i != m_Inputs.end(); ++i)
				if (i->second.Starts && !OfferInput(i->first, i->second.Offered))
					device[i->first] = i->second.Offered;
		}

		void Panel::SelectMode(size_t index)
		{
			if (index >= m_Modes.size())
				return;

			const PanelProperty *property = FindProperty(m_Modes[index].Property);
			if (!property)
				return;

			m_Mode = index;
			Write(*property, m_Modes[index].Value);
		}

		void Panel::ReadLayouts(const Spumoni::JSON &panel)
		{
			const Spumoni::JSON *layouts = panel.Get("layouts");
			if (!layouts || layouts->GetType() != Spumoni::JSON::Array)
				return;

			for (size_t i = 0; i < layouts->Size(); ++i)
			{
				const Spumoni::JSON *node = layouts->At(i);
				if (!node || node->GetType() != Spumoni::JSON::Object)
					continue;

				PanelLayout layout;
				layout.Name = PanelControl::TextOf(node->Get("name"));
				layout.Width = (int)PanelControl::NumberOf(node->Get("width"), m_Host.Width());
				layout.Height = (int)PanelControl::NumberOf(node->Get("height"), m_Host.Height());
				layout.MinWidth = (int)PanelControl::NumberOf(node->Get("min_width"), m_MinWidth);
				layout.MinHeight = (int)PanelControl::NumberOf(node->Get("min_height"), m_MinHeight);
				const Spumoni::JSON *controls = node->Get("controls");

				if (controls && controls->GetType() == Spumoni::JSON::Object)
				{
					const std::vector<std::string> names = controls->Keys();
					for (size_t n = 0; n < names.size(); ++n)
					{
						const Spumoni::JSON *bounds = controls->Get(names[n]);
						if (!bounds || bounds->GetType() != Spumoni::JSON::Array || bounds->Size() != 4)
							continue;

						Bounds b = {(int)PanelControl::NumberOf(bounds->At(0), 0),
							(int)PanelControl::NumberOf(bounds->At(1), 0),
						             (int)PanelControl::NumberOf(bounds->At(2), 0),
									 (int)PanelControl::NumberOf(bounds->At(3), 0)};
						layout.Controls[names[n]] = b;
					}
				}

				m_Layouts.push_back(layout);
			}

			if (m_Layouts.empty())
				return;

			int originX, originY;
			m_Host.Origin(originX, originY);
			for (size_t i = 0; i < m_Controls.size(); ++i)
			{
				PanelControl *control = m_Controls[i];
				ControlView *view = control->View();
				const std::string &name = control->Name();
				if (!view || m_Layouts[0].Controls.count(name))
					continue;

				// Only controls named by a layout move with the panel. Settings have their own window.
				for (size_t j = 0; j < m_Layouts.size(); ++j)
					if (m_Layouts[j].Controls.count(name))
					{
						int x, y, w, h;
						view->GetBounds(x, y, w, h);
						const Bounds bounds = {x - originX, y - originY, w, h};
						m_Layouts[0].Controls[name] = bounds;
						break;
					}
			}

			for (size_t i = 0; i < m_Controls.size(); ++i)
			{
				std::map<std::string, Bounds>::const_iterator b = m_Layouts[0].Controls.find(m_Controls[i]->Name());

				if (m_Controls[i]->View() && b != m_Layouts[0].Controls.end()
					&& (b->second.W <= 0 || b->second.H <= 0))
					m_Controls[i]->View()->Show(false);
			}
		}

		void Panel::ApplyLayout(size_t index)
		{
			if (index >= m_Layouts.size())
				return;

			const PanelLayout &layout = m_Layouts[index];
			m_Host.Resize(layout.Width, layout.Height);
			m_Width = layout.Width;
			m_Height = layout.Height;
			m_MinWidth = layout.MinWidth;
			m_MinHeight = layout.MinHeight;
			m_Arranged = false;
			for (size_t r = 0; r < m_Repeats.size(); ++r)
				m_Repeats[r].Shown = -1;
			int originX, originY;
			m_Host.Origin(originX, originY);

			for (size_t i = 0; i < m_Controls.size(); ++i)
			{
				ControlView *view = m_Controls[i]->View();
				if (!view)
					continue;

				const std::string &name = m_Controls[i]->Name();
				const std::map<std::string, Bounds> &controls =
				    layout.Controls.count(name) ? layout.Controls : m_Layouts[0].Controls;
				const std::map<std::string, Bounds>::const_iterator b = controls.find(name);
				if (b == controls.end())
					continue;

				view->SetBounds(originX + b->second.X, originY + b->second.Y, b->second.W, b->second.H);
				view->Show(b->second.W > 0 && b->second.H > 0);

				for (size_t p = 0; p < m_Placed.size(); ++p)
					if (m_Placed[p].Control == m_Controls[i])
						m_Placed[p].Drawn = b->second;
			}

			m_Layout = index;
			ShowRepeats();
			Arrange();
			AlignRepeats();
			m_Host.Redraw();
		}

		int Panel::RepeatCount(const Repeat &repeat) const
		{
			return repeat.Count ? (int)Read(*repeat.Count) : (int)repeat.Copies.size();
		}

		void Panel::ShowRepeats()
		{
			int width = 0;
			int originX, originY;
			m_Host.Origin(originX, originY);

			for (size_t r = 0; r < m_Repeats.size(); ++r)
			{
				Repeat &repeat = m_Repeats[r];
				const int count = RepeatCount(repeat);
				const int before = repeat.Shown;
				repeat.Shown = count;
				for (size_t i = 0; i < repeat.Copies.size(); ++i)
					for (size_t w = 0; w < repeat.Copies[i].size(); ++w)
					{
						ControlView *view = repeat.Copies[i][w];
						view->Show((int)i < count);

						if ((int)i < count && repeat.AutoWidth && !repeat.HasCell)
						{
							int x, y, wide, high;
							view->GetBounds(x, y, wide, high);

							if (x + wide - originX > width)
								width = x + wide - originX;
						}
					}

				for (int i = std::min(before, count); before >= 0 && i < std::max(before, count); ++i)
					for (size_t c = 0; i < (int)repeat.Members.size() && c < repeat.Members[i].size(); ++c)
						repeat.Members[i][c]->CopyShown(i < count);

				if (repeat.AutoWidth && repeat.HasCell && count > 0 &&
						repeat.CellRight + (count - 1) * repeat.StepX > width)
					width = repeat.CellRight + (count - 1) * repeat.StepX;
			}

			m_RepeatWidth = width > 0 ? width + m_Padding : 0;
		}

		void Panel::AlignRepeats()
		{
			int originX, originY;
			m_Host.Origin(originX, originY);
			bool moved = false;

			for (size_t r = 0; r < m_Repeats.size(); ++r)
			{
				Repeat &repeat = m_Repeats[r];

				if (!repeat.Grid)
					continue;

				int gridX, y, w, h, middle;
				repeat.Grid->View()->GetBounds(gridX, y, w, h);

				for (int i = 0; i < repeat.Shown && i < (int)repeat.Copies.size() && repeat.Grid->ColumnMiddle(i, middle); ++i)
				{
					const int shift = gridX - originX + middle - repeat.CellMiddle;

					if (shift == repeat.Shifts[i])
						continue;

					for (size_t v = 0; v < repeat.Copies[i].size(); ++v)
					{
						int x;
						repeat.Copies[i][v]->GetBounds(x, y, w, h);
						repeat.Copies[i][v]->SetBounds(x + shift - repeat.Shifts[i], y, w, h);
					}

					repeat.Shifts[i] = shift;
					moved = true;
				}
			}

			if (moved)
				m_Host.Redraw();
		}

		void Panel::Load(bool patch)
		{
			m_Loading = true;
			m_Patch = patch;
			m_Source->Refresh();
			for (std::map<std::string, Spiral::Data::RowSource *>::iterator rows = m_Rows.begin();
				rows != m_Rows.end(); ++rows)
				rows->second->Poll();
			ShowRepeats();
			m_Binder.Refresh();
			for (size_t i = 0; i < m_Controls.size(); ++i)
			{
				if (!m_Controls[i]->Bound())
					m_Controls[i]->Load();
				m_Controls[i]->Tick();
			}

			Arrange();
			AlignRepeats();
			m_Patch = false;
			m_Loading = false;
		}

		void Panel::Refresh()
		{
			m_Loading = true;
			m_Source->Refresh();
			for (std::map<std::string, Spiral::Data::RowSource *>::iterator rows = m_Rows.begin();
				rows != m_Rows.end(); ++rows)
				rows->second->Poll();
			for (size_t r = 0; r < m_Repeats.size(); ++r)
				if (RepeatCount(m_Repeats[r]) != m_Repeats[r].Shown)
				{
					ShowRepeats();
					break;
				}

			for (size_t i = 0; i < m_Controls.size(); ++i)
			{
				m_Controls[i]->Refresh();
				m_Controls[i]->Tick();
			}

			Arrange();
			AlignRepeats();
			m_Loading = false;
		}

		const PanelProperty *Panel::FindProperty(const std::string &name) const
		{
			std::map<std::string, PanelProperty *>::const_iterator i = m_Properties.find(name);
			return i == m_Properties.end() ? NULL : i->second;
		}

		PanelControl *Panel::FindControl(const std::string &name) const
		{
			for (size_t i = 0; i < m_Controls.size(); ++i)
			{
				if (m_Controls[i]->Name() == name)
					return m_Controls[i];
			}
			return NULL;
		}

		bool Panel::Write(const PanelProperty &property, double value)
		{
			if (m_Loading || property.IsReadOnly())
				return false;

			Spiral::Data::DataSource &source = SourceOf(property);
			const int before = (int)Read(property);

			if (!source.Set(source.FindField(property.Name()), ControlValue(value)))
				return false;

			StartCopies(property, before, (int)value);
			return true;
		}

		void Panel::StartCopies(const PanelProperty &count, int before, int after)
		{
			for (size_t r = 0; r < m_Repeats.size(); ++r)
			{
				const Repeat &repeat = m_Repeats[r];

				if (repeat.Count != &count)
					continue;

				for (int i = before; i < after && i < (int)repeat.Members.size(); ++i)
					for (size_t s = 0; s < repeat.Start.size(); ++s)
					{
						const PanelProperty *target = FindProperty(Indexed(repeat.Start[s].first, repeat.Base + i));

						if (!target)
							continue;

						if (repeat.Start[s].second.type == ControlValue::String)
							WriteText(*target, repeat.Start[s].second.text);
						else
							Write(*target, repeat.Start[s].second.number);
					}
			}
		}

		void Panel::DataChanged(Spiral::Data::DataSource &source, int field)
		{
			if (field < 0)
			{
				FollowRows(source);
				return;
			}

			if (source.FieldCount() <= field)
				return;

			const PanelProperty *property = FindProperty(source.Field(field).Key);
			if (!property)
				return;

			const bool loading = m_Loading;
			m_Loading = true;
			for (size_t i = 0; i < m_Controls.size(); ++i)
				if (m_Controls[i]->DependsOn(*property))
					m_Controls[i]->Reload();
			m_Loading = loading;
		}

		void Panel::DataSourceDestroyed(Spiral::Data::DataSource &)
		{
		}

		bool Panel::Command(const std::string &name, const std::vector<std::string> &args)
		{
			return !m_Loading && m_Source->Command(name, args);
		}

		void Panel::WriteText(const PanelProperty &property, const std::string &text)
		{
			if (m_Loading || property.IsReadOnly())
				return;

			Spiral::Data::DataSource &source = SourceOf(property);
			source.Set(source.FindField(property.Name()), ControlValue(text));
		}

		double Panel::Read(const PanelProperty &property) const
		{
			ControlValue value;
			Spiral::Data::DataSource &source = SourceOf(property);
			if (!source.Get(source.FindField(property.Name()), value))
				return property.Default();
			return value.type == ControlValue::Boolean ? (value.boolean ? 1 : 0) : value.number;
		}

		std::string Panel::ReadText(const PanelProperty &property) const
		{
			ControlValue value;
			Spiral::Data::DataSource &source = SourceOf(property);
			return source.Get(source.FindField(property.Name()), value) ? value.text : std::string();
		}

		bool Panel::Scope::HasField(const std::string &name) const
		{
			return m_Panel.FindOnRow(m_Rows, name) != NULL;
		}

		double Panel::Scope::Field(const std::string &name) const
		{
			const PanelProperty *property = m_Panel.FindOnRow(m_Rows, name);
			return property ? m_Panel.Read(*property) : 0;
		}

		bool Panel::Scope::HasAttribute(const std::string &control, const std::string &attribute) const
		{
			if (m_Panel.Building())
				return true;

			const PanelControl *source = m_Panel.FindControl(control);
			double value;
			return source && source->GetAttribute(attribute, value);
		}

		double Panel::Scope::Attribute(const std::string &control, const std::string &attribute) const
		{
			const PanelControl *source = m_Panel.FindControl(control);
			double value = 0;
			if (source)
				source->GetAttribute(attribute, value);
			return value;
		}

		bool Panel::HandlerScope::HasField(const std::string &name) const
		{
			return m_Panel.FindOnRow(m_Control.RowSourceName(), name) != NULL;
		}

		bool Panel::HandlerScope::HasControl(const std::string &name) const
		{
			return m_Panel.Building() || m_Panel.FindControl(name) != NULL;
		}

		bool Panel::HandlerScope::HasAttribute(const std::string &control, const std::string &attribute) const
		{
			if (m_Panel.Building())
				return true;

			const PanelControl *source = m_Panel.FindControl(control);
			double value;
			return source && source->GetAttribute(attribute, value);
		}

		bool Panel::HandlerScope::CanSetAttribute(const std::string &control, const std::string &) const
		{
			return m_Panel.Building() || m_Panel.FindControl(control) != NULL;
		}

		bool Panel::HandlerScope::Event(const std::string &name, std::vector<std::string> &arguments) const
		{
			std::vector<PanelControl::Event> events;
			m_Control.DeclareEvents(events);
			for (size_t i = 0; i < events.size(); ++i)
				if (name == events[i].name)
				{
					arguments.clear();
					for (size_t a = 0; events[i].arguments[a]; ++a)
						arguments.push_back(events[i].arguments[a]);
					return true;
				}
			return false;
		}
	}
}
