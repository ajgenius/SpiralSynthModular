// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef JACK_ATOMIC_CLOCK_H
#define JACK_ATOMIC_CLOCK_H
#include "AtomicClock.h"
#include "SharedValue.h"
#include <jack/jack.h>

// The server's sample count, in seconds. Every client counts the same samples, so one
// clock serves them all. It runs while any of them is being called.
class JackAtomicClock : public AtomicClock
{
public:
	static JackAtomicClock &Get();
	virtual const char *Name() const { return "JACK"; }
	virtual double Rate() const { return m_Latest.Get().Rate; }
	virtual double Now() const;
	virtual bool Read(Moment &moment) const;

	// From a process callback, with its first frame in JACK's 32 bits. Returns the whole count.
	uint64_t Cycle(jack_nframes_t frame, double rate, double now);

private:
	struct Count { double Time, Platform, Rate; };
	Spiral::Core::SharedValue<Count> m_Latest;
	SSMCompat::Atomic<uint32_t> m_Upper;

	JackAtomicClock();
};
#endif
