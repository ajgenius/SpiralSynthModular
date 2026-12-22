// Copyright (C) 2004 David Griffiths <dave@pawfal.org>
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.

#ifndef ATOMIC_CLOCK
#define ATOMIC_CLOCK

// The one clock that audio runs on. What drives it is an implementation: the
// platform's timer, or a server whose samples several devices count, such as JACK.
class AtomicClock
{
public:
	virtual ~AtomicClock() {}
	virtual const char *Name() const = 0;

	// Samples a second for a clock that counts them, whose moments are then whole
	// samples. Zero for a timer.
	virtual double Rate() const { return 0; }

	// Seconds, or negative while the clock is stopped.
	virtual double Now() const = 0;

	// One moment on this clock and on the platform's. It can be noted a little late,
	// never early. False while the clock is stopped.
	struct Moment { double Time, Platform; };
	virtual bool Read(Moment &moment) const
	{
		moment.Time = moment.Platform = Now();
		return moment.Time >= 0;
	}

	// Monotonic, and shares its epoch with native audio timestamps.
	static const AtomicClock &Platform();

	// Each blocking thread owns its timer. Waiting never advances another client's clock.
	class Waiter
	{
	public:
#ifdef _WIN32
		Waiter();
		~Waiter();
#else
		Waiter() {}
#endif
		bool Until(double deadline); // on the platform's clock
		bool Until(const AtomicClock &clock, double deadline);

	private:
#ifdef _WIN32
		void *m_Timer;
#endif
		Waiter(const Waiter &);
		Waiter &operator=(const Waiter &);
	};
};

#endif
