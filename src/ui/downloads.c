/*
 * downloads.c — Fila Real de Downloads (Interface NULD 720p HD)
 *
 * Fila dinâmica de downloads acionada pela Loja Homebrew ou rede.
 * Sem dados mockados: inicia vazia e recebe requisições reais.
 * [○] Voltar ao Hub (SCREEN_HOME).
 * [X] Pausar / Retomar download.
 */

#include "ui/screens.h"
#include "ui/ui_text.h"
#include "ui/downloads.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "net/http_client.h"
#include "net/net_manager.h"
#include "util/ini.h"
#include "util/log.h"

#include <tamtypes.h>
#include <kernel.h>
#include <libpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>
#include <time.h>

extern void *_gp;

#define MAX_DOWNLOADS 32

typedef enum {
    DL_COMPLETED,
    DL_DOWNLOADING,
    DL_PAUSED,
    DL_QUEUED
} DownloadState;

typedef struct {
    char          title[64];
    char          dest[64];
    char          url[160];
    char          size_str[24];
    char          speed[24];
    u32           downloaded_bytes;
    u32           total_bytes;
    int           progress;    /* 0 a 100 */
    DownloadState state;
    int           cancel_requested;
} DownloadItem;

static DownloadItem s_queue[MAX_DOWNLOADS];
static int          s_queue_count = 0;
static int          s_sel         = 0;
static int          s_frame       = 0;
static int          s_from_store  = 0;

static u8 s_dl_stack[32 * 1024] __attribute__((aligned(16)));
static int s_dl_tid = -1;
static volatile int s_dl_thread_running = 0;
static volatile int s_dl_should_stop = 0;

static int download_progress_callback(u32 downloaded, u32 total, u32 bytes_sec, void *user)
{
    DownloadItem *item = (DownloadItem *)user;
    if (!item) return -1;
    if (item->cancel_requested) return 2; /* 2 = Cancelar e limpar temporario .part */
    if (s_dl_should_stop || item->state == DL_PAUSED) return 1;

    item->downloaded_bytes = downloaded;
    item->total_bytes = total;

    if (total > 0) {
        item->progress = (int)((downloaded * 100ULL) / total);
        if (item->progress > 100) item->progress = 100;
    } else {
        item->progress = (int)((downloaded / 1024) % 100);
    }

    if (bytes_sec >= 1024 * 1024) {
        snprintf(item->speed, sizeof(item->speed), "%.1f MB/s", bytes_sec / (1024.0f * 1024.0f));
    } else if (bytes_sec >= 1024) {
        snprintf(item->speed, sizeof(item->speed), "%u KB/s", bytes_sec / 1024);
    } else if (bytes_sec > 0) {
        snprintf(item->speed, sizeof(item->speed), "%u B/s", bytes_sec);
    } else {
        snprintf(item->speed, sizeof(item->speed), "0 B/s");
    }

    return 0;
}

static void process_single_download(DownloadItem *cur)
{
    if (!cur) return;

    /* 1. Assegura conexão de rede ativa */
    if (!net_manager_is_connected()) {
        net_manager_ensure_started();
        snprintf(cur->speed, sizeof(cur->speed), "Conectando...");
        int wait_cnt = 0;
        while (!net_manager_is_connected() && wait_cnt < 25 && !s_dl_should_stop) {
            usleep(200000);
            wait_cnt++;
        }
        if (!net_manager_is_connected()) {
            cur->state = DL_PAUSED;
            snprintf(cur->speed, sizeof(cur->speed), "Sem rede");
            return;
        }
    }

    /* 2. Normaliza URL relativa para servidor local se necessário */
    char full_url[256];
    if (strncmp(cur->url, "http://", 7) != 0 && strncmp(cur->url, "https://", 8) != 0) {
        const LauncherConfig *cfg = ini_get();
        const char *ip = (cfg && cfg->store_server_ip[0]) ? cfg->store_server_ip : "192.168.1.100";
        int port = (cfg && cfg->store_server_port > 0) ? cfg->store_server_port : 8080;
        if (cur->url[0] == '/') {
            snprintf(full_url, sizeof(full_url), "http://%s:%d%s", ip, port, cur->url);
        } else {
            snprintf(full_url, sizeof(full_url), "http://%s:%d/%s", ip, port, cur->url);
        }
    } else {
        snprintf(full_url, sizeof(full_url), "%s", cur->url);
    }

    /* 3. Determina nome do arquivo a partir da URL */
    char filename[128] = {0};
    const char *last_slash = strrchr(cur->url, '/');
    if (last_slash && *(last_slash + 1)) {
        const char *qmark = strchr(last_slash + 1, '?');
        int flen = qmark ? (int)(qmark - (last_slash + 1)) : (int)strlen(last_slash + 1);
        if (flen > 0 && flen < (int)sizeof(filename)) {
            memcpy(filename, last_slash + 1, flen);
            filename[flen] = '\0';
        }
    }

    if (filename[0] == '\0') {
        snprintf(filename, sizeof(filename), "%s.elf", cur->title);
        for (char *p = filename; *p; p++) {
            if (*p == ' ' || *p == '/' || *p == '\\') *p = '_';
        }
    }

    char full_dest[256];
    int dlen = strlen(cur->dest);
    if (dlen > 0 && (cur->dest[dlen - 1] == '/' || cur->dest[dlen - 1] == '\\')) {
        snprintf(full_dest, sizeof(full_dest), "%s%s", cur->dest, filename);
    } else {
        snprintf(full_dest, sizeof(full_dest), "%s/%s", cur->dest, filename);
    }

    log_info("Downloads: iniciando transferencia de '%s' para '%s'", full_url, full_dest);
    snprintf(cur->speed, sizeof(cur->speed), "Conectando...");

    /* 4. Executa o streaming via http_download_file */
    int st = http_download_file(full_url, full_dest, download_progress_callback, cur);

    if (st == 200) {
        cur->progress = 100;
        cur->state = DL_COMPLETED;
        snprintf(cur->speed, sizeof(cur->speed), "Concluido");
        log_info("Downloads: concluido com sucesso: %s", full_dest);
    } else if (cur->cancel_requested || st == HTTP_ERR_CANCELLED) {
        cur->state = DL_PAUSED;
        cur->cancel_requested = 0;
        snprintf(cur->speed, sizeof(cur->speed), "Cancelado");
        log_info("Downloads: cancelado pelo usuario: %s", full_dest);
    } else if (cur->state != DL_PAUSED) {
        cur->state = DL_PAUSED;
        snprintf(cur->speed, sizeof(cur->speed), "%s", http_client_errstr(st));
        log_warn("Downloads: erro no download (%d: %s)", st, http_client_errstr(st));
    }
}

static void downloads_thread_func(void *arg)
{
    (void)arg;
    log_info("Downloads: worker thread ativo");

    while (!s_dl_should_stop) {
        DownloadItem *cur = NULL;

        for (int i = 0; i < s_queue_count; i++) {
            if (s_queue[i].state == DL_DOWNLOADING) {
                cur = &s_queue[i];
                break;
            }
        }

        if (!cur) {
            for (int i = 0; i < s_queue_count; i++) {
                if (s_queue[i].state == DL_QUEUED) {
                    s_queue[i].state = DL_DOWNLOADING;
                    cur = &s_queue[i];
                    break;
                }
            }
        }

        if (!cur) {
            usleep(250000);
            continue;
        }

        process_single_download(cur);
    }

    s_dl_thread_running = 0;
    ExitDeleteThread();
}

static void start_download_thread(void)
{
    if (s_dl_thread_running) return;

    s_dl_thread_running = 1;
    s_dl_should_stop = 0;

    ee_thread_t th = {
        .func             = (void *)downloads_thread_func,
        .stack            = s_dl_stack,
        .stack_size       = sizeof(s_dl_stack),
        .gp_reg           = &_gp,
        .initial_priority = 0x48
    };

    s_dl_tid = CreateThread(&th);
    if (s_dl_tid >= 0) {
        StartThread(s_dl_tid, NULL);
        log_info("Downloads: thread de download criada (tid=%d)", s_dl_tid);
    } else {
        s_dl_thread_running = 0;
        log_error("Downloads: falha ao criar thread de download");
    }
}

#define DL_STOP_MAX_MS 10000 /* o mesmo limite das tarefas de capas e de icones */

void downloads_shutdown(void)
{
    if (!s_dl_thread_running) return;
    s_dl_should_stop = 1; /* o callback devolve 1: fecha o arquivo e guarda o .part */
    clock_t t0 = clock();
    int ms = 0;
    while (s_dl_thread_running && ms < DL_STOP_MAX_MS) {
        usleep(10000);
        ms = (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC);
    }
    if (s_dl_thread_running)
        log_warn("Partida: fila de downloads nao parou em %d ms (tid=%d); segue sem ser derrubada", ms, s_dl_tid);
    else
        log_info("Partida: fila de downloads parada em %d ms", ms);
}

void downloads_resume(void)
{
    if (s_dl_thread_running) s_dl_should_stop = 0;
    else if (s_queue_count > 0) start_download_thread();
}

void downloads_set_from_store(int from_store)
{
    s_from_store = from_store;
}

int downloads_add(const char *title, const char *url, const char *dest, const char *size_str)
{
    if (s_queue_count >= MAX_DOWNLOADS)
        return -1;

    DownloadItem *item = &s_queue[s_queue_count];
    snprintf(item->title, sizeof(item->title), "%s", title ? title : "Homebrew");
    snprintf(item->url, sizeof(item->url), "%s", url ? url : "");
    snprintf(item->dest, sizeof(item->dest), "%s", dest ? dest : "mass:/APPS/");
    snprintf(item->size_str, sizeof(item->size_str), "%s", size_str ? size_str : "Desconhecido");
    snprintf(item->speed, sizeof(item->speed), "Conectando...");
    item->progress = 0;
    item->state = (s_queue_count == 0) ? DL_DOWNLOADING : DL_QUEUED;

    s_queue_count++;
    log_info("Downloads: item '%s' adicionado a fila (%s)", item->title, item->url);

    start_download_thread();
    return s_queue_count - 1;
}

int downloads_get_count(void)
{
    return s_queue_count;
}

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 1, rgb);
    gfx_rect(x,         y + h - 1, w, 1, rgb);
    gfx_rect(x,         y,         1, h, rgb);
    gfx_rect(x + w - 1, y,         1, h, rgb);
}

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

void downloads_init(void)
{
    s_sel = 0;
    s_frame = 0;
    log_info("Downloads: tela inicializada");
}

void downloads_update(float dt)
{
    (void)dt;
    s_frame++;

    if (s_sel >= s_queue_count && s_queue_count > 0)
        s_sel = s_queue_count - 1;
    if (s_sel < 0)
        s_sel = 0;

    /* ○ → Cancela download em andamento ou volta (para Loja/Hub) */
    if (pad_pressed(PAD_CIRCLE)) {
        if (s_queue_count > 0 && s_queue[s_sel].state == DL_DOWNLOADING) {
            sound_play(SFX_EDGE, 80);
            s_queue[s_sel].cancel_requested = 1;
            return;
        }
        sound_play(SFX_PANEL, 70);
        if (s_from_store) {
            app_goto(SCREEN_STORE);
        } else {
            app_goto(SCREEN_HOME);
        }
        return;
    }

    if (s_queue_count == 0)
        return;

    if (pad_pressed(PAD_UP)) {
        if (s_sel > 0) { s_sel--; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }
    if (pad_pressed(PAD_DOWN)) {
        if (s_sel < s_queue_count - 1) { s_sel++; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }

    /* X alterna Pausar / Retomar */
    if (pad_pressed(PAD_CROSS)) {
        sound_play(SFX_CONFIRM, 85);
        DownloadItem *cur = &s_queue[s_sel];
        if (cur->state == DL_DOWNLOADING) cur->state = DL_PAUSED;
        else if (cur->state == DL_PAUSED) cur->state = DL_DOWNLOADING;
    }
}

void downloads_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 124;
    int footer_y = compact ? (gh - 48) : 638;

    /* 1. Fundo NULD: Limpeza completa do framebuffer com OLED profundo */
    gfx_alpha(0x80);
    gfx_scissor(0, 0, gw - 1, gh - 1);
    gfx_rect(0, 0, gw, gh, BG);
    splash_floor(s_frame / 120.0f, TEXT, 0x12);
    splash_mark(compact ? (float)(margin + 16) : 92.0f,
                compact ? 42.0f : 73.0f,
                compact ? 16.0f : 24.0f);

    /* 2. Header */
    gfx_text(&gfx_font_title, compact ? (margin + 42) : 140, compact ? ui_title_y() : 34, "Meus Downloads", TEXT);

    char header_info[96];
    snprintf(header_info, sizeof(header_info), "Fila: %d item(ns)  |  Interface eth0", s_queue_count);
    gfx_text(&gfx_font_mono, compact ? (margin + 42) : 140, compact ? 48 : 86, header_info, LABEL);

    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* 3. Lista de Downloads ou Mensagem de Vazio */
    int list_x = margin;
    int list_y = header_h + (compact ? 12 : 26);
    int list_w = gw - margin * 2;
    int item_h = compact ? 80 : 96;

    if (s_queue_count == 0) {
        int empty_box_h = 240;
        gfx_alpha(0x80);
        gfx_rect(list_x, list_y, list_w, empty_box_h, PANEL);
        frame1(list_x, list_y, list_w, empty_box_h, EDGE);

        gfx_icon(UI_NET_18, list_x + list_w / 2 - 9, list_y + 60, LABEL);
        const char *m1 = "Nenhum download ativo ou no historico.";
        const char *m2 = "Visite a aba Loja para instalar emuladores e aplicativos.";
        int m1_w = gfx_text_width(&gfx_font_ui, m1);
        int m2_w = gfx_text_width(&gfx_font_mono, m2);
        gfx_text(&gfx_font_ui,   list_x + (list_w - m1_w) / 2, list_y + 110, m1, TEXT);
        gfx_text(&gfx_font_mono, list_x + (list_w - m2_w) / 2, list_y + 144, m2, LABEL);
    } else {
        int vis = (footer_y - list_y + 8) / (item_h + 12); /* 4 itens; 3 em 480i */
        int start_i = (s_sel >= vis) ? (s_sel - vis + 1) : 0;
        ui_list_bar(list_x + list_w + 8, list_y, vis * (item_h + 12) - 12, s_queue_count, vis, start_i);
        for (int i = start_i; i < s_queue_count && i < start_i + vis; i++) {
            DownloadItem *e = &s_queue[i];
            int iy = list_y + (i - start_i) * (item_h + 12);
            int is_sel = (i == s_sel);

            gfx_alpha(0x80);
            gfx_rect(list_x, iy, list_w, item_h, is_sel ? ROW : PANEL);
            frame1(list_x, iy, list_w, item_h, is_sel ? ACID : EDGE);

            if (is_sel) {
                gfx_rect(list_x, iy, 4, item_h, ACID);
            }

            int ic = (e->state == DL_COMPLETED) ? UI_CROSS_14 : UI_NET_18;
            unsigned ic_col = (e->state == DL_COMPLETED) ? 0x4CAF50 :
                              (e->state == DL_DOWNLOADING ? ACID :
                              (e->state == DL_PAUSED ? 0xFF9F43 : LABEL));

            gfx_icon(ic, list_x + 20, iy + 24, ic_col);

            int y1 = iy + (compact ? 10 : 16), y2 = iy + (compact ? 36 : 44);
            const char *st_txt = (e->state == DL_COMPLETED)   ? "Concluido" :
                                 (e->state == DL_DOWNLOADING) ? "Baixando..." :
                                 (e->state == DL_PAUSED)      ? "Pausado" : "Na fila";
            int st_w = gfx_text_width(&gfx_font_mono, st_txt);
            gfx_text(&gfx_font_mono, list_x + list_w - st_w - 24, y1, st_txt, ic_col);
            ui_text(&gfx_font_ui, list_x + 52, y1, list_w - 92 - st_w, e->title, is_sel ? TEXT : TEXT2);

            char stat_str[96];
            char dl_str[24], tot_str[24];
            if (e->downloaded_bytes >= 1024 * 1024) snprintf(dl_str, sizeof(dl_str), "%.1f MB", (float)e->downloaded_bytes / (1024.0f * 1024.0f));
            else if (e->downloaded_bytes >= 1024) snprintf(dl_str, sizeof(dl_str), "%u KB", e->downloaded_bytes / 1024);
            else snprintf(dl_str, sizeof(dl_str), "%u B", e->downloaded_bytes);

            if (e->total_bytes >= 1024 * 1024) snprintf(tot_str, sizeof(tot_str), "%.1f MB", (float)e->total_bytes / (1024.0f * 1024.0f));
            else if (e->total_bytes >= 1024) snprintf(tot_str, sizeof(tot_str), "%u KB", e->total_bytes / 1024);
            else if (e->total_bytes > 0) snprintf(tot_str, sizeof(tot_str), "%u B", e->total_bytes);
            else snprintf(tot_str, sizeof(tot_str), "%s", e->size_str[0] ? e->size_str : "N/D");

            if (e->total_bytes > 0) {
                snprintf(stat_str, sizeof(stat_str), "%s / %s (%d%%)  |  %s", dl_str, tot_str, e->progress, e->speed);
            } else if (e->downloaded_bytes > 0) {
                snprintf(stat_str, sizeof(stat_str), "%s (%d%%)  |  %s", dl_str, e->progress, e->speed);
            } else {
                snprintf(stat_str, sizeof(stat_str), "%d%%  |  %s  |  %s", e->progress, e->speed, e->size_str);
            }
            int sw = gfx_text_width(&gfx_font_mono, stat_str);
            gfx_text(&gfx_font_mono, list_x + list_w - sw - 24, y2, stat_str, TEXT2);
            ui_path(&gfx_font_mono, list_x + 52, y2, list_w - 92 - sw, e->dest, LABEL);

            /* Barra de Progresso */
            int bar_x = list_x + 52;
            int bar_y = iy + (compact ? 62 : 72);
            int bar_w = list_w - 76;
            int bar_h = 8;

            gfx_rect(bar_x, bar_y, bar_w, bar_h, 0x161A21);
            frame1(bar_x, bar_y, bar_w, bar_h, EDGE);

            if (e->progress > 0) {
                int fill_w = (bar_w * e->progress) / 100;
                gfx_rect(bar_x, bar_y, fill_w, bar_h, ic_col);
            }
        }
    }

    /* 4. Rodapé */
    gfx_alpha(0x80);
    gfx_rect(margin, footer_y, gw - margin * 2, 1, EDGE);
    int rx = gw - margin;
    int is_cur_downloading = (s_queue_count > 0 && s_queue[s_sel].state == DL_DOWNLOADING);
    rx = hint(rx, UI_CIRCLE_14, NULL, is_cur_downloading ? "Cancelar Download" : (s_from_store ? "Voltar a Loja" : "Voltar ao Hub"));
    if (s_queue_count > 0) {
        rx = hint(rx, UI_CROSS_14, NULL, "Pausar / Retomar");
        (void)rx;

        if (gw >= 720) {
            int dpad_kw = gfx_text_width(&gfx_font_mono, "D-Pad") + 16;
            int dy = footer_y + 15;
            frame1(margin, dy, dpad_kw, 24, LABEL);
            gfx_text(&gfx_font_mono, margin + 8, dy + 4, "D-Pad", ACID);
            gfx_text(&gfx_font_ui, margin + dpad_kw + 10, dy + 2, "Navegar", TEXT2);
        }
    }
}
