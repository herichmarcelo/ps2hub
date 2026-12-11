#include "ui/wizard.h"
#include "ui/ui_text.h"
#include "app.h"
#include "fs/boot_installer.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/ui_data.h"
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

#define VIDEO_COUNT GFX_VIDEO_MODE_COUNT

static const char *s_mc_names[] = {
    "Slot 1 MC / SD2PSXTD (mc0:/BOOT/BOOT.ELF)",
    "Slot 2 MC (mc1:/BOOT/BOOT.ELF)",
    "Mass 0 - USB / SD (mass0:/BOOT/BOOT.ELF)",
    "Mass 1 - MX4SIO / USB (mass1:/BOOT/BOOT.ELF)",
    "MMCE Slot 1 (mmce0:/BOOT/BOOT.ELF)",
    "MMCE Slot 2 (mmce1:/BOOT/BOOT.ELF)",
    "Nao Instalar"
};
static const char *s_mc_devs[] = {
    "mc0:",
    "mc1:",
    "mass0:",
    "mass1:",
    "mmce0:",
    "mmce1:",
    NULL
};
#define MC_COUNT 7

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
    "Pre-visualizacao em tempo real! Use Esq/Dir para testar; SELECT volta para 480i.",
    "Grava o atalho BOOT/BOOT.ELF (~400KB) para IGR. Em SD2PSXTD use mc0: (ou mmce0:).",
    "Configura a inicializacao automatica ao ligar o PlayStation 2 pelo FMCB (mc0:/mc1:).",
    "Grava o atalho no dispositivo, salva as preferencias e inicia o PS2 HUB."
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

    /* Instala o forwarder no dispositivo selecionado */
    if (s_opt_mc >= 0 && s_opt_mc < MC_COUNT - 1 && s_mc_devs[s_opt_mc]) {
        char msg[96] = {0};
        int autoboot = (s_opt_fmcb == 0);
        int menu = (s_opt_fmcb == 1);
        int ok = boot_installer_install_dev(s_mc_devs[s_opt_mc], autoboot, menu, msg, sizeof(msg));
        if (ok) {
            snprintf(s_status_msg, sizeof(s_status_msg), "%s", msg);
        } else {
            /* Mostra o motivo real (antes era sempre "ausente", mesmo com o dispositivo presente) */
            if (msg[0])
                snprintf(s_status_msg, sizeof(s_status_msg), "Aviso: %s", msg);
            else
                snprintf(s_status_msg, sizeof(s_status_msg), "Aviso: falha ao gravar em %s", s_mc_devs[s_opt_mc]);
            log_warn("Wizard: BOOT.ELF nao gravado em %s: %s", s_mc_devs[s_opt_mc], msg);
        }
    } else {
        snprintf(s_status_msg, sizeof(s_status_msg), "Configuracoes salvas! Iniciando...");
    }

    /* Atualiza e salva o launcher.ini */
    LauncherConfig *cfg = ini_get();
    if (cfg) {
        cfg->lang = s_opt_lang;
        cfg->video_mode = s_opt_video;
        if (!GFX_VIDEO_IS_SD(s_opt_video)) /* o usuario concluiu o assistente vendo este modo na tela */
            cfg->video_ok = s_opt_video;
        cfg->boot_video_pending = 0;
        gfx_set_video_mode(cfg->video_mode);
        cfg->wizard_completed = 1;
        cfg->boot_mc_installed = (s_opt_mc < MC_COUNT - 1) ? 1 : 0;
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

    /* SELECT: atalho de seguranca para retornar imediatamente ao 480i */
    if (pad_pressed(PAD_SELECT)) {
        s_opt_video = 3;
        gfx_set_video_mode(s_opt_video);
        sound_play(SFX_PANEL, 70);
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
            gfx_set_video_mode(s_opt_video);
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
            gfx_set_video_mode(s_opt_video);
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

/* Atalho do rodape no padrao das outras telas (icone PlayStation ou tecla em moldura + texto).
 * Desenha da esquerda para a direita e devolve o x seguinte. */
static int wiz_hint(int x, int y, int key_icon, const char *key_text, const char *label)
{
    if (key_icon >= 0) {
        theme_draw_ps_hint_icon(key_icon, (float)(x + 13), (float)(y + 12), LABEL, ACID);
        x += 30;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 14;
        gfx_rect(x, y, kw, 1, LABEL);
        gfx_rect(x, y + 23, kw, 1, LABEL);
        gfx_rect(x, y, 1, 24, LABEL);
        gfx_rect(x + kw - 1, y, 1, 24, LABEL);
        gfx_text(&gfx_font_mono, x + 7, y + 3, key_text, ACID);
        x += kw + 8;
    }
    gfx_text(&gfx_font_ui, x, y + 2, label, TEXT);
    return x + gfx_text_width(&gfx_font_ui, label) + 24;
}

void wizard_draw(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);

    /* Fundo seguindo o tema ativo */
    splash_floor(s_time / 3.0f, TEXT, 0x12);

    /* Cabeçalho */
    int hdr_h = compact ? 54 : 78;
    int mx = compact ? 20 : 48;
    gfx_rect(0, 0, gw, hdr_h, PANEL);
    gfx_line(0, hdr_h, gw, hdr_h, EDGE, 0x80, 0x80);

    /* Linha de acento no topo */
    gfx_line(0, 0, gw, 0, ACID, 0x80, 0x80);

    /* Ícone / Título */
    gfx_text(&gfx_font_ui, mx, compact ? 10 : 18, "PS2 HUB  |  ASSISTENTE INICIAL", ACID);
    gfx_text(&gfx_font_mono, mx, compact ? 32 : 44,
             gw < 880 ? "Video ao vivo | SELECT = 480i" : "Configuracao rapida de hardware, video e atalho de Memory Card", LABEL);

    /* Card Central */
    int card_x = compact ? 20 : 180;
    int card_y = compact ? 64 : 100;
    int card_w = gw - card_x * 2;
    int row_h = compact ? 48 : 66;
    int card_h = compact ? (24 + 5 * row_h) : 430;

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
    int row_y = card_y + (compact ? 12 : 20);

    for (int i = 0; i < 5; i++) {
        int ry = row_y + (i * row_h);
        int is_sel = (i == s_sel_row);

        if (is_sel) {
            gfx_rect(card_x + 10, ry, card_w - 20, row_h - 6, ROW);
            /* Barra de destaque lateral */
            gfx_rect(card_x + 10, ry, 4, row_h - 6, ACID);
        }

        /* Título da Opção (em 480i/576i fica numa linha e o valor na linha de baixo) */
        int ty = ry + (compact ? 3 : 16);
        gfx_text(&gfx_font_ui, card_x + (compact ? 20 : 28), ty, s_row_titles[i], is_sel ? TEXT : LABEL);

        /* Valor da Opção */
        char val_buf[80] = {0};
        switch (i) {
        case 0:
            snprintf(val_buf, sizeof(val_buf), "%s %s %s", is_sel ? "<" : " ", s_lang_names[s_opt_lang], is_sel ? ">" : " ");
            break;
        case 1:
            snprintf(val_buf, sizeof(val_buf), "%s %s %s %s",
                     is_sel ? "<" : " ",
                     GFX_VIDEO_IS_VGA(s_opt_video) ? "[VGA/SoG]" : "[Comp/HDMI]",
                     gfx_video_mode_name(s_opt_video),
                     is_sel ? ">" : " ");
            break;
        case 2:
            snprintf(val_buf, sizeof(val_buf), "%s %s %s", is_sel ? "<" : " ", s_mc_names[s_opt_mc], is_sel ? ">" : " ");
            break;
        case 3:
            snprintf(val_buf, sizeof(val_buf), "%s %s %s", is_sel ? "<" : " ", s_fmcb_names[s_opt_fmcb], is_sel ? ">" : " ");
            break;
        case 4:
            snprintf(val_buf, sizeof(val_buf), "[X] SALVAR E INICIAR");
            break;
        }

        int pad_r = compact ? 16 : 28;
        if (compact) {
            /* valor na segunda linha, recortado na largura do card */
            int vx = card_x + 40, vy = ry + 22;
            gfx_scissor(card_x + 12, ry, card_x + card_w - 14, ry + row_h - 7);
            if (i == 4)
                gfx_text(&gfx_font_ui, vx, vy, val_buf, is_sel ? ACID : TEXT);
            else
                gfx_text(&gfx_font_mono, vx, vy, val_buf, is_sel ? ACID : LABEL);
            gfx_scissor(0, 0, gw - 1, gh - 1);
        } else if (i == 4) {
            int vw = gfx_text_width(&gfx_font_ui, val_buf);
            gfx_text(&gfx_font_ui, card_x + card_w - pad_r - vw, ty, val_buf, is_sel ? ACID : TEXT);
        } else {
            int vw = gfx_text_width(&gfx_font_mono, val_buf);
            gfx_text(&gfx_font_mono, card_x + card_w - pad_r - vw, ry + (compact ? 12 : 18), val_buf, is_sel ? ACID : LABEL);
        }
    }

    /* Card de Dicas / Informação da Opção Selecionada */
    int info_y = card_y + card_h + (compact ? 10 : 18);
    int info_h = compact ? (gh - info_y - 36) : 88;
    if (info_h > 48) {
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

        if (info_h >= 88) { /* 720p e 480p inteiro: cartao completo */
            const char *tip = (s_sel_row == 2 || s_sel_row == 4)
                ? "[IGR Padrao]: Segure L1+L2+R1+R2+START+SELECT nos jogos para retornar instantaneamente!"
                : "Utilize as setas Direita / Esquerda para alternar as opcoes.";
            gfx_text(&gfx_font_mono, card_x + 24, info_y + 14, "DETALHES DA CONFIGURACAO:", ACID);
            int ty = 38 + ui_text_block(card_x + 24, info_y + 36, card_w - 48, info_h - 60, s_row_descs[s_sel_row], TEXT);
            ui_text_wrap(&gfx_font_mono, card_x + 24, info_y + ty, card_w - 48, 18, (info_h - ty) / 18, tip, LABEL);
        } else {
            ui_text_block(card_x + 14, info_y + 8, card_w - 28, info_h - 14, s_row_descs[s_sel_row], TEXT);
        }
    }

    /* Mensagem de Status se estiver finalizando */
    if (s_status_msg[0] != '\0') {
        gfx_rect(card_x + 20, card_y + card_h - 44, card_w - 40, 36, ROW);
        gfx_line(card_x + 20, card_y + card_h - 44, card_x + card_w - 20, card_y + card_h - 44, ACID, 0x80, 0x80);
        ui_text(&gfx_font_ui, card_x + 40, card_y + card_h - 36, card_w - 80, s_status_msg, ACID);
    }

    /* Rodapé com atalhos de controle */
    int foot_h = compact ? 30 : 48;
    int foot_y = gh - foot_h;
    gfx_rect(0, foot_y, gw, foot_h, PANEL);
    gfx_line(0, foot_y, gw, foot_y, EDGE, 0x80, 0x80);

    int hy = foot_y + (compact ? 3 : 12);
    int hx = mx;
    hx = wiz_hint(hx, hy, -1, "D-Pad", "Alterar");
    hx = wiz_hint(hx, hy, UI_CROSS_14, NULL, "Salvar");
    if (compact)
        hx = wiz_hint(hx, hy, -1, "SELECT", "480i");
    if (gw >= 880)
        hx = wiz_hint(hx, hy, UI_TRIANGLE_14, NULL, "Pular Assistente");
    (void)hx;
}
