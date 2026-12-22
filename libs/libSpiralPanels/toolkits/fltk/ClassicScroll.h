// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_CLASSIC_SCROLL_H
#define SPIRAL_PANELS_CLASSIC_SCROLL_H
#include <FL/Fl.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Pixmap.H>
#include <algorithm>
#include "Patch/ClassicScroll.xpm"

namespace Spiral
{
	namespace Panels
	{
		class ClassicScroll: public Fl_Scroll
		{
		public:
			ClassicScroll(int x, int y, int w, int h): Fl_Scroll(x, y, w, h), m_Pressed(None)
			{
				type(VERTICAL_ALWAYS);
				scrollbar_size(Width);
				scrollbar.linesize(16);
				scrollbar.box(FL_FLAT_BOX);
			}

			int handle(int event)
			{
				if (m_Pressed != None && (event == FL_DRAG || event == FL_RELEASE))
				{
					const int handled = scrollbar.handle(event);
					if (event == FL_RELEASE)
						m_Pressed = None;
					redraw();

					return handled;
				}

				if (event == FL_PUSH && Fl::event_inside(&scrollbar) && scrollbar.maximum() > 0)
				{
					int start, length;
					Thumb(start, length);
					const int pos = Fl::event_y() - scrollbar.y();
					m_Pressed = pos < Width ? Up : pos >= scrollbar.h() - Width ? Down :
						pos >= start && pos < start + length ? Knob : Page;
					if (scrollbar.handle(event))
					{
						Fl::pushed(this);
						redraw();
						return 1;
					}

					m_Pressed = None;
				}

				return Fl_Scroll::handle(event);
			}

		protected:
			void draw()
			{
				if (damage() & FL_DAMAGE_SCROLL)
					damage(FL_DAMAGE_ALL);
				Fl_Scroll::draw();
				if (scrollbar.h() < 2 * Width + 2)
					return;

				const int x = scrollbar.x(), y = scrollbar.y(), h = scrollbar.h();
				const Part pressed = m_Pressed;
				static Fl_Pixmap skin(classicScroll);
				skin.draw(x, y, Width, Width, 0, pressed == Up ? 2 * Width : 0);
				skin.draw(x, y + h - Width, Width, Width, 0, pressed == Down ? 3 * Width : Width);
				for (int row = Width; row < h - Width; row += 16)
					skin.draw(x, y + row, Width, std::min(16, h - Width - row), 0, Trough);

				int start, length;
				Thumb(start, length);
				if (length <= 0)
					return;

				if (length <= 8)
				{
					skin.draw(x, y + start, Width, length, 0, pressed == Knob ? SmallThumb + 8 : SmallThumb);
					return;
				}

				const int shape = length >= 23 ? TallThumb : length >= 18 ? MediumThumb : ShortThumb;
				const int source = shape + (pressed == Knob ? 24 : 0);
				const int cap = std::min(8, length / 2);
				skin.draw(x, y + start, Width, cap, 0, source);
				for (int row = cap; row < length - cap; row += 8)
					skin.draw(x, y + start + row, Width, std::min(8, length - cap - row), 0, source + 8);
				skin.draw(x, y + start + length - cap, Width, cap, 0, source + 24 - cap);
			}

		private:
			enum { Width = 14, Trough = 4 * Width, ShortThumb = Trough + 16,
				TallThumb = ShortThumb + 48, MediumThumb = TallThumb + 48, SmallThumb = MediumThumb + 48 };
			enum Part { None, Up, Down, Knob, Page };
			Part m_Pressed;

			void Thumb(int &start, int &length) const
			{
				const int page = scrollbar.h(), track = page - 2 * Width - 2;
				const double range = scrollbar.maximum();
				const double size =
					range > 0 ? std::min<double>(track, std::max(8.0, track * page / (range + page))) : track;
				const double offset = Width + 1 + (range > 0 ? (track - size) * scrollbar.value() / range : 0);
				start = int(offset);
				length = int(offset + size) - start;
			}
		};
	}
}
#endif
