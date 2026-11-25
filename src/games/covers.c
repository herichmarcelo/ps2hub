#include "games/covers.h"
#include "gfx/gs.h"
#include "gfx/shapes.h"
#include "gfx/text.h"
#include "gfx/theme.h"
#include "util/lru.h"
#include "util/log.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define DISC_SEGS 16

static LRUCache s_cover_cache;

void covers_init(void)
{
    lru_init(&s_cover_cache, gfx_gs(), LRU_MAX_ITEMS);
}

/* Desenha um círculo preenchido usando gsKit_prim_triangle_fan */
static void draw_circle(float cx, float cy, float r, int z, u64 color)
{
    float v[(DISC_SEGS + 2) * 2];
    int i;

    v[0] = cx;
    v[1] = cy;
    for (i = 0; i <= DISC_SEGS; i++) {
        float a = ((float)i / (float)DISC_SEGS) * (float)M_PI * 2.0f;
        v[(i + 1) * 2] = cx + cosf(a) * r;
        v[(i + 1) * 2 + 1] = cy + sinf(a) * r;
    }
    gsKit_prim_triangle_fan(gfx_gs(), v, DISC_SEGS + 2, z, color);
}

static void draw_placeholder(const GameItem *game, float x, float y, float w, float h)
{
    u64 bg_color, border_color, disc_outer, disc_inner, badge_bg;
    const char *plat_text;
    float cx = x + w * 0.5f;
    float cy = y + h * 0.44f;
    float r_disc = w * 0.28f;
    float r_hole = r_disc * 0.30f;

    if (game && game->platform == PLATFORM_PS1) {
        bg_color = GS_SETREG_RGBAQ(0x1A, 0x1E, 0x28, 0x00, 0x00);
        border_color = GS_SETREG_RGBAQ(0x35, 0x3D, 0x4F, 0x00, 0x00);
        badge_bg = GS_SETREG_RGBAQ(0x4F, 0x57, 0x68, 0x00, 0x00);
        plat_text = "PS1";
    } else {
        bg_color = GS_SETREG_RGBAQ(0x10, 0x1B, 0x33, 0x00, 0x00);
        border_color = GS_SETREG_RGBAQ(0x23, 0x38, 0x63, 0x00, 0x00);
        badge_bg = GS_SETREG_RGBAQ(0x1B, 0x48, 0xB0, 0x00, 0x00);
        plat_text = "PS2";
    }

    disc_outer = GS_SETREG_RGBAQ(0x7D, 0x8C, 0xA8, 0x00, 0x00);
    disc_inner = GS_SETREG_RGBAQ(0x9E, 0xAD, 0xCC, 0x00, 0x00);

    /* Corpo da capa */
    gfx_round_rect_bordered(x, y, w, h, 6.0f, 1.5f, 2, bg_color, border_color);

    /* Etiqueta da plataforma no topo */
    gfx_fill_round_rect(x + 4.0f, y + 4.0f, w - 8.0f, 14.0f, 3.0f, 3, badge_bg);
    gfx_text(cx, y + 5.0f, 0.30f, THEME_TEXT_WHITE, GFX_ALIGN_CENTER, plat_text);

    /* Disco estilizado */
    draw_circle(cx, cy, r_disc, 3, disc_outer);
    draw_circle(cx, cy, r_disc * 0.70f, 4, disc_inner);
    draw_circle(cx, cy, r_hole, 5, bg_color);

    /* ID do jogo na parte inferior */
    if (game && game->game_id[0] != '\0') {
        gfx_text(cx, y + h - 16.0f, 0.28f, THEME_TEXT_SEC, GFX_ALIGN_CENTER, game->game_id);
    }
}

void covers_draw(const GameItem *game, float x, float y, float w, float h)
{
    if (!game)
        return;

    LRUNode *node = lru_get(&s_cover_cache, game->game_id);

    /* Se a textura estiver carregada no cache LRU, desenha o sprite texturizado */
    if (node && node->is_loaded) {
        gsKit_prim_sprite_texture(gfx_gs(), &node->texture,
                                  x, y, 0.0f, 0.0f,
                                  x + w, y + h, (float)node->texture.Width, (float)node->texture.Height,
                                  2, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x00));
        return;
    }

    /* Fallback para o placeholder estilizado */
    draw_placeholder(game, x, y, w, h);
}
