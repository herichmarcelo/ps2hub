#include "app.h"
#include "gfx/gfx.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/log.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "irx/irx_modules.h"

#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <stdio.h>
#include <string.h>

char g_boot_path[256] = {0};

int main(int argc, char *argv[])
{
    if (argc > 0 && argv[0]) {
        strncpy(g_boot_path, argv[0], sizeof(g_boot_path) - 1);
    }

    /* 1. Inicializa SIF, IOP Heap, RPC, patches da BIOS e fileXio */
    init_ps2_hardware_pre();

    log_init();

#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif
    log_info("=========================================");
    log_info("PS2 Launcher & Hub v%s", APP_VERSION);
    log_info("=========================================");

    /* 2. Carrega os modulos de armazenamento USB (BDM Core, FATFS, USBD, USB Mass) */
    init_ps2_hardware_bdm();

    /* 3. Carrega configuracoes do launcher (pode ler de mass:/, mass0:, mc0:, host:) */
    ini_load(NULL);
    LauncherConfig *cfg = ini_get();
    i18n_scan_languages();
    i18n_set((LangId)cfg->lang);

    log_info("PS2 Launcher & NULD Console Hub v%s (720p HD)", APP_VERSION);

    /* 4. Inicializa o subsistema grafico GS */
    if (gfx_init() == 0) {
        printf("Falha ao inicializar o subsistema de video GS\n");
        SleepThread();
        return 1;
    }

    /* 5. Inicializa gamepad, subsistema de som SPU2 (audsrv) e aplicativo */
    pad_init();
    sound_init();
    sound_play(SFX_SPLASH, 100);
    app_init();

    /* 5. Loop principal — entra direto no menu com visual Carbon + Azul */
    for (;;) {
        pad_poll();
        app_tick(1.0f / 60.0f);
        gfx_begin();
        app_draw();
        gfx_end();
        gfx_flip();
    }

    return 0;
}
