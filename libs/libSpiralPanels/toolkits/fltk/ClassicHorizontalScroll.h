// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_CLASSIC_HORIZONTAL_SCROLL_H
#define SPIRAL_PANELS_CLASSIC_HORIZONTAL_SCROLL_H

#include "Fl_VirtualScrollArea.H"
#include "Patch/ClassicHorizontalScroll.xpm"
#include <FL/Fl.H>
#include <FL/Fl_Pixmap.H>
#include <algorithm>

namespace Spiral
{
	namespace Panels
	{
		class ClassicHorizontalScroll: public Fl_VirtualScrollArea
		{
		public:
			ClassicHorizontalScroll(int x, int y, int w, int h):
				Fl_VirtualScrollArea(x, y, w, h), m_Part(None), m_Offset(0)
			{
				scrollbar_size(Thickness);
			}

			~ClassicHorizontalScroll()
			{
				Fl::remove_timeout(Repeat, this);
			}

			int handle(int event)
			{
				const int x = Fl::event_x() - hscrollbar.x();
				if (event == FL_PUSH && Fl::event_button() == 1 && hscrollbar.visible() &&
				    hscrollbar.w() > 2 * Thickness + 2 && Fl::event_inside(&hscrollbar))
				{
					const Thumb thumb(*this);
					if (thumb.range <= 0 || thumb.travel <= 0)
						return 0;

					m_Part = x < Thickness ? Left : x >= hscrollbar.w() - Thickness ? Right :
						x < thumb.start ? PageLeft : x >= thumb.start + thumb.length ? PageRight : Knob;
					m_Offset = x - thumb.start;
					Fl::pushed(this);
					if (m_Part != Knob)
					{
						Advance();
						Fl::add_timeout(.4, Repeat, this);
					}
					redraw();
					return 1;
				}

				if (event == FL_DRAG && m_Part != None)
				{
					const Thumb thumb(*this);
					if (m_Part == Knob && thumb.travel > 0)
						SetView(int((x - m_Offset - Thickness - 1) * thumb.range / thumb.travel + .5), 0);
					return 1;
				}

				if (m_Part != None && (event == FL_RELEASE || event == FL_HIDE || event == FL_DEACTIVATE))
				{
					Fl::remove_timeout(Repeat, this);
					m_Part = None;
					redraw();
					if (event == FL_RELEASE)
						return 1;
				}

				if (event == FL_MOUSEWHEEL)
				{
					const int before = ViewX();
					SetView(before + 16 * (Fl::event_dx() ? Fl::event_dx() : Fl::event_dy()), 0);
					return before != ViewX();
				}

				return Fl_VirtualScrollArea::handle(event);
			}

		protected:
			void draw()
			{
				Fl_VirtualScrollArea::draw();
				if (!hscrollbar.visible() || hscrollbar.w() <= 2 * Thickness + 2)
					return;

				static Fl_Pixmap skin(classicHorizontalScroll);
				const int x = hscrollbar.x(), y = hscrollbar.y(), w = hscrollbar.w();
				skin.draw(x, y, Thickness, Thickness, m_Part == Left ? 2 * Thickness : 0, 0);
				skin.draw(x + w - Thickness, y, Thickness, Thickness, m_Part == Right ? 3 * Thickness : Thickness, 0);
				Tile(skin, x + Thickness, y, w - 2 * Thickness, 4 * Thickness);

				const Thumb thumb(*this);
				const int start = int(thumb.start), length = int(thumb.start + thumb.length) - start;
				const int cap = std::min(4, length / 2);
				const int source = 4 * Thickness + TileWidth + (m_Part == Knob ? TileWidth + 8 : 0);

				if (cap > 0)
				{
					skin.draw(x + start, y, cap, Thickness, source, 0);
					Tile(skin, x + start + cap, y, length - 2 * cap, source + 4);
					skin.draw(x + start + length - cap, y, cap, Thickness, source + TileWidth + 8 - cap, 0);
				}
			}

		private:
			enum { Thickness = 14, TileWidth = 16 };
			enum Part { None, Left, Right, PageLeft, PageRight, Knob };
			Part m_Part;
			double m_Offset;

			struct Thumb
			{
				int range;
				double length, travel, start;
				explicit Thumb(const ClassicHorizontalScroll &area)
				{
					const int page = area.hscrollbar.w();
					const int track = std::max(0, page - 2 * Thickness - 2);
					range = std::max(0, area.ContentWidth() - page);
					length = range
								 ? std::min<double>(track, std::max(8., double(track) * page / (range + page)))
								 : track;
					travel = track - length;
					start = Thickness + 1 + (range ? travel * area.ViewX() / range : 0);
				}
			};

			static void Tile(Fl_Pixmap &skin, int x, int y, int length, int source)
			{
				for (int offset = 0; offset < length; offset += TileWidth)
					skin.draw(x + offset, y, std::min<int>(TileWidth, length - offset), Thickness, source, 0);
			}

			void Advance()
			{
				const int step = m_Part == PageLeft || m_Part == PageRight ? hscrollbar.w() : 16;
				SetView(ViewX() + (m_Part == Left || m_Part == PageLeft ? -step : step), 0);
			}

			static void Repeat(void *data)
			{
				ClassicHorizontalScroll *area = static_cast<ClassicHorizontalScroll *>(data);
				area->Advance();
				Fl::repeat_timeout(.06, Repeat, data);
			}
		};
	}
}
#endif
