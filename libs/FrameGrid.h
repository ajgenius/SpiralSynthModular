// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_FRAME_GRID_H
#define SPIRAL_FRAME_GRID_H

#include <cmath>

namespace Spiral
{
	struct FrameGrid
	{
		static double Rounded(double value)
		{
			// A fractional step can put an exact midpoint one ULP below half.
			return std::round(std::nextafter(value, value + 1));
		}

		static double Line(double frame, double step)
		{
			return Rounded(frame / step);
		}

		static double At(double line, double step)
		{
			// Round each absolute position so fractional steps do not accumulate error.
			return Rounded(line * step);
		}

		static double Nearest(double frame, double step)
		{
			return step > 0 ? At(Line(frame, step), step) : frame;
		}
	};
}

#endif
