#include "app.h"
#include "gfx/gfx.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/log.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "games/igr.h"
#include "games/favorites.h"
#include "irx/irx_modules.h"

#include <kernel.h>
#include <libpad.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <stdio.h>
#include <string.h>
#include "util/boottime.h"

char g_boot_path[256] = {0};
int g_boot_safe = 0; /* SELECT segurado no boot: video basico e MX4SIO sem carga automatica */

int main(int argc, char *argv[])
{
    if (argc > 0 && argv[0]) {
        strncpy(g_boot_path, argv[0], sizeof(g_boot_path) - 1);
    }

    boot_mark("inicio"); /* zera o relogio da medida do boot (util/boottime.c) */

    /* 1. Inicializa SIF, IOP Heap, RPC, patches da BIOS e fileXio */
    init_ps2_hardware_pre();

    log_init();
    boot_mark("IOP e fileXio");

#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif
    log_info("=========================================");
    log_info("PS2 Launcher & Hub v%s", APP_VERSION);
    log_info("=========================================");

    /* 2. Carrega os modulos de armazenamento USB (BDM Core, FATFS, USBD, USB Mass) */
    init_ps2_hardware_bdm();
    boot_mark("USB (BDM e pendrive)");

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

    /* argv[1] vem do BOOT.ELF do memory card: "BOOT.ELF:<tempo que ele levou>" (src/boot/boot.c) */
    log_info("BOOT: iniciado de '%s' (MMCE=%d)%s%s", g_boot_path[0] ? g_boot_path : "(vazio)", mmce_is_loaded(),
             argc > 1 && argv[1] ? " por " : "", argc > 1 && argv[1] ? argv[1] : "");
    igr_log_last_return();
    boot_mark("log em arquivo");

    /* 3. Carrega configuracoes do launcher (pode ler de mass:/, mass0:, mc0:, host:) */
    ini_load(NULL);
    LauncherConfig *cfg = ini_get();
    i18n_scan_languages();
    i18n_set((LangId)cfg->lang);

    /* Estatisticas: fecha a partida do ultimo jogo (com o tempo, se ele voltou pelo atalho) */
    stats_boot();
    boot_mark("launcher.ini, idioma e estatisticas");

    /* 4. Inicializa gamepad antes do video para detectar modo seguro (SELECT = 480i) */
    pad_init();
    pad_wait_ready(1000); /* o controle leva varios quadros ate ficar STABLE */
    pad_poll();
    boot_mark("controle");
    int boot_video_mode = cfg->video_mode;
    /* Com START, L1 ou R1 junto nao e pedido de modo seguro: sao os seis botoes da volta do jogo, que o usuario ainda
     * segura. Sem esta separacao a volta trocava o 720p por 480i e pulava o MX4SIO. */
    int return_combo = pad_held(PAD_SELECT) && pad_held(PAD_START | PAD_L1 | PAD_R1);
    /* Quem solta os outros cinco antes do SELECT tambem esta voltando do jogo: o recado do ee_core diz isso */
    if (pad_held(PAD_SELECT) && igr_came_back(NULL))
        return_combo = 1;
    if (return_combo)
        log_info("BOOT: botoes da volta do jogo ainda segurados; SELECT nao conta como modo seguro");
    if (pad_held(PAD_SELECT) && !return_combo) {
        g_boot_safe = 1;
        /* Auto = 480i em console NTSC / 576i em console PAL (TV PAL antiga pode nao mostrar 60 Hz) */
        boot_video_mode = 6;
        log_info("BOOT: SELECT pressionado -> forcando modo seguro Auto (480i/576i)");
        if (!GFX_VIDEO_IS_SD(cfg->video_mode)) {
            /* Grava o modo seguro: sem isso o proximo boot voltaria ao modo que deu tela preta */
            cfg->video_mode = 6;
            cfg->boot_video_pending = 0;
            ini_save(cfg);
        }
    } else if (!GFX_VIDEO_IS_SD(boot_video_mode) && boot_video_mode == cfg->video_ok) {
        /* Modo que o usuario ja confirmou: abre direto, sem perguntar e sem gravar nada. Ate a 1.0.86 todo boot
         * em HD pedia START de novo e, sem resposta em 30 s, gravava 480i por cima do 720p. */
        log_info("BOOT: modo de video %d ja confirmado pelo usuario", boot_video_mode);
        cfg->boot_video_pending = 0;
    } else if (cfg->boot_video_pending && !GFX_VIDEO_IS_SD(boot_video_mode)) {
        log_warn("BOOT: Rede de seguranca ativada (boot anterior em modo %d sem confirmacao) -> voltando para Auto (SD)", boot_video_mode);
        boot_video_mode = 6;
        cfg->video_mode = 6;
        cfg->boot_video_pending = 0;
        ini_save(cfg);
    } else if (!GFX_VIDEO_IS_SD(boot_video_mode)) {
        cfg->boot_video_pending = 1; /* HD nunca confirmado (launcher.ini editado a mao): app.c pede START */
        ini_save(cfg);
    }

    log_info("PS2 Launcher & NULD Console Hub v%s (video_mode=%d)", APP_VERSION, boot_video_mode);

    /* 5. Inicializa o subsistema grafico GS (com o Ajuste de Tela salvo para cada modo) */
    for (int m = 0; m < GFX_VIDEO_MODE_COUNT && m < 20; m++)
        gfx_screen_adjust_set(m, cfg->scr_x[m], cfg->scr_y[m], cfg->scr_pct[m] ? cfg->scr_pct[m] : 100);
    gfx_set_menu480(cfg->menu_480p);
    gfx_set_tv_wide(cfg->tv_wide);
    if (gfx_init_mode(boot_video_mode) == 0) {
        printf("Falha ao inicializar o subsistema de video GS\n");
        SleepThread();
        return 1;
    }
    boot_mark("video");

    /* 6. Inicializa subsistema de som SPU2 (audsrv) e aplicativo */
    sound_init();
    boot_mark("som");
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
        boot_mark_done(); /* so faz algo no primeiro quadro */
    }

    return 0;
}
