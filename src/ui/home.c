#include "ui/home.h"
#include "app.h"
#include "games/scan.h"
#include "games/config.h"
#include "games/neutrino.h"
#include "games/popstarter.h"
#include "games/covers_mgr.h"
#include "gfx/cover.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/log.h"

#include <libpad.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static int s_sel = 0;
static int s_filter = 0; /* 0=ALL, 1=PS2, 2=PS1, 3=APPS */
static float s_anim_pos = 0.0f;
static int s_frame_cnt = 0;

static int s_options_open = 0;
static int s_opt_row = 0;
static GameConfig s_current_cfg;
static int s_opt_gc = 0;
static int s_opt_gsm = 0;
static int s_opt_qb = 0;
static const char *s_gc_labels[] = {"Desativado", "GC 1", "GC 2", "GC 3"};
static const char *s_gsm_labels[] = {"Nativo (480i)", "480p", "720p", "1080i", "VGA"};

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x, y, w, 1, rgb);
    gfx_rect(x, y + h - 1, w, 1, rgb);
    gfx_rect(x, y, 1, h, rgb);
    gfx_rect(x + w - 1, y, 1, h, rgb);
}

static int tag(int x, const char *t, int icon, unsigned edge, unsigned ink, int filled)
{
    int pad = (icon != -1) ? 8 + 18 + 6 : 12;
    int w = pad + gfx_text_width(&gfx_font_mono, t) + 12;
    if (filled) {
        gfx_rect(x, 86, w, 26, edge);
        ink = BG;
    } else {
        frame1(x, 86, w, 26, edge);
    }
    if (icon >= 0)
        gfx_icon(icon, x + 8, 90, ink);
    gfx_text(&gfx_font_mono, x + pad, 91, t, ink);
    return x + w + 10;
}

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    const int y = 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float rx[34], ry[34], cx = x - 13, cy = y + 13;
        for (int i = 0; i < 34; i++) {
            rx[i] = cx + 12.0f * cosf(i * 6.28318f / 32.0f);
            ry[i] = cy + 12.0f * sinf(i * 6.28318f / 32.0f);
        }
        gfx_stroke(rx, ry, 34, 1.2f, LABEL);
        gfx_icon(key_icon, (int)cx - 7, (int)cy - 7, ACID);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

void home_init(void)
{
    games_scan_init();
    s_sel = 0;
    s_filter = 0;
    s_anim_pos = 0.0f;
    s_frame_cnt = 0;
    s_options_open = 0;
    s_opt_row = 0;
}

static GamePlatform active_platform_filter(void)
{
    if (s_filter == 1) return PLATFORM_PS2;
    if (s_filter == 2) return PLATFORM_PS1;
    return PLATFORM_ALL;
}

void home_update(float dt)
{
    (void)dt;
    s_frame_cnt++;

    int total = games_get_count(active_platform_filter());
    if (total == 0)
        return;

    if (s_options_open) {
        if (pad_pressed(PAD_UP)) {
            if (s_opt_row > 0) { s_opt_row--; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_opt_row < 3) { s_opt_row++; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_RIGHT) || pad_pressed(PAD_CROSS)) {
            sound_play(SFX_MOVE, 70);
            if (s_opt_row == 0) s_opt_gc = (s_opt_gc + 1) % 4;
            else if (s_opt_row == 1) s_opt_gsm = (s_opt_gsm + 1) % 5;
            else if (s_opt_row == 2) s_opt_qb = !s_opt_qb;
            else if (s_opt_row == 3) {
                if (s_opt_gc == 1) snprintf(s_current_cfg.gc_modes, sizeof(s_current_cfg.gc_modes), "1");
                else if (s_opt_gc == 2) snprintf(s_current_cfg.gc_modes, sizeof(s_current_cfg.gc_modes), "2");
                else if (s_opt_gc == 3) snprintf(s_current_cfg.gc_modes, sizeof(s_current_cfg.gc_modes), "3");
                else s_current_cfg.gc_modes[0] = '\0';

                if (s_opt_gsm == 1) snprintf(s_current_cfg.gsm_mode, sizeof(s_current_cfg.gsm_mode), "480p");
                else if (s_opt_gsm == 2) snprintf(s_current_cfg.gsm_mode, sizeof(s_current_cfg.gsm_mode), "720p");
                else if (s_opt_gsm == 3) snprintf(s_current_cfg.gsm_mode, sizeof(s_current_cfg.gsm_mode), "1080i");
                else if (s_opt_gsm == 4) snprintf(s_current_cfg.gsm_mode, sizeof(s_current_cfg.gsm_mode), "vga");
                else s_current_cfg.gsm_mode[0] = '\0';

                s_current_cfg.fast_boot = s_opt_qb;
                game_config_save(&s_current_cfg);
                sound_play(SFX_CONFIRM, 85);
                s_options_open = 0;
            }
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            sound_play(SFX_PANEL, 70);
            s_options_open = 0;
        }
        return;
    }

    /* Navegacao horizontal no carrossel */
    if (pad_pressed(PAD_LEFT)) {
        if (s_sel > 0) { s_sel--; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }
    if (pad_pressed(PAD_RIGHT)) {
        if (s_sel < total - 1) { s_sel++; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }

    /* L1 e R1 alternam filtros */
    if (pad_pressed(PAD_L1)) {
        s_filter = (s_filter + 3) % 4;
        s_sel = 0;
        sound_play(SFX_PANEL, 70);
    }
    if (pad_pressed(PAD_R1)) {
        s_filter = (s_filter + 1) % 4;
        s_sel = 0;
        sound_play(SFX_PANEL, 70);
    }

    /* Animacao de deslize suave */
    s_anim_pos += ((float)s_sel - s_anim_pos) * 0.25f;

    /* [X] Iniciar jogo */
    if (pad_pressed(PAD_CROSS)) {
        const GameItem *g = games_get_at(active_platform_filter(), s_sel);
        if (g) {
            sound_play(SFX_CONFIRM, 85);
            game_config_load(g->game_id, &s_current_cfg);
            if (g->platform == PLATFORM_PS2) {
                if (s_current_cfg.runner == 1)
                    opl_launch(g, &s_current_cfg);
                else
                    neutrino_launch(g, &s_current_cfg);
            }
            else if (g->platform == PLATFORM_PS1)
                popstarter_launch(g);
        }
    }

    /* [△] Abrir opcoes do Neutrino */
    if (pad_pressed(PAD_TRIANGLE)) {
        const GameItem *g = games_get_at(active_platform_filter(), s_sel);
        if (g) {
            sound_play(SFX_PANEL, 70);
            game_config_load(g->game_id, &s_current_cfg);
            s_opt_gc = (s_current_cfg.gc_modes[0] >= '1' && s_current_cfg.gc_modes[0] <= '3') ? (s_current_cfg.gc_modes[0] - '0') : 0;
            s_opt_gsm = (strcmp(s_current_cfg.gsm_mode, "480p") == 0) ? 1 :
                        (strcmp(s_current_cfg.gsm_mode, "720p") == 0) ? 2 :
                        (strcmp(s_current_cfg.gsm_mode, "1080i") == 0) ? 3 :
                        (strcmp(s_current_cfg.gsm_mode, "vga") == 0) ? 4 : 0;
            s_opt_qb = s_current_cfg.fast_boot;
            s_options_open = 1;
            s_opt_row = 0;
        }
    }

    /* [□] Alternar para Gerenciador wLaunchELF Modern */
    if (pad_pressed(PAD_SQUARE)) {
        sound_play(SFX_PANEL, 70);
        app_goto(SCREEN_FILEMANAGER);
    }
}

/* ─── Cache e Carregamento de Capas (.c16) ────────────────────────────────── */

static void draw_cover_card(const GameItem *g, int x, int y, int w, int h, int is_sel)
{
    /* Se tiver jogo, desenha a capa real via covers_get_texture (funciona para card central e laterais) */
    if (g && g->game_id[0] != '\0') {
        int sq = (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS);
        int tex_w = 0, tex_h = 0;
        void *pix = covers_get_texture(g->game_id, is_sel, sq, &tex_w, &tex_h);

        if (pix) {
            gfx_image(pix, tex_w, tex_h, x, y, w, h);
            frame1(x, y, w, h, is_sel ? 0x3A4150 : 0x232833);
            return;
        }
    }

    int a = 0x80;
    gfx_alpha(a);
    gfx_rect(x, y, w, h, 0x11141A);
    gfx_scissor(x, y, x + w - 1, y + h - 1);

    /* Linhas diagonais estilizas (estilo NULD) */
    for (int d = -h; d < w; d += 14)
        gfx_line(x + d, y + h, x + d + h, y, TEXT, a / 9, a / 9);

    gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);
    gfx_alpha(a);

    /* Barra preta superior oficial PlayStation 2 */
    int top_bar_h = (int)(32.0f * (float)w / 256.0f);
    gfx_rect(x, y, w, top_bar_h, 0x06070A);
    gfx_text(&gfx_font_ui, x + 10, y + 6, (g && g->platform == PLATFORM_PS1) ? "PlayStation" : "PlayStation.2", TEXT);

    if (g) {
        /* Icone e Serial no rodape da capa */
        int ic = (g->platform == PLATFORM_PS1) ? UI_CD_18 : UI_DVD_18;
        gfx_icon(ic, x + 12, y + h - 30, is_sel ? ACID : LABEL);
        if (w >= 160)
            gfx_text(&gfx_font_mono, x + 38, y + h - 28, g->game_id, LABEL);

        /* Titulo central quebrado em ate 2 linhas */
        char t1[28] = {0}, t2[28] = {0};
        snprintf(t1, sizeof(t1), "%.18s", g->title);
        if (strlen(g->title) > 18)
            snprintf(t2, sizeof(t2), "%.18s", g->title + 18);

        int ty = y + h / 2 - 12;
        gfx_text(&gfx_font_ui, x + 16, ty, t1, TEXT);
        if (t2[0])
            gfx_text(&gfx_font_ui, x + 16, ty + 20, t2, TEXT);
    } else {
        /* Slot de drive vazio "No disc" (exatamente como na imagem 3) */
        gfx_icon(UI_DISC_24, x + 16, y + 16, LABEL);
        if (w >= 160)
            gfx_text(&gfx_font_mono, x + 44, y + 18, "DISC", LABEL);
        gfx_text(&gfx_font_ui, x + w / 2 - gfx_text_width(&gfx_font_ui, "No disc") / 2, y + h / 2 - 6, "No disc", TEXT2);
    }

    frame1(x, y, w, h, is_sel ? 0x3A4150 : 0x232833);
}

void home_draw(void)
{
    int total = games_get_count(active_platform_filter());
    const GameItem *sel_game = games_get_at(active_platform_filter(), s_sel);

    /* 1. Fundo Preto OLED com Grid 3D de Perspectiva (NULD floor) */
    splash_floor(s_frame_cnt / 120.0f, TEXT, 0x12);

    /* 2. Topo: Emblema circular ∅, Titulo e Badges */
    splash_mark(92.0f, 73.0f, 24.0f);

    if (sel_game) {
        char title_buf[64];
        snprintf(title_buf, sizeof(title_buf), "%.36s", sel_game->title);
        gfx_text(&gfx_font_title, 140, 34, title_buf, TEXT);

        int bx = 140;
        if (sel_game->game_id[0])
            bx = tag(bx, sel_game->game_id, -1, EDGE, TEXT2, 0);
        bx = tag(bx, (sel_game->platform == PLATFORM_PS1) ? "CD" : "DVD", UI_DVD_18, EDGE, TEXT, 0);
        bx = tag(bx, "USB", UI_USB_18, ACID, ACID, 0);
        bx = tag(bx, "480p", UI_CHIP_18, EDGE, TEXT, 0);

        /* Cartao de Memory Card Virtual no topo direito */
        const char *mc_title = "Virtual memory card";
        const char *mc_sub   = "CREATED ON FIRST PLAY (8 MB)";
        int w_title = gfx_text_width(&gfx_font_ui, mc_title);
        int w_sub   = gfx_text_width(&gfx_font_mono, mc_sub);
        int max_w   = (w_title > w_sub) ? w_title : w_sub;
        int cw      = 18 + 64 + 14 + max_w + 18;
        int cx      = GFX_W - 64 - cw;
        int sx      = cx + 18, sy = 48;

        gfx_rect(cx, 36, cw, 88, PANEL);
        frame1(cx, 36, cw, 88, EDGE);
        gfx_icon(UI_MEMCARD_48, sx + 8, sy + 4, ACID);
        gfx_text(&gfx_font_ui,   cx + 96, 58, mc_title, TEXT);
        gfx_text(&gfx_font_mono, cx + 96, 82, mc_sub, LABEL);
    }

    /* Linha divisoria superior */
    gfx_rect(64, 138, GFX_W - 128, 1, EDGE);

    /* 3. Carrossel Central de Capas (3D Cover Flow) */
    int cy = CAROUSEL_CY;
    int center_x = GFX_W / 2;

    /* Capas laterais a esquerda */
    if (s_sel >= 2) {
        const GameItem *g = games_get_at(active_platform_filter(), s_sel - 2);
        draw_cover_card(g, center_x - CAROUSEL_D * 2 - COVER_SW / 2, cy - COVER_SH / 2, COVER_SW, COVER_SH, 0);
    }
    if (s_sel >= 1) {
        const GameItem *g = games_get_at(active_platform_filter(), s_sel - 1);
        draw_cover_card(g, center_x - CAROUSEL_D - COVER_SW / 2, cy - COVER_SH / 2, COVER_SW, COVER_SH, 0);
    } else {
        /* Slot de disco vazio no lado esquerdo */
        draw_cover_card(NULL, center_x - CAROUSEL_D - COVER_SW / 2, cy - COVER_SH / 2, COVER_SW, COVER_SH, 0);
    }

    /* Capas laterais a direita */
    if (s_sel + 1 < total) {
        const GameItem *g = games_get_at(active_platform_filter(), s_sel + 1);
        draw_cover_card(g, center_x + CAROUSEL_D - COVER_SW / 2, cy - COVER_SH / 2, COVER_SW, COVER_SH, 0);
    }
    if (s_sel + 2 < total) {
        const GameItem *g = games_get_at(active_platform_filter(), s_sel + 2);
        draw_cover_card(g, center_x + CAROUSEL_D * 2 - COVER_SW / 2, cy - COVER_SH / 2, COVER_SW, COVER_SH, 0);
    }

    /* Capa Central em Destaque */
    if (sel_game) {
        int cx = center_x - COVER_LW / 2;
        int cy_top = cy - COVER_LH / 2;

        /* Cantoneiras HUD em Amarelo/Verde Neon Acid (exatamente como na imagem 3) */
        splash_hud(cx - 12, cy_top - 12, COVER_LW + 24, COVER_LH + 24, 30);

        draw_cover_card(sel_game, cx, cy_top, COVER_LW, COVER_LH, 1);
    }

    /* 4. Status do Downloader de Capas (Estilo NULD no rodape inferior esquerdo) */
    int dl_done = 0, dl_total = 0, dl_got = 0;
    int dl_state = covers_get_dl_status(&dl_done, &dl_total, &dl_got);
    static int dl_fade = 240;
    if (dl_state == 3 && dl_fade > 0) dl_fade--;
    if (dl_state && (dl_state != 3 || dl_fade > 0)) {
        char st[80];
        switch (dl_state) {
        case 1: snprintf(st, sizeof(st), "CAPAS: CONECTANDO A REDE"); break;
        case 2: snprintf(st, sizeof(st), "CAPAS: BAIXANDO  %d / %d", dl_done, dl_total); break;
        case 3: snprintf(st, sizeof(st), "CAPAS: %d BAIXADAS DE %d", dl_got, dl_total); break;
        default: snprintf(st, sizeof(st), "CAPAS: SEM CONEXAO DE REDE"); break;
        }
        gfx_alpha(dl_state == 3 && dl_fade < 30 ? dl_fade * 0x80 / 30 : 0x80);
        gfx_tracking(2);
        gfx_text(&gfx_font_mono, 64, 614, st, dl_state < 0 ? 0xFF9FB0 : LABEL);
        gfx_tracking(0);
    }

    /* 5. Rodape com Contagem, Filtros (L1/R1) e Botoes PlayStation */
    char counter_str[32];
    snprintf(counter_str, sizeof(counter_str), "%02d / %02d", s_sel + 1, total > 0 ? total : 1);
    gfx_text(&gfx_font_mono, 64, 658, counter_str, LABEL);

    int tx = 64 + gfx_text_width(&gfx_font_mono, counter_str) + 16;

    /* L1 Button cap */
    int l1_w = gfx_text_width(&gfx_font_mono, "L1") + 12;
    frame1(tx, 655, l1_w, 22, LABEL);
    gfx_text(&gfx_font_mono, tx + 6, 658, "L1", TEXT2);
    tx += l1_w + 6;

    const char *filter_names[] = {"ALL", "PS2", "PS1", "APPS"};
    for (int f = 0; f < 4; f++) {
        int pw = gfx_text_width(&gfx_font_mono, filter_names[f]) + 18;
        int on = (f == s_filter);
        if (on) {
            gfx_rect(tx, 655, pw, 22, ACID);
            gfx_text(&gfx_font_mono, tx + 9, 658, filter_names[f], BG);
        } else {
            gfx_text(&gfx_font_mono, tx + 9, 658, filter_names[f], TEXT2);
        }
        tx += pw + 6;
    }

    /* R1 Button cap */
    int r1_w = gfx_text_width(&gfx_font_mono, "R1") + 12;
    frame1(tx, 655, r1_w, 22, LABEL);
    gfx_text(&gfx_font_mono, tx + 6, 658, "R1", TEXT2);

    /* Dicas de botoes PlayStation a direita */
    int rx = GFX_W - 64;
    rx = hint(rx, -1, "SELECT", "Data");
    rx = hint(rx, UI_SQUARE_14, NULL, "View");
    rx = hint(rx, UI_TRIANGLE_14, NULL, "Options");
    hint(rx, UI_CROSS_14, NULL, "Play");

    /* 5. Painel Modal de Opcoes (quando aberto via △) */
    if (s_options_open && sel_game) {
        int px = 300, py = 130, pw = 680, ph = 420;
        gfx_alpha(0x60);
        gfx_rect(0, 0, GFX_W, GFX_H, BG);
        gfx_alpha(0x80);
        gfx_rect(px, py, pw, ph, PANEL);
        frame1(px, py, pw, ph, EDGE);

        gfx_icon(UI_GEAR_18, px + 24, py + 22, ACID);
        gfx_text(&gfx_font_ui, px + 52, py + 20, sel_game->title, TEXT);
        gfx_text(&gfx_font_mono, px + pw - 24 - gfx_text_width(&gfx_font_mono, sel_game->game_id), py + 22, sel_game->game_id, TEXT2);
        gfx_rect(px + 24, py + 56, pw - 48, 1, EDGE);

        const char *opt_labels[] = {
            "Modo Compatibilidade (GC):",
            "Resolucao de Video (GSM):",
            "Quick Boot (Pular Splash):",
            "Salvar e Fechar"
        };

        for (int r = 0; r < 4; r++) {
            int ry = py + 76 + r * 64;
            int is_r_sel = (r == s_opt_row);
            if (is_r_sel) {
                gfx_rect(px + 16, ry - 4, pw - 32, 48, ROW);
                gfx_rect(px + 16, ry - 4, 4, 48, ACID);
            }
            gfx_text(&gfx_font_ui, px + 32, ry + 8, opt_labels[r], is_r_sel ? TEXT : TEXT2);

            if (r == 0) gfx_text(&gfx_font_mono, px + pw - 180, ry + 10, s_gc_labels[s_opt_gc % 4], ACID);
            else if (r == 1) gfx_text(&gfx_font_mono, px + pw - 180, ry + 10, s_gsm_labels[s_opt_gsm % 5], ACID);
            else if (r == 2) gfx_text(&gfx_font_mono, px + pw - 180, ry + 10, s_opt_qb ? "Ativado" : "Desativado", ACID);
        }
    }
}
