#ifndef PS2L_TEXT_H
#define PS2L_TEXT_H

#include <tamtypes.h>

typedef enum {
    GFX_ALIGN_LEFT = 0,
    GFX_ALIGN_CENTER,
    GFX_ALIGN_RIGHT
} GfxAlign;

void gfx_text(float x, float y, float scale, u64 color, GfxAlign align, const char *s);

#endif
