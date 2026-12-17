#ifndef MOD2_RENDER_H
#define MOD2_RENDER_H
#include "video.h"
#include "dsp.h"
enum { MODE_PATTERN, MODE_SCOPE, MODE_STRATA, MODE_SPECTRUM, MODE_COUNT };
typedef struct { int16_t history[16][W]; unsigned head; } RenderState;
void render(Frame f,RenderState *state,unsigned mode,const int16_t *samples,
            unsigned count,unsigned time,unsigned gain,const uint32_t *power);
#endif
