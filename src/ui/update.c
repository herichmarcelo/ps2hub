/*
 * Tela Atualizacao: mostra as novidades da versao nova do GitHub, e o usuario escolhe atualizar, deixar para depois ou
 * pular a versao. Abre pelo aviso da tela inicial (SELECT) ou em Configuracoes > Geral. O trabalho e de net/update.c.
 */
#include "ui/screens.h"
#include "app.h"
#include "loader.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/ui_data.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "net/update.h"
#include "games/launch.h"
#include "ui/ui_text.h"
#include "util/log.h"
#include "util/ini.h"

#include <libpad.h>
#include <sbv_patches.h>
#include <stdio.h>
#include <string.h>

#ifndef APP_VERSION
#define APP_VERSION "0"
#endif

extern char g_boot_path[256];

#define MAX_LINES 260
static struct { short at, len, head; } s_line[MAX_LINES];
static int s_lines = 0, s_wrap_w = 0;
static int s_top = 0, s_vis = 1;
static int s_frame = 0;
static int s_ask = 0;       /* conferencia pedida nesta tela, a espera da rede */
static UpdState s_prev = UPD_IDLE;

/* Quebra as novidades na largura w; cada linha guarda onde comeca no texto */
static void wrap_notes(const char *t, int w)
{
    s_lines = 0;
    s_wrap_w = w;
    for (int i = 0; t[i] && s_lines < MAX_LINES; ) {
        int end = i + (int)strcspn(t + i, "\n"), head = t[i] >= 'A' && t[i] <= 'Z';
        for (int k = i; k < end && head; k++)
            if (t[k] >= 'a' && t[k] <= 'z') head = 0; /* titulo de grupo: todo em maiusculas */
        do {
            char buf[256];
            int n = 0, cut = 0;
            while (i + n < end && n < (int)sizeof(buf) - 4) {
                int step = 1;
                while (((unsigned char)t[i + n + step] & 0xC0) == 0x80) step++;
                memcpy(buf + n, t + i + n, step);
                buf[n + step] = 0;
                if (gfx_text_width(&gfx_font_ui, buf) > w) break;
                if (t[i + n] == ' ') cut = n;
                n += step;
            }
            if (i + n < end && cut > 0) n = cut;
            if (n == 0 && i < end) n = 1;
            s_line[s_lines].at = (short)i;
            s_line[s_lines].len = (short)n;
            s_line[s_lines++].head = (short)head;
            i += n;
            while (i < end && t[i] == ' ') i++;
        } while (i < end && s_lines < MAX_LINES);
        if (t[i] == '\n') i++;
    }
}

void update_screen_init(void)
{
    UpdStatus st;
    s_top = 0;
    s_wrap_w = 0;
    s_frame = 0;
    s_ask = 0;
    update_status(&st);
    if (st.state != UPD_AVAILABLE && st.state != UPD_DONE && st.state != UPD_CHECKING) {
        net_manager_ensure_started();
        s_ask = 1;
    }
    s_prev = st.state;
    log_info("Atualizacao: tela aberta (estado %d)", (int)st.state);
}

/* START volta ao inicio em qualquer tela, menos com a troca de arquivos em andamento */
int update_screen_uses_start(void) { return update_busy(); }

static void restart_hub(void)
{
    static char path[256];
    char *av[3] = { path, path, NULL };
    snprintf(path, sizeof(path), "%s", g_boot_path);
    log_info("Atualizacao: reabrindo %s", path);
    launch_show("PS2 HUB", "Abrindo a versão nova...");
    /* A mesma saida dos jogos: uma tarefa de fundo com pedido de arquivo no ar trava a troca de programa */
    launch_stop_tasks("Atualizacao");
    smb_manager_shutdown();
    net_manager_shutdown();
    launch_release_hdd("PS2 HUB");
    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();
    sbv_patch_disable_prefix_check();
    run_loader(2, av);
}

void update_screen_update(float dt)
{
    (void)dt;
    UpdStatus st;
    s_frame++;
    if (s_ask && net_manager_is_connected()) {
        s_ask = 0;
        update_check_start();
    }
    update_status(&st);
    if (st.state != s_prev) {
        if (st.state == UPD_DONE) sound_play(SFX_CONFIRM, 85);
        if (st.state == UPD_ERROR) sound_play(SFX_EDGE, 85);
        s_prev = st.state;
    }
    if (update_busy()) {
        if (st.state == UPD_DOWNLOADING && pad_pressed(PAD_CIRCLE)) {
            update_cancel();
            sound_play(SFX_PANEL, 70);
        }
        return;
    }
    if (st.state == UPD_AVAILABLE) {
        int max = s_lines > s_vis ? s_lines - s_vis : 0, to = s_top;
        if (pad_pressed(PAD_DOWN)) to++;
        if (pad_pressed(PAD_UP)) to--;
        if (pad_pressed(PAD_R1) || pad_pressed(PAD_RIGHT)) to += s_vis - 1;
        if (pad_pressed(PAD_L1) || pad_pressed(PAD_LEFT)) to -= s_vis - 1;
        if (to > max) to = max;
        if (to < 0) to = 0;
        if (to != s_top) sound_play(SFX_MOVE, 60);
        s_top = to;
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            update_install_start();
            return;
        }
        if (pad_pressed(PAD_SQUARE)) {
            LauncherConfig *cfg = ini_get();
            if (cfg) {
                snprintf(cfg->update_skip, sizeof(cfg->update_skip), "%s", update_manifest()->version);
                ini_save(cfg);
            }
            sound_play(SFX_PANEL, 70);
            app_goto(SCREEN_HOME);
            return;
        }
    } else if (st.state == UPD_DONE && pad_pressed(PAD_CROSS)) {
        restart_hub();
        return;
    } else if (st.state == UPD_ERROR && pad_pressed(PAD_CROSS)) {
        sound_play(SFX_CONFIRM, 85);
        update_check_start(); /* confere de novo antes de oferecer: a release pode ter mudado */
        return;
    }
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        app_goto(SCREEN_HOME);
    }
}

static int hint(int x, int y, int icon, const char *label)
{
    x -= gfx_text_width(&gfx_font_ui, label);
    gfx_text(&gfx_font_ui, x, y + 3, label, TEXT);
    theme_draw_ps_hint_icon(icon, (float)(x - 23), (float)(y + 13), LABEL, ACID);
    return x - 62;
}

void update_screen_draw(void)
{
    UpdStatus st;
    update_status(&st);
    const UpdManifest *m = update_manifest();
    int gw = gfx_w(), gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 124;
    int tx = compact ? margin + 42 : 140;
    int th = gfx_text_height(&gfx_font_ui);
    int fy = (gh < 600) ? (gh - 36) : 652;
    int w = gw - margin * 2, y = header_h + (compact ? 12 : 28);
    char line[192];

    gfx_alpha(0x80);
    gfx_scissor(0, 0, gw - 1, gh - 1);
    gfx_rect(0, 0, gw, gh, BG);
    splash_floor(s_frame / 120.0f, TEXT, 0x12);
    splash_mark(compact ? (float)(margin + 16) : 92.0f, compact ? 42.0f : 73.0f, compact ? 16.0f : 24.0f);
    gfx_text(&gfx_font_title, tx, compact ? ui_title_y() : 34, "Atualização", TEXT);
    if (st.state >= UPD_AVAILABLE && st.state <= UPD_DONE) snprintf(line, sizeof(line), "Versão nova: %s. Você tem a %s", m->version, APP_VERSION);
    else snprintf(line, sizeof(line), "Você tem a versão %s", APP_VERSION);
    ui_text(&gfx_font_ui, tx, compact ? 48 : 84, gw - margin - tx, line, LABEL);
    gfx_rect(margin, header_h, w, 1, EDGE);

    int rx = gw - margin;
    if (st.state == UPD_AVAILABLE) {
        int pad = compact ? 12 : 24, lh = th + (compact ? 3 : 6), h = fy - (compact ? 10 : 20) - y;
        gfx_rect(margin, y, w, h, PANEL);
        gfx_rect(margin, y, w, 1, EDGE);
        gfx_rect(margin, y + h - 1, w, 1, EDGE);
        int tw = w - pad * 2 - 12;
        if (s_wrap_w != tw) {
            wrap_notes(m->notes[0] ? m->notes : "Sem descrição das novidades.", tw);
            s_top = 0;
        }
        s_vis = (h - pad * 2) / lh;
        if (s_vis < 1) s_vis = 1;
        const char *t = m->notes[0] ? m->notes : "Sem descrição das novidades.";
        for (int i = 0; i < s_vis && s_top + i < s_lines; i++) {
            char b[256];
            int n = s_line[s_top + i].len;
            memcpy(b, t + s_line[s_top + i].at, n);
            b[n] = 0;
            gfx_text(&gfx_font_ui, margin + pad, y + pad + i * lh, b, s_line[s_top + i].head ? ACID : TEXT);
        }
        ui_list_bar(margin + w - 10, y + pad, s_vis * lh, s_lines, s_vis, s_top);
        rx = hint(rx, fy, UI_CIRCLE_14, "Agora não");
        rx = hint(rx, fy, UI_SQUARE_14, "Pular versão");
        hint(rx, fy, UI_CROSS_14, "Atualizar");
        return;
    }

    const char *big = "", *small = "";
    switch (st.state) {
    case UPD_DOWNLOADING: big = st.total ? "Baixando" : "Conferindo os arquivos atuais"; small = "O HUB atual só é trocado depois que tudo chegar e for conferido."; break;
    case UPD_WRITING: big = "Gravando. Não desligue o PS2"; small = "O HUB antigo fica guardado como cópia (.old)."; break;
    case UPD_DONE: big = "Atualização instalada"; small = "Abra o HUB de novo para usar a versão nova."; break;
    case UPD_ERROR: big = "Não deu certo"; small = st.error; break;
    case UPD_NONE: big = "Você já tem a versão mais nova"; small = "O HUB confere sozinho quando a rede liga."; break;
    default:
        big = s_ask ? "Esperando a rede" : "Procurando versão nova";
        small = s_ask ? net_manager_get_status_str() : "Perguntando ao GitHub...";
        break;
    }
    ui_head(margin, y, w, big, st.state == UPD_ERROR ? ACID : TEXT);
    y += gfx_text_height(&gfx_font_title) + (compact ? 10 : 20);
    y += ui_text_wrap(&gfx_font_ui, margin, y, w, th + 4, 3, small, TEXT2) * (th + 4) + (compact ? 12 : 24);
    if (update_busy() && st.total > 0) {
        int pct = (int)((long long)st.done * 100 / st.total);
        if (pct > 100) pct = 100;
        gfx_rect(margin, y, w, 8, EDGE);
        gfx_rect(margin, y, w * pct / 100, 8, ACID);
        snprintf(line, sizeof(line), "%s (%d de %d): %d de %d KB", st.name, st.file, st.files, st.done / 1024, st.total / 1024);
        ui_text(&gfx_font_ui, margin, y + 18, w, line, LABEL);
    }
    if (st.state == UPD_DOWNLOADING) hint(rx, fy, UI_CIRCLE_14, "Cancelar");
    else if (st.state != UPD_WRITING) {
        rx = hint(rx, fy, UI_CIRCLE_14, st.state == UPD_DONE ? "Depois" : "Voltar");
        if (st.state == UPD_DONE) hint(rx, fy, UI_CROSS_14, "Reabrir o HUB");
        if (st.state == UPD_ERROR) hint(rx, fy, UI_CROSS_14, "Tentar de novo");
    }
}
