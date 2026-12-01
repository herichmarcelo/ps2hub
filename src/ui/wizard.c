#include "ui/wizard.h"
#include "app.h"
#include "fs/boot_installer.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "util/log.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>

static int s_sel_row = 0;
static int s_opt_lang = 0;   /* 0: PT, 1: EN, 2: ES */
static int s_opt_video = 0;  /* 0: 720p, 1: 1080i, 2: 480p, 3: 480i CRT */
static int s_opt_mc = 0;     /* 0: Slot 1 (mc0:), 1: Slot 2 (mc1:), 2: Nao Instalar */
static int s_opt_fmcb = 0;   /* 0: AutoBoot LK_Auto_E1, 1: Menu OSDSYS, 2: Nao Modificar */

static char s_status_msg[128] = {0};
static int  s_status_timer = 0;
static int  s_is_finishing = 0;
static float s_time = 0.0f;

static const char *s_lang_names[] = {
    "Portugues (Brasil)",
    "English (US)",
    "Espanol"
};
#define LANG_COUNT 3

static const char *s_video_names[] = {
    "720p HDTV (1280x720 @ 60Hz)",
    "1080i HDTV (1920x1080 @ 60Hz)",
    "480p EDTV (Componente / D-Terminal)",
    "480i CRT (TV Tubo / Composto / RGB)"
};
#define VIDEO_COUNT 4

static const char *s_mc_names[] = {
    "Slot 1 (mc0:/BOOT/BOOT.ELF)",
    "Slot 2 (mc1:/BOOT/BOOT.ELF)",
    "Nao Instalar no Memory Card"
};
#define MC_COUNT 3

static const char *s_fmcb_names[] = {
    "AutoBoot Direto (LK_Auto_E1 -> Hub)",
    "Adicionar Item ao Menu OSDSYS (PS2 HUB)",
    "Nao Modificar FREEMCB.CNF"
};
#define FMCB_COUNT 3

static const char *s_row_titles[] = {
    "1. Idioma do Sistema",
    "2. Resolucao e Modo de Video",
    "3. Atalho no Memory Card",
    "4. Integracao FreeMcBoot (FMCB)",
    "5. Concluir e Iniciar o PS2 HUB"
};

static const char *s_row_descs[] = {
    "Define a lingua de exibicao da interface, menus e descricoes.",
    "Ajusta a saida de video. Selecione 480i para televisores de tubo CRT.",
    "Grava o atalho mc0:/BOOT/BOOT.ELF (~280KB) para IGR (L1+L2+R1+R2+START+SELECT).",
    "Configura a inicializacao automatica ao ligar o PlayStation 2 pelo FMCB.",
    "Grava o atalho no cartao, salva as preferencias e inicia o PS2 HUB."
};

void wizard_init(void)
{
    LauncherConfig *cfg = ini_get();
    if (cfg) {
        s_opt_lang = cfg->lang;
        if (s_opt_lang < 0 || s_opt_lang >= LANG_COUNT) s_opt_lang = 0;
        s_opt_video = cfg->video_mode;
        if (s_opt_video < 0 || s_opt_video >= VIDEO_COUNT) s_opt_video = 0;
    } else {
        s_opt_lang = 0;
        s_opt_video = 0;
    }
    s_opt_mc = 0;   /* Padrão: Slot 1 */
    s_opt_fmcb = 0; /* Padrão: AutoBoot */
    s_sel_row = 0;
    s_status_msg[0] = '\0';
    s_status_timer = 0;
    s_is_finishing = 0;
    s_time = 0.0f;
}

static void wizard_finish(void)
{
    s_is_finishing = 1;

    /* Instala o forwarder no Memory Card se selecionado */
    if (s_opt_mc < 2) {
        char msg[96];
        int autoboot = (s_opt_fmcb == 0);
        int menu = (s_opt_fmcb == 1);
        int ok = boot_installer_install(s_opt_mc, autoboot, menu, msg, sizeof(msg));
        if (ok) {
            snprintf(s_status_msg, sizeof(s_status_msg), "%s", msg);
        } else {
            snprintf(s_status_msg, sizeof(s_status_msg), "Aviso: MC ausente. Continuando...");
        }
    } else {
        snprintf(s_status_msg, sizeof(s_status_msg), "Configuracoes salvas! Iniciando...");
    }

    /* Atualiza e salva o launcher.ini */
    LauncherConfig *cfg = ini_get();
    if (cfg) {
        cfg->lang = s_opt_lang;
        cfg->video_mode = s_opt_video;
        cfg->wizard_completed = 1;
        cfg->boot_mc_installed = (s_opt_mc < 2) ? 1 : 0;
        ini_save(cfg);
    }

    sound_play(SFX_CONFIRM, 90);
    s_status_timer = 45; /* Aguarda cerca de 0.7s para exibir a mensagem na tela antes de ir ao Hub */
}

void wizard_update(float dt)
{
    s_time += dt;

    if (s_status_timer > 0) {
        s_status_timer--;
        if (s_status_timer == 0 && s_is_finishing) {
            app_goto(SCREEN_HOME);
        }
        return;
    }

    /* Pular com Triângulo */
    if (pad_pressed(PAD_TRIANGLE)) {
        LauncherConfig *cfg = ini_get();
        if (cfg) {
            cfg->wizard_completed = 1;
            ini_save(cfg);
        }
        sound_play(SFX_PANEL, 70);
        app_goto(SCREEN_HOME);
        return;
    }

    /* Navegação vertical */
    if (pad_pressed(PAD_UP)) {
        s_sel_row = (s_sel_row + 5 - 1) % 5;
        sound_play(SFX_MOVE, 70);
    }
    if (pad_pressed(PAD_DOWN)) {
        s_sel_row = (s_sel_row + 1) % 5;
        sound_play(SFX_MOVE, 70);
    }

    /* START em qualquer linha conclui o assistente */
    if (pad_pressed(PAD_START)) {
        wizard_finish();
        return;
    }

    /* Alteração horizontal */
    if (pad_pressed(PAD_LEFT)) {
        switch (s_sel_row) {
        case 0:
            s_opt_lang = (s_opt_lang + LANG_COUNT - 1) % LANG_COUNT;
            i18n_set((LangId)s_opt_lang);
            break;
        case 1:
            s_opt_video = (s_opt_video + VIDEO_COUNT - 1) % VIDEO_COUNT;
            break;
        case 2:
            s_opt_mc = (s_opt_mc + MC_COUNT - 1) % MC_COUNT;
            break;
        case 3:
            s_opt_fmcb = (s_opt_fmcb + FMCB_COUNT - 1) % FMCB_COUNT;
            break;
        case 4:
            break;
        }
        sound_play(SFX_MOVE, 70);
    }

    if (pad_pressed(PAD_RIGHT) || (pad_pressed(PAD_CROSS) && s_sel_row < 4)) {
        switch (s_sel_row) {
        case 0:
            s_opt_lang = (s_opt_lang + 1) % LANG_COUNT;
            i18n_set((LangId)s_opt_lang);
            break;
        case 1:
            s_opt_video = (s_opt_video + 1) % VIDEO_COUNT;
            break;
        case 2:
            s_opt_mc = (s_opt_mc + 1) % MC_COUNT;
            break;
        case 3:
            s_opt_fmcb = (s_opt_fmcb + 1) % FMCB_COUNT;
            break;
        case 4:
            break;
        }
        sound_play(SFX_MOVE, 70);
    }

    /* Botão X na última linha conclui */
    if (pad_pressed(PAD_CROSS) && s_sel_row == 4) {
        wizard_finish();
    }
}

void wizard_draw(void)
{
    /* Fundo seguindo o tema ativo */
    splash_floor(s_time / 3.0f, TEXT, 0x12);

    /* Cabeçalho */
    gfx_rect(0, 0, GFX_W, 78, PANEL);
    gfx_line(0, 78, GFX_W, 78, EDGE, 0x80, 0x80);

    /* Linha de acento no topo */
    gfx_line(0, 0, GFX_W, 0, ACID, 0x80, 0x80);

    /* Ícone / Título */
    gfx_text(&gfx_font_ui, 48, 18, "PS2 HUB  |  ASSISTENTE DE CONFIGURACAO INICIAL", ACID);
    gfx_text(&gfx_font_mono, 48, 44, "Configuracao rapida de hardware, video e atalho de Memory Card", LABEL);

    /* Card Central */
    int card_x = 180;
    int card_y = 100;
    int card_w = 920;
    int card_h = 430;

    if (theme_is_curved()) {
        gfx_rrect(card_x, card_y, card_w, card_h, 12, EDGE, EDGE);
        gfx_rrect(card_x + 1, card_y + 1, card_w - 2, card_h - 2, 11, PANEL, PANEL);
    } else {
        gfx_rect(card_x, card_y, card_w, card_h, PANEL);
        gfx_rect(card_x, card_y, card_w, 1, EDGE);
        gfx_rect(card_x, card_y + card_h - 1, card_w, 1, EDGE);
        gfx_rect(card_x, card_y, 1, card_h, EDGE);
        gfx_rect(card_x + card_w - 1, card_y, 1, card_h, EDGE);
    }

    /* Linhas de Opções */
    int row_y = card_y + 20;
    int row_h = 66;

    for (int i = 0; i < 5; i++) {
        int ry = row_y + (i * row_h);
        int is_sel = (i == s_sel_row);

        if (is_sel) {
            gfx_rect(card_x + 12, ry, card_w - 24, row_h - 8, ROW);
            /* Barra de destaque lateral */
            gfx_rect(card_x + 12, ry, 4, row_h - 8, ACID);
        }

        /* Título da Opção */
        gfx_text(&gfx_font_ui, card_x + 28, ry + 16, s_row_titles[i], is_sel ? TEXT : LABEL);

        /* Valor da Opção */
        char val_buf[80] = {0};
        switch (i) {
        case 0:
            snprintf(val_buf, sizeof(val_buf), "%s  %s  %s", is_sel ? "<" : " ", s_lang_names[s_opt_lang], is_sel ? ">" : " ");
            break;
        case 1:
            snprintf(val_buf, sizeof(val_buf), "%s  %s  %s", is_sel ? "<" : " ", s_video_names[s_opt_video], is_sel ? ">" : " ");
            break;
        case 2:
            snprintf(val_buf, sizeof(val_buf), "%s  %s  %s", is_sel ? "<" : " ", s_mc_names[s_opt_mc], is_sel ? ">" : " ");
            break;
        case 3:
            snprintf(val_buf, sizeof(val_buf), "%s  %s  %s", is_sel ? "<" : " ", s_fmcb_names[s_opt_fmcb], is_sel ? ">" : " ");
            break;
        case 4:
            snprintf(val_buf, sizeof(val_buf), "[ X ]  SALVAR E INICIAR O PS2 HUB");
            break;
        }

        if (i == 4) {
            /* Botão de conclusão alinhado dinamicamente à direita */
            int vw = gfx_text_width(&gfx_font_ui, val_buf);
            gfx_text(&gfx_font_ui, card_x + card_w - 28 - vw, ry + 16, val_buf, is_sel ? ACID : TEXT);
        } else {
            int vw = gfx_text_width(&gfx_font_mono, val_buf);
            gfx_text(&gfx_font_mono, card_x + card_w - 28 - vw, ry + 18, val_buf, is_sel ? ACID : LABEL);
        }
    }

    /* Card de Dicas / Informação da Opção Selecionada */
    int info_y = 548;
    int info_h = 88;
    if (theme_is_curved()) {
        gfx_rrect(card_x, info_y, card_w, info_h, 10, EDGE, EDGE);
        gfx_rrect(card_x + 1, info_y + 1, card_w - 2, info_h - 2, 9, PANEL, PANEL);
    } else {
        gfx_rect(card_x, info_y, card_w, info_h, PANEL);
        gfx_rect(card_x, info_y, card_w, 1, EDGE);
        gfx_rect(card_x, info_y + info_h - 1, card_w, 1, EDGE);
        gfx_rect(card_x, info_y, 1, info_h, EDGE);
        gfx_rect(card_x + card_w - 1, info_y, 1, info_h, EDGE);
    }

    gfx_text(&gfx_font_mono, card_x + 24, info_y + 14, "DETALHES DA CONFIGURACAO:", ACID);
    gfx_text(&gfx_font_ui, card_x + 24, info_y + 36, s_row_descs[s_sel_row], TEXT);

    if (s_sel_row == 2 || s_sel_row == 4) {
        gfx_text(&gfx_font_mono, card_x + 24, info_y + 60,
                 "[IGR Padrao]: Segure L1+L2+R1+R2+START+SELECT nos jogos para retornar instantaneamente!",
                 LABEL);
    } else {
        gfx_text(&gfx_font_mono, card_x + 24, info_y + 60,
                 "Utilize as setas Direita / Esquerda para alternar as opcoes.",
                 LABEL);
    }

    /* Mensagem de Status se estiver finalizando */
    if (s_status_msg[0] != '\0') {
        gfx_rect(card_x + 20, card_y + card_h - 44, card_w - 40, 36, ROW);
        gfx_line(card_x + 20, card_y + card_h - 44, card_x + card_w - 20, card_y + card_h - 44, ACID, 0x80, 0x80);
        gfx_text(&gfx_font_ui, card_x + 40, card_y + card_h - 36, s_status_msg, ACID);
    }

    /* Rodapé com atalhos de controle */
    gfx_rect(0, 672, GFX_W, 48, PANEL);
    gfx_line(0, 672, GFX_W, 672, EDGE, 0x80, 0x80);

    gfx_text(&gfx_font_mono, 48, 688,
             "[D-Pad] Navegar e Alterar    [X / START] Confirmar    [Triangulo] Pular Assistente",
             LABEL);
}
