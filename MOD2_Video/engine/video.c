#include "video.h"
#include <string.h>

/* 75 MHz / 4768 = 15729.87 Hz, 262 lines = 60.0377 Hz.
   LSB first. 0 V sync, nominal black 1/3, white full scale.
   Restart the density accumulator per pixel (exact rational density). */
static uint16_t lut[9];
static uint32_t blank[WORDS], vertical[9][WORDS];

static uint16_t density(unsigned n) {
    unsigned acc=0; uint16_t bits=0;
    for(unsigned b=0;b<12;b++) {
        acc+=n;
        if(acc>=12) { acc-=12; bits|=(uint16_t)(1u<<b); }
    }
    return bits;
}
static void span(uint32_t *d,unsigned start,unsigned end,unsigned n) {
    unsigned acc=0;
    for(unsigned i=start;i<end;i++) {
        acc+=n;
        if(acc>=12) {acc-=12; d[i/32]|=1u<<(i%32);}
    }
}
void video_init(void) {
    for(unsigned i=0;i<=WHITE;i++) lut[i]=density(i+4);
    memset(blank,0,sizeof blank);
    span(blank,352,LINE_BITS,4);
    for(unsigned l=0;l<9;l++) {
        memset(vertical[l],0,sizeof vertical[l]);
        for(unsigned h=0;h<2;h++) {
            unsigned s=h*(LINE_BITS/2), e=s+LINE_BITS/2;
            /* Six short equalization pulses, six broad sync pulses, six short. */
            unsigned pulse=(l>=3 && l<6)?2032:176;
            span(vertical[l],s+pulse,e,4);
        }
    }
}
void video_line(uint32_t dst[WORDS],unsigned line,const uint8_t *p) {
    if(line<9) { memcpy(dst,vertical[line],sizeof blank); return; }
    memcpy(dst,blank,sizeof blank);
    if(line<ACTIVE_LINE || line>=ACTIVE_LINE+H || !p) return;
    uint32_t *d=dst+ACTIVE_BIT/32;
    for(unsigned x=0;x<W;x+=8) {
        uint32_t v[8];
        for(unsigned i=0;i<8;i++) v[i]=lut[p[x+i]>WHITE?WHITE:p[x+i]];
        *d++=v[0]|(v[1]<<12)|(v[2]<<24);
        *d++=(v[2]>>8)|(v[3]<<4)|(v[4]<<16)|(v[5]<<28);
        *d++=(v[5]>>4)|(v[6]<<8)|(v[7]<<20);
    }
}
/* Integer one-pole model: approx 180R || 75R and 560pF,
   alpha ~= 0.36 at 75 MHz. Box aperture models TV pixel integration.
   This is not a TV sync PLL or analog bench measurement. */
void video_decode(const uint32_t src[WORDS],uint8_t pixels[W],int32_t *filter) {
    int32_t f=*filter, sum=0;
    for(unsigned b=0;b<LINE_BITS;b++) {
        int32_t target=((src[b/32]>>(b%32))&1u)?65536:0;
        f+=(target-f)*92/256;
        if(b>=ACTIVE_BIT && b<ACTIVE_BIT+W*PIX_BITS) {
            unsigned q=b-ACTIVE_BIT;
            sum+=f;
            if(q%PIX_BITS==PIX_BITS-1) {
                int32_t y=(sum/PIX_BITS-21845)*255/43691;
                pixels[q/PIX_BITS]=(uint8_t)(y<0?0:y>255?255:y);
                sum=0;
            }
        }
    }
    *filter=f;
}
void video_pattern(Frame f) {
    for(unsigned y=0;y<H;y++) for(unsigned x=0;x<W;x++)
        f[y][x]=(uint8_t)(y< H/2? x*9/W: ((x/16+y/16)&1u)?WHITE:0);
}
