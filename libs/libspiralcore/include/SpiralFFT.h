// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SPIRAL_FFT_H
#define SPIRAL_FFT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SpiralFFTPlan SpiralFFTPlan;

SpiralFFTPlan *SpiralFFTPlanForward(unsigned n);
SpiralFFTPlan *SpiralFFTPlanInverse(unsigned n);

void SpiralFFTExecute(const SpiralFFTPlan *plan, const float *in, float *out);
void SpiralFFTDestroyPlan(SpiralFFTPlan *plan);

void SpiralFFTBindPlan(SpiralFFTPlan *plan, const float *in, float *out);
const float *SpiralFFTPlanInput(const SpiralFFTPlan *plan);
float *SpiralFFTPlanOutput(const SpiralFFTPlan *plan);

unsigned SpiralFFTPlanSize(const SpiralFFTPlan *plan);

#ifdef __cplusplus
}
#endif

#endif
