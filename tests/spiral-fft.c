/* Compare SpiralFFT with a naive DFT, and with FFTW R2HC/HC2R when
 * SPIRAL_FFT_HAVE_FFTW is defined. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "SpiralFFT.h"

#ifdef SPIRAL_FFT_HAVE_FFTW
#include <fftw3.h>
#endif

static unsigned rng = 1;

static float frand(void)
{
	rng = rng * 1664525u + 1013904223u;
	return (float)((rng >> 8) & 0xffffff) / (float)0x800000 - 1.0f;
}

static double db(double err, double ref)
{
	if (err <= 0.0)
		return -999.0;
	if (ref <= 0.0)
		ref = 1.0;
	return 20.0 * log10(err / ref);
}

static void naive_r2hc(unsigned n, const float *in, double *out)
{
	const double pi = 3.14159265358979323846;
	unsigned k, i;

	for (k = 0; k <= n / 2; ++k)
	{
		double re = 0.0, im = 0.0;
		for (i = 0; i < n; ++i)
		{
			double a = -2.0 * pi * (double)k * (double)i / (double)n;
			re += (double)in[i] * cos(a);
			im += (double)in[i] * sin(a);
		}
		if (k == 0 || k == n / 2)
			out[k] = re;
		else
		{
			out[k] = re;
			out[n - k] = im;
		}
	}
}

static int failures = 0;

static void check_size(unsigned n)
{
	float *in = (float *)malloc(n * sizeof(float));
	float *ours = (float *)malloc(n * sizeof(float));
	float *back = (float *)malloc(n * sizeof(float));
	double *naive = (double *)malloc(n * sizeof(double));
	SpiralFFTPlan *sr = SpiralFFTPlanForward(n);
	SpiralFFTPlan *si = SpiralFFTPlanInverse(n);
	unsigned trial;
	double max_fwd_naive = 0, max_round = 0, peak_fwd = 0;
#ifdef SPIRAL_FFT_HAVE_FFTW
	float *fftw_out = (float *)fftwf_malloc(n * sizeof(float));
	float *back_fftw = (float *)fftwf_malloc(n * sizeof(float));
	fftwf_plan pr = fftwf_plan_r2r_1d((int)n, in, fftw_out, FFTW_R2HC, FFTW_ESTIMATE);
	fftwf_plan pi = fftwf_plan_r2r_1d((int)n, fftw_out, back_fftw, FFTW_HC2R, FFTW_ESTIMATE);
	double max_fwd_fftw = 0, max_inv_fftw = 0;
#endif

	for (trial = 0; trial < 3; ++trial)
	{
		unsigned i;
		for (i = 0; i < n; ++i)
		{
			if (trial == 0)
				in[i] = frand();
			else if (trial == 1)
				in[i] = (float)sin(2.0 * 3.14159265358979323846 * 7.0 * (double)i / (double)n);
			else
				in[i] = (i == 0) ? 1.0f : 0.0f;
		}

		SpiralFFTExecute(sr, in, ours);
		naive_r2hc(n, in, naive);
		for (i = 0; i < n; ++i)
		{
			double en = fabs((double)ours[i] - naive[i]);
			if (en > max_fwd_naive) max_fwd_naive = en;
			if (fabs(naive[i]) > peak_fwd) peak_fwd = fabs(naive[i]);
		}

#ifdef SPIRAL_FFT_HAVE_FFTW
		fftwf_execute(pr);
		for (i = 0; i < n; ++i)
		{
			double ef = fabs((double)ours[i] - (double)fftw_out[i]);
			if (ef > max_fwd_fftw) max_fwd_fftw = ef;
		}
		fftwf_execute(pi);
		SpiralFFTExecute(si, fftw_out, back);
		for (i = 0; i < n; ++i)
		{
			double ei = fabs((double)back[i] - (double)back_fftw[i]);
			double er = fabs((double)back[i] / (double)n - (double)in[i]);
			if (ei > max_inv_fftw) max_inv_fftw = ei;
			if (er > max_round) max_round = er;
		}
#else
		SpiralFFTExecute(si, ours, back);
		for (i = 0; i < n; ++i)
		{
			double er = fabs((double)back[i] / (double)n - (double)in[i]);
			if (er > max_round) max_round = er;
		}
#endif
	}

#ifdef SPIRAL_FFT_HAVE_FFTW
	printf("n=%u fwd vs FFTW max %.3g (%.1f dB) fwd vs DFT %.3g inv vs FFTW %.3g roundtrip/n %.3g\n",
	       n, max_fwd_fftw, db(max_fwd_fftw, peak_fwd), max_fwd_naive, max_inv_fftw, max_round);
	if (max_fwd_fftw > 2e-4 * (peak_fwd > 1.0 ? peak_fwd : 1.0) ||
	    max_inv_fftw > 2e-3 * (double)n)
	{
		printf("FAIL n=%u FFTW comparison\n", n);
		failures++;
	}
#else
	printf("n=%u fwd vs DFT %.3g (%.1f dB) roundtrip/n %.3g\n",
	       n, max_fwd_naive, db(max_fwd_naive, peak_fwd), max_round);
#endif

	if (max_fwd_naive > 2e-4 * (peak_fwd > 1.0 ? peak_fwd : 1.0) || max_round > 2e-4)
	{
		printf("FAIL n=%u\n", n);
		failures++;
	}

	SpiralFFTDestroyPlan(sr);
	SpiralFFTDestroyPlan(si);
	free(in);
	free(ours);
	free(back);
	free(naive);
#ifdef SPIRAL_FFT_HAVE_FFTW
	fftwf_destroy_plan(pr);
	fftwf_destroy_plan(pi);
	fftwf_free(fftw_out);
	fftwf_free(back_fftw);
#endif
}

int main(void)
{
	unsigned sizes[] = {2, 8, 128, 256, 1024, 2048, 4096, 8192, 16384};
	unsigned i;

	for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
		check_size(sizes[i]);

	if (SpiralFFTPlanForward(1000) != NULL || SpiralFFTPlanForward(1) != NULL)
	{
		printf("FAIL unsupported size accepted\n");
		failures++;
	}

	if (failures)
		printf("%d FFT checks failed\n", failures);
	else
		printf("All SpiralFFT checks passed\n");
	return failures ? 1 : 0;
}
