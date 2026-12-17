#include "render.h"
static Frame fb;
static FFTWork work;
static RenderState state;
static uint32_t power[FFT_BINS];
/* Used by SDL2 desktop viewer and tests. Every line passes the real PDM encoder. */
void preview_init(void){video_init();}
void preview_frame(const int16_t *audio,unsigned mode,unsigned time,unsigned gain,uint8_t *out){
    uint32_t bits[WORDS]; uint8_t scan[W]; int32_t filter=0;
    fft_q15(audio+FFT_N,power,&work);
    render(fb,&state,mode,audio,FFT_N*2,time,gain,power);
    for(unsigned l=0;l<LINES;l++){
        video_line(bits,l,l>=ACTIVE_LINE?fb[l-ACTIVE_LINE]:0);
        video_decode(bits,scan,&filter);
        if(l>=ACTIVE_LINE)for(unsigned x=0;x<W;x++)out[(l-ACTIVE_LINE)*W+x]=scan[x];
    }
}
