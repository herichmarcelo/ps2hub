/*
 * emulators.c — Submenu de Seleção de Consoles do PS2 HUB
 *
 * Exibe a lista de consoles descobertos (SNES, etc.) em padrão NULD:
 *   - Lado Esquerdo: Lista de consoles, contagem de ROMs e status do motor.
 *   - Lado Direito: Painel detalhado do console (motor ELF, formatos, caminho e stub).
 *
 * Ao selecionar com [X] → chama games_enter_emulator(id) e abre SCREEN_GAMES.
 * Ao pressionar [O] → volta ao Hub inicial (SCREEN_HOME).
 */

#include "ui/emulators.h"
#include "ui/screens.h"
#include "ui/games.h"
#include "app.h"
#include "games/emu_manager.h"
#include "games/popstarter.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/ini.h"
#include "util/i18n.h"
#include "util/log.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static int   s_sel = 0;
static float s_anim_sel = 0.0f;
static float s_time_sec = 0.0f;
static int   s_warn_modal = 0;
static int   s_stub_ok = 0;

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 1, rgb);
    gfx_rect(x,         y + h - 1, w, 1, rgb);
    gfx_rect(x,         y,         1, h, rgb);
    gfx_rect(x + w - 1, y,         1, h, rgb);
}

static void frame2(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 2, rgb);
    gfx_rect(x,         y + h - 2, w, 2, rgb);
    gfx_rect(x,         y,         2, h, rgb);
    gfx_rect(x + w - 2, y,         2, h, rgb);
}

static const float s_circ_dx[34] = {
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f
};
static const float s_circ_dy[34] = {
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f
};

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    int gh = gfx_h();
    const int y = (gh < 600) ? (gh - 34) : 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float cx = (float)(x - 13), cy = (float)(y + 13);
        theme_draw_ps_hint_icon(key_icon, cx, cy, LABEL, ACID);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

void emulators_init(void)
{
    emu_manager_init();
    s_sel = 0;
    s_anim_sel = 0.0f;
    s_warn_modal = 0;
    static int s_stub_checked = 0;
    if (!s_stub_checked) {
        s_stub_ok = emu_check_boot_stub(); /* Checa Memory Card apenas uma vez */
        s_stub_checked = 1;
    }

    /* Restaura o último console selecionado no config.ini */
    const LauncherConfig *cfg = ini_get();
    if (cfg && cfg->last_emu_console[0] != '\0') {
        int cnt = emu_get_console_count();
        for (int i = 0; i < cnt; i++) {
            const EmuConsole *c = emu_get_console(i);
            if (c && strcasecmp(c->id, cfg->last_emu_console) == 0) {
                s_sel = i;
                s_anim_sel = (float)i;
                break;
            }
        }
    }

    log_info("Emulators: tela inicializada");
}

void emulators_update(float dt)
{
    s_time_sec += dt;
    int total = emu_get_console_count();

    if (s_warn_modal) {
        if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_CIRCLE)) {
            s_warn_modal = 0;
            sound_play(SFX_CONFIRM, 80);
        }
        return;
    }

    /* Voltar ao Hub principal com Círculo */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_EDGE, 75);
        app_goto(SCREEN_HOME);
        return;
    }

    /* Re-escanear com Triângulo */
    if (pad_pressed(PAD_TRIANGLE)) {
        sound_play(SFX_PANEL, 80);
        emu_manager_rescan();
        s_sel = 0;
        return;
    }

    /* Navegação vertical entre consoles */
    if (total > 0) {
        if (pad_pressed(PAD_UP)) {
            if (s_sel > 0) {
                s_sel--;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_sel < total - 1) {
                s_sel++;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }

        /* [X] Abrir console selecionado */
        if (pad_pressed(PAD_CROSS)) {
            const EmuConsole *c = emu_get_console(s_sel);
            if (c) {
                sound_play(SFX_CONFIRM, 85);
                games_enter_emulator(c->id);
                app_goto(SCREEN_GAMES);
            }
        }
    }

    s_anim_sel += ((float)s_sel - s_anim_sel) * 0.25f;
}

void emulators_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 110;
    int footer_y = compact ? (gh - 48) : 636;

    /* 1. FUNDO NULD: Limpeza completa do framebuffer com OLED profundo e perspective floor 3D */
    gfx_alpha(0x80);
    gfx_scissor(0, 0, gw - 1, gh - 1);
    gfx_rect(0, 0, gw, gh, BG);
    splash_floor(s_time_sec / 3.0f, TEXT, 0x12);

    /* 2. Header Superior Padrão NULD */
    splash_mark(compact ? (float)(margin + 16) : 92.0f,
                compact ? 42.0f : 73.0f,
                compact ? 16.0f : 24.0f);
    gfx_text(&gfx_font_title, compact ? (margin + 42) : 140, compact ? 12 : 34, "Central de Emuladores", TEXT);
    gfx_text(&gfx_font_mono, compact ? (margin + 42) : 140, compact ? 48 : 86, "RETRO GAMING & NATIVE CORES", LABEL);

    /* Tag de Status de Armazenamento / Consoles */
    int total = emu_get_console_count();
    char st_tag[48];
    snprintf(st_tag, sizeof(st_tag), "%d CONSOLES", total);
    int tag_w = gfx_text_width(&gfx_font_mono, st_tag) + 20;
    int tag_x = gw - margin - tag_w;
    int tag_y = compact ? 18 : 52;
    if (theme_is_curved()) {
        gfx_rrect(tag_x, tag_y, tag_w, 24, 12, ACID, ACID);
        gfx_rrect(tag_x + 1, tag_y + 1, tag_w - 2, 22, 11, PANEL, PANEL);
    } else {
        gfx_rect(tag_x, tag_y, tag_w, 24, PANEL);
        frame1(tag_x, tag_y, tag_w, 24, EDGE);
    }
    gfx_text(&gfx_font_mono, tag_x + 10, tag_y + 4, st_tag, ACID);

    /* Linha divisória de topo */
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* 2. Coluna Esquerda: Lista de Consoles Disponíveis */
    int has_right = (gw >= 880);
    const int lx = margin, ly = header_h + (compact ? 12 : 26);
    const int lw = has_right ? ((gw - margin * 2 - 24) / 2) : (gw - margin * 2);
    const int item_h = compact ? 58 : 76;

    if (total == 0) {
        gfx_rect(lx, ly, lw, 120, PANEL);
        frame1(lx, ly, lw, 120, EDGE);
        gfx_text(&gfx_font_ui, lx + 24, ly + 36, "Nenhum console encontrado em EMULADORES/", LABEL);
        gfx_text(&gfx_font_mono, lx + 24, ly + 68, "Crie a pasta EMULADORES/SNES no pendrive USB.", DIM);
    } else {
        for (int i = 0; i < total; i++) {
            const EmuConsole *c = emu_get_console(i);
            if (!c) continue;

            int y = ly + i * (item_h + 12);
            int is_sel = (i == s_sel);

            if (theme_is_curved()) {
                if (is_sel) {
                    theme_halo(lx, y, lw, item_h, ACID, 12);
                    gfx_alpha(0x75);
                    gfx_rrect(lx, y, lw, item_h, 12, ROW, ROW);
                    gfx_alpha(0x80);
                    gfx_rrect(lx, y, lw, item_h, 12, ACID, ACID);
                    gfx_rrect(lx + 1, y + 1, lw - 2, item_h - 2, 11, ROW, ROW);
                } else {
                    gfx_alpha(0x55);
                    gfx_rrect(lx, y, lw, item_h, 12, PANEL, PANEL);
                    gfx_alpha(0x80);
                    gfx_rrect(lx, y, lw, item_h, 12, EDGE, EDGE);
                    gfx_rrect(lx + 1, y + 1, lw - 2, item_h - 2, 11, PANEL, PANEL);
                }
            } else {
                gfx_rect(lx, y, lw, item_h, is_sel ? ROW : PANEL);
                if (is_sel) {
                    frame2(lx, y, lw, item_h, ACID);
                    splash_hud(lx - 4, y - 4, lw + 8, item_h + 8, 16);
                } else {
                    frame1(lx, y, lw, item_h, EDGE);
                }
            }

            /* Ícone de troféu/console */
            gfx_icon(UI_TROPHY_18, lx + 20, y + 26, is_sel ? ACID : LABEL);

            /* Nome do Console e ID */
            gfx_text(&gfx_font_ui, lx + 54, y + 16, c->name, is_sel ? TEXT : TEXT2);

            char sub[128];
            int roms = c->game_count;
            snprintf(sub, sizeof(sub), "%s  |  %d Jogos  |  %s",
                     c->id, roms, c->is_available ? "Pronto" : "Sem Motor ELF");
            gfx_text(&gfx_font_mono, lx + 54, y + 44, sub, is_sel ? ACID : LABEL);

            /* Indicador de Status à Direita */
            const char *badge = c->is_available ? "DISPONIVEL" : "OFFLINE";
            unsigned bcolor = c->is_available ? ACID : 0xFF6B6B;
            int bw = gfx_text_width(&gfx_font_mono, badge) + 16;
            int bx = lx + lw - bw - 16;
            int by = y + (item_h - 22) / 2;
            if (theme_is_curved()) {
                gfx_rrect(bx, by, bw, 22, 11, is_sel ? bcolor : EDGE, is_sel ? bcolor : EDGE);
                gfx_rrect(bx + 1, by + 1, bw - 2, 20, 10, PANEL, PANEL);
            } else {
                frame1(bx, by, bw, 22, is_sel ? bcolor : EDGE);
            }
            gfx_text(&gfx_font_mono, bx + 8, by + 4, badge, bcolor);
        }
    }

    /* 3. Coluna Direita: Painel Técnico Detalhado */
    if (has_right) {
    const int rx = lx + lw + 24, ry = ly, rw = gw - margin - rx, rh = compact ? (footer_y - ry - 10) : 470;
    if (theme_is_curved()) {
        gfx_alpha(0x60);
        gfx_rrect(rx, ry, rw, rh, 14, PANEL, PANEL);
        gfx_alpha(0x80);
        gfx_rrect(rx, ry, rw, rh, 14, EDGE, EDGE);
        gfx_rrect(rx + 1, ry + 1, rw - 2, rh - 2, 13, PANEL, PANEL);
    } else {
        gfx_rect(rx, ry, rw, rh, PANEL);
        frame1(rx, ry, rw, rh, EDGE);
    }

    const EmuConsole *cur = emu_get_console(s_sel);
    if (cur) {
        /* Cabeçalho do Card da Direita */
        if (theme_is_curved()) {
            gfx_rrect(rx + 1, ry + 1, rw - 2, 35, 13, 0x060B1A, 0x060B1A);
            gfx_rect(rx, ry + 35, rw, 1, EDGE);
        } else {
            gfx_rect(rx, ry, rw, 36, BG);
            gfx_rect(rx, ry + 35, rw, 1, EDGE);
        }
        gfx_icon(UI_CHIP_18, rx + 16, ry + 9, ACID);
        gfx_text(&gfx_font_mono, rx + 44, ry + 10, "DETALHES DO SISTEMA", ACID);

        /* Título do Console */
        gfx_text(&gfx_font_title, rx + 24, ry + 56, cur->name, TEXT);

        char meta_str[128];
        snprintf(meta_str, sizeof(meta_str), "ID: %s   |   EXT: %s", cur->id, cur->exts);
        gfx_text(&gfx_font_mono, rx + 24, ry + 96, meta_str, LABEL);

        gfx_rect(rx + 24, ry + 120, rw - 48, 1, EDGE);

        int is_pops_c = (strcasecmp(cur->id, "POPS") == 0 || strcasecmp(cur->id, "PS1") == 0);
        if (is_pops_c) {
            PopsValidation pv;
            popstarter_validate(NULL, &pv);

            /* 1. Motor POPSTARTER.ELF */
            gfx_text(&gfx_font_mono, rx + 24, ry + 128, "EXECUTAVEL / MOTOR DO EMULADOR:", LABEL);
            gfx_rect(rx + 24, ry + 148, rw - 48, 28, BG);
            frame1(rx + 24, ry + 148, rw - 48, 28, pv.popstarter_elf_ok ? ACID : 0xFF5252);
            gfx_text(&gfx_font_mono, rx + 34, ry + 155, pv.popstarter_elf_path, pv.popstarter_elf_ok ? TEXT : 0xFF9FB0);
            const char *tag_mot = pv.popstarter_elf_ok ? "[OK]" : "[AUSENTE]";
            int mw_tag = gfx_text_width(&gfx_font_mono, tag_mot);
            gfx_text(&gfx_font_mono, rx + rw - 34 - mw_tag, ry + 155, tag_mot, pv.popstarter_elf_ok ? 0x4ADE80 : 0xFF5252);

            /* 2. Arquivos de Suporte Complementares */
            gfx_text(&gfx_font_mono, rx + 24, ry + 184, "ARQUIVOS DE SUPORTE NECESSARIOS (SYS-LOAD/pops/):", LABEL);
            gfx_rect(rx + 24, ry + 204, rw - 48, 64, BG);
            frame1(rx + 24, ry + 204, rw - 48, 64, (pv.pops_elf_ok && pv.ioprp_ok && pv.pops_iox_ok) ? ACID : EDGE);

            /* Linha 1: POPS.ELF */
            gfx_text(&gfx_font_mono, rx + 34, ry + 211, "POPS.ELF (Emulador):", LABEL);
            gfx_text(&gfx_font_mono, rx + 240, ry + 211, pv.pops_elf_ok ? "OK" : "AUSENTE", pv.pops_elf_ok ? 0x4ADE80 : 0xFF5252);

            /* Linha 2: IOPRP252.IMG */
            gfx_text(&gfx_font_mono, rx + 34, ry + 228, "IOPRP252.IMG (BIOS):", LABEL);
            gfx_text(&gfx_font_mono, rx + 240, ry + 228, pv.ioprp_ok ? "OK" : "AUSENTE", pv.ioprp_ok ? 0x4ADE80 : 0xFF5252);

            /* Linha 3: POPS_IOX.PAK */
            gfx_text(&gfx_font_mono, rx + 34, ry + 245, "POPS_IOX.PAK (Drivers):", LABEL);
            if (pv.pops_iox_ok) {
                gfx_text(&gfx_font_mono, rx + 240, ry + 245, "OK", 0x4ADE80);
            } else if (pv.has_wrong_pak) {
                gfx_text(&gfx_font_mono, rx + 240, ry + 245, "RENOMEIE POPS.PAK!", 0xFF9F43);
            } else {
                gfx_text(&gfx_font_mono, rx + 240, ry + 245, "AUSENTE", 0xFF5252);
            }

            /* 3. Diretório de ROMs / Jogos VCD */
            gfx_text(&gfx_font_mono, rx + 24, ry + 276, "DIRETORIO DE JOGOS (VCD):", LABEL);
            gfx_rect(rx + 24, ry + 296, rw - 48, 28, BG);
            frame1(rx + 24, ry + 296, rw - 48, 28, EDGE);
            const char *roms_disp = cur->roms_dir[0] ? cur->roms_dir : (cur->dir_path[0] ? cur->dir_path : "mass:/EMULADORES/POPS");
            gfx_text(&gfx_font_mono, rx + 34, ry + 303, roms_disp, TEXT);

            /* 4. Retorno ao Hub */
            gfx_text(&gfx_font_mono, rx + 24, ry + 332, "ATALHO DE RETORNO AO HUB:", LABEL);
            gfx_rect(rx + 24, ry + 350, rw - 48, 48, BG);
            frame1(rx + 24, ry + 350, rw - 48, 48, EDGE);
            gfx_text(&gfx_font_mono, rx + 34, ry + 357, "L2 + R2 + START + SELECT", ACID);
            if (s_stub_ok) {
                gfx_text(&gfx_font_mono, rx + 34, ry + 377, "Status do Stub: mc0:/BOOT/BOOT.ELF detectado (Retorno Seguro)", 0x3DD6A5);
            } else {
                gfx_text(&gfx_font_mono, rx + 34, ry + 377, "Status: mc0:/BOOT/BOOT.ELF sera criado no primeiro boot", 0xFF9F43);
            }

            /* 5. Instruções */
            gfx_rect(rx + 24, ry + 406, rw - 48, 52, ROW);
            frame1(rx + 24, ry + 406, rw - 48, 52, EDGE);
            gfx_text(&gfx_font_mono, rx + 36, ry + 414, "Pressione [X] para entrar e listar todos os jogos.", TEXT);
            gfx_text(&gfx_font_mono, rx + 36, ry + 434, "Plano A ativo: Execucao direta sem clonar arquivos ELF em disco.", 0x4ADE80);
        } else {
            /* Motor ELF para outros consoles */
            gfx_text(&gfx_font_mono, rx + 24, ry + 138, "EXECUTAVEL / MOTOR DO EMULADOR:", LABEL);
            gfx_rect(rx + 24, ry + 160, rw - 48, 30, BG);
            frame1(rx + 24, ry + 160, rw - 48, 30, cur->motor_elf[0] ? ACID : EDGE);
            const char *elf_display = cur->motor_elf[0] ? cur->motor_elf : "Nenhum ELF encontrado em SYS-LOAD/";
            gfx_text(&gfx_font_mono, rx + 34, ry + 168, elf_display, cur->motor_elf[0] ? TEXT : 0xFF9FB0);

            /* Diretório de ROMs */
            gfx_text(&gfx_font_mono, rx + 24, ry + 208, "DIRETORIO DE ROMS:", LABEL);
            gfx_rect(rx + 24, ry + 230, rw - 48, 30, BG);
            frame1(rx + 24, ry + 230, rw - 48, 30, EDGE);
            const char *roms_disp = cur->roms_dir[0] ? cur->roms_dir : (cur->dir_path[0] ? cur->dir_path : "mass0:/EMULADORES/SNES/ROMS");
            gfx_text(&gfx_font_mono, rx + 34, ry + 238, roms_disp, TEXT);

            /* Informações de Retorno ao Hub */
            gfx_text(&gfx_font_mono, rx + 24, ry + 280, "ATALHO DE RETORNO AO HUB:", LABEL);
            gfx_rect(rx + 24, ry + 302, rw - 48, 64, BG);
            frame1(rx + 24, ry + 302, rw - 48, 64, EDGE);
            gfx_text(&gfx_font_mono, rx + 34, ry + 312, "L2 + R2 + START + SELECT", ACID);
            if (s_stub_ok) {
                gfx_text(&gfx_font_mono, rx + 34, ry + 336, "Status do Stub: mc0:/BOOT/BOOT.ELF detectado (Retorno Seguro)", 0x3DD6A5);
            } else {
                gfx_text(&gfx_font_mono, rx + 34, ry + 336, "Aviso: mc0:/BOOT/BOOT.ELF nao existe (Cai no Browser PS2)", 0xFF9F43);
            }

            /* Instruções de Uso */
            gfx_rect(rx + 24, ry + 384, rw - 48, 60, ROW);
            frame1(rx + 24, ry + 384, rw - 48, 60, EDGE);
            gfx_text(&gfx_font_mono, rx + 36, ry + 396, "Pressione [X] para entrar e listar todos os jogos.", TEXT);
            gfx_text(&gfx_font_mono, rx + 36, ry + 418, "O emulador abrira a ROM diretamente sem telas intermediarias.", LABEL);
        }
    }
    } /* if (has_right) */

    /* 4. Rodapé de Navegação */
    if (theme_has_footer_bar()) {
        gfx_alpha(0x60);
        gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_rect(0, footer_y, gw, 1, EDGE);
    } else {
        gfx_rect(margin, footer_y + 2, gw - margin * 2, 1, EDGE);
    }
    int hx = gw - margin;
    hx = hint(hx, UI_CIRCLE_14, NULL, i18n("hint.back"));
    hx = hint(hx, UI_CROSS_14,  NULL, "Abrir Console");
    hx = hint(hx, UI_TRIANGLE_14, NULL, "Re-escanear");
}
