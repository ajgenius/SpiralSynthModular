// SPDX-License-Identifier: GPL-2.0-or-later
// The handful of single-precision FFTW 3 names the bundled SWH FFT plugins
// use, mapped onto SpiralFFT. Include this instead of <fftw3.h> when
// SPIRAL_FFT is defined. Only R2HC and HC2R plans are supported.

#ifndef SPIRAL_FFTW_COMPAT_H
#define SPIRAL_FFTW_COMPAT_H

#include <stdlib.h>
#include "SpiralFFT.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef SpiralFFTPlan *fftwf_plan;
typedef float fftw_real;

typedef enum
{
	FFTW_R2HC = 0,
	FFTW_HC2R = 1
} fftw_r2r_kind;

#define FFTW_MEASURE 0
#define FFTW_ESTIMATE 64
#define FFTW_PATIENT 32

static inline void *fftwf_malloc(size_t size)
{
	return malloc(size);
}

static inline void fftwf_free(void *p)
{
	free(p);
}

static inline fftwf_plan fftwf_plan_r2r_1d(int n, float *in, float *out,
                                           fftw_r2r_kind kind, unsigned flags)
{
	SpiralFFTPlan *plan;

	(void)flags;

	if (n < 2)
		return NULL;

	plan = (kind == FFTW_HC2R) ? SpiralFFTPlanInverse((unsigned)n)
	                           : SpiralFFTPlanForward((unsigned)n);

	if (plan)
		SpiralFFTBindPlan(plan, in, out);

	return plan;
}

static inline void fftwf_execute(const fftwf_plan plan)
{
	const float *in;
	float *out;

	if (!plan)
		return;

	in = SpiralFFTPlanInput(plan);
	out = SpiralFFTPlanOutput(plan);
	SpiralFFTExecute(plan, in, out);
}

static inline void fftwf_destroy_plan(fftwf_plan plan)
{
	SpiralFFTDestroyPlan(plan);
}

#ifdef __cplusplus
}
#endif

#endif
