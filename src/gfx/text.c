#include "gfx/text.h"
#include "gfx/gs.h"

void gfx_text(float x, float y, float scale, u64 color, GfxAlign align, const char *s)
{
    GSFONTM *font = gfx_font();
    GSGLOBAL *gs = gfx_gs();
    int saved;

    if (!font || !gs || !s)
        return;

    saved = font->Align;
    if (align == GFX_ALIGN_CENTER)
        font->Align = GSKIT_FALIGN_CENTER;
    else if (align == GFX_ALIGN_RIGHT)
        font->Align = GSKIT_FALIGN_RIGHT;
    else
        font->Align = GSKIT_FALIGN_LEFT;

    gsKit_fontm_print_scaled(gs, font, x, y, 8, scale, color, (char *)s);
    font->Align = saved;
}
