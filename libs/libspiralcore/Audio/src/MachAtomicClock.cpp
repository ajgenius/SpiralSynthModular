// SPDX-License-Identifier: GPL-2.0-or-later
// Mach absolute-time AtomicClock for macOS. Each Tick waits for an
// absolute deadline computed from the start, so periods do not
// accumulate sleep error.
#include "AtomicClock.h"
#include <mach/mach_time.h>
#include <cmath>
#include <limits>

namespace
{
	class MachAtomicClock : public AtomicClock
	{
	public:
		double Seconds; // in a tick

		MachAtomicClock()
	{
		mach_timebase_info_data_t info;
		mach_timebase_info(&info);
			Seconds = double(info.numer) / info.denom / 1e9;
		}

		virtual const char *Name() const { return "system"; }
		virtual double Now() const { return mach_absolute_time() * Seconds; }
	};

	// Never destroyed, because device threads can outlast static objects.
	const MachAtomicClock &Clock()
	{
		static const MachAtomicClock *clock = new MachAtomicClock;
		return *clock;
	}
}

const AtomicClock &AtomicClock::Platform()
{
	return Clock();
}

bool AtomicClock::Waiter::Until(double deadline)
{
	if (deadline <= Clock().Now())
		return true;

	const double ticks = std::ceil(deadline / Clock().Seconds);
	if (!(ticks < double(std::numeric_limits<uint64_t>::max())))
		return false;

	kern_return_t result;
	do
	{
		result = mach_wait_until(static_cast<uint64_t>(ticks));
	}
	while (result == KERN_ABORTED);
	return result == KERN_SUCCESS;
}
