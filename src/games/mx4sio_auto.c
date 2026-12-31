#include "games/mx4sio_auto.h"
#include "games/covers_mgr.h"
#include "games/emu_manager.h"
#include "games/scan.h"
#include "gfx/gfx.h"
#include "irx/irx_modules.h"
#include "ui/games.h"
#include "util/ini.h"
#include "util/log.h"
#include "util/watchdog.h"

extern int g_boot_safe; /* main.c: SELECT segurado no boot */

/* Tempos escolhidos no projeto, nao medidas do console. O driver olha o cartao uma vez por segundo
 * (modules/mx4sio_bd/src/mx4sio.c, sd_detect_thread), entao 15 s sao umas 14 tentativas. */
#define LOAD_AFTER_S 1.5f  /* o mesmo do HDD automatico (app.c) */
#define SEARCH_S     15.0f /* sem cartao ate aqui: anota "sem cartao" */
#define RETRIES      3     /* cartao que ja funcionou e nao subiu: tenta mais vezes nesta sessao */
#define RETRY_S      3.0f
#define ALIVE_S      5.0f  /* HUB vivo depois de ler o cartao: a tentativa deu certo */

static int s_marked = 0;                    /* esta sessao gravou uma tentativa ainda sem resultado */
static int s_before_mark = MX4SIO_AUTO_NOVO; /* valor antes da marca */
static int s_retry = 0;                     /* tentativas que faltam quando o slot 2 pareceu ter Memory Card */
static int s_scan_in = 0;                   /* quadros ate a leitura: o aviso precisa aparecer antes */

static void set_state(int st)
{
    LauncherConfig *cfg = ini_get();
    s_marked = 0;
    if (!cfg || cfg->mx4sio_auto == st)
        return;
    log_info("MX4SIO: mx4sio_auto %d -> %d", cfg->mx4sio_auto, st);
    cfg->mx4sio_auto = st;
    ini_save(cfg);
}

static void auto_load(LauncherConfig *cfg)
{
    int st = cfg->mx4sio_auto;
    if (mx4sio_is_loaded())
        return;
    watchdog_step_main("MX4SIO: carga do driver");
    if (g_boot_safe) {
        log_info("MX4SIO: SELECT no boot - driver nao carregado sozinho");
        return;
    }
    if (st == MX4SIO_AUTO_TRY2) {
        log_warn("MX4SIO: duas tentativas seguidas sem resultado - abra MX4SIO em Arquivos para tentar de novo");
        return;
    }
    if (st == MX4SIO_AUTO_SEM) {
        log_info("MX4SIO: sem cartao na ultima busca - abra MX4SIO em Arquivos para procurar de novo");
        return;
    }
    if (!mx4sio_can_load()) {
        s_retry = 0;
        return;
    }
    if (st != MX4SIO_AUTO_OK) {
        /* Gravado ANTES de tocar no slot 2: se o console travar aqui, o proximo boot sabe */
        set_state(st == MX4SIO_AUTO_NOVO ? MX4SIO_AUTO_TRY1 : MX4SIO_AUTO_TRY2);
        s_before_mark = st;
        s_marked = 1;
    }
    if (mx4sio_load() == 0) {
        s_retry = 0;
        return;
    }
    /* Memory Card no slot 2, ou o driver recusou ficar; sem travar.
     * Quem ja teve cartao continua automatico: uma falha so (por exemplo na volta de um jogo) gravava "sem cartao" no
     * launcher.ini, e o MX4SIO nao subia mais em nenhum boot. */
    if (st != MX4SIO_AUTO_OK) {
        set_state(MX4SIO_AUTO_SEM);
        return;
    }
    s_retry = s_retry > 0 ? s_retry - 1 : RETRIES;
    log_warn("MX4SIO: o driver nao entrou, mas este console ja teve cartao; tentativas que faltam: %d", s_retry);
}

static void scan_card(void)
{
    watchdog_step_main("MX4SIO: lendo os jogos do cartao");
    games_scan_mx4sio_only();
    emu_manager_storage_changed();
    LauncherConfig *c = ini_get();
    if (c && c->cover_download && !g_games_diag) {
        covers_emu_session_clear(NULL);
        covers_start_downloader();
    }
}

void mx4sio_auto_tick(float dt)
{
    static float t_boot = 0.0f, t_search = 0.0f, t_poll = 0.0f, t_alive = -1.0f;
    static int auto_done = 0, gave_up = 0, scanned_unit = -1;
    LauncherConfig *cfg = ini_get();
    if (!cfg)
        return;

    if (!auto_done && cfg->wizard_completed) {
        t_boot += dt;
        if (t_boot >= LOAD_AFTER_S && iop_mod_is_free()) {
            auto_done = 1;
            auto_load(cfg);
        }
    }

    if (s_retry > 0) {
        static float t_retry = 0.0f;
        t_retry += dt;
        if (t_retry >= RETRY_S && iop_mod_is_free()) {
            t_retry = 0.0f;
            auto_load(cfg);
        }
    }

    if (mx4sio_is_loaded() && mx4sio_get_unit() < 0) {
        t_search += dt;
        t_poll += dt;
        if (t_poll >= (t_search < SEARCH_S ? 0.5f : 2.0f)) {
            t_poll = 0.0f;
            mx4sio_poll();
        }
        if (!gave_up && t_search >= SEARCH_S) {
            gave_up = 1;
            log_info("MX4SIO: nenhum cartao SD em %d s (a busca segue, mais espacada)", (int)SEARCH_S);
            if (cfg->mx4sio_auto != MX4SIO_AUTO_OK) /* quem ja teve cartao continua automatico */
                set_state(MX4SIO_AUTO_SEM);
        }
    }

    int unit = mx4sio_get_unit();
    if (unit >= 0 && unit != scanned_unit) {
        if (s_scan_in == 0) {
            s_scan_in = 3;
        } else if (--s_scan_in == 0) {
            scanned_unit = unit;
            scan_card();
            t_alive = 0.0f;
        }
    }
    if (t_alive >= 0.0f) {
        t_alive += dt;
        if (t_alive >= ALIVE_S) {
            t_alive = -1.0f;
            set_state(MX4SIO_AUTO_OK);
        }
    }
}

void mx4sio_auto_draw(void)
{
    if (s_scan_in <= 0)
        return;
    const char *msg = "MX4SIO: lendo os jogos do cartao SD...";
    int w = gfx_text_width(&gfx_font_ui, msg) + 40;
    int x = (gfx_w() - w) / 2, y = gfx_h() / 12;
    gfx_rect(x, y, w, 40, 0x101018);
    gfx_rect(x, y, w, 2, 0x38BDF8);
    gfx_text(&gfx_font_ui, x + 20, y + 10, msg, 0xFFFFFF);
}

void mx4sio_auto_settle(void)
{
    if (s_marked)
        set_state(mx4sio_get_unit() >= 0 ? MX4SIO_AUTO_OK : s_before_mark);
}
