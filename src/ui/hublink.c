/*
 * Tela HUB Link (Configuracoes > Rede > HUB Link): mostra o IP, a porta e o codigo de pareamento para o app do
 * celular, e o que o servidor esta fazendo (pedido, envio com velocidade medida). O servidor so fica ligado
 * enquanto esta tela esta aberta; O/Circulo volta para Configuracoes e desliga.
 */
#include "ui/screens.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "net/net_manager.h"
#include "net/hublink_server.h"
#include "ui/ui_text.h"
#include "util/log.h"
#include "util/ini.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>

static int s_frame = 0;

void hublink_background_apply(void)
{
    const LauncherConfig *cfg = ini_get();
    int want = cfg && cfg->hublink_always;
    HubLinkStatus st;
    hublink_server_status(&st);
    if (want && !st.running) {
        net_manager_ensure_started();
        hublink_server_start();
        log_info("HUB Link: ligado tambem nos menus (codigo na tela HUB Link)");
    } else if (!want && st.running && app_state()->screen != SCREEN_HUBLINK) {
        hublink_server_stop();
        log_info("HUB Link: desligado fora da tela HUB Link");
    }
}

void hublink_background_tick(void)
{
    if (app_state()->screen == SCREEN_HUBLINK)
        return; /* a propria tela chama hublink_server_main_tick */
    hublink_server_main_tick();
}

void hublink_init(void)
{
    s_frame = 0;
    net_manager_ensure_started();
    hublink_server_start();
    log_info("HUB Link: tela aberta");
}

void hublink_update(float dt)
{
    (void)dt;
    s_frame++;
    hublink_server_main_tick();
    if (pad_pressed(PAD_SQUARE)) {
        /* O pareamento fica salvo entre os jogos; o quadrado e o jeito de tirar o acesso do celular */
        hublink_server_new_code();
        sound_play(SFX_CONFIRM, 75);
    }
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        app_goto(SCREEN_SETTINGS); /* app_goto desliga o servidor ao sair desta tela */
    }
}

static void text_center(const gfx_font *f, int cx, int y, const char *s, unsigned rgb)
{
    gfx_text(f, cx - gfx_text_width(f, s) / 2, y, s, rgb);
}

void hublink_draw(void)
{
    HubLinkStatus st;
    hublink_server_status(&st);

    int gw = gfx_w(), gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 124;
    int cx = gw / 2;

    gfx_alpha(0x80);
    gfx_scissor(0, 0, gw - 1, gh - 1);
    gfx_rect(0, 0, gw, gh, BG);
    splash_floor(s_frame / 120.0f, TEXT, 0x12);
    splash_mark(compact ? (float)(margin + 16) : 92.0f, compact ? 42.0f : 73.0f, compact ? 16.0f : 24.0f);

    gfx_text(&gfx_font_title, compact ? (margin + 42) : 140, compact ? ui_title_y() : 34, "HUB Link", TEXT);
    gfx_text(&gfx_font_mono, compact ? (margin + 42) : 140, compact ? 48 : 86,
             "Gerencie jogos e capas pelo celular, na mesma rede", LABEL);
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* Caixa central: endereco e codigo */
    int box_w = compact ? gw - margin * 2 : 760;
    int box_h = compact ? 220 : 300;
    int bx = cx - box_w / 2, by = header_h + (compact ? 16 : 40);
    gfx_rect(bx, by, box_w, box_h, PANEL);
    gfx_rect(bx, by, box_w, 1, EDGE);
    gfx_rect(bx, by + box_h - 1, box_w, 1, EDGE);

    char line[128];
    const char *ip = net_manager_get_ip();
    int y = by + (compact ? 18 : 30);
    if (st.listening && ip && ip[0]) {
        text_center(&gfx_font_mono, cx, y, "No app HUB Link, escolha este PS2 ou digite o endereco:", LABEL);
        y += compact ? 32 : 44;
        snprintf(line, sizeof(line), "%s : %d", ip, HUBLINK_HTTP_PORT);
        text_center(&gfx_font_title, cx, y, line, TEXT);
        y += compact ? 52 : 74;
        text_center(&gfx_font_mono, cx, y, "Codigo de pareamento", LABEL);
        y += compact ? 26 : 34;
        char spaced[16];
        snprintf(spaced, sizeof(spaced), "%.3s %.3s", st.code, st.code + 3);
        text_center(&gfx_font_title, cx, y, spaced, ACID);
    } else {
        y += compact ? 60 : 90;
        text_center(&gfx_font_ui, cx, y, st.status[0] ? st.status : "Ligando", TEXT);
        y += 40;
        text_center(&gfx_font_mono, cx, y, "Ligue o cabo de rede do PS2 no roteador do Wi-Fi do celular.", LABEL);
    }

    /* Estado e envio em andamento */
    int sy = by + box_h + (compact ? 14 : 28);
    snprintf(line, sizeof(line), "Estado: %s", st.status);
    gfx_text(&gfx_font_ui, bx, sy, line, TEXT2);
    if (st.device[0]) {
        snprintf(line, sizeof(line), "Celular: %.40s   Pedidos: %d", st.device, st.requests);
        gfx_text(&gfx_font_mono, bx, sy + 30, line, LABEL);
    }
    if (st.xfer_total > 0) {
        int pw = box_w, py = sy + 64;
        unsigned pct = (unsigned)(st.xfer_done * 100ULL / st.xfer_total);
        if (pct > 100) pct = 100;
        gfx_rect(bx, py, pw, 10, EDGE);
        gfx_rect(bx, py, pw * (int)pct / 100, 10, ACID);
        snprintf(line, sizeof(line), "%.40s  %u%%  %u MB de %u MB  %u KB/s (medido)", st.xfer_name, pct,
                 (unsigned)(st.xfer_done >> 20), (unsigned)(st.xfer_total >> 20), st.xfer_kbps);
        gfx_text(&gfx_font_mono, bx, py + 18, line, LABEL);
    } else if (st.last_error[0]) {
        snprintf(line, sizeof(line), "Ultimo aviso: %.80s", st.last_error);
        gfx_text(&gfx_font_mono, bx, sy + 64, line, LABEL);
    }

    /* Rodape */
    int fy = (gh < 600) ? (gh - 34) : 652;
    const LauncherConfig *cfg = ini_get();
    const char *hint = (cfg && cfg->hublink_always) ? "[]  Codigo novo     O  Voltar (continua ligado)"
                                                    : "[]  Codigo novo     O  Sair (desliga o HUB Link)";
    gfx_text(&gfx_font_mono, gw - margin - gfx_text_width(&gfx_font_mono, hint), fy + 3, hint, LABEL);
}
