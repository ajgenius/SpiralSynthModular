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
#include "JSON.h"
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include "IntegerSpinner.h"
#include "ClassicScroll.h"
#include <FL/Fl_Scroll.H>
#include <climits>
#include <algorithm>
#include <FL/fl_draw.H>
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

		class RowLamp: public Fl_Box
		{
		public:
			RowLamp(int x, int y): Fl_Box(x, y, 9, 9), m_Lit(false) {}

			void SetLit(bool lit, Fl_Color onColor)
			{
				m_Lit = lit;
				color(lit ? onColor : fl_rgb_color(45, 45, 45));
				redraw();
			}

			void draw()
			{
				fl_color(FL_BLACK);
				fl_pie(x() + 1, y() + 1, 8, 8, 0, 360);
				fl_color(color());
				if (!m_Lit)
					fl_pie(x() + 2, y() + 3, 5, 5, 0, 360);
				else
				{
					fl_pie(x() + 2, y() + 2, 6, 6, 0, 360);
					fl_color(fl_color_average(fl_rgb_color(255, 217, 179), color(), .45f));
					fl_pie(x() + 2, y() + 2, 3, 3, 0, 360);
				}
			}
		private:
			bool m_Lit;
		};

		class ValueTableView: public ClassicScroll
		{
		public:
			ValueTableView(int x, int y, int w, int h, int columns, int rowHeight, ValueTableControl &owner,
					const FltkLook &look):
				ClassicScroll(x, y, w, h), Columns(std::max(1, columns)), RowHeight(std::max(4, rowHeight)),
				Pos(-1), m_Owner(owner), m_Look(look)
			{
				box(FL_FLAT_BOX);
				color(look.Colour("face"));
				end();
			}

			void SetRows(int count)
			{
				if (count == (int)Rows.size())
					return;

				Fl_Group *previous = Fl_Group::current();
				while ((int)Rows.size() > count)
				{
					delete Rows.back();
					Rows.pop_back();
				}

				while ((int)Rows.size() < count)
				{
					const int r = (int)Rows.size();
					const int width = w() - scrollbar_size();
					const int ry = y() - yposition() + r * RowHeight;
					begin();
					Fl_Group *row = new Fl_Group(x(), ry, width, RowHeight);
					row->box(FL_FLAT_BOX);
					row->color(m_Look.Colour(r % 4 == 0 ? "beat" : "face"));
					char number[16];
					snprintf(number, sizeof(number), "%d", r);
					Fl_Box *label = new Fl_Box(x(), ry, 17, RowHeight);
					label->copy_label(number);
					label->labelsize(m_Look.Size("text_size"));
					label->labelfont(m_Look.Font("text_font"));
					label->labelcolor(m_Look.Colour("text"));
					RowLamp *lamp = new RowLamp(x() + 17, ry + (RowHeight - 9) / 2);
					lamp->SetLit(r == Pos, m_Look.Colour("position"));

					for (int c = 0; c < Columns; ++c)
					{
						int left = x() + 28 + (width - 28) * c / Columns;
						int right = x() + 28 + (width - 28) * (c + 1) / Columns;
						IntegerSpinner *cell = new IntegerSpinner(left, ry + 1, right - left, RowHeight - 2, 8);
						cell->Minimum = m_Owner.Clamp(r, INT_MIN);
						cell->Maximum = m_Owner.Clamp(r, INT_MAX);
						cell->SetValue(IntAt(Values, (size_t)r * Columns + c));
						cell->callback(Changed, this);
					}

					row->end();
					Rows.push_back(row);
				}

				Fl_Group::current(previous);
				scroll_to(0, std::min(yposition(), std::max(0, count * RowHeight - h())));
				redraw();
			}

			void SetValues(const std::vector<unsigned char> &values)
			{
				if (values == Values)
					return;

				Values = values;
				for (size_t r = 0; r < Rows.size(); ++r)
					for (int c = 0; c < Columns; ++c)
						static_cast<IntegerSpinner *>(Rows[r]->child(c + 2))->SetValue(IntAt(Values, r * Columns + c));
			}

			void SetPosition(int pos)
			{
				if (Pos == pos)
					return;

				int old = Pos;
				Pos = pos;
				UpdateLamp(old);
				UpdateLamp(pos);
			}

		private:
			int Columns, RowHeight, Pos;
			std::vector<Fl_Group *> Rows;
			std::vector<unsigned char> Values;
			ValueTableControl &m_Owner;
			FltkLook m_Look;

			void UpdateLamp(int row)
			{
				if (row >= 0 && row < (int)Rows.size())
					static_cast<RowLamp *>(Rows[row]->child(1))->SetLit(row == Pos, m_Look.Colour("position"));
			}

			static void Changed(Fl_Widget *widget, void *data)
			{
				ValueTableView *self = static_cast<ValueTableView *>(data);
				Fl_Group *row = widget->parent();
				int r = (int)(std::find(self->Rows.begin(), self->Rows.end(), row) - self->Rows.begin());
				int c = row->find(widget) - 2;
				int value = static_cast<IntegerSpinner *>(widget)->Value();
				size_t index = (size_t)r * self->Columns + c;

				if ((index + 1) * sizeof(int) <= self->Values.size())
					memcpy(&self->Values[index * sizeof(int)], &value, sizeof(value));
				self->m_Owner.Act(r, c, value);
			}
		};

		namespace
		{
			class FltkTable: public FltkView, public virtual TableView
			{
			public:
				explicit FltkTable(ValueTableView *view): FltkView(view), m_View(view) {}

				void SetValues(const std::vector<unsigned char> &values)
				{
					m_View->SetValues(values);
				}

				void SetRows(int rows)
				{
					m_View->SetRows(rows);
				}

				void SetPosition(int position)
				{
					m_View->SetPosition(position);
				}

			private:
				ValueTableView *m_View;
			};

			ControlView *MakeValueTable(PanelControl &control, const Spumoni::JSON &node)
			{
				ValueTableView *view = new ValueTableView(control.X(), control.Y(), control.W(), control.H(),
					(int)PanelControl::NumberOf(node.Get("columns"), 8),
					(int)PanelControl::NumberOf(node.Get("row_height"), 14),
					static_cast<ValueTableControl &>(control), FltkTheme::For(control, "ValueTable", node));
				view->SetRows((int)PanelControl::NumberOf(node.Get("rows"), 0));

				return new FltkTable(view);
			}

			ViewRegistry::Entry s_ValueTable("ValueTable", &MakeValueTable);
		}
	}
}
