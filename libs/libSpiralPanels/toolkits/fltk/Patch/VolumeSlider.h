// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_FLTK_VOLUME_SLIDER_H
#define SPIRAL_FLTK_VOLUME_SLIDER_H

#include <FL/Fl_Slider.H>
#include <algorithm>

namespace Spiral
{
	namespace Panels
	{
		class VolumeSlider: public Fl_Slider
		{
		public:
			VolumeSlider(int x, int y, int w, int h, Fl_Slider **owner, Fl_Color colour, float level, int steps = 255):
				Fl_Slider(x, y, w, h), m_Owner(owner)
			{
				type(FL_VERT_NICE_SLIDER);
				selection_color(colour);
				maximum(steps);
				step(1);
				value(steps - steps * std::max(0.0f, std::min(1.0f, level)));
			}

			~VolumeSlider()
			{
				if (*m_Owner == this)
					*m_Owner = NULL;
			}

			float Level() const
			{
				return 1.0f - (float)(value() / maximum());
			}

		private:
			Fl_Slider **m_Owner;
		};
	}
}
#endif
