/*
 * hub.c — Menu Principal do PS2 HUB (Visual NULD com Carrossel de 5 Ícones)
 *
 * Fundo: OLED profundo (BG 0x06070A) com perspective floor 3D (splash_floor)
 * Header: Emblema NULD (splash_mark) + Título + Badges de Sistema + Relógio/IOP
 * Carrossel: 5 cards principais (Meus Jogos, Arquivos, Utilidades, Loja, Configurações)
 *            com animação contínua (Lerp), card central em destaque HUD (splash_hud),
 *            cards laterais em perspectiva com escala reduzida e suave desvanecimento.
 * Rodapé: Contador "01 / 05" à esquerda, paginação com pílulas e botões de navegação.
 */

#include "ui/hub.h"
#include "ui/screens.h"
#include "ui/games.h"
#include "ui/ui_text.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/log.h"
#include "util/i18n.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>

/* ─── Configurações de Layout (1280×720) ───────────────────────────────────── */
#define NUM_ITEMS 6

#define CARD_FOCUS_W   240
#define CARD_FOCUS_H   340
#define CARD_SIDE_W    180
#define CARD_SIDE_H    264
#define CARD_SPACING   252.0f
#define CARD_CY        368

typedef struct {
    const char *title;
    const char *subtitle;
    int         icon_id;
    ScreenId    screen;
} HubMenuItem;

static HubMenuItem s_items[NUM_ITEMS] = {
    { "Meus Jogos",    "Iniciar ISOs via OPL / Neutrino", UI_PLAY_18,     SCREEN_GAMES },
    { "Emuladores",    "Retro SNES e Consoles Classicos", UI_TROPHY_18,   SCREEN_EMULATORS },
    { "Arquivos",      "Gerenciador USB, MC e HDD",       UI_USB_18,      SCREEN_FILEMANAGER },
    { "Utilidades",    "Memory Card, VMC e PS2 HDD",      UI_CHIP_18,     SCREEN_UTILITIES },
    { "Loja",          "Baixar Homebrews e Apps",         UI_CAROUSEL_18, SCREEN_STORE },
    { "Configuracoes", "Rede, Video e Sistema",           UI_GEAR_18,     SCREEN_SETTINGS }
};

static const char *s_hub_keys[NUM_ITEMS][2] = {
    { "home.games",      "games.subtitle" },
    { "home.emulators",  "emu.subtitle" },
    { "home.files",      "files.subtitle" },
    { "home.utilities",  "utils.subtitle" },
    { "home.store",      "store.subtitle" },
    { "home.settings",   "set.subtitle" }
};

static int   s_selected = 0;
static float s_anim_pos = 0.0f;
static float s_time_sec = 0.0f;

/* ─── Helpers Gráficos NULD ────────────────────────────────────────────────── */

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 1, rgb);
    gfx_rect(x,         y + h - 1, w, 1, rgb);
    gfx_rect(x,         y,         1, h, rgb);
    gfx_rect(x + w - 1, y,         1, h, rgb);
}

static void frame2(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 2, rgb);
    gfx_rect(x,         y + h - 2, w, 2, rgb);
    gfx_rect(x,         y,         2, h, rgb);
    gfx_rect(x + w - 2, y,         2, h, rgb);
}

static int tag(int x, const char *t, int icon, unsigned edge, unsigned ink, int filled)
{
    int y   = ui_tag_y();
    int pad = (icon != -1) ? 8 + 18 + 6 : 12;
    int w   = pad + gfx_text_width(&gfx_font_mono, t) + 12;
    if (theme_is_curved()) {
        if (filled) {
            gfx_rrect(x, y, w, 26, 13, edge, edge);
            ink = INVERSO;
        } else {
            gfx_rrect(x, y, w, 26, 13, PANEL, PANEL);
            gfx_alpha(0x80);
            gfx_rrect(x, y, w, 26, 13, edge, edge);
            gfx_rrect(x + 1, y + 1, w - 2, 24, 12, PANEL, PANEL);
        }
    } else {
        if (filled) {
            gfx_rect(x, y, w, 26, edge);
            ink = BG;
        } else {
            frame1(x, y, w, 26, edge);
        }
    }
    if (icon >= 0)
        gfx_icon(icon, x + 8, y + 4, ink);
    gfx_text(&gfx_font_mono, x + pad, y + 5, t, ink);
    return x + w + 10;
}

/* Nome curto do modo de video em uso. Pela altura da tela nao da: o menu inteiro do 480p tem a mesma do 1080i. */
static const char *res_label(void)
{
    static const char *const names[6] = { "720p", "1080i", "480p", "480i", "576i", "576p" };
    int m = gfx_get_video_mode();
    if (m >= 0 && m < 6) return names[m];
    if (m == 6) return (gfx_h() > 448) ? "576i" : "480i"; /* Auto: PAL ou NTSC */
    return "VGA";
}

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    int gh = gfx_h();
    const int y = (gh < 600) ? (gh - 36) : 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float cx = (float)(x - 13), cy = (float)(y + 13);
        theme_draw_ps_hint_icon(key_icon, cx, cy, LABEL, ACID);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

/* ─── Renderização de Card Individual no Carrossel ────────────────────────── */

static void draw_hub_card(int index, float rel_pos)
{
    float abs_rel = fabsf(rel_pos);
    float k = 1.0f - abs_rel;
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;

    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    float focus_w = compact ? (gw < 800 ? 132.0f : 190.0f) : (float)CARD_FOCUS_W;
    float focus_h = compact ? (gh < 500 ? 160.0f : 226.0f) : (float)CARD_FOCUS_H;
    float side_w  = compact ? (focus_w * 0.75f) : (float)CARD_SIDE_W;
    float side_h  = compact ? (focus_h * 0.78f) : (float)CARD_SIDE_H;
    float spacing = compact ? (focus_w + 12.0f) : CARD_SPACING;
    int header_h  = compact ? 84 : 138;
    int footer_y  = compact ? (gh - 64) : 636;
    int card_cy   = compact ? (header_h + (footer_y - header_h) / 2 - 14) : CARD_CY;

    /* Centro horizontal relativo ao scroll suave */
    float cx = (float)gw * 0.5f + rel_pos * spacing;
    if (cx < -220.0f || cx > (float)gw + 220.0f)
        return;

    float w = side_w + k * (focus_w - side_w);
    float h = side_h + k * (focus_h - side_h);
    /* cy fixo no eixo Y — apenas o card central sobe levemente (sem oscilação) */
    float cy = (float)card_cy - k * (compact ? 4.0f : 6.0f);

    /* roundf() elimina o jitter de ±1px causado por truncamento de float→int */
    int rx = (int)roundf(cx - w * 0.5f);
    int ry = (int)roundf(cy - h * 0.5f);
    int rw = (int)roundf(w);
    int rh = (int)roundf(h);
    /* Alinha a largura a número par para evitar oscilação ímpar↔par */
    rw = rw & ~1;
    rh = rh & ~1;

    /* Fator de foco contínuo baseado na posição real (k), não no salto do botão.
     * Transita suavemente entre 0.65 e 1.0: elimina qualquer quebra ou teleporte. */
    float focus_t = (k - 0.65f) / 0.35f;
    if (focus_t < 0.0f) focus_t = 0.0f;
    if (focus_t > 1.0f) focus_t = 1.0f;

    int has_cards = theme_has_hub_cards();

    if (!has_cards) {
        /* MODO ÍCONE LIMPO (Sem arte conceitual de capa/caixa de PS2) */
        int ic_alpha = 0x48 + (int)(k * 0x38);
        gfx_alpha(ic_alpha);

        /* Ícone proporcional e nítido (experiência HD nativa) */
        int base_focus = theme_hub_icon_size();
        if (compact) base_focus = (int)(base_focus * (gw < 800 ? 0.48f : 0.65f));
        int base_side = (int)(base_focus * 0.72f);
        float icon_sz = (float)base_side + k * (float)(base_focus - base_side);
        /* roundf + par: elimina jitter de ícone oscilando 1px por frame */
        int isz = (int)roundf(icon_sz) & ~1;
        int ic_x = (int)roundf(cx - isz * 0.5f);
        int ic_y = (int)roundf(cy - 16.0f - isz * 0.5f);
        unsigned ic_col = (focus_t > 0.5f) ? ACID : LABEL;

        /* Brilho radial suave atrás do ícone em foco (surge com fade suave) */
        if (focus_t > 0.05f) {
            gfx_alpha((int)(0x35 * focus_t));
            gfx_glow(ic_x - 16, ic_y - 16, isz + 32, isz + 32, ACID, ACID);
            gfx_alpha(ic_alpha);
        }

        /* Renderiza o ícone personalizado */
        gfx_hub_icon(index, ic_x, ic_y, isz, ic_col);

        /* Título do Card centralizado logo abaixo do ícone */
        const char *card_title = i18n(s_hub_keys[index][0]);
        int tw = gfx_text_width(&gfx_font_ui, card_title);
        int tx = (int)roundf(cx - tw * 0.5f);
        int ty = ic_y + isz + 14;
        gfx_text(&gfx_font_ui, tx, ty, card_title, (focus_t > 0.5f) ? TEXT : TEXT2);

        /* Indicador inferior em ACID para card ativo */
        if (focus_t > 0.05f) {
            int ind_w = (int)(18.0f + focus_t * 18.0f);
            gfx_alpha((int)(0x80 * focus_t));
            if (theme_is_curved()) {
                gfx_rrect((int)(cx - ind_w * 0.5f), ty + 20, ind_w, 3, 2, ACID, ACID);
            } else {
                gfx_rect((int)(cx - ind_w * 0.5f), ty + 20, ind_w, 2, ACID);
            }
        }

        gfx_alpha(0x80);
        return;
    }

    /* Alpha gradual: cards laterais discretos, card central iluminado */
    int card_alpha = 0x54 + (int)(k * 0x2C);
    gfx_alpha(card_alpha);

    /* Fundo do card em painel elevado */
    if (theme_is_curved()) {
        gfx_rrect(rx, ry, rw, rh, 14, PANEL, PANEL);
    } else {
        gfx_rect(rx, ry, rw, rh, PANEL);
    }

    /* Trama diagonal interna suave NULD */
    gfx_scissor(rx, ry, rx + rw - 1, ry + rh - 1);
    unsigned stripe_col = (focus_t > 0.5f) ? ACID : TEXT;
    int stripe_a = 0x06 + (int)(focus_t * 0x06);
    for (int d = -rh; d < rw; d += 16) {
        gfx_line((float)(rx + d), (float)(ry + rh), (float)(rx + d + rh), (float)ry, stripe_col, stripe_a, stripe_a);
    }
    gfx_scissor(0, 0, gw - 1, gh - 1);
    gfx_alpha(card_alpha);

    /* Barra de Topo do Card — altura arredondada para evitar jitter de borda */
    int top_bar_h = (int)roundf(28.0f + k * 4.0f);

    if (theme_is_curved()) {
        /* Base curva lateral */
        gfx_rrect(rx, ry, rw, rh, 14, EDGE, EDGE);
        gfx_rrect(rx + 1, ry + 1, rw - 2, rh - 2, 13, PANEL, PANEL);
        gfx_rect(rx, ry + top_bar_h - 1, rw, 1, EDGE);
        /* "PS2 HUB" removido do topo do card (tema NULD) */

        /* Destaque Aurora em foco com fade suave */
        if (focus_t > 0.02f) {
            gfx_alpha((int)(0x35 * focus_t));
            theme_halo(rx, ry, rw, rh, ACID, (int)(3.0f + focus_t * 3.0f));
            gfx_alpha((int)(0x80 * focus_t));
            gfx_rrect(rx, ry, rw, rh, 14, ACID, ACID);
            gfx_rrect(rx + 1, ry + 1, rw - 2, rh - 2, 13, PANEL, PANEL);
            gfx_rrect(rx + 1, ry + 1, rw - 2, top_bar_h, 13, 0x060B1A, 0x060B1A);
            gfx_rect(rx, ry + top_bar_h - 1, rw, 1, ACID);
            /* "PLAYSTATION 2" removido da barra de foco (tema NULD) */
            gfx_alpha(card_alpha);
        }
    } else {
        /* Estilo Clássico NULD: Estrutura base estável */
        gfx_rect(rx, ry, rw, top_bar_h, BG);
        gfx_rect(rx, ry + top_bar_h - 1, rw, 1, EDGE);
        /* "PS2 HUB" removido do topo do card (tema NULD) */
        frame1(rx, ry, rw, rh, EDGE);

        /* Destaque NULD em foco: Colchetes HUD e borda dupla com fade suave */
        if (focus_t > 0.02f) {
            gfx_alpha((int)(0x80 * focus_t));
            gfx_rect(rx, ry + top_bar_h - 1, rw, 2, ACID);
            /* "PLAYSTATION 2" removido da barra de foco (tema NULD) */
            frame2(rx, ry, rw, rh, ACID);
            splash_hud(rx - 8, ry - 8, rw + 16, rh + 16, (int)(16.0f + focus_t * 8.0f));
            gfx_alpha(card_alpha);
        }
    }

    /* Ícone vetorial/rasterizado no miolo da caixa */
    float icon_sz = compact ? (36.0f + k * 14.0f)
                            : (theme_is_sly_cooper() ? (58.0f + k * 22.0f) : (52.0f + k * 18.0f));
    int isz = (int)roundf(icon_sz) & ~1;
    int ic_x = rx + (rw - isz) / 2;
    int ic_y = ry + top_bar_h + (compact ? 8 : 14) + (rh - top_bar_h - (compact ? 48 : 66) - isz) / 2;
    unsigned ic_col = (focus_t > 0.5f) ? ACID : LABEL;

    gfx_hub_icon(index, ic_x, ic_y, isz, ic_col);

    /* Título do Card */
    const char *card_title = i18n(s_hub_keys[index][0]);
    int tw = gfx_text_width(&gfx_font_ui, card_title);
    int tx = rx + (rw - tw) / 2;
    int ty = ry + rh - 38;
    gfx_text(&gfx_font_ui, tx, ty, card_title, (focus_t > 0.5f) ? TEXT : TEXT2);

    /* Indicador inferior em ACID para card ativo (expande e surge suavemente) */
    if (focus_t > 0.05f) {
        int ind_w = (int)(18.0f + focus_t * 22.0f);
        gfx_alpha((int)(0x80 * focus_t));
        if (theme_is_curved()) {
            gfx_rrect(rx + (rw - ind_w) / 2, ry + rh - 15, ind_w, 3, 2, ACID, ACID);
        } else {
            gfx_rect(rx + (rw - ind_w) / 2, ry + rh - 15, ind_w, 2, ACID);
        }
    }

    gfx_alpha(0x80);
}

/* ─── API pública ─────────────────────────────────────────────────────────── */

void hub_init(void)
{
    s_selected = 0;
    s_anim_pos = 0.0f;
    s_time_sec = 0.0f;
    log_info("Hub: inicializado com 6 icones em Carrossel NULD");
}

void hub_update(float dt)
{
    (void)dt;
    s_time_sec += 0.025f;

    /* Navegação horizontal com D-Pad e L1/R1 */
    if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_R1)) {
        if (s_selected < NUM_ITEMS - 1) {
            s_selected++;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }
    if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_L1)) {
        if (s_selected > 0) {
            s_selected--;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }

    /* Interpolação suave — snap agressivo evita micro-oscilação residual */
    s_anim_pos += ((float)s_selected - s_anim_pos) * 0.18f;
    if (fabsf((float)s_selected - s_anim_pos) < 0.003f) {
        s_anim_pos = (float)s_selected;
    }

    /* [X] Entrar na subtela selecionada */
    if (pad_pressed(PAD_CROSS)) {
        sound_play(SFX_CONFIRM, 85);
        log_info("Hub: navegando para tela %d", (int)s_items[s_selected].screen);
        if (s_items[s_selected].screen == SCREEN_GAMES) {
            games_enter_normal();
        }
        app_goto(s_items[s_selected].screen);
    }
}

void hub_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 24 : 40) : 64;
    int header_h = compact ? 84 : 138;
    int footer_y = compact ? (gh - 64) : 636;
    int footer_text_y = compact ? (gh - 34) : 658; /* como em Meus Jogos, na linha das dicas */
    float focus_h = compact ? (gh < 500 ? 160.0f : 226.0f) : (float)CARD_FOCUS_H;
    int card_cy = compact ? (header_h + (footer_y - header_h) / 2 - 14) : CARD_CY;

    /* 1. FUNDO NULD: OLED profundo (BG) com perspective floor 3D animado */
    if (theme_is_dragonball() || theme_is_techstep_layout() || theme_has_bg_image() || theme_has_animated_bg()) {
        theme_draw_bg();
    } else {
        splash_floor(s_time_sec / 3.0f, TEXT, 0x12);
    }

    /* 2. HEADER NULD: Emblema circular com corte acid (splash_mark) + Título + Badges */
    int bx = compact ? (margin + 44) : 140;
    if (compact)
        splash_mark((float)(margin + 16), 42.0f, 16.0f);
    else
        splash_mark(92.0f, 73.0f, 24.0f);
    gfx_text(&gfx_font_title, bx, compact ? ui_title_y() : 34, "PS2 HUB", TEXT);
    bx = tag(bx, "SISTEMA", -1, EDGE, TEXT2, 0);
    bx = tag(bx, "NULD & wLE", -1, EDGE, ACID, 0);
    tag(bx, res_label(), UI_CHIP_18, EDGE, TEXT, 0);

    /* Status do sistema à direita (relógio RTC real com fallback seguro) */
    char status_str[48];
    time_t now_t = time(NULL);
    struct tm *tm_now = (now_t != (time_t)-1) ? localtime(&now_t) : NULL;
    if (tm_now && tm_now->tm_year >= 100) {
        snprintf(status_str, sizeof(status_str), "%02d:%02d:%02d   IOP: 36.8MHz",
                 tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
    } else {
        snprintf(status_str, sizeof(status_str), "v%s   IOP: 36.8MHz", APP_VERSION);
    }
    int sw = gfx_text_width(&gfx_font_mono, status_str);
    gfx_text(&gfx_font_mono, gw - margin - sw, compact ? 22 : 34, status_str, TEXT2);

    /* Linha divisora horizontal padrão NULD */
    if (!theme_is_techstep_layout()) {
        gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);
    }

    /* 3. CARROSSEL NULD: Ordenação por profundidade dinâmica (Depth Sorting)
     * Cards mais distantes do centro são desenhados primeiro.
     * O card mais central fica sempre por cima de todos sem clipping ou inversão brusca. */
    int order[NUM_ITEMS];
    for (int i = 0; i < NUM_ITEMS; i++) order[i] = i;

    for (int i = 0; i < NUM_ITEMS - 1; i++) {
        for (int j = i + 1; j < NUM_ITEMS; j++) {
            float dist_i = fabsf((float)order[i] - s_anim_pos);
            float dist_j = fabsf((float)order[j] - s_anim_pos);
            if (dist_i < dist_j) {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    for (int i = 0; i < NUM_ITEMS; i++) {
        int idx = order[i];
        float rel = (float)idx - s_anim_pos;
        draw_hub_card(idx, rel);
    }

    /* 4. PAGINAÇÃO NULD (Pílula em ACID para o item ativo, retângulos discretos para os demais) */
    float dots_y = (float)card_cy + (focus_h / 2.0f) + (compact ? 14.0f : 24.0f);
    float dots_total_w = (NUM_ITEMS - 1) * (18.0f + 8.0f) + 38.0f;
    float dot_x = ((float)gw - dots_total_w) / 2.0f;

    for (int i = 0; i < NUM_ITEMS; i++) {
        if (i == s_selected) {
            if (theme_is_curved()) {
                gfx_rrect((int)dot_x, (int)dots_y, 38, 6, 3, ACID, ACID);
            } else {
                gfx_rect((int)dot_x, (int)dots_y, 38, 5, ACID);
            }
            dot_x += 38.0f + 8.0f;
        } else {
            if (theme_is_curved()) {
                gfx_rrect((int)dot_x, (int)dots_y, 18, 6, 3, ROW, ROW);
                gfx_alpha(0x80);
                gfx_rrect((int)dot_x, (int)dots_y, 18, 6, 3, EDGE, EDGE);
                gfx_rrect((int)dot_x + 1, (int)dots_y + 1, 16, 4, 2, PANEL, PANEL);
            } else {
                gfx_rect((int)dot_x, (int)dots_y, 18, 5, ROW);
                frame1((int)dot_x, (int)dots_y, 18, 5, EDGE);
            }
            dot_x += 18.0f + 8.0f;
        }
    }

    /* 5. SUBTÍTULO DINÂMICO CENTRALIZADO DO ITEM SELECIONADO */
    const char *sub = i18n(s_hub_keys[s_selected][1]);
    int sub_w = gfx_text_width(&gfx_font_ui, sub);
    gfx_text(&gfx_font_ui, (gw - sub_w) / 2, (int)dots_y + (compact ? 12 : 18), sub,
             theme_is_techstep_layout() ? PANEL : TEXT);

    /* 6. DOCK BAR AURORA (Caso o tema possua barra inferior translúcida) */
    if (theme_has_footer_bar()) {
        gfx_alpha(0x70);
        gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_line(0, footer_y, gw, footer_y, EDGE, 0.4f, 0.4f);
    }

    /* 7. RODAPÉ DE NAVEGAÇÃO NULD / wLaunchELF Modern */
    /* Contador de posição à esquerda (01 / 06) */
    char counter_str[32];
    snprintf(counter_str, sizeof(counter_str), "%02d / %02d", s_selected + 1, NUM_ITEMS);
    gfx_text(&gfx_font_mono, margin, footer_text_y, counter_str, LABEL);

    /* Dicas de botões à direita com círculos PlayStation */
    int rx = gw - margin;
    rx = hint(rx, -1, "L1/R1", i18n("hint.navigate"));
    hint(rx, UI_CROSS_14, NULL, i18n("hint.open"));
}
