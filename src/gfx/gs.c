#include "gfx/gs.h"
#include "gfx/theme.h"
#include "util/log.h"

#include <dmaKit.h>
#include <stdio.h>

static GSGLOBAL *s_gs;
static GSFONTM *s_font;

int gfx_init(void)
{
    s_gs = gsKit_init_global();
    if (!s_gs) {
        log_error("gsKit_init_global falhou");
        return -1;
    }

    /* Autodetecta NTSC 640x448 ou PAL 640x512. Z desligado: UI 2D. */
    s_gs->ZBuffering = GS_SETTING_OFF;
    s_gs->PrimAlphaEnable = GS_SETTING_ON;

    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);

    gsKit_init_screen(s_gs);
    gsKit_mode_switch(s_gs, GS_ONESHOT);

    s_font = gsKit_init_fontm();
    if (s_font) {
        gsKit_fontm_upload(s_gs, s_font);
        s_font->Spacing = 0.92f;
        s_font->Align = GSKIT_FALIGN_LEFT;
    } else {
        log_warn("FONTM indisponivel (PS2 muito antigo); texto pode falhar");
    }

    log_info("GS %dx%d mode=%d", s_gs->Width, s_gs->Height, s_gs->Mode);
    return 0;
}

void gfx_begin_frame(void)
{
    gsKit_clear(s_gs, THEME_BG);
}

void gfx_end_frame(void)
{
    gsKit_queue_exec(s_gs);
    gsKit_sync_flip(s_gs);
    gsKit_TexManager_nextFrame(s_gs);
}

GSGLOBAL *gfx_gs(void)
{
    return s_gs;
}

GSFONTM *gfx_font(void)
{
    return s_font;
}

int gfx_width(void)
{
    return s_gs ? s_gs->Width : 640;
}

int gfx_height(void)
{
    return s_gs ? s_gs->Height : 448;
}

float gfx_safe_x(void)
{
    return gfx_width() * 0.05f;
}

float gfx_safe_y(void)
{
    return gfx_height() * 0.05f;
}
