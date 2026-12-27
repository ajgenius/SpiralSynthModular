// SPDX-License-Identifier: GPL-2.0-or-later
#include "JackAtomicClock.h"

namespace
{
	// Longer than any cycle.
	const double StoppedSeconds = 0.25;
}

// The upper part starts one wrap up, which keeps a capture time earlier than the
// server's first sample positive.
JackAtomicClock::JackAtomicClock() : m_Upper(1U << 16)
{
	const Count none = {0, 0, 0};
	m_Latest.Set(none);
}

// Never destroyed, because JACK's threads can outlast static objects.
JackAtomicClock &JackAtomicClock::Get()
{
	static JackAtomicClock *clock = new JackAtomicClock;
	return *clock;
}

// Clients that attach either side of a wrap still have to agree on the count, so they
// share its upper part.
uint64_t JackAtomicClock::Cycle(jack_nframes_t frame, double rate, double now)
{
	const uint64_t near = uint64_t(m_Upper.load(SSMCompat::Relaxed)) << 16;
	const uint64_t whole = near + int32_t(frame - uint32_t(near));
	m_Upper.store(uint32_t(whole >> 16), SSMCompat::Relaxed);

	// Another client's callback may be setting it, from the same cycle.
	const Count count = {rate > 0 ? whole / rate : 0, now, rate};
	m_Latest.Set(count);
	return whole;
}

bool JackAtomicClock::Read(Moment &moment) const
{
	const Count count = m_Latest.Get();
	moment.Time = count.Time;
	moment.Platform = count.Platform;
	return count.Rate > 0 && Platform().Now() - count.Platform < StoppedSeconds;
}

double JackAtomicClock::Now() const
{
	Moment moment;
	return Read(moment) ? moment.Time + Platform().Now() - moment.Platform : -1;
}
