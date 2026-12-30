// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_FLTK_GRID_DRAWING_H
#define SPIRAL_PANELS_FLTK_GRID_DRAWING_H

#include "FltkTheme.h"
#include <FL/Fl_Group.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

namespace Spiral
{
	namespace Panels
	{
		static inline void DrawPanelFace(const Fl_Widget &widget, int x, int y, int w, int h)
		{
			const Fl_Widget *under = widget.parent();

			while (under && under != widget.window() && under->box() == FL_NO_BOX)
				under = under->parent();
			if (under && w > 0)
			{
				const bool own = under == widget.window();
				fl_push_clip(x, y, w, h);
				fl_draw_box(under->box(), own ? 0 : under->x(), own ? 0 : under->y(), under->w(), under->h(),
					under->color());
				fl_pop_clip();
			}
		}

		static inline Fl_Color PastEndColour(Fl_Color colour, const FltkLook &look)
		{
			return fl_color_average(colour, look.Colour("past_end"), 0.7f);
		}
	}
}

#endif
