// SPDX-License-Identifier: GPL-2.0-or-later
#include "AtomicClock.h"

bool AtomicClock::Waiter::Until(const AtomicClock &clock, double deadline)
{
	// The two can differ a little in pace. Look again after waking, in case the given
	// clock is the slower. If it is the faster, the wait ends late by the difference.
	for (;;)
	{
		const double now = clock.Now();
		if (now < 0)
			return false;

		if (now >= deadline)
			return true;

		if (!Until(Platform().Now() + (deadline - now)))
			return false;
	}
}
