// SPDX-License-Identifier: GPL-2.0-or-later
//
// TPT/ZDF core for VAFilter. Formulas are from Vadim Zavalishin,
// "The Art of VA Filter Design", rev 2.1.2 (14 Feb 2020), and from the
// same integrator / SVF / ladder ticks we already use in Filter, SVFilter
// and Moog Mode 1. This header does not use ZynAddSubFX or the
// feature/zyn-integration AnalogFilter.
#ifndef VAFILTER_CORE_H
#define VAFILTER_CORE_H

#include <math.h>
#include <stdint.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace VAFilter {

// Response types offered by the prototype.
// 1-pole LP/HP/AP: chapters 2.8, 2.11, 2.13, discretized in 3.7-3.10.
// 2-pole SVF LP/BP/HP/notch/peak/AP: chapter 4, especially 4.4-4.7.
// 12/24 dB slopes: one SVF, or a cascade of two (chapter 8.2, 8.5-8.6).
// 1-pole and 2-pole shelves: chapters 2.12 and 10.2 / 10.6.
// 4-pole ladder LP: chapter 5.3, optional tanh feedback from 6.4-6.5.
enum Type
{
	TypeLP1 = 0,
	TypeHP1,
	TypeAP1,
	TypeLP,
	TypeHP,
	TypeBP,
	TypeNotch,
	TypePeak,
	TypeAP,
	TypeLowShelf,
	TypeHighShelf,
	TypeLadderLP,
	TypeCount
};

enum Slope
{
	Slope12 = 0,
	Slope24 = 1
};

// Butterworth section Q for a 4-pole (n=8? no n=4) low-pass, chapter 8.5-8.6:
// Q_i = 1 / (2 sin((2i-1) pi / (2n))) for i=1,2 and n=4.
const double kButterQ[2] = { 1.3065629648763766, 0.5411961001461970 };
const double kInvSqrt2 = 0.7071067811865476;

struct State
{
	double pole;
	double svf[2][2];
	double lad[4];
	double y4;
};

inline void Wipe(State &s)
{
	s.pole = 0;
	s.svf[0][0] = s.svf[0][1] = s.svf[1][0] = s.svf[1][1] = 0;
	s.lad[0] = s.lad[1] = s.lad[2] = s.lad[3] = 0;
	s.y4 = 0;
}

// Codex convention: drop non-finite or overloaded cable values (72 dB over unity).
inline float ReadCable(float input)
{
	uint32_t bits;
	memcpy(&bits, &input, sizeof(bits));
	if ((bits & 0x7fffffffu) >= 0x45800000u)
		bits = 0;
	memcpy(&input, &bits, sizeof(input));
	return input;
}

// At either extreme, cutoff and Q already saturate for every supported sample rate.
// Limit the octave shift before raising 2 to a power to avoid floating-point range errors.
inline double ModulateOctaves(double base, double octaves)
{
	if (octaves > 32.0)
		octaves = 32.0;
	else if (octaves < -32.0)
		octaves = -32.0;
	return base * pow(2.0, octaves);
}

inline double ClampHz(double hz, double fs)
{
	const double hi = fs * 0.49;
	if (hz < 20.0)
		hz = 20.0;
	if (hz > hi)
		hz = hi;
	return hz;
}

inline double ClampQ(double q)
{
	if (q < 0.25)
		q = 0.25;
	if (q > 40.0)
		q = 40.0;
	return q;
}

// Chapter 3.8: cutoff prewarp for the bilinear / trapezoidal integrator,
// g = tan(omega T / 2) = tan(pi * f / fs).
inline double PrewarpG(double hz, double fs)
{
	if (fs <= 0.0)
		return 0.0;
	return tan(M_PI * ClampHz(hz, fs) / fs);
}

// Chapter 3.9-3.10 (TPT 1-pole). Same tick as our Moog TPT stage:
// G = g/(1+g), y = s + G*(x-s), s := y + G*(x-s).
inline double TickOnePole(double x, double G, double &s)
{
	const double delta = (x - s) * G;
	const double y = delta + s;
	s = y + delta;
	return y;
}

struct SVFOut
{
	double lp, bp, hp, notch, peak, ap;
};

// Chapter 4.4 digital SVF in Simper / TPT form, same coefficients as our
// Filter Mode 1 and SVFilter Mode 1 cores (no 0.5 Classic input scale).
inline void SVFCoeffs(double g, double q, double &a1, double &a2, double &a3, double &k)
{
	q = ClampQ(q);
	k = 1.0 / q;
	a1 = 1.0 / (1.0 + g * (g + k));
	a2 = g * a1;
	a3 = g * a2;
}

inline SVFOut TickSVF(double in, double a1, double a2, double a3, double k, double &ic1, double &ic2)
{
	const double v3 = in - ic2;
	const double v1 = a1 * ic1 + a2 * v3;
	const double v2 = ic2 + a2 * ic1 + a3 * v3;
	ic1 = 2.0 * v1 - ic1;
	ic2 = 2.0 * v2 - ic2;
	SVFOut o;
	o.lp = v2;
	o.bp = v1;
	o.hp = in - k * v1 - v2;
	o.notch = o.lp + o.hp;          // chapter 4.7
	o.peak = o.lp - o.hp;           // chapter 4.7 peaking output
	o.ap = in - 2.0 * k * v1;       // chapter 4.7 allpass
	return o;
}

inline double PickSVF(const SVFOut &o, unsigned type)
{
	switch (type)
	{
	case TypeLP: return o.lp;
	case TypeHP: return o.hp;
	case TypeBP: return o.bp;
	case TypeNotch: return o.notch;
	case TypePeak: return o.peak;
	case TypeAP: return o.ap;
	default: return o.lp;
	}
}

// Chapter 5.3: resolved ZDF around four TPT 1-poles.
// Chapter 6.4-6.5: when drive > 0, tanh sits in the feedback path and the
// instantaneous loop is solved with four Newton steps (same method as our
// Moog Mode 1). drive == 0 keeps the feedback linear.
inline double TickLadder(double x, double g, double kfb, double drive, State &st)
{
	const double G = g / (1.0 + g);
	const double Gall = G * G * G * G;
	const double inv = 1.0 / (1.0 + g);
	const double S1 = st.lad[0] * inv;
	const double S2 = st.lad[1] * inv;
	const double S3 = st.lad[2] * inv;
	const double S4 = st.lad[3] * inv;
	const double S = ((S1 * G + S2) * G + S3) * G + S4;

	double y4 = st.y4;
	double x0;
	if (drive <= 0.0)
	{
		const double denom = 1.0 + kfb * Gall;
		y4 = (denom != 0.0) ? (Gall * x + S) / denom : S;
		x0 = x - kfb * y4;
	}
	else
	{
		if (y4 == 0.0)
		{
			const double denom = 1.0 + kfb * Gall;
			y4 = (denom != 0.0) ? (Gall * x + S) / denom : S;
		}
		for (int i = 0; i < 4; i++)
		{
			const double th = tanh(drive * y4);
			const double F = y4 - Gall * (x - kfb * th) - S;
			const double sech2 = drive * (1.0 - th * th);
			const double Fp = 1.0 + Gall * kfb * sech2;
			if (Fp != 0.0)
				y4 -= F / Fp;
		}
		x0 = x - kfb * tanh(drive * y4);
	}

	double stage = x0;
	for (int i = 0; i < 4; i++)
		stage = TickOnePole(stage, G, st.lad[i]);
	st.y4 = stage;
	return stage;
}

inline int FiniteState(const State &s)
{
	if (!isfinite(s.pole) || !isfinite(s.y4))
		return 0;
	for (int i = 0; i < 2; i++)
		if (!isfinite(s.svf[i][0]) || !isfinite(s.svf[i][1]))
			return 0;
	for (int i = 0; i < 4; i++)
		if (!isfinite(s.lad[i]))
			return 0;
	return 1;
}

// gainDb is the shelf / band-shelf mid-band gain, chapter 2.12 and 10.6.
// Cutoff CV elsewhere: hz is already the instantaneous Hertz value.
inline double Tick(double in, double hz, double fs, double q, double gainDb, double drive,
                   unsigned type, unsigned slope, State &st)
{
	if (drive > 0.0)
	{
		// Chapter 6.1-6.2: a tanh waveshaper on the input, scaled so the
		// small-signal gain stays 1. The output of tanh is bounded.
		in = tanh(drive * in) / drive;
	}

	q = ClampQ(q);
	const double g = PrewarpG(hz, fs);
	const double G = g / (1.0 + g);
	const double A = pow(10.0, gainDb / 20.0);

	if (type == TypeLP1 || type == TypeHP1 || type == TypeAP1)
	{
		const double lp = TickOnePole(in, G, st.pole);
		const double hp = in - lp;
		if (type == TypeLP1)
			return lp;
		if (type == TypeHP1)
			return hp;
		return lp - hp; // chapter 2.13, equation (2.12)
	}

	if (type == TypeLadderLP)
	{
		// Map Q so 0.5 is no extra resonance and 20 approaches k = 4
		// (the self-oscillation neighborhood of the 4-pole ladder, ch. 5.2).
		double kfb = 4.0 * (q - 0.5) / 19.5;
		if (kfb < 0.0)
			kfb = 0.0;
		if (kfb > 4.0)
			kfb = 4.0;
		return TickLadder(in, g, kfb, drive, st);
	}

	const int sections = (slope == Slope24) ? 2 : 1;
	double y = in;
	for (int s = 0; s < sections; s++)
	{
		double secQ = q;
		if (sections == 2)
			secQ = kButterQ[s] * (q / kInvSqrt2);
		double a1, a2, a3, k;
		SVFCoeffs(g, secQ, a1, a2, a3, k);

		if (type == TypePeak && sections == 2)
		{
			// Chapter 10.6: a higher-order band-shelf is a cascade of
			// 2-pole band-shelves. Split the linear gain across stages.
			// Chapter 4.5: k * bp is the unit-gain (normalized) band-pass.
			const double As = sqrt(A);
			const SVFOut o = TickSVF(y, a1, a2, a3, k, st.svf[s][0], st.svf[s][1]);
			y = y + (As - 1.0) * (k * o.bp);
		}
		else if (type == TypePeak)
		{
			const SVFOut o = TickSVF(y, a1, a2, a3, k, st.svf[s][0], st.svf[s][1]);
			y = y + (A - 1.0) * (k * o.bp); // chapter 10.6 + 4.5
		}
		else if (type == TypeLowShelf || type == TypeHighShelf)
		{
			// Chapter 2.12 / 10.2: mix the input with a low- or high-pass
			// of the same cutoff. 24 dB uses the chapter 8.5 Butterworth cascade.
			const SVFOut o = TickSVF(y, a1, a2, a3, k, st.svf[s][0], st.svf[s][1]);
			const double filt = (type == TypeLowShelf) ? o.lp : o.hp;
			if (s + 1 == sections)
				y = in + (A - 1.0) * filt;
			else
				y = filt;
		}
		else
		{
			const SVFOut o = TickSVF(y, a1, a2, a3, k, st.svf[s][0], st.svf[s][1]);
			y = PickSVF(o, type);
		}
	}
	return y;
}

} // namespace VAFilter

#endif
