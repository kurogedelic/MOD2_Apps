#include "render.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned bit(uint32_t *w,unsigned i){return (w[i/32]>>(i%32))&1;}
static unsigned ones(uint32_t *w,unsigned start,unsigned n){
    unsigned s=0;for(unsigned i=start;i<start+n;i++)s+=bit(w,i);return s;
}
int main(void){
    uint32_t words[WORDS]; uint8_t pixels[W],decoded[W]; int32_t rc=0;
    video_init();
    for(unsigned l=0;l<LINES;l++){
        for(unsigned x=0;x<W;x++)pixels[x]=x%9;
        video_line(words,l,pixels);
        if(l<9){
            unsigned width=l>=3&&l<6?2032:176;
            assert(!ones(words,0,width));
            assert(!ones(words,LINE_BITS/2,width));
        }else assert(!ones(words,0,352));
        if(l>=ACTIVE_LINE)
            for(unsigned x=0;x<W;x++)assert(ones(words,ACTIVE_BIT+x*12,12)==4+x%9);
        video_decode(words,decoded,&rc);
    }
    for(unsigned g=0;g<=8;g++){
        memset(pixels,g,W);video_line(words,ACTIVE_LINE,pixels);
        video_decode(words,decoded,&rc);
        int expected=(int)(g*255/8);
        assert(decoded[W/2]>=expected-12&&decoded[W/2]<=expected+12);
    }
    static int16_t signal[FFT_N*2]; static FFTWork work; static uint32_t p[FFT_BINS];
    for(unsigned i=0;i<FFT_N*2;i++)signal[i]=sine_q15(i*32)/2;
    fft_q15(signal,p,&work);
    unsigned peak=1;for(unsigned i=2;i<FFT_BINS;i++)if(p[i]>p[peak])peak=i;
    assert(peak==32);assert(p[peak]>1000000u);
    memset(signal,0,sizeof signal);fft_q15(signal,p,&work);
    for(unsigned i=0;i<FFT_BINS;i++)assert(p[i]==0);
    signal[FFT_N/2]=32767;fft_q15(signal,p,&work);
    for(unsigned i=0;i<FFT_BINS;i++)assert(p[i]>0);
    static Frame f; static RenderState s;
    for(unsigned mode=0;mode<MODE_COUNT;mode++)render(f,&s,mode,signal,FFT_N*2,2048,2048,p);
    puts("PASS: line timing, vertical pulses, every pixel density, RC grayscale, FFT bin and silence, all render modes");
    return 0;
}
