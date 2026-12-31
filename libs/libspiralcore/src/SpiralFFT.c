// SPDX-License-Identifier: GPL-2.0-or-later

#include "SpiralFFT.h"

#include <math.h>
#include <stdlib.h>

struct SpiralFFTPlan
{
	unsigned n;
	unsigned bits;
	int inverse;
	double *re;
	double *im;
	double *cosTable;
	double *sinTable;
	unsigned *reversed;
	const float *boundIn;
	float *boundOut;
};

static const double Pi = 3.14159265358979323846;

static unsigned ReverseBits(unsigned index, unsigned bits)
	{
		unsigned result = 0;

		for (unsigned bit = 0; bit < bits; ++bit)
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

static SpiralFFTPlan *MakePlan(unsigned n, int inverse)
	{
		if (!IsSupportedSize(n))
			return NULL;

		SpiralFFTPlan *plan = (SpiralFFTPlan *)calloc(1, sizeof(SpiralFFTPlan));

		if (!plan)
			return NULL;

		plan->n = n;
		plan->inverse = inverse;
		plan->boundIn = NULL;
		plan->boundOut = NULL;
		plan->bits = 0;

		while ((1u << plan->bits) < n)
			++plan->bits;

		plan->re = (double *)calloc(n, sizeof(double));
		plan->im = (double *)calloc(n, sizeof(double));
		plan->cosTable = (double *)calloc(n / 2, sizeof(double));
		plan->sinTable = (double *)calloc(n / 2, sizeof(double));
		plan->reversed = (unsigned *)calloc(n, sizeof(unsigned));

		if (!plan->re || !plan->im || !plan->cosTable || !plan->sinTable || !plan->reversed)
		{
			SpiralFFTDestroyPlan(plan);
			return NULL;
		}

		for (unsigned i = 0; i < n; ++i)
			plan->reversed[i] = ReverseBits(i, plan->bits);

		for (unsigned i = 0; i < n / 2; ++i)
		{
			plan->cosTable[i] = cos(2.0 * Pi * i / n);
			plan->sinTable[i] = sin(2.0 * Pi * i / n);
		}

		return plan;
	}

	// Iterative radix-2 transform of the plan's re/im, which must already be
	// in bit-reversed order. sign is -1 for the forward transform.
static void Transform(const SpiralFFTPlan *plan, double sign)
	{
		const unsigned n = plan->n;

		for (unsigned span = 1; span < n; span *= 2)
		{
			const unsigned stride = n / (span * 2);

			for (unsigned start = 0; start < n; start += span * 2)
			{
				for (unsigned pair = 0; pair < span; ++pair)
				{
					const unsigned even = start + pair;
					const unsigned odd = even + span;
					const unsigned twiddle = pair * stride;

					const double cosine = plan->cosTable[twiddle];
					const double sine = sign * plan->sinTable[twiddle];

					const double real = plan->re[odd] * cosine - plan->im[odd] * sine;
					const double imaginary = plan->re[odd] * sine + plan->im[odd] * cosine;

					plan->re[odd] = plan->re[even] - real;
					plan->im[odd] = plan->im[even] - imaginary;
					plan->re[even] += real;
					plan->im[even] += imaginary;
				}
			}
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

	free(plan->re);
	free(plan->im);
	free(plan->cosTable);
	free(plan->sinTable);
	free(plan->reversed);
	free(plan);
}

void SpiralFFTExecute(const SpiralFFTPlan *plan, const float *in, float *out)
{
	if (!plan || !in || !out)
		return;

	const unsigned n = plan->n;
	const unsigned half = n / 2;

	if (!plan->inverse)
	{
		for (unsigned i = 0; i < n; ++i)
		{
			const unsigned source = plan->reversed[i];

			plan->re[i] = in[source];
			plan->im[i] = 0.0;
		}

		Transform(plan, -1.0);

		out[0] = (float)plan->re[0];
		out[half] = (float)plan->re[half];

		for (unsigned k = 1; k < half; ++k)
		{
			out[k] = (float)plan->re[k];
			out[n - k] = (float)plan->im[k];
		}
	}
	else
	{
		// Rebuild the full complex spectrum from the halfcomplex layout.
		// Bin k sits at reversed[k] in the working arrays only after the
		// permutation below, so unpack into natural order first via a
		// temporary use of re/im, then permute.
		double *re = plan->re;
		double *im = plan->im;

		// Use the arrays as natural-order scratch, then copy into
		// bit-reversed order. n can be large (16384) but this is a first
		// pass; do the permutation with a second pass over the same arrays
		// by swapping. Simpler: write natural order into re/im, then
		// reorder in place.
		re[0] = in[0];
		im[0] = 0.0;
		re[half] = in[half];
		im[half] = 0.0;

		for (unsigned k = 1; k < half; ++k)
		{
			const double real = in[k];
			const double imaginary = in[n - k];

			re[k] = real;
			im[k] = imaginary;
			re[n - k] = real;
			im[n - k] = -imaginary;
		}

		for (unsigned i = 0; i < n; ++i)
		{
			const unsigned j = plan->reversed[i];

			if (j > i)
			{
				const double tr = re[i];
				const double ti = im[i];

				re[i] = re[j];
				im[i] = im[j];
				re[j] = tr;
				im[j] = ti;
			}
		}

		Transform(plan, 1.0);

		for (unsigned i = 0; i < n; ++i)
			out[i] = (float)re[i];
	}
}

