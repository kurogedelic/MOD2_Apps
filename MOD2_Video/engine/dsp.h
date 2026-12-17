#ifndef MOD2_DSP_H
#define MOD2_DSP_H
#include <stdint.h>
#define FFT_N 1024
#define FFT_BINS (FFT_N/2)
typedef struct { int16_t re[FFT_N], im[FFT_N]; } FFTWork;
void fft_q15(const int16_t input[FFT_N],uint32_t power[FFT_BINS],FFTWork *w);
int16_t sine_q15(unsigned phase);
#endif
