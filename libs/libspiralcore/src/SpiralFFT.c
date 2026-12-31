// SPDX-License-Identifier: GPL-2.0-or-later

#include "SpiralFFT.h"

#include <math.h>
#include <stdlib.h>

typedef struct
{
	double re;
	double im;
} Complex;

struct SpiralFFTPlan
{
	unsigned n;
	unsigned half;
	int inverse;
	Complex *work;
	Complex *stepTwiddles;
	Complex *splitTwiddles;
	unsigned *reversed;
	const float *boundIn;
	float *boundOut;
};

static const double Pi = 3.14159265358979323846;

static unsigned ReverseBits(unsigned index, unsigned bits)
	{
		unsigned result = 0;
		unsigned bit;

		for (bit = 0; bit < bits; ++bit)
		{
			result = (result << 1) | (index & 1);
			index >>= 1;
		}

		return result;
	}

static int IsSupportedSize(unsigned n)
	{
		if (n < 2)
			return 0;

		return (n & (n - 1)) == 0;
	}

static unsigned FirstFourWaySpan(unsigned half)
	{
		unsigned span = 1;

		while (span * 4 <= half)
			span *= 4;

		return (span == half) ? 1 : 2;
	}

static Complex Twiddle(unsigned index, unsigned size, int inverse)
	{
		const double angle = 2.0 * Pi * index / size;
		Complex result;

		result.re = cos(angle);
		result.im = inverse ? sin(angle) : -sin(angle);

		return result;
	}

static SpiralFFTPlan *MakePlan(unsigned n, int inverse)
	{
		SpiralFFTPlan *plan;
		Complex *twiddle;
		unsigned half, bits, span, i, power;

		if (!IsSupportedSize(n))
			return NULL;

		plan = (SpiralFFTPlan *)calloc(1, sizeof(SpiralFFTPlan));

		if (!plan)
			return NULL;

		half = n / 2;

		plan->n = n;
		plan->half = half;
		plan->inverse = inverse;

		plan->work = (Complex *)calloc(half, sizeof(Complex));
		plan->stepTwiddles = (Complex *)calloc(half, sizeof(Complex));
		plan->splitTwiddles = (Complex *)calloc(half / 2 + 1, sizeof(Complex));
		plan->reversed = (unsigned *)calloc(half, sizeof(unsigned));

		if (!plan->work || !plan->stepTwiddles || !plan->splitTwiddles || !plan->reversed)
		{
			SpiralFFTDestroyPlan(plan);
			return NULL;
		}

		bits = 0;

		while ((1u << bits) < half)
			++bits;

		for (i = 0; i < half; ++i)
			plan->reversed[i] = ReverseBits(i, bits);

		for (i = 0; i <= half / 2; ++i)
			plan->splitTwiddles[i] = Twiddle(i, n, inverse);

		twiddle = plan->stepTwiddles;

		for (span = FirstFourWaySpan(half); span * 4 <= half; span *= 4)
		{
			for (i = 0; i < span; ++i)
			{
				for (power = 1; power <= 3; ++power)
					*twiddle++ = Twiddle(i * power, span * 4, inverse);
			}
		}

		return plan;
	}

static Complex Multiply(Complex a, Complex b)
	{
		Complex result;

		result.re = a.re * b.re - a.im * b.im;
		result.im = a.re * b.im + a.im * b.re;

		return result;
	}

static void TwoWayStep(Complex *work, unsigned half)
	{
		unsigned start;

		for (start = 0; start < half; start += 2)
		{
			const Complex a = work[start];
			const Complex b = work[start + 1];

			work[start].re = a.re + b.re;
			work[start].im = a.im + b.im;
			work[start + 1].re = a.re - b.re;
			work[start + 1].im = a.im - b.im;
		}
	}

static void FourWayStep(Complex *group, unsigned span, const Complex *twiddle, double sign)
	{
		Complex *first = group;
		Complex *second = first + span;
		Complex *third = second + span;
		Complex *fourth = third + span;
		unsigned i;

		for (i = 0; i < span; ++i, twiddle += 3)
		{
			const Complex a = first[i];
			const Complex b = Multiply(second[i], twiddle[1]);
			const Complex c = Multiply(third[i], twiddle[0]);
			const Complex d = Multiply(fourth[i], twiddle[2]);

			const double sumRe = a.re + b.re;
			const double sumIm = a.im + b.im;
			const double differenceRe = a.re - b.re;
			const double differenceIm = a.im - b.im;

			const double oddSumRe = c.re + d.re;
			const double oddSumIm = c.im + d.im;
			const double turnedRe = -sign * (c.im - d.im);
			const double turnedIm = sign * (c.re - d.re);

			first[i].re = sumRe + oddSumRe;
			first[i].im = sumIm + oddSumIm;
			second[i].re = differenceRe + turnedRe;
			second[i].im = differenceIm + turnedIm;
			third[i].re = sumRe - oddSumRe;
			third[i].im = sumIm - oddSumIm;
			fourth[i].re = differenceRe - turnedRe;
			fourth[i].im = differenceIm - turnedIm;
		}
	}

static void Transform(const SpiralFFTPlan *plan)
	{
		const unsigned half = plan->half;
		const double sign = plan->inverse ? 1.0 : -1.0;
		const Complex *twiddle = plan->stepTwiddles;
		unsigned span = FirstFourWaySpan(half);
		unsigned start;

		if (span == 2)
			TwoWayStep(plan->work, half);

		for (; span * 4 <= half; span *= 4)
		{
			for (start = 0; start < half; start += span * 4)
				FourWayStep(plan->work + start, span, twiddle, sign);

			twiddle += span * 3;
		}
	}

static void ExecuteForward(const SpiralFFTPlan *plan, const float *in, float *out)
	{
		const unsigned n = plan->n;
		const unsigned half = plan->half;
		Complex *work = plan->work;
		unsigned i, k;

		for (i = 0; i < half; ++i)
		{
			const unsigned source = plan->reversed[i];

			work[i].re = in[source * 2];
			work[i].im = in[source * 2 + 1];
		}

		Transform(plan);

		out[0] = (float)(work[0].re + work[0].im);
		out[half] = (float)(work[0].re - work[0].im);

		for (k = 1; k <= half / 2; ++k)
		{
			const Complex a = work[k];
			const Complex b = work[half - k];
			Complex even, odd;

			even.re = 0.5 * (a.re + b.re);
			even.im = 0.5 * (a.im - b.im);
			odd.re = 0.5 * (a.im + b.im);
			odd.im = 0.5 * (b.re - a.re);
			odd = Multiply(odd, plan->splitTwiddles[k]);

			out[k] = (float)(even.re + odd.re);
			out[n - k] = (float)(even.im + odd.im);
			out[half - k] = (float)(even.re - odd.re);
			out[half + k] = (float)(odd.im - even.im);
		}
	}

static void ExecuteInverse(const SpiralFFTPlan *plan, const float *in, float *out)
	{
		const unsigned n = plan->n;
		const unsigned half = plan->half;
		Complex *work = plan->work;
		unsigned i, k;

		work[0].re = (double)in[0] + in[half];
		work[0].im = (double)in[0] - in[half];

		for (k = 1; k <= half / 2; ++k)
		{
			Complex *low = &work[plan->reversed[k]];
			Complex *high = &work[plan->reversed[half - k]];
			Complex even, odd;

			even.re = (double)in[k] + in[half - k];
			even.im = (double)in[n - k] - in[half + k];
			odd.re = (double)in[k] - in[half - k];
			odd.im = (double)in[n - k] + in[half + k];
			odd = Multiply(odd, plan->splitTwiddles[k]);

			low->re = even.re - odd.im;
			low->im = even.im + odd.re;
			high->re = even.re + odd.im;
			high->im = odd.re - even.im;
		}

		Transform(plan);

		for (i = 0; i < half; ++i)
		{
			out[i * 2] = (float)work[i].re;
			out[i * 2 + 1] = (float)work[i].im;
		}
	}

SpiralFFTPlan *SpiralFFTPlanForward(unsigned n)
{
	return MakePlan(n, 0);
}

SpiralFFTPlan *SpiralFFTPlanInverse(unsigned n)
{
	return MakePlan(n, 1);
}

unsigned SpiralFFTPlanSize(const SpiralFFTPlan *plan)
{
	return plan ? plan->n : 0;
}

void SpiralFFTBindPlan(SpiralFFTPlan *plan, const float *in, float *out)
{
	if (!plan)
		return;

	plan->boundIn = in;
	plan->boundOut = out;
}

const float *SpiralFFTPlanInput(const SpiralFFTPlan *plan)
{
	return plan ? plan->boundIn : NULL;
}

float *SpiralFFTPlanOutput(const SpiralFFTPlan *plan)
{
	return plan ? plan->boundOut : NULL;
}

void SpiralFFTDestroyPlan(SpiralFFTPlan *plan)
{
	if (!plan)
		return;

	free(plan->work);
	free(plan->stepTwiddles);
	free(plan->splitTwiddles);
	free(plan->reversed);
	free(plan);
}

void SpiralFFTExecute(const SpiralFFTPlan *plan, const float *in, float *out)
{
	if (!plan || !in || !out)
		return;

	if (plan->inverse)
		ExecuteInverse(plan, in, out);
	else
		ExecuteForward(plan, in, out);
}
