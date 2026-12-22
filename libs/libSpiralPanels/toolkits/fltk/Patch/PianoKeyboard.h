// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_FLTK_PIANO_KEYBOARD_H
#define SPIRAL_PANELS_FLTK_PIANO_KEYBOARD_H

#include "FltkTheme.h"
#include <FL/Fl_Group.H>

class Fl_Button;

namespace Spiral
{
	namespace Panels
	{
		class PianoKeyboard: public Fl_Group
		{
		public:
			PianoKeyboard(int x, int y, int w, int h): Fl_Group(x, y, w, h) {}

			void draw();

			static int BlackLength(int length)
			{
				return length * 3 / 5;
			}
		};

		Fl_Button *MakePianoKey(int x, int y, int w, int h, bool toggle, bool black, const FltkLook &look);
	}
}

#endif
