// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_SAVED_FLOAT_TEXT_H
#define SPIRALCORE_SAVED_FLOAT_TEXT_H

#include <cstdio>
#include <cstdlib>
#include <string>

namespace Spiral
{
namespace Core
{
	inline std::string SavedFloatText(float value)
	{
		char text[48];
		for (int digits = 6; digits <= 9; ++digits)
		{
			std::snprintf(text, sizeof text, "%.*g", digits, value);
			if (strtof(text, NULL) == value)
				break;
		}
		return text;
	}
}
}

#endif
