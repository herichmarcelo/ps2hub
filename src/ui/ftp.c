/*
 * Tela Servidor FTP (Configuracoes > Rede > Servidor FTP): mostra o endereco, o usuario e a senha para digitar no
 * FileZilla, no WinSCP ou no Explorador do Windows, e o arquivo a caminho com a velocidade medida.
 * O servidor so fica ligado enquanto esta tela esta aberta. O HUB Link descansa enquanto isso: o lwIP do PS2 so tem
 * lugar para 5 conexoes (ver net/ftp_server.c).
 */
#include "ui/screens.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "net/net_manager.h"
#include "net/ftp_server.h"
#include "net/hublink_server.h"
#include "games/scan.h"
#include "ui/ui_text.h"
#include "util/log.h"
#include "util/ini.h"

#include <libpad.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int s_frame = 0;
static int s_ask_exit = 0; /* quadros que faltam para o segundo O */

static void new_password(LauncherConfig *cfg)
{
    static unsigned seed = 0;
    seed ^= (unsigned)clock() * 2654435761u ^ (unsigned)time(NULL) ^ (unsigned)(uintptr_t)&seed;
    seed = seed * 1103515245u + 12345u;
    snprintf(cfg->ftp_password, sizeof(cfg->ftp_password), "%06u", (seed >> 8) % 1000000u);
    ini_save(cfg);
}

static void server_on(void)
{
    LauncherConfig *cfg = ini_get();
    if (!cfg) return;
    if (strlen(cfg->ftp_password) < 6) new_password(cfg);
    ftp_server_start(cfg->ftp_password);
}

void ftp_screen_init(void)
{
    s_frame = 0;
    s_ask_exit = 0;
    net_manager_ensure_started();
    hublink_server_stop();
    server_on();
    log_info("FTP: tela aberta");
}

/* app_goto chama ao sair da tela, por qualquer caminho */
void ftp_screen_leave(void)
{
    ftp_server_stop();
    if (ftp_server_take_dirty()) {
        log_info("FTP: algo mudou, varrendo os jogos de novo");
        games_scan_all();
    }
    hublink_background_apply(); /* "HUB Link sempre ligado": volta a ouvir */
}

/* START volta ao inicio em qualquer tela; com um arquivo a caminho ele vale como O, que pergunta antes */
int ftp_screen_uses_start(void)
{
    FtpStatus st;
    ftp_server_status(&st);
    return st.busy;
}

void ftp_screen_update(float dt)
{
    (void)dt;
    FtpStatus st;
    ftp_server_status(&st);
    s_frame++;
    if (s_ask_exit > 0) s_ask_exit--;
    if (!st.busy) s_ask_exit = 0;
    if (pad_pressed(PAD_SQUARE) && !st.busy) {
        LauncherConfig *cfg = ini_get();
        ftp_server_stop(); /* quem estava dentro com a senha antiga sai */
        if (cfg) new_password(cfg);
        server_on();
        sound_play(SFX_CONFIRM, 75);
    }
    if (pad_pressed(PAD_CIRCLE) || (st.busy && pad_pressed(PAD_START))) {
        sound_play(SFX_PANEL, 70);
        if (st.busy && !s_ask_exit) {
            s_ask_exit = 300;
            return;
        }
        app_goto(SCREEN_SETTINGS); /* app_goto desliga o servidor */
    }
}

static int size_text(unsigned long long v, char *out, int n)
{
    if (v >= (1ULL << 20)) return snprintf(out, n, "%u MB", (unsigned)(v >> 20));
    return snprintf(out, n, "%u KB", (unsigned)(v >> 10));
}

void ftp_screen_draw(void)
{
    FtpStatus st;
    ftp_server_status(&st);
    const LauncherConfig *cfg = ini_get();

    int gw = gfx_w(), gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 124;
    int tx = compact ? margin + 42 : 140;
    int th = gfx_text_height(&gfx_font_ui), tt = gfx_text_height(&gfx_font_title);

    gfx_alpha(0x80);
    gfx_scissor(0, 0, gw - 1, gh - 1);
    gfx_rect(0, 0, gw, gh, BG);
    splash_floor(s_frame / 120.0f, TEXT, 0x12);
    splash_mark(compact ? (float)(margin + 16) : 92.0f, compact ? 42.0f : 73.0f, compact ? 16.0f : 24.0f);
    gfx_text(&gfx_font_title, tx, compact ? ui_title_y() : 34, "Servidor FTP", TEXT);
    ui_text(&gfx_font_ui, tx, compact ? 48 : 84, gw - margin - tx, "Copie arquivos do computador sem tirar o pendrive", LABEL);
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* Caixa: endereco, usuario e senha */
    int box_w = compact ? gw - margin * 2 : 860;
    int bx = (gw - box_w) / 2, by = header_h + (compact ? 12 : 36);
    int pad = compact ? 14 : 28, row = tt + (compact ? 8 : 18);
    int box_h = pad * 2 + th + (compact ? 8 : 18) + row * 3;
    gfx_rect(bx, by, box_w, box_h, PANEL);
    gfx_rect(bx, by, box_w, 1, EDGE);
    gfx_rect(bx, by + box_h - 1, box_w, 1, EDGE);
    int y = by + pad, ix = bx + pad, iw = box_w - pad * 2;
    const char *ip = net_manager_get_ip();
    if (st.listening && ip && ip[0] && cfg) {
        static const char *const lab[3] = { "Servidor", "Usuário", "Senha" };
        const char *val[3] = { ip, FTP_USER, cfg->ftp_password };
        int lw = compact ? 110 : 160;
        ui_text(&gfx_font_ui, ix, y, iw, "No FileZilla ou no WinSCP (FTP, porta 21), digite:", LABEL);
        y += th + (compact ? 8 : 18);
        for (int i = 0; i < 3; i++) {
            gfx_text(&gfx_font_ui, ix, ui_mid(&gfx_font_ui, y, tt), lab[i], TEXT2);
            gfx_text(&gfx_font_title, ix + lw, y, val[i], i == 2 ? ACID : TEXT);
            y += row;
        }
    } else {
        ui_text(&gfx_font_ui, ix, y, iw, st.status[0] ? st.status : "Ligando", TEXT);
        ui_text_wrap(&gfx_font_ui, ix, y + th + 12, iw, th + 4, 2, "O PS2 precisa estar no mesmo roteador do computador.", LABEL);
    }

    /* Estado e arquivo a caminho */
    int fy = (gh < 600) ? (gh - 34) : 652;
    int sy = by + box_h + (compact ? 10 : 24);
    char line[160];
    ui_text(&gfx_font_ui, bx, sy, box_w, s_ask_exit ? "Há um arquivo a caminho. Aperte O de novo para interromper." : st.status,
            s_ask_exit ? ACID : TEXT);
    sy += th + 10;
    if (st.busy) {
        char a[24], b[24];
        size_text(st.xfer_done, a, sizeof(a));
        if (st.xfer_total > 0) {
            unsigned pct = (unsigned)(st.xfer_done * 100ULL / st.xfer_total);
            if (pct > 100) pct = 100;
            gfx_rect(bx, sy, box_w, 8, EDGE);
            gfx_rect(bx, sy, box_w * (int)pct / 100, 8, ACID);
            sy += 16;
            size_text(st.xfer_total, b, sizeof(b));
            snprintf(line, sizeof(line), "%s de %s   %u KB/s", a, b, st.xfer_kbps);
        } else {
            snprintf(line, sizeof(line), "%s recebidos   %u KB/s", a, st.xfer_kbps);
        }
        ui_text(&gfx_font_ui, bx, sy, box_w, line, TEXT2);
    } else {
        if (st.files > 0) snprintf(line, sizeof(line), "Arquivos: %d   Última velocidade: %u KB/s", st.files, st.xfer_kbps);
        else snprintf(line, sizeof(line), "Use só na rede de casa: o FTP não tem criptografia.");
        ui_text(&gfx_font_ui, bx, sy, box_w, line, LABEL);
    }
    if (st.last_error[0] && sy + 2 * (th + 6) < fy) {
        snprintf(line, sizeof(line), "Último aviso: %.90s", st.last_error);
        ui_text(&gfx_font_ui, bx, sy + th + 6, box_w, line, LABEL);
    }

    const char *hint = st.busy ? "O  Interromper" : "[]  Senha nova     O  Sair e desligar";
    gfx_text(&gfx_font_ui, gw - margin - gfx_text_width(&gfx_font_ui, hint), fy + 3, hint, LABEL);
}
