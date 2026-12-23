// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SSM_COMPATIBILITY_H
#define SSM_COMPATIBILITY_H
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include "AtomicClock.h"

namespace SSMCompat
{
	template <class T> std::string ToString(T value)
	{
		std::ostringstream text;
		text.imbue(std::locale::classic());
		text << value;
		return text.str();
	}

	inline bool IsFinite(double value)
	{
		return value >= -std::numeric_limits<double>::max() && value <= std::numeric_limits<double>::max();
	}

	inline double MonotonicMilliseconds()
	{
		const double now = AtomicClock::Platform().Now();
		if (now < 0)
			throw std::runtime_error("Cannot read the monotonic clock");
		return now * 1000.0;
	}
}
#endif
