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
#include "Input.h"
#include "FltkView.h"
#include "FltkTheme.h"
#include "Fl_LED_Button.H"
#include "JSON.h"
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Counter.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Pack.H>
#include <FL/Fl_Scroll.H>
#include <cstdio>
#include <cstring>
#include <vector>

namespace Spiral
{
	namespace Panels
	{
		static int IntAt(const std::vector<unsigned char> &bytes, size_t index)
		{
			int v = 0;
			if ((index + 1) * sizeof(int) <= bytes.size())
				memcpy(&v, &bytes[index * sizeof(int)], sizeof(v));
			return v;
		}

		class ValueTableRow: public Fl_Group
		{
		public:
			ValueTableRow(int index, int columns, int height, Fl_Color beat, Fl_Callback *changed, void *data):
				Fl_Group(0, 0, 250, height, "")
			{
				box(FL_FLAT_BOX);
				if (index % 4 == 0)
					color(beat);

				snprintf(m_Count, sizeof(m_Count), "%d", index);
				Fl_Box *number = new Fl_Box(5, 2, 30, 20, m_Count);
				number->labelsize(10);
				number->labeltype(FL_ENGRAVED_LABEL);
				number->align(FL_ALIGN_TOP_LEFT | FL_ALIGN_INSIDE);

				Lamp = new Fl_LED_Button(15, -3, 20, 20, "");
				Lamp->selection_color(FL_RED);

				for (int c = 0; c < columns; ++c)
				{
					Fl_Counter *counter = new Fl_Counter(30 + c * 25, 2, 25, 12, "");
					counter->labelsize(8);
					counter->textsize(8);
					counter->type(FL_SIMPLE_COUNTER);
					counter->step(1);
					counter->value(0);
					counter->callback(changed, data);
					Counters.push_back(counter);
				}
				end();
			}

			Fl_LED_Button *Lamp;
			std::vector<Fl_Counter *> Counters;

		private:
			char m_Count[16];
		};

		namespace
		{
			class FltkTable: public FltkView, public virtual TableView
			{
			public:
				FltkTable(Fl_Scroll *scroll, Fl_Pack *pack, int columns, int height, ValueTableControl &owner,
						const FltkLook &look):
					FltkView(scroll), m_Scroll(scroll), m_Pack(pack), m_Columns(columns), m_Height(height),
					m_Position(-1), m_Owner(owner), m_Look(look) {}

				void SetValues(const std::vector<unsigned char> &values)
				{
					m_Values = values;
					ShowValues();
				}

				void SetRows(int rows)
				{
					if (rows == (int)m_Rows.size())
						return;

					while ((int)m_Rows.size() > rows)
					{
						ValueTableRow *row = m_Rows.back();
						m_Rows.pop_back();
						m_Pack->remove(row);
						delete row;
					}

					while ((int)m_Rows.size() < rows)
					{
						Fl_Group *current = Fl_Group::current();
						Fl_Group::current(NULL);
						ValueTableRow *row = new ValueTableRow((int)m_Rows.size(), m_Columns, m_Height,
							m_Look.Colour("beat"), CounterChanged, this);
						Fl_Group::current(current);
						row->Lamp->value((int)m_Rows.size() == m_Position);
						m_Pack->add(row);
						m_Rows.push_back(row);
					}

					ShowValues();
					m_Pack->redraw();
					m_Scroll->redraw();
				}

				void SetPosition(int position)
				{
					if (position == m_Position)
						return;

					m_Position = position;

					for (size_t r = 0; r < m_Rows.size(); ++r)
						m_Rows[r]->Lamp->value((int)r == position);
				}

			private:
				static void CounterChanged(Fl_Widget *widget, void *data)
				{
					static_cast<FltkTable *>(data)->Changed(static_cast<Fl_Counter *>(widget));
				}

				void Changed(Fl_Counter *counter)
				{
					for (size_t r = 0; r < m_Rows.size(); ++r)
					{
						for (size_t c = 0; c < m_Rows[r]->Counters.size(); ++c)
						{
							if (m_Rows[r]->Counters[c] != counter)
								continue;

							const int value = m_Owner.Clamp((int)r, (int)counter->value());
							if (counter->value() != value)
								counter->value(value);

							const size_t i = r * m_Columns + c;
							if ((i + 1) * sizeof(int) <= m_Values.size())
								memcpy(&m_Values[i * sizeof(int)], &value, sizeof(value));

							m_Owner.Act((int)r, (int)c, value);
							return;
						}
					}
				}

				void ShowValues()
				{
					for (size_t r = 0; r < m_Rows.size(); ++r)
					{
						for (size_t c = 0; c < m_Rows[r]->Counters.size(); ++c)
						{
							const int value = IntAt(m_Values, r * m_Columns + c);

							if (m_Rows[r]->Counters[c]->value() != value)
								m_Rows[r]->Counters[c]->value(value);
						}
					}
				}

				Fl_Scroll *m_Scroll;
				Fl_Pack *m_Pack;
				int m_Columns, m_Height, m_Position;
				std::vector<ValueTableRow *> m_Rows;
				std::vector<unsigned char> m_Values;
				ValueTableControl &m_Owner;
				FltkLook m_Look;
			};

			ControlView *MakeValueTable(PanelControl &control, const Spumoni::JSON &node)
			{
				Fl_Scroll *scroll = new Fl_Scroll(control.X(), control.Y(), control.W(), control.H(), "");
				scroll->type(Fl_Scroll::VERTICAL_ALWAYS);
				scroll->box(FL_NO_BOX);

				Fl_Pack *pack = new Fl_Pack(control.X() - 10, control.Y(), control.W() + 10, control.H(), "");
				pack->box(FL_NO_BOX);
				pack->end();
				scroll->end();

				FltkTable *table = new FltkTable(scroll, pack, (int)PanelControl::NumberOf(node.Get("columns"), 8),
					(int)PanelControl::NumberOf(node.Get("row_height"), 14), static_cast<ValueTableControl &>(control),
					FltkTheme::For(control, "ValueTable", node));
				table->SetRows((int)PanelControl::NumberOf(node.Get("rows"), 0));

				return table;
			}

			ViewRegistry::Entry s_ValueTable("ValueTable", &MakeValueTable);
		}
	}
}
