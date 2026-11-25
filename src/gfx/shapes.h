#ifndef PS2L_SHAPES_H
#define PS2L_SHAPES_H

#include <tamtypes.h>

void gfx_fill_rect(float x, float y, float w, float h, int z, u64 color);

/* Retângulo arredondado: sprites no miolo + fans nos cantos. */
void gfx_fill_round_rect(float x, float y, float w, float h, float r, int z, u64 color);

/* Borda: desenha um rect maior na cor da borda e o miolo por cima. */
void gfx_round_rect_bordered(float x, float y, float w, float h, float r,
                             float border, int z, u64 fill, u64 border_color);

#endif
