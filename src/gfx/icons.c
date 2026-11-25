#include "gfx/icons.h"
#include "gfx/gs.h"
#include "gfx/shapes.h"

static void line(float x0, float y0, float x1, float y1, u64 color)
{
    gsKit_prim_line(gfx_gs(), x0, y0, x1, y1, 6, color);
}

static void icon_games(float cx, float cy, float s, u64 c)
{
    float w = s * 0.72f;
    float h = s * 0.44f;
    float x = cx - w * 0.5f;
    float y = cy - h * 0.5f;

    /* Contorno do gamepad em traço com cantos chanfrados */
    line(x + 3.0f, y, x + w - 3.0f, y, c);
    line(x + w, y + 3.0f, x + w, y + h - 3.0f, c);
    line(x + 3.0f, y + h, x + w - 3.0f, y + h, c);
    line(x, y + 3.0f, x, y + h - 3.0f, c);
    line(x, y + 3.0f, x + 3.0f, y, c);
    line(x + w - 3.0f, y, x + w, y + 3.0f, c);
    line(x + w, y + h - 3.0f, x + w - 3.0f, y + h, c);
    line(x + 3.0f, y + h, x, y + h - 3.0f, c);

    /* D-pad */
    gfx_fill_rect(x + w * 0.16f, y + h * 0.38f, w * 0.20f, h * 0.24f, 6, c);
    gfx_fill_rect(x + w * 0.22f, y + h * 0.20f, w * 0.08f, h * 0.60f, 6, c);

    /* 4 Botões da direita */
    gfx_fill_rect(x + w * 0.72f, y + h * 0.22f, 3.0f, 3.0f, 6, c);
    gfx_fill_rect(x + w * 0.82f, y + h * 0.42f, 3.0f, 3.0f, 6, c);
    gfx_fill_rect(x + w * 0.72f, y + h * 0.62f, 3.0f, 3.0f, 6, c);
    gfx_fill_rect(x + w * 0.62f, y + h * 0.42f, 3.0f, 3.0f, 6, c);
}

static void icon_apps(float cx, float cy, float s, u64 c)
{
    float g = s * 0.18f;
    float gap = s * 0.08f;
    float x0 = cx - (g * 1.5f + gap);
    float y0 = cy - (g * 1.5f + gap);
    int i, j;

    for (j = 0; j < 3; j++) {
        for (i = 0; i < 3; i++) {
            gfx_fill_round_rect(x0 + i * (g + gap), y0 + j * (g + gap), g, g, 2.0f, 6, c);
        }
    }
}

static void icon_store(float cx, float cy, float s, u64 c)
{
    float x = cx - s * 0.28f;
    float y = cy - s * 0.08f;
    float w = s * 0.56f;
    float h = s * 0.42f;

    /* Corpo da sacola em traço com cantos chanfrados */
    line(x + 2.0f, y, x + w - 2.0f, y, c);
    line(x + w, y + 2.0f, x + w, y + h - 2.0f, c);
    line(x + 2.0f, y + h, x + w - 2.0f, y + h, c);
    line(x, y + 2.0f, x, y + h - 2.0f, c);
    line(x, y + 2.0f, x + 2.0f, y, c);
    line(x + w - 2.0f, y, x + w, y + 2.0f, c);
    line(x + w, y + h - 2.0f, x + w - 2.0f, y + h, c);
    line(x + 2.0f, y + h, x, y + h - 2.0f, c);

    /* Alça da sacola */
    line(cx - s * 0.14f, y, cx - s * 0.14f, cy - s * 0.26f, c);
    line(cx + s * 0.14f, y, cx + s * 0.14f, cy - s * 0.26f, c);
    line(cx - s * 0.14f, cy - s * 0.26f, cx + s * 0.14f, cy - s * 0.26f, c);
}

static void icon_downloads(float cx, float cy, float s, u64 c)
{
    float top = cy - s * 0.28f;
    line(cx, top, cx, cy + s * 0.10f, c);
    line(cx, cy + s * 0.10f, cx - s * 0.16f, cy - s * 0.06f, c);
    line(cx, cy + s * 0.10f, cx + s * 0.16f, cy - s * 0.06f, c);
    line(cx - s * 0.24f, cy + s * 0.22f, cx + s * 0.24f, cy + s * 0.22f, c);
}

static void icon_settings(float cx, float cy, float s, u64 c)
{
    float y1 = cy - s * 0.18f;
    float y2 = cy + s * 0.04f;
    float y3 = cy + s * 0.26f;

    line(cx - s * 0.30f, y1, cx + s * 0.30f, y1, c);
    line(cx - s * 0.30f, y2, cx + s * 0.30f, y2, c);
    line(cx - s * 0.30f, y3, cx + s * 0.30f, y3, c);
    gfx_fill_round_rect(cx - s * 0.18f, y1 - 3.0f, 8.0f, 6.0f, 2.0f, 6, c);
    gfx_fill_round_rect(cx + s * 0.06f, y2 - 3.0f, 8.0f, 6.0f, 2.0f, 6, c);
    gfx_fill_round_rect(cx - s * 0.10f, y3 - 3.0f, 8.0f, 6.0f, 2.0f, 6, c);
}

void gfx_icon(IconId id, float cx, float cy, float size, u64 color)
{
    switch (id) {
    case ICON_GAMES:
        icon_games(cx, cy, size, color);
        break;
    case ICON_APPS:
        icon_apps(cx, cy, size, color);
        break;
    case ICON_STORE:
        icon_store(cx, cy, size, color);
        break;
    case ICON_DOWNLOADS:
        icon_downloads(cx, cy, size, color);
        break;
    case ICON_SETTINGS:
        icon_settings(cx, cy, size, color);
        break;
    }
}
