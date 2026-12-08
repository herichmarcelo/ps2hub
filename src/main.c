#include "app.h"
#include "gfx/gfx.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/log.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "irx/irx_modules.h"

#include <kernel.h>
#include <libpad.h>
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

    /* 2b. Console real: log em arquivo no USB (ou na pasta do launcher), para diagnosticar travamentos */
    if (strncmp(g_boot_path, "host", 4) != 0) {
        if (log_open_file("mass0:/") != 0) {
            char root[200];
            snprintf(root, sizeof(root), "%s", g_boot_path);
            char *sl = strrchr(root, '/');
            if (sl) sl[1] = 0;
            else { char *c = strchr(root, ':'); if (c) c[1] = 0; }
            if (strncmp(root, "mc", 2) != 0) /* Memory Card: escrita lenta e gasta o cartao */
                log_open_file(root);
        }
    }

    log_info("BOOT: iniciado de '%s' (MMCE=%d, MX4SIO unit=%d)", g_boot_path[0] ? g_boot_path : "(vazio)",
             mmce_is_loaded(), mx4sio_get_unit());

    /* 3. Carrega configuracoes do launcher (pode ler de mass:/, mass0:, mc0:, host:) */
    ini_load(NULL);
    LauncherConfig *cfg = ini_get();
    i18n_scan_languages();
    i18n_set((LangId)cfg->lang);

    /* 4. Inicializa gamepad antes do video para detectar modo seguro (SELECT = 480i) */
    pad_init();
    pad_wait_ready(1000); /* o controle leva varios quadros ate ficar STABLE */
    pad_poll();
    int boot_video_mode = cfg->video_mode;
    if (pad_held(PAD_SELECT)) {
        /* Auto = 480i em console NTSC / 576i em console PAL (TV PAL antiga pode nao mostrar 60 Hz) */
        boot_video_mode = 6;
        log_info("BOOT: SELECT pressionado -> forcando modo seguro Auto (480i/576i)");
        if (!GFX_VIDEO_IS_SD(cfg->video_mode)) {
            /* Grava o modo seguro: sem isso o proximo boot voltaria ao modo que deu tela preta */
            cfg->video_mode = 6;
            cfg->boot_video_pending = 0;
            ini_save(cfg);
        }
    } else if (cfg->boot_video_pending && !GFX_VIDEO_IS_SD(boot_video_mode)) {
        log_warn("BOOT: Rede de seguranca ativada (boot anterior em modo %d falhou) -> voltando para Auto (SD)", boot_video_mode);
        boot_video_mode = 6;
        cfg->video_mode = 6;
        cfg->boot_video_pending = 0;
        ini_save(cfg);
    } else if (!GFX_VIDEO_IS_SD(boot_video_mode)) {
        cfg->boot_video_pending = 1;
        ini_save(cfg);
    }

    log_info("PS2 Launcher & NULD Console Hub v%s (video_mode=%d)", APP_VERSION, boot_video_mode);

    /* 5. Inicializa o subsistema grafico GS (com o Ajuste de Tela salvo para cada modo) */
    for (int m = 0; m < GFX_VIDEO_MODE_COUNT && m < 20; m++)
        gfx_screen_adjust_set(m, cfg->scr_x[m], cfg->scr_y[m], cfg->scr_pct[m] ? cfg->scr_pct[m] : 100);
    if (gfx_init_mode(boot_video_mode) == 0) {
        printf("Falha ao inicializar o subsistema de video GS\n");
        SleepThread();
        return 1;
    }

    /* 6. Inicializa subsistema de som SPU2 (audsrv) e aplicativo */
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
