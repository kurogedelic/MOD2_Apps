#include "render.h"
#include <string.h>
static void pixel(Frame f,int x,int y,uint8_t v){
    if(x>=0 && x<W && y>=0 && y<H && f[y][x]<v) f[y][x]=v;
}
static void trace(Frame f,int x,int a,int b,uint8_t v){
    if(a>b){int t=a;a=b;b=t;}
    if(a<0)a=0;
    if(b>=H)b=H-1;
    for(int y=a;y<=b;y++)pixel(f,x,y,v);
}
static int coord(int16_t v,unsigned gain,int height){
    return (int)((int64_t)v*(int32_t)(gain+256)*height/(4096*32768));
}
void render(Frame f,RenderState *s,unsigned mode,const int16_t *in,
            unsigned n,unsigned time,unsigned gain,const uint32_t *power){
    if(mode==MODE_PATTERN){video_pattern(f);return;}
    memset(f,0,sizeof(Frame));
    if(mode==MODE_SPECTRUM){
        for(unsigned b=0;b<48;b++){
            unsigned lo=1+b*b*510/(48*48),hi=1+(b+1)*(b+1)*510/(48*48);
            if(hi<=lo)hi=lo+1;
            uint32_t p=0;for(unsigned i=lo;i<hi;i++)if(power[i]>p)p=power[i];
            unsigned log=0;while(p>1){p>>=1;log++;}
            unsigned height=log*8;if(height>H-12)height=H-12;
            for(unsigned x=b*W/48+1;x<(b+1)*W/48-1;x++)
                for(unsigned y=H-4-height;y<H-4;y++)f[y][x]=WHITE;
        }return;
    }
    if(n<65)return;
    unsigned span=64+time*(n-65)/4095;
    if(span>n)span=n;
    unsigned start=n-span;
    /* Find a rising zero crossing before the latest available window. */
    for(unsigned i=start;i>0;i--)if(in[i-1]<0&&in[i]>=0){start=i;break;}
    unsigned row=s->head++&15;
    for(unsigned x=0;x<W;x++)s->history[row][x]=in[start+x*(span-1)/(W-1)];
    if(mode==MODE_SCOPE){
        for(int x=0;x<W;x++)pixel(f,x,H/2,1);
        int last=H/2;
        for(int x=0;x<W;x++){
            int y=H/2-coord(s->history[row][x],gain,H/2);
            trace(f,x,x?last:y,y,WHITE);last=y;
        }
    } else {
        for(unsigned a=0;a<16;a++){
            int base=H-17-(int)a*13,last=base;
            for(int x=0;x<W;x++){
                int y=base-coord(s->history[(row+16-a)&15][x],gain,32);
                trace(f,x,x?last:y,y,(uint8_t)(8-a/2));last=y;
            }
        }
    }
}
