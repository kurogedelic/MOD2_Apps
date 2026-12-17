#include "dsp.h"
static const int16_t sine[1024]={
#include "sine.inc"
};
int16_t sine_q15(unsigned phase) {return sine[phase&1023];}
static int16_t sat(int32_t x){return (int16_t)(x>32767?32767:x< -32768?-32768:x);}
static int32_t mul(int32_t a,int32_t b){return (a*b)/32768;}
void fft_q15(const int16_t input[FFT_N],uint32_t power[FFT_BINS],FFTWork *w) {
    unsigned j=0;
    for(unsigned i=0;i<FFT_N;i++){
        int32_t window=(32767-sine_q15(i+256))/2;
        w->re[j]=(int16_t)mul(input[i],window); w->im[j]=0;
        unsigned bit=FFT_N/2;
        while(bit && (j&bit)){j^=bit;bit>>=1;} j^=bit;
    }
    for(unsigned span=2;span<=FFT_N;span*=2){
        unsigned half=span/2;
        for(unsigned k=0;k<half;k++){
            unsigned phase=k*FFT_N/span;
            int32_t c=sine_q15(phase+256),s=-sine_q15(phase);
            for(unsigned i=k;i<FFT_N;i+=span){
                unsigned b=i+half;
                int32_t re=mul(w->re[b],c)-mul(w->im[b],s);
                int32_t im=mul(w->re[b],s)+mul(w->im[b],c);
                int32_t ar=w->re[i],ai=w->im[i];
                w->re[i]=sat((ar+re)/2);w->im[i]=sat((ai+im)/2);
                w->re[b]=sat((ar-re)/2);w->im[b]=sat((ai-im)/2);
            }
        }
    }
    for(unsigned i=0;i<FFT_BINS;i++){
        int32_t r=w->re[i],im=w->im[i];
        power[i]=(uint32_t)((int64_t)r*r+(int64_t)im*im);
    }
}
