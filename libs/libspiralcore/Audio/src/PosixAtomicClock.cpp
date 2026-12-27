// SPDX-License-Identifier: GPL-2.0-or-later
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif
#include "AtomicClock.h"
#include <time.h>
#include <cstddef>
#include <errno.h>
#include <cmath>
#include <limits>

namespace
{
	class PosixAtomicClock : public AtomicClock
	{
	public:
		virtual const char *Name() const { return "system"; }
		virtual double Now() const
		{
			struct timespec now;
			if (clock_gettime(CLOCK_MONOTONIC, &now))
				return -1;
			return now.tv_sec + now.tv_nsec / 1e9;
		}
	};
}

// Never destroyed, because device threads can outlast static objects.
const AtomicClock &AtomicClock::Platform()
{
	static const AtomicClock *clock = new PosixAtomicClock;
	return *clock;
}

static timespec SplitTime(double seconds)
{
	timespec stamp;
	stamp.tv_sec = static_cast<time_t>(seconds);
	stamp.tv_nsec = static_cast<long>(std::ceil((seconds - stamp.tv_sec) * 1e9));
	if (stamp.tv_nsec == 1000000000)
	{
		++stamp.tv_sec;
		stamp.tv_nsec = 0;
	}
	return stamp;
}

bool AtomicClock::Waiter::Until(double deadline)
{
	if (deadline <= 0)
		return true;

	if (!(deadline < double(std::numeric_limits<time_t>::max())))
		return false;

#if defined(HAVE_CLOCK_NANOSLEEP) && defined(TIMER_ABSTIME)
	const timespec target = SplitTime(deadline);
	int result;
	do
	{
		result = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &target, NULL);
	}
	while (result == EINTR || (result < 0 && errno == EINTR));
	if (!result)
		return true;
#endif

	// Some BSD systems provide only relative sleeps. Keep the original deadline across interruptions.
	for (;;)
	{
		const double now = Platform().Now();
		if (now < 0)
			return false;

		if (now >= deadline)
			return true;

		const timespec delay = SplitTime(deadline - now);
		if (nanosleep(&delay, NULL) != 0 && errno != EINTR)
			return false;
	}
}
