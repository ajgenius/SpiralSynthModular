// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_SESSION_CLOCK_H
#define SPIRALCORE_SESSION_CLOCK_H
#include "AtomicClock.h"
#include "AudioTiming.h"
#include "SharedValue.h"
namespace Spiral
{
namespace Core
{
// The clock the graph runs on. It advances with the platform's clock, or with one that
// counts the samples several devices share, and carries on when it changes between them.
// Any thread can read it. Only the one that runs the graph calls the rest.
class SessionClock : public AtomicClock
{
public:
	SessionClock();

	// What drives it now. The hold after a counted clock stops still counts as that clock.
	virtual const char *Name() const { return m_Name.load(SSMCompat::Relaxed); }
	virtual double Rate() const { return m_Samples.load(SSMCompat::Relaxed); }
	virtual double Now() const;
	virtual bool Read(Moment &moment) const;

	// Call once a period with the clock to follow, or NULL for the platform's. A change
	// of pace applies from the next block's time, where it meets the audio already queued.
	void Follow(const AtomicClock *source, double now, double next);
	bool Following() const { return m_Counted.Anchor != 0; }

	double Time(double platform) const { return m_Host.ToGraph(platform); }

	// How a clock that a stream runs on relates to this one.
	AudioTimebase Timebase(const AtomicClock &clock) const;

private:
	void Place(const Moment &moment);
	void Observe(const Moment &moment);
	void Approach(double now, double next);

	AudioTimebase m_Host, m_Counted;
	SharedValue<AudioTimebase> m_Shared; // m_Host, for the other threads
	SSMCompat::Atomic<const char *> m_Name;
	SSMCompat::Atomic<unsigned> m_Samples;
	double m_Rate, m_Drift, m_Pace, m_Changed;

	// The interval being observed, and the moment in it that was noted least late.
	Moment m_Last, m_Best;
	double m_Opened, m_BestError;
	unsigned m_Moments, m_Anchors;
};
}
}
#endif
