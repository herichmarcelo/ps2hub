#include "games/launch.h"
#include "games/covers_mgr.h"
#include "games/mx4sio_auto.h"
#include "games/save_icon.h"
#include "fs/boot_installer.h"
#include "ui/downloads.h"
#include "ui/ui_text.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "util/log.h"
#include "util/watchdog.h"

#include <stdio.h>
#include <time.h>

void launch_show(const char *title, const char *msg)
{
    launch_show_note(title, msg, NULL);
}

void launch_show_note(const char *title, const char *msg, const char *note)
{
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
    covers_shutdown();
    save_icon_shutdown();
    downloads_shutdown();
    mx4sio_auto_settle();
    log_info("Partida (%s): espera pelas tarefas de fundo: %d ms", path,
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC));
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

int launch_prepare_return(const char *title, const char *msg)
{
    s_return_title = title;
    s_return_wrote = 0;
    int ok = boot_installer_prepare_return(0, return_writing);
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
    log_info("Partida: o programa nao abriu; tarefas de fundo religadas");
}
