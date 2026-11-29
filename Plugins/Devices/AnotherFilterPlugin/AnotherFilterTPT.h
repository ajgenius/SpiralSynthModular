// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef ANOTHER_FILTER_TPT_H
#define ANOTHER_FILTER_TPT_H

#include "../VAFilterPlugin/VAFilterCore.h"

namespace AnotherFilterTPT
{
	struct State
	{
		State() : ic1(0), ic2(0) {}
		double ic1, ic2;
	};

	struct Coefficients
	{
		double a1, a2, a3, damping;

		void Set(double cutoff, double resonance, double sampleRate)
		{
			const double rate = sampleRate > 0 ? sampleRate : 44100.0;
			const double hz = fmin(fmax(1.0 + cutoff * 10000.0, 1.0), 0.49 * rate);
			const double angle = 2.0 * M_PI * hz / rate;
			const double loss = angle / (20.0 * fmax(0.0, resonance) + angle + 1.0 / (1.0 + angle));
			const double radius = 1.0 - loss;

			// Match Classic's poles z = radius * exp(±i*angle) in the book's
			// two-integrator SVF. a3 = |1-z|²/4 and a1 = |1+z|²/4.
			// The half-angle form retains precision at the 1 Hz endpoint.
			const double sine = sin(0.5 * angle);
			a3 = 0.25 * loss * loss + radius * sine * sine;
			a1 = 0.5 * (1.0 + radius * radius) - a3;
			a2 = sqrt(a1 * a3);
			damping = loss * (2.0 - loss) / (2.0 * a2);
		}

		float Lowpass(float input, State &state) const
		{
			const double drive = 0.3 * VAFilter::ReadCable(input);
			const double out = VAFilter::TickSVF(drive, a1, a2, a3, damping, state.ic1, state.ic2).lp;
			return static_cast<float>(fmin(1.0, fmax(-1.0, out)));
		}
	};
}

#endif
