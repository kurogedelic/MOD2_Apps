#ifndef MOD2_VIDEO_H
#define MOD2_VIDEO_H
#include <stdint.h>
#include <stddef.h>
enum { W=320,H=240,LINES=262,ACTIVE_LINE=22,LINE_BITS=4768,
       WORDS=LINE_BITS/32,ACTIVE_BIT=800,PIX_BITS=12,WHITE=8 };
typedef uint8_t Frame[H][W];
void video_init(void);
void video_line(uint32_t dst[WORDS], unsigned line, const uint8_t *pixels);
void video_decode(const uint32_t src[WORDS], uint8_t pixels[W], int32_t *filter);
void video_pattern(Frame f);
#endif
