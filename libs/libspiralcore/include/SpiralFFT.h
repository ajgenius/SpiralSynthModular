// SPDX-License-Identifier: GPL-2.0-or-later
// SpiralFFT: single-precision real FFTs laid out like FFTW's real-to-real
// halfcomplex transforms, so the bundled SWH plugins that call FFTW can use
// this instead.
//
// Forward (R2HC), for real input x[0..n-1]:
//   out[0]       = Re X[0]            (DC)
//   out[k]       = Re X[k]            for 1 <= k < n/2
//   out[n-k]     = Im X[k]            for 1 <= k < n/2
//   out[n/2]     = Re X[n/2]          (Nyquist, n even)
// Inverse (HC2R) reads that layout and writes real output, unnormalized:
// HC2R(R2HC(x)) == n * x, as with FFTW.
//
// n must be a power of two, at least 2. Input and output may be the same
// array. Plans are not safe to execute from two threads at once.

#ifndef SPIRAL_FFT_H
#define SPIRAL_FFT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SpiralFFTPlan SpiralFFTPlan;

// NULL when n is not a supported size or memory runs out.
SpiralFFTPlan *SpiralFFTPlanForward(unsigned n);
SpiralFFTPlan *SpiralFFTPlanInverse(unsigned n);

void SpiralFFTExecute(const SpiralFFTPlan *plan, const float *in, float *out);
void SpiralFFTDestroyPlan(SpiralFFTPlan *plan);

// Remember the arrays a plan was made for, so a caller that executes the
// plan without passing arrays again (FFTW 3's fftwf_execute) can find them.
void SpiralFFTBindPlan(SpiralFFTPlan *plan, const float *in, float *out);
const float *SpiralFFTPlanInput(const SpiralFFTPlan *plan);
float *SpiralFFTPlanOutput(const SpiralFFTPlan *plan);

unsigned SpiralFFTPlanSize(const SpiralFFTPlan *plan);

#ifdef __cplusplus
}
#endif

#endif
