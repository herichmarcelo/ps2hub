/*
 * Tela de entrada do boot (openspec hub-identity-logo-and-boot-intro, design D3/D4).
 *
 * O HUB procura jogos (games_init) e emuladores (emulators_init) na thread principal, antes do primeiro quadro do
 * menu (app.c). Enquanto isso, esta thread desenha o logo H e quantos jogos ja apareceram em cada dispositivo.
 * Ela tem a prioridade mais baixa do HUB (0x70; a principal roda com 1, as outras de 0x48 a 0x50): so desenha
 * quando a principal dorme esperando o disco, entao a varredura nunca espera por um quadro. Sem tempo minimo.
 * Como o NULD (ref_nuld/launcher.c:1556-1580, 2578-2611), mas com a varredura do HUB, que fica na principal.
 *
 * Entre intro_start e intro_stop so esta thread usa o gfx (src/gfx/splash.h: o gfx nao aceita duas threads).
 */
#include "ui/intro.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "games/scan.h"
#include "games/emu_manager.h"
#include "irx/irx_modules.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "util/log.h"

#include <kernel.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif

static volatile int s_run, s_done, s_stage;
static volatile unsigned s_frames;
static int s_tid = -1;
static clock_t s_t0;
/* Estado de HD, SMB e MX4SIO, lido da configuracao na thread principal antes de comecar: 1 = carrega depois,
 * 0 = desligado, -1 = nao achado */
static int s_hdd_state, s_smb_state, s_mx4_state;
static unsigned char s_stack[0x4000] __attribute__((aligned(16)));

static int msec_since(clock_t t0) { return (int)((clock() - t0) * 1000 / CLOCKS_PER_SEC); }

/* uma linha da tabela: nome a esquerda, numero ou estado a direita */
static void row(int x, int w, int y, const char *label, int count, int state)
{
    char v[32];
    unsigned col = TEXT;
    if (state > 0) snprintf(v, sizeof(v), "%s", i18n("intro.later")), col = MUTED;
    else if (state == 0) snprintf(v, sizeof(v), "%s", i18n("intro.off")), col = DIM;
    else if (state == -1) snprintf(v, sizeof(v), "%s", i18n("intro.none")), col = DIM;
    else {
        snprintf(v, sizeof(v), "%d", count);
        col = count > 0 ? ACID : TEXT2;
    }
    gfx_tracking(2);
    gfx_text(&gfx_font_mono, x, y + 2, label, TEXT2);
    gfx_tracking(0);
    gfx_text(&gfx_font_ui, x + w - gfx_text_width(&gfx_font_ui, v), y, v, col);
}

#define COUNT (-2) /* row(): mostrar o numero */

static void draw(float t)
{
    int gw = gfx_w(), gh = gfx_h();
    gfx_alpha(0x80);
    if (theme_has_bg_image() || theme_has_animated_bg()) gfx_rect(0, 0, gw, gh, BG); /* sem carregar imagem aqui */
    else splash_floor(t / 3.0f, TEXT, 0x12);

    /* logo: entra em 0,3 s; uma linha de varredura passa por ele */
    float r = gh * (gh < 600 ? 0.095f : 0.11f), cy = gh * 0.23f;
    int a = t < 0.3f ? (int)(0x80 * t / 0.3f) : 0x80;
    gfx_alpha(a);
    splash_mark(gw / 2.0f, cy, r);
    float sy = cy - r * 1.1f + (float)((int)(t * 120) % (int)(r * 2.2f));
    gfx_alpha(0x28), gfx_rect((int)(gw / 2 - r * 1.1f), (int)sy, (int)(r * 2.2f), 2, ACID);

    gfx_alpha(0x80);
    int y = (int)(cy + r * 1.25f);
    const char *title = "PS2 HUB";
    gfx_text(&gfx_font_title, (gw - gfx_text_width(&gfx_font_title, title)) / 2, y, title, TEXT);
    y += gfx_text_height(&gfx_font_title) + 2;
    char ver[40];
    snprintf(ver, sizeof(ver), "v%s", APP_VERSION);
    gfx_tracking(2);
    gfx_text(&gfx_font_mono, (gw - gfx_text_width(&gfx_font_mono, ver)) / 2, y, ver, MUTED);
    gfx_tracking(0);
    y += gfx_text_height(&gfx_font_mono) + (gh < 600 ? 10 : 22);

    /* tabela por dispositivo */
    int host = games_scan_dev_count(DEV_HOST);
    int rows = 7 + (host > 0);
    int rh = gfx_text_height(&gfx_font_ui) + (gh < 600 ? 3 : 8);
    int tw = gw < 900 ? gw - 120 : 460, tx = (gw - tw) / 2;
    gfx_alpha(0x50), gfx_rect(tx - 16, y - 8, tw + 32, rows * rh + 12, PANEL);
    gfx_alpha(0x80), gfx_rect(tx - 16, y - 8, tw + 32, 1, EDGE), gfx_rect(tx - 16, y + rows * rh + 3, tw + 32, 1, EDGE);
    row(tx, tw, y, "USB", games_scan_dev_count(DEV_USB), COUNT), y += rh;
    int mx = games_scan_dev_count(DEV_MX4SIO);
    row(tx, tw, y, "MX4SIO", mx, mx > 0 || mx4sio_get_unit() >= 0 ? COUNT : s_mx4_state), y += rh;
    int mm = games_scan_dev_count(DEV_MMCE);
    row(tx, tw, y, "MMCE", mm, mm > 0 || mmce_is_loaded() ? COUNT : -1), y += rh;
    row(tx, tw, y, "HD", 0, s_hdd_state), y += rh;
    row(tx, tw, y, "SMB", 0, s_smb_state), y += rh;
    if (host > 0) row(tx, tw, y, "PC (HOST)", host, COUNT), y += rh;
    {
        char v[48];
        snprintf(v, sizeof(v), "%d ROMs / %d %s", emu_boot_rom_total(), emu_get_console_count(), i18n("intro.consoles"));
        gfx_tracking(2);
        gfx_text(&gfx_font_mono, tx, y + 2, i18n("intro.emulators"), TEXT2);
        gfx_tracking(0);
        gfx_text(&gfx_font_ui, tx + tw - gfx_text_width(&gfx_font_ui, v), y, v, s_stage ? ACID : MUTED);
        y += rh;
    }
    {
        int total = 0;
        for (int d = 0; d <= DEV_MMCE; d++) total += games_scan_dev_count((GameDevice)d);
        char v[24];
        snprintf(v, sizeof(v), "%d", total);
        gfx_tracking(2);
        gfx_text(&gfx_font_mono, tx, y + 2, "TOTAL", TEXT);
        gfx_tracking(0);
        gfx_text(&gfx_font_ui, tx + tw - gfx_text_width(&gfx_font_ui, v), y, v, TEXT);
        y += rh;
    }

    /* estado com cursor piscando e uma barra que corre (o total nao e conhecido antes) */
    y += gh < 600 ? 12 : 18;
    const char *st = i18n(s_stage ? "intro.emus" : "intro.games");
    int sw = gfx_text_width(&gfx_font_mono, st), sx = (gw - sw) / 2;
    gfx_tracking(1);
    gfx_text(&gfx_font_mono, sx, y, st, LABEL);
    gfx_tracking(0);
    if ((int)(t * 1.9f) & 1) gfx_rect(sx + sw + 6, y, 8, gfx_text_height(&gfx_font_mono) - 2, ACID);
    y += gfx_text_height(&gfx_font_mono) + 8;
    int bw = tw < 300 ? tw : 300, bx = (gw - bw) / 2, seg = bw / 4;
    gfx_rect(bx, y, bw, 2, EDGE);
    int px = (int)(t * 260) % (bw + seg) - seg;
    int x0 = px < 0 ? 0 : px, x1 = px + seg > bw ? bw : px + seg;
    if (x1 > x0) gfx_rect(bx + x0, y, x1 - x0, 2, ACID);

    splash_hud(24, 24, gw - 48, gh - 48, gh < 600 ? 18 : 28);
}

static void intro_thread(void *arg)
{
    (void)arg;
    while (s_run) {
        gfx_begin();
        draw((float)msec_since(s_t0) / 1000.0f);
        gfx_end();
        gfx_flip();
        s_frames++;
    }
    s_done = 1;
    ExitThread();
}

void intro_start(void)
{
    if (s_run) return;
    const LauncherConfig *cfg = ini_get();
    s_hdd_state = cfg && cfg->hdd_mode == HDD_MODE_AUTO ? 1 : 0;
    s_smb_state = cfg && cfg->smb_server[0] && cfg->smb_share[0] ? 1 : 0;
    /* MX4SIO: o driver entra depois do boot (games/mx4sio_auto.c), menos quando a ultima tentativa falhou */
    s_mx4_state = !cfg ? 0 : (cfg->mx4sio_auto == MX4SIO_AUTO_TRY2 || cfg->mx4sio_auto == MX4SIO_AUTO_SEM) ? -1 : 1;
    s_stage = 0, s_frames = 0, s_done = 0, s_run = 1;
    s_t0 = clock();
    extern void *_gp;
    ee_thread_t th = {.func = intro_thread, .stack = s_stack, .stack_size = sizeof(s_stack), .gp_reg = &_gp,
                      .initial_priority = 0x70};
    s_tid = CreateThread(&th);
    if (s_tid < 0) {
        s_run = 0;
        log_warn("Intro: CreateThread falhou (%d); boot segue sem a tela de entrada", s_tid);
        return;
    }
    StartThread(s_tid, NULL);
    log_info("Intro: ligada");
}

void intro_set_stage(int stage) { s_stage = stage; }

void intro_stop(void)
{
    if (!s_run) return;
    clock_t t_stop = clock();
    s_run = 0;
    while (!s_done) usleep(2000); /* no maximo o quadro que estava sendo desenhado */
    DeleteThread(s_tid);
    s_tid = -1;
    log_info("Intro: %u quadros em %d ms (espera do ultimo quadro: %d ms)", (unsigned)s_frames, msec_since(s_t0),
             msec_since(t_stop));
}
