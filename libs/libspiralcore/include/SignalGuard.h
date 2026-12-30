// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_SIGNAL_GUARD_H
#define SPIRALCORE_SIGNAL_GUARD_H

#include "Finite.h"
#include <cmath>

namespace Spiral
{
namespace Core
{
	class SignalGuard
	{
	public:
		static bool Broken(const float *data, int length, float ceiling)
		{
			int broken = 0;
			for (int n = 0; n < length; ++n)
				broken |= !(std::fabs(data[n]) <= ceiling);

			return broken != 0;
		}

		static void Mend(float *data, int length, float ceiling)
		{
			for (int n = 0; n < length; ++n)
				if (!IsFinite(data[n]))
					data[n] = 0;
				else if (std::fabs(data[n]) > ceiling)
					data[n] = data[n] > 0 ? ceiling : -ceiling;
		}
	};
}
}

#endif
