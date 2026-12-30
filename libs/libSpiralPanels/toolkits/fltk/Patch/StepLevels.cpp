// SPDX-License-Identifier: GPL-2.0-or-later
#include "Patch.h"
#include "FltkTheme.h"
#include "FltkView.h"
#include "GridDrawing.h"
#include "JSON.h"
#include <FL/Fl.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace Spiral
{
	namespace Panels
	{
		namespace
		{
			class StepLevelsWidget: public Fl_Widget
			{
			public:
				StepLevelsWidget(int x, int y, int w, int h, StepLevelsControl &control, const FltkLook &look):
					Fl_Widget(x, y, w, h),
					m_Control(control),
					m_Look(look),
					m_Hover(-1)
				{
				}

				void draw()
				{
					const LevelGrid &grid = m_Control.Grid();
					DrawPanelFace(*this, x(), y(), w(), h());

					for (int column = 0; column < grid.ShownColumns(); ++column)
					{
						DrawCells(grid, column);
						DrawLevel(grid, column);
					}

					DrawHeader(grid);
					DrawScale(grid);
				}

				int handle(int event)
				{
					const double lx = Fl::event_x() - x();
					const double ly = Fl::event_y() - y();

					switch (event)
					{
						case FL_PUSH:
							if (Fl::event_button() == FL_LEFT_MOUSE)
								m_Control.Press(lx, ly);
							else if (Fl::event_button() == FL_RIGHT_MOUSE)
								m_Control.Clear(lx);

							Hover(lx);

							return 1;
						case FL_DRAG:
							m_Control.Drag(lx, ly);
							Hover(lx);

							return 1;
						case FL_RELEASE:
							if (Fl::event_button() == FL_LEFT_MOUSE)
								m_Control.Release();

							return 1;
						case FL_ENTER:
						case FL_MOVE:
							Hover(lx);

							return 1;
						case FL_LEAVE:
							Hover(-1);

							return 1;
						case FL_MOUSEWHEEL:
							m_Control.Nudge(lx, -Fl::event_dy());

							return 1;
					}

					return Fl_Widget::handle(event);
				}

			private:
				int Left(const LevelGrid &grid, int column) const
				{
					return x() + (int)grid.X(column);
				}

				int Every(const LevelGrid &grid) const
				{
					return grid.X(1) - grid.X(0) < 12 ? 8 : 4;
				}

				void DrawCells(const LevelGrid &grid, int column) const
				{
					const int left = Left(grid, column);
					const int width = Left(grid, column + 1) - left;
					const bool bar = column % Every(grid) == 0;
					const bool playing = column == (int)grid.Playhead;

					for (int row = 0; row < grid.Rows; ++row)
					{
						const int top = y() + (int)grid.RowY(grid.LowRow + row);
						const int bottom = y() + (int)(grid.RowY(grid.LowRow + row) + grid.RowHeight());
						Fl_Color colour = m_Look.Colour(bar ? "bar" : row % 4 < 2 ? "natural" : "accidental");

						if (playing)
							colour = fl_color_average(m_Look.Colour("playing"), colour, 0.6f);

						fl_color(grid.PastEnd(column) ? PastEndColour(colour, m_Look) : colour);
						fl_rectf(left, top, width, bottom - top);
						fl_color(m_Look.Colour("cell_edge"));
						fl_rect(left, top, width + 1, bottom - top + 1);
					}
				}

				void DrawLevel(const LevelGrid &grid, int column) const
				{
					const GridLevel &level = grid.Levels[column];
					const int left = Left(grid, column) + 1;
					const int width = Left(grid, column + 1) - left;
					const int base = y() + (int)(grid.LevelY(column, grid.Base(column)) + 0.5);
					const int end = y() + (int)(grid.LevelY(column, level.Value) + 0.5);
					const bool past = grid.PastEnd(column);
					const Fl_Color bar = m_Look.Colour(level.Locked ? "hover" : "note_loud");
					const Fl_Color cap = m_Look.Colour("note_quiet");

					fl_color(past ? PastEndColour(bar, m_Look) : bar);
					fl_rectf(left, std::min(base, end), width, std::abs(end - base));
					fl_color(past ? PastEndColour(cap, m_Look) : cap);
					fl_rectf(left, end <= base && end + 2 <= y() + h() ? end : end - 2, width, 2);
				}

				void DrawHeader(const LevelGrid &grid) const
				{
					const int header = (int)grid.Header;
					char text[48];
					fl_color(m_Look.Colour("text"));

					if (m_Hover >= 0)
					{
						const GridLevel &level = grid.Levels[m_Hover];
						std::snprintf(text, sizeof(text), "Step %d: %.2f%s", m_Hover + 1, level.Value,
							level.Locked ? " (wired)" : "");
						fl_font(m_Look.Font("text_font"), std::max(1, header - 1));
						fl_draw(text, Left(grid, 0), y(), w() - (int)grid.Gutter, header - 1, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
						return;
					}

					fl_font(m_Look.Font("text_font"), m_Look.Size("text_size"));

					for (int column = 0; column < grid.ShownColumns(); column += Every(grid))
					{
						std::snprintf(text, sizeof(text), "%d", column + 1);
						fl_draw(text, Left(grid, column), y(), 30, header - 1, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
					}
				}

				void DrawScale(const LevelGrid &grid) const
				{
					const GridLevel &level = grid.Levels[0];
					const double middle = (level.Low + level.High) / 2;
					fl_font(m_Look.Font("text_font"), m_Look.Size("text_size"));
					fl_color(m_Look.Colour("text"));

					DrawMark(grid, level.High, 0);
					DrawMark(grid, middle, 0.5);
					DrawMark(grid, level.Low, 1);
				}

				void DrawMark(const LevelGrid &grid, double value, double part) const
				{
					const int height = m_Look.Size("text_size");
					const int room = (int)grid.Gutter - 2;
					const int top = y() + (int)(grid.Header + part * (grid.Height - grid.Header - height));
					char text[24];
					std::snprintf(text, sizeof(text), "%.3g", value);

					std::string mark = text;
					const size_t zero = mark.find("0.");

					if (fl_width(mark.c_str()) > room && zero != std::string::npos)
						mark.erase(zero, 1);

					if (fl_width(mark.c_str()) <= room)
						fl_draw(mark.c_str(), x(), top, room, height, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
				}

				void Hover(double lx)
				{
					const int column = lx < w() ? m_Control.Grid().ColumnAt(lx) : -1;

					if (column == m_Hover)
						return;

					m_Hover = column;
					redraw();
				}

				StepLevelsControl &m_Control;
				FltkLook m_Look;
				int m_Hover;
			};

			class FltkStepLevels: public FltkView, public virtual RollView
			{
			public:
				explicit FltkStepLevels(StepLevelsWidget *widget): FltkView(widget), m_Widget(widget) {}

				void Redraw()
				{
					m_Widget->redraw();
				}

				void Size(double &w, double &h) const
				{
					w = m_Widget->w();
					h = m_Widget->h();
				}

			private:
				StepLevelsWidget *m_Widget;
			};

			ControlView *MakeStepLevels(PanelControl &control, const Spumoni::JSON &node)
			{
				return new FltkStepLevels(new StepLevelsWidget(control.X(), control.Y(), control.W(), control.H(),
					static_cast<StepLevelsControl &>(control), FltkTheme::For(control, "MatrixGrid", node, "classic")));
			}

			ViewRegistry::Entry s_StepLevels("StepLevels", &MakeStepLevels);
		}
	}
}
