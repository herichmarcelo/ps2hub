#include "games/launch.h"
#include "fs/hdd_manager.h"
#include "games/covers_mgr.h"
#include "games/mx4sio_auto.h"
#include "games/save_icon.h"
#include "games/ra_client.h"
#include "net/hublink_server.h"
#include "net/ftp_server.h"
#include "ui/screens.h"
#include "fs/boot_installer.h"
#include "ui/downloads.h"
#include "ui/ui_text.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include <unistd.h>
#include "input/pad.h"
#include "util/ini.h"
#include "media/hms_engine.h"
#include "util/log.h"
#include "util/watchdog.h"

#include <libpad.h>
#include <stdio.h>
#include <time.h>

static char s_title[96]; /* para o partidas.txt */

void launch_show(const char *title, const char *msg)
{
    launch_show_note(title, msg, NULL);
}

void launch_show_note(const char *title, const char *msg, const char *note)
{
    snprintf(s_title, sizeof(s_title), "%s", title ? title : "");
    int gw = gfx_w(), gh = gfx_h();
    gfx_begin();
    gfx_rect(0, 0, gw, gh, BG);
    ui_head_center(gh / 2 - 40, title, TEXT);
    ui_center(&gfx_font_mono, 20, gh / 2 + 12, gw - 40, msg, ACID);
    if (note)
        ui_center(&gfx_font_mono, 20, gh / 2 + 60, gw - 40, note, TEXT2);
    gfx_end();
    gfx_flip();
    watchdog_main_tick(); /* esta tela tambem mostra gravacoes demoradas: o programa esta andando */
}

void launch_stop_tasks(const char *path)
{
    /* Ate a 1.0.86 so a partida pelo Neutrino parava as tarefas. Nos outros caminhos a tarefa de capas seguia
     * viva, e LoadELFFromFile reinicia o IOP: um pedido de arquivo podia cair no meio do reinicio. */
    clock_t t0 = clock();
    log_play_begin(s_title);
    ftp_server_stop();
    hublink_server_stop(); /* HUB Link: as portas fecham antes de a rede ser desligada */
    ra_client_stop();      /* conquistas: nenhuma pergunta ao celular fica pela metade */
    covers_shutdown();
    save_icon_shutdown();
    downloads_shutdown();
    mx4sio_auto_settle();
    log_info("Partida (%s): espera pelas tarefas de fundo: %d ms", path,
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC));
}

#define HDD_WAIT_MAX_S 120 /* no PCSX2 com adaptador de rede e sem HD, cada tentativa do atad leva 31 s */

void launch_wait_hdd(const char *title)
{
    hms_engine_stop(); /* jogo aberto pelo celular com o player tocando: a tarefa de leitura nao pode seguir */
    /* hdd_manager_is_present() vale 0 durante a procura: a espera depende do estado, nao dele */
    clock_t t0 = clock();
    int shown = -1, s = 0;
    while (hdd_manager_get_state() == HDD_STATE_LOADING && s < HDD_WAIT_MAX_S) {
        s = (int)((clock() - t0) / CLOCKS_PER_SEC);
        if (s != shown) {
            char msg[48];
            snprintf(msg, sizeof(msg), "PROCURANDO O HD... %d s", s);
            launch_show_note(title, msg, "Sem HD? Desative o HD Interno em Configuracoes.");
            shown = s;
        }
        usleep(50000);
    }
    if (shown >= 0)
        log_info("Partida: espera pela procura do HD: %d s (estado %d)", s, (int)hdd_manager_get_state());
}

void launch_release_hdd(const char *title)
{
    launch_wait_hdd(title);
    if (hdd_manager_is_present() && hdd_manager_get_state() == HDD_STATE_READY)
        hdd_manager_shutdown();
}

static const char *s_return_title;
static int s_return_wrote; /* 1 = a tela mostra a gravacao */

static void return_writing(int pct)
{
    char msg[40] = "CONFERINDO O MEMORY CARD...";
    if (pct < 100)
        snprintf(msg, sizeof(msg), "GRAVANDO NO MEMORY CARD... %2d%%", pct);
    launch_show_note(s_return_title, msg, "So na primeira vez desta versao do HUB. Nao desligue.");
    s_return_wrote = 1;
}

/* O mc0:/BOOT/BOOT.ELF e de outro programa. E ele que o FreeMcBoot ou o exploit do cartao (OpenTuna, por exemplo)
 * abre ao ligar o console. Pergunta antes de trocar: 1 = trocar (o antigo vira BOOT_OLD.ELF), 0 = manter. */
static int ask_replace_boot(const char *title)
{
    for (int frames = 0;; frames++) {
        pad_poll();
        if (frames > 20) { /* ignora o X que abriu o jogo */
            if (pad_pressed(PAD_CROSS))
                return 1;
            if (pad_pressed(PAD_CIRCLE))
                return 0;
        }
        int gw = gfx_w(), gh = gfx_h();
        gfx_begin();
        gfx_rect(0, 0, gw, gh, BG);
        ui_head_center(gh / 2 - 120, title, TEXT);
        ui_center(&gfx_font_mono, 20, gh / 2 - 70, gw - 40, "O MEMORY CARD JA TEM OUTRO PROGRAMA EM mc0:/BOOT/BOOT.ELF", ACID);
        ui_center(&gfx_font_mono, 20, gh / 2 - 30, gw - 40, "E o que o console abre ao ligar (FreeMcBoot ou exploit).", TEXT2);
        ui_center(&gfx_font_mono, 20, gh / 2, gw - 40, "Para voltar do jogo ao HUB, o HUB grava o BOOT.ELF dele ali.", TEXT2);
        ui_center(&gfx_font_mono, 20, gh / 2 + 30, gw - 40, "O antigo fica guardado em mc0:/BOOT/BOOT_OLD.ELF.", TEXT2);
        ui_center(&gfx_font_mono, 20, gh / 2 + 90, gw - 40, "[X] TROCAR      [O] MANTER (SEM VOLTA AO HUB)", ACID);
        gfx_end();
        gfx_flip();
        watchdog_main_tick();
    }
}

int launch_prepare_return(const char *title, const char *msg)
{
    s_return_title = title;
    s_return_wrote = 0;
    if (boot_installer_owner(0) == 2) {
        LauncherConfig *cfg = ini_get();
        if (cfg && cfg->boot_mc_keep) {
            log_info("Volta ao HUB: mc0:/BOOT/BOOT.ELF e de outro programa; o usuario ja escolheu manter");
            return 0;
        }
        int yes = ask_replace_boot(title);
        log_info("Volta ao HUB: mc0:/BOOT/BOOT.ELF e de outro programa; o usuario escolheu %s", yes ? "trocar" : "manter");
        launch_show(title, msg);
        if (!yes) {
            if (cfg) {
                cfg->boot_mc_keep = 1;
                ini_save(cfg);
            }
            return 0;
        }
        boot_installer_allow_foreign(1);
    }
    int ok = boot_installer_prepare_return(0, return_writing);
    boot_installer_allow_foreign(0);
    if (s_return_wrote)
        launch_show(title, msg);
    return ok;
}

void launch_resume_tasks(void)
{
    covers_resume();
    save_icon_resume();
    downloads_resume();
    watchdog_resume();
    ra_client_resume();
    hublink_background_apply(); /* "HUB Link sempre ligado": volta a ouvir */
    log_info("Partida: o programa nao abriu; tarefas de fundo religadas");
}
