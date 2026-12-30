// SPDX-License-Identifier: GPL-2.0-or-later
#include "Patch.h"
#include "FltkView.h"
#include "FltkTheme.h"
#include "JSON.h"
#include "PianoKeyboard.h"
#include "VolumeSlider.h"
#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Spiral
{
	namespace Panels
	{
		namespace
		{
			class RollBar: public Fl_Scrollbar
			{
			public:
				RollBar(PianoRollControl &control) : Fl_Scrollbar(0, 0, 1, 1), m_Control(control)
				{
					slider(FL_PLASTIC_UP_BOX);
					color(FL_BACKGROUND_COLOR);
				}

				int handle(int event)
				{
					if (event == FL_PUSH)
						m_Control.HoldView(true);
					else if (event == FL_RELEASE)
						m_Control.HoldView(false);

					return Fl_Scrollbar::handle(event);
				}

			private:
				PianoRollControl &m_Control;
			};

			class PianoRollWidget: public Fl_Group
			{
			public:
				enum
				{
					Bar = 16
				};

				PianoRollWidget(int x, int y, int w, int h, PianoRollControl &control, const FltkLook &look,
						const FltkLook &keys):
					Fl_Group(x, y, w, h),
					m_Control(control),
					m_Look(look),
					m_KeyLook(keys),
					m_Slider(NULL),
					m_Target(-1)
				{
					look.Apply(this);
					m_Time = new RollBar(control);
					m_Time->type(FL_HORIZONTAL);
					m_Time->callback(&TimeMoved, this);
					m_Keys = new RollBar(control);
					m_Keys->callback(&KeysMoved, this);
					end();
					PlaceBars();
				}

				~PianoRollWidget()
				{
					delete m_Slider;
				}

				int RollW() const
				{
					return w() - Bar;
				}

				int RollH() const
				{
					return h() - Bar;
				}

				void resize(int nx, int ny, int nw, int nh)
				{
					if (nx != x() || ny != y() || nw != w() || nh != h())
						CloseSlider();
					Fl_Widget::resize(nx, ny, nw, nh);
					PlaceBars();
				}

				void draw()
				{
					NoteGrid &grid = m_Control.Grid();
					if (m_Slider && (!grid.Editable || grid.Selected != m_Target || !grid.Selection()))
						CloseSlider();
					const int left = x() + (int)grid.Gutter;
					const int top = y() + (int)grid.Header;
					const double rowHeight = grid.RowHeight();
					SyncBars(grid);
					PlaceBars();

					if (parent() && parent()->damage() == FL_DAMAGE_CHILD)
					{
						fl_color(parent()->color());
						fl_rectf(x(), y(), w(), (int)grid.Header);
					}

					draw_child(*m_Time);
					draw_child(*m_Keys);
					fl_push_clip(x(), top, (int)grid.Gutter, RollH() - (int)grid.Header);
					DrawKeys(grid);
					fl_pop_clip();
					fl_push_clip(x(), y(), RollW(), RollH());

					for (int row = grid.LowRow + grid.Rows - 1; row >= grid.LowRow; --row)
					{
						const int ry = y() + (int)grid.RowY(row);
						fl_color(m_Look.Colour(NoteGrid::IsAccidental(row) ? "accidental" : "natural"));
						fl_rectf(left, ry, RollW() - (int)grid.Gutter, (int)rowHeight + 1);
						fl_color(m_Look.Colour(m_Control.FullGrid() ? "full_grid_line" : "row_line"));
						fl_line(left, ry, x() + RollW(), ry);
					}

					const std::vector<double> lines = grid.GridLines(256, m_Control.LineStep());

					for (size_t i = 0; i < lines.size(); ++i)
					{
						const int lx = x() + (int)grid.X(lines[i]);
						fl_color(m_Look.Colour(m_Control.FullGrid() ? "full_grid_line" : "grid_line"));
						fl_line(lx, top, lx, y() + RollH());
					}

					fl_color(m_Look.Colour("octave_line"));

					for (int row = grid.LowRow + grid.Rows - 1; row >= grid.LowRow; --row)
					{
						const int under = y() + (int)(grid.RowY(row) + rowHeight);

						if (row % 12 == 0)
							fl_line(left, under, x() + RollW(), under);
					}

					char range[192];
					const GridNote *note = grid.Selection();

					const int activity = m_Control.RecordActivity();
					const char *status = activity == 1 ? "AUTO REC" : activity == 2 ? "ARMED" :
						activity == 3 ? "OVERWRITE" : activity == 4 ? "REC PAUSED" : NULL;

					if (m_Control.Ruler())
					{
						fl_color(m_Look.Colour("text"));
						fl_font(m_Look.Font("text_font"), m_Look.Size("header_text_size"));
						std::snprintf(range, sizeof(range), "%.3f s", std::max(0.0, grid.Playhead));
						fl_draw(range, x() + 2, y(), (int)grid.Gutter - 2, (int)grid.Header, FL_ALIGN_LEFT | FL_ALIGN_CLIP);
						fl_push_clip(left, y(), RollW() - (int)grid.Gutter, (int)grid.Header);
						const double tick = m_Control.Tick();

						for (double at = tick > 0 ? std::floor(grid.First / tick) * tick : grid.First + grid.Span + 1;
							at <= grid.First + grid.Span; at += tick)
						{
							const int lx = x() + (int)grid.X(at);
							std::snprintf(range, sizeof(range), "%.3g s", at);
							fl_draw(range, lx + 3, y() + 14);
							fl_yxline(lx, y() + 14, y() + (int)grid.Header);
						}

						fl_pop_clip();

						if (status)
						{
							const int width = int(fl_width(status)) + 8;
							fl_color(parent() ? parent()->color() : color());
							fl_rectf(x() + RollW() - width, y(), width, 13);
							fl_color(m_Look.Colour("record"));
							fl_draw(status, x() + RollW() - width, y(), width - 2, 13, FL_ALIGN_RIGHT | FL_ALIGN_CLIP);
						}
					}
					else if (note)
						std::snprintf(range, sizeof(range),
							"%.3f - %.3f s | %s (key %d) | %.3f - %.3f s | velocity %.2f%s",
							grid.First, grid.First + grid.Span, NoteGrid::NoteName(note->Row).c_str(), note->Row,
							note->Start, note->End, note->Velocity, note->Closed ? "" : " | missing release");
					else
						std::snprintf(range, sizeof(range), "%.3f - %.3f s", grid.First, grid.First + grid.Span);
					if (!m_Control.Ruler())
					{
						fl_color(m_Look.Colour("text"));
						fl_font(m_Look.Font("text_font"), m_Look.Size("header_text_size"));
						const int textHeight = (int)grid.Header - 5;
						char position[40];
						std::snprintf(position, sizeof(position), "%.3f s", std::max(0., grid.Playhead));
						fl_draw(position, x(), y(), (int)grid.Gutter, textHeight, FL_ALIGN_CENTER);
						const int available = RollW() - (int)grid.Gutter - 4;
						const int badge = status ? std::min(available, int(fl_width(status)) + 8) : 0;

						if (available > badge)
							fl_draw(range, left + 2, y(), available - badge, textHeight, FL_ALIGN_LEFT | FL_ALIGN_CLIP);
						if (badge > 0)
						{
							fl_color(m_Look.Colour("record"));
							fl_draw(status, left + 2 + available - badge, y(), badge, textHeight,
								FL_ALIGN_RIGHT | FL_ALIGN_CLIP);
						}
					}

					fl_pop_clip();
					fl_push_clip(left, top, RollW() - (int)grid.Gutter, RollH() - (int)grid.Header);

					for (size_t i = 0; i < grid.Notes.size(); ++i)
					{
						const GridNote &note = grid.Notes[i];

						if (grid.Dragging() && grid.Mode() != NoteGrid::Create && note.Id == grid.Original().Id)
							continue;

						DrawNote(grid, note, note.Id == grid.Selected);
					}

					if (grid.Dragging())
						DrawNote(grid, grid.Draft(), true);

					const double end = m_Control.End();

					if (end >= grid.First && end <= grid.First + grid.Span)
					{
						fl_color(m_Look.Colour("end_line"));
						fl_yxline(x() + (int)grid.X(end), top, y() + RollH());
					}

					const int rgb = m_Control.PlayheadColor();
					const Fl_Color ink = rgb < 0 ? m_Look.Colour("text") : fl_rgb_color(rgb >> 16, rgb >> 8, rgb);
					const bool marked = m_Control.CursorShown() && grid.ShowPlayhead && grid.Playhead >= grid.First
										&& grid.Playhead <= grid.First + grid.Span;
					const int px = x() + (int)grid.X(grid.Playhead);

					if (marked)
					{
						fl_color(ink);
						fl_line(px, top + 1, px, y() + RollH());
					}

					fl_pop_clip();

					if (marked && (m_Control.Marks() || m_Control.Ruler()))
					{
						fl_push_clip(x(), y(), w(), (int)grid.Header);
						fl_color(ink);

						if (m_Control.Ruler())
							fl_polygon(px - 4, top - 8, px + 4, top - 8, px, top);
						else
							fl_polygon(px - 4, top - 5, px + 4, top - 5, px, top - 1);
						fl_pop_clip();
					}

					if (m_Slider)
						draw_child(*m_Slider);
				}

				int handle(int event)
				{
					const double lx = Fl::event_x() - x();
					const double ly = Fl::event_y() - y();

					switch (event)
					{
						case FL_PUSH:
							if (m_Slider && Fl::event_inside(m_Slider) && Fl::event_button() == FL_LEFT_MOUSE)
								return Fl_Group::handle(event);

							CloseSlider();
							if (lx >= RollW() || ly >= RollH())
								return Fl_Group::handle(event);

							if (Fl::event_button() == FL_RIGHT_MOUSE)
							{
								NoteGrid &grid = m_Control.Grid();
								const int hit = grid.Editable ? grid.HitNote(lx, ly) : -1;

								if (hit >= 0)
								{
									static const Fl_Menu_Item menu[] = {{"delete", 0, 0, 0, 0, FL_NORMAL_LABEL, FL_HELVETICA, 8, FL_BLACK},
										{0}};
									static const Fl_Menu_Item levels[] = {{"delete", 0, 0, 0, 0, FL_NORMAL_LABEL, FL_HELVETICA, 8, FL_BLACK},
										{"velocity", 0, 0, 0, 0, FL_NORMAL_LABEL, FL_HELVETICA, 8, FL_BLACK}, {0}};
									const Fl_Menu_Item *items = m_Control.EditVelocity() ? levels : menu;
									grid.Selected = grid.Notes[hit].Id;
									redraw();

									const Fl_Menu_Item *picked = items->popup(Fl::event_x(), Fl::event_y());

									if (picked == items)
										m_Control.RemoveSelected();
									else if (picked)
										OpenSlider(lx, ly);
								}

								return 1;
							}

							if (Fl::event_button() != FL_LEFT_MOUSE)
								return 1;

							take_focus();
							m_Control.Press(lx, ly);

							return 1;
						case FL_DRAG:
							m_Control.Drag(lx, ly);

							return 1;
						case FL_RELEASE:
							if (Fl::event_button() == FL_LEFT_MOUSE)
								m_Control.Release(lx, ly);

							return 1;
						case FL_KEYDOWN:
							if (Fl::event_key() == FL_Escape)
							{
								CloseSlider();
								m_Control.Cancel();

								return 1;
							}

							if (Fl::event_key() == FL_Delete || Fl::event_key() == FL_BackSpace)
							{
								m_Control.RemoveSelected();

								return 1;
							}

							return 0;
						case FL_MOUSEWHEEL:
							CloseSlider();
							if (Fl::event_state(FL_SHIFT))
								m_Control.Scroll(0, Fl::event_dy() / 8.0);
							else
								m_Control.Scroll(-Fl::event_dy(), 0);

							return 1;
						case FL_FOCUS:
						case FL_UNFOCUS:
						case FL_ENTER:
						case FL_LEAVE:
							return 1;
					}

					return Fl_Group::handle(event);
				}

			private:
				static void SliderMoved(Fl_Widget *slider, void *data)
				{
					PianoRollWidget *self = static_cast<PianoRollWidget *>(data);
					if (self->m_Slider == slider && self->m_Control.Grid().Selected == self->m_Target)
						self->m_Control.SetSelectedVelocity(static_cast<VolumeSlider *>(slider)->Level());
				}

				void OpenSlider(double lx, double ly)
				{
					NoteGrid &grid = m_Control.Grid();
					const int hit = grid.HitNote(lx, ly);
					const int previous = m_Target;
					CloseSlider();
					if (hit < 0 || !grid.Editable || grid.Dragging())
						return;

					const GridNote &note = grid.Notes[hit];
					if (!note.Closed || previous == note.Id)
						return;

					take_focus();
					grid.Selected = m_Target = note.Id;
					const int width = 12, height = 96;
					const int left = std::max((int)grid.Gutter, std::min(RollW() - width, (int)lx - width / 2));
					const int top = (int)grid.RowY(note.Row);
					const int below = top + (int)grid.RowHeight();
					Fl_Group::current(NULL);
					m_Slider = new VolumeSlider(x() + left, y() + (below + height <= RollH() ? below : top - height),
						width, height, &m_Slider, m_Look.Colour("note_loud"), note.Velocity, 100);
					m_Slider->callback(SliderMoved, this);
					add(m_Slider);
					redraw();
				}

				void CloseSlider()
				{
					if (!m_Slider)
						return;

					m_Slider->hide();
					remove(m_Slider);
					Fl::delete_widget(m_Slider);
					m_Slider = NULL;
					m_Target = -1;
					redraw();
				}

				static void TimeMoved(Fl_Widget *bar, void *data)
				{
					PianoRollWidget *self = static_cast<PianoRollWidget *>(data);
					self->m_Control.ShowFrom(self->m_Control.Grid().LowRow,
						static_cast<Fl_Scrollbar *>(bar)->value() / 1000.0);
				}

				static void KeysMoved(Fl_Widget *bar, void *data)
				{
					PianoRollWidget *self = static_cast<PianoRollWidget *>(data);
					NoteGrid &grid = self->m_Control.Grid();
					self->m_Control.ShowFrom(grid.TotalRows - grid.Rows - static_cast<Fl_Scrollbar *>(bar)->value(), grid.First);
				}

				void PlaceBars()
				{
					const NoteGrid &grid = m_Control.Grid();
					const int gutter = (int)grid.Gutter, header = (int)grid.Header;
					m_Time->resize(x() + gutter, y() + RollH(), std::max(1, RollW() - gutter), Bar);
					m_Keys->resize(x() + RollW(), y() + header, Bar, std::max(1, RollH() - header));
				}

				void SyncBars(const NoteGrid &grid)
				{
					if (Fl::pushed() != m_Time)
					{
						m_Time->value((int)(grid.First * 1000), (int)(grid.Span * 1000), 0,
							(int)((m_Control.TimeEnd() + (m_Control.FixedExtent() ? 0 : grid.Span)) * 1000));
						m_Time->linesize(std::max(1, (int)(grid.Span * 1000 / 16)));
					}

					if (Fl::pushed() != m_Keys)
						m_Keys->value(grid.TotalRows - grid.Rows - grid.LowRow, grid.Rows, 0, grid.TotalRows);
				}

				void DrawKeys(const NoteGrid &grid) const
				{
					const int gutter = int(grid.Gutter);
					const int blackWidth = PianoKeyboard::BlackLength(gutter);
					const int first = std::max(0, grid.LowRow - 1);
					const int last = std::min(grid.TotalRows, grid.LowRow + grid.Rows + 1);
					const Fl_Boxtype box = m_KeyLook.Box("key_box");
					fl_font(FL_HELVETICA, m_KeyLook.Size("key_label_size"));

					for (int pass = 0; pass < 2; ++pass)
						for (int note = first; note < last; ++note)
						{
							const bool black = NoteGrid::IsAccidental(note);
							if (black != (pass == 1))
								continue;

							double from, to;
							grid.KeySpan(note, from, to);
							const int width = black ? blackWidth : gutter;
							const int left = x() + gutter - width;
							const int top = y() + int(from);
							const int bottom = y() + int(to);
							const bool down = grid.KeyDown(note);
							const int face = down || black ? top : top + 1;
							const Fl_Color fill = m_KeyLook.Colour(down ? "pressed" : black ? "black" : "white");

							fl_draw_box(down ? fl_down(box) : box, left, face, width, bottom - face + 1, fill);
							fl_color(m_Look.Colour(down ? "row_line" : "octave_line"));
							if (down || black)
								fl_xyline(left, top, left + width - 1);
							if (down)
								fl_xyline(left, bottom, left + width - 1);
							if (note % 12 == 0)
							{
								fl_color(m_Look.Colour("text"));
								fl_draw(NoteGrid::NoteName(note).c_str(), left + Fl::box_dx(box) + 3,
									face, width - 6, bottom - face + 1, FL_ALIGN_LEFT);
							}
						}
				}

				void DrawNote(const NoteGrid &grid, const GridNote &note, bool marked)
				{
					if (!grid.Visible(note))
						return;

					const int nx = x() + (int)grid.X(note.Start);
					const int ny = y() + (int)grid.RowY(note.Row);
					const int width = std::max(5, (int)(grid.X(note.End) - grid.X(note.Start)));
					const int height = std::max(2, (int)grid.RowHeight());
					fl_color(fl_color_average(m_Look.Colour("note_loud"), m_Look.Colour("note_quiet"), note.Velocity));
					fl_rectf(nx + 1, ny + 1, width - 1, height - 1);
					fl_color(m_Look.Colour(marked ? "note_selected" : "note_edge"));
					fl_rect(nx, ny, width + 1, height + 1);
					if (marked && width > 2 && height > 2)
						fl_rect(nx + 1, ny + 1, width - 1, height - 1);
				}

				PianoRollControl &m_Control;
				FltkLook m_Look;
				FltkLook m_KeyLook;
				Fl_Scrollbar *m_Time, *m_Keys;
				Fl_Slider *m_Slider;
				int m_Target;
			};

			class FltkRoll: public FltkView, public virtual RollView
			{
			public:
				explicit FltkRoll(PianoRollWidget *widget): FltkView(widget), m_Widget(widget) {}

				void Redraw()
				{
					m_Widget->redraw();
				}

				void Size(double &w, double &h) const
				{
					w = m_Widget->RollW();
					h = m_Widget->RollH();
				}

			private:
				PianoRollWidget *m_Widget;
			};

			ControlView *MakePianoRoll(PanelControl &control, const Spumoni::JSON &node)
			{
				return new FltkRoll(new PianoRollWidget(control.X(), control.Y(), control.W(), control.H(),
					static_cast<PianoRollControl &>(control), FltkTheme::For(control, "PianoRoll", node),
					FltkTheme::For(control, "PianoKeys", node)));
			}

			ViewRegistry::Entry s_PianoRoll("PianoRoll", &MakePianoRoll);
		}
	}
}
