// SPDX-License-Identifier: GPL-2.0-or-later
#include "SessionClock.h"
#include <algorithm>
#include <cmath>
using namespace Spiral::Core;

namespace
{
	// A callback can be late but never early, so the least late of several places the
	// count best. A server's own cycle times are no substitute. JACK smooths them, and
	// after losing a cycle they are milliseconds out for the next few seconds.
	const unsigned LeastMoments = 4;
	const double ObserveSeconds = 0.2;

	// Every cycle this far out means that the count itself stopped or jumped.
	const double JumpSeconds = 0.005;
	const double JumpObserveSeconds = 0.05;

	// A server that reconfigures itself is away for less than this.
	const double HoldSeconds = 1;

	// A second order loop, 0.1 Hz wide, that settles within a few seconds. Bounding the
	// error it sees keeps the other devices within 500 ppm or so of their pitch while a
	// smaller jump is absorbed.
	const double Bandwidth = 2 * 3.14159265358979323846 * 0.1;
	const double LargestError = 0.0005;
	const double LargestDrift = 0.005;

	// Input is read from behind the next block, so there a change of pace is a small
	// step. Changing by 500 ppm a second keeps each one well below a microsecond.
	const double PaceChange = 0.0005;
	const double LongestChange = 0.020;
}

SessionClock::SessionClock() : m_Name(Platform().Name()), m_Samples(0), m_Rate(0), m_Drift(1), m_Pace(1),
	m_Changed(0), m_Opened(0), m_BestError(0), m_Moments(0), m_Anchors(0)
{
	m_Last.Time = m_Last.Platform = 0;
	m_Best = m_Last;
	m_Shared.Set(m_Host);
}

double SessionClock::Now() const
{
	const double now = Platform().Now();
	return now < 0 ? now : m_Shared.Get().ToGraph(now);
}

bool SessionClock::Read(Moment &moment) const
{
	moment.Platform = Platform().Now();
	moment.Time = m_Shared.Get().ToGraph(moment.Platform);
	return moment.Platform >= 0;
}

AudioTimebase SessionClock::Timebase(const AtomicClock &clock) const
{
	if (&clock == &Platform())
		return m_Host;

	if (&clock != this)
		return m_Counted;

	AudioTimebase same;
	same.Anchor = 1;
	return same;
}

void SessionClock::Follow(const AtomicClock *source, double now, double next)
{
	Moment moment;
	const bool running = source && source->Read(moment);
	const double rate = running ? source->Rate() : 0;
	if (running && (!Following() || rate != m_Rate))
	{
		m_Rate = rate;
		m_Last = moment;
		Place(moment);
		m_Name.store(source->Name(), SSMCompat::Relaxed);
		m_Samples.store(unsigned(rate + 0.5), SSMCompat::Relaxed);
	}

	else if (running && moment.Platform != m_Last.Platform)
	{
		m_Last = moment;
		Observe(moment);
	}

	else if (!running && Following() && now - m_Last.Platform > HoldSeconds)
	{
		m_Counted.Anchor = 0;
		m_Drift = m_Pace = 1;
		m_Name.store(Platform().Name(), SSMCompat::Relaxed);
		m_Samples.store(0, SSMCompat::Relaxed);
	}

	Approach(now, next);
}

// Pin the count to the nearest whole sample of graph time. Samples then go to and
// from the server unchanged when it runs at the engine's rate.
void SessionClock::Place(const Moment &moment)
{
	m_Counted.Native = moment.Time;
	m_Counted.Graph = std::floor(Time(moment.Platform) * m_Rate + 0.5) / m_Rate;
	m_Counted.Anchor = ++m_Anchors;
	m_Moments = 0;
	m_Opened = m_Last.Platform;
}

void SessionClock::Observe(const Moment &moment)
{
	const double error = m_Counted.ToGraph(moment.Time) - Time(moment.Platform);
	if (!m_Moments || error > m_BestError)
	{
		m_BestError = error;
		m_Best = moment;
	}

	++m_Moments;
	const bool jumped = std::fabs(m_BestError) > JumpSeconds;
	const double elapsed = moment.Platform - m_Opened;
	if (m_Moments < LeastMoments || elapsed < (jumped ? JumpObserveSeconds : ObserveSeconds))
		return;

	if (jumped)
	{
		Place(m_Best);
		return;
	}

	const double bounded = std::max(-LargestError, std::min(LargestError, m_BestError));
	m_Drift += Bandwidth * Bandwidth * std::min(elapsed, HoldSeconds) * bounded;
	m_Drift = std::max(1 - LargestDrift, std::min(1 + LargestDrift, m_Drift));
	m_Pace = m_Drift + std::sqrt(2.0) * Bandwidth * bounded;
	m_Moments = 0;
	m_Opened = moment.Platform;
}

void SessionClock::Approach(double now, double next)
{
	const double change = PaceChange * std::max(0.0, std::min(now - m_Changed, LongestChange));
	m_Changed = now;
	if (m_Host.Pace == m_Pace)
		return;

	m_Host.Native = m_Host.ToNative(next);
	m_Host.Graph = next;
	m_Host.Pace += std::max(-change, std::min(change, m_Pace - m_Host.Pace));
	m_Shared.Set(m_Host);
}
