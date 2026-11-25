#include "gfx/shapes.h"
#include "gfx/gs.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define CORNER_SEGS 8

void gfx_fill_rect(float x, float y, float w, float h, int z, u64 color)
{
    gsKit_prim_sprite(gfx_gs(), x, y, x + w, y + h, z, color);
}

static void corner_fan(float cx, float cy, float r, float a0, float a1, int z, u64 color)
{
    float v[(CORNER_SEGS + 2) * 2];
    int i;

    v[0] = cx;
    v[1] = cy;
    for (i = 0; i <= CORNER_SEGS; i++) {
        float t = (float)i / (float)CORNER_SEGS;
        float a = a0 + (a1 - a0) * t;
        v[(i + 1) * 2] = cx + cosf(a) * r;
        v[(i + 1) * 2 + 1] = cy + sinf(a) * r;
    }
    gsKit_prim_triangle_fan(gfx_gs(), v, CORNER_SEGS + 2, z, color);
}

void gfx_fill_round_rect(float x, float y, float w, float h, float r, int z, u64 color)
{
    if (r < 1.0f) {
        gfx_fill_rect(x, y, w, h, z, color);
        return;
    }
    if (r * 2.0f > w)
        r = w * 0.5f;
    if (r * 2.0f > h)
        r = h * 0.5f;

    /* Faixa do meio (largura total menos cantos, altura completa). */
    gfx_fill_rect(x + r, y, w - 2.0f * r, h, z, color);
    /* Faixas laterais (sem os cantos). */
    gfx_fill_rect(x, y + r, r, h - 2.0f * r, z, color);
    gfx_fill_rect(x + w - r, y + r, r, h - 2.0f * r, z, color);

    /* Y cresce para baixo; sin negativo aponta para cima no ecrã. */
    corner_fan(x + r, y + r, r, (float)M_PI, (float)M_PI * 1.5f, z, color);
    corner_fan(x + w - r, y + r, r, (float)M_PI * 1.5f, (float)M_PI * 2.0f, z, color);
    corner_fan(x + w - r, y + h - r, r, 0.0f, (float)M_PI * 0.5f, z, color);
    corner_fan(x + r, y + h - r, r, (float)M_PI * 0.5f, (float)M_PI, z, color);
}

void gfx_round_rect_bordered(float x, float y, float w, float h, float r,
                             float border, int z, u64 fill, u64 border_color)
{
    gfx_fill_round_rect(x, y, w, h, r, z, border_color);
    gfx_fill_round_rect(x + border, y + border, w - 2.0f * border, h - 2.0f * border,
                        r > border ? r - border : 0.0f, z, fill);
}
