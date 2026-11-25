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
    int pad = (icon != -1) ? 8 + 18 + 6 : 12;
    int w   = pad + gfx_text_width(&gfx_font_mono, t) + 12;
    if (filled) {
        gfx_rect(x, 86, w, 26, edge);
        ink = BG;
    } else {
        frame1(x, 86, w, 26, edge);
    }
    if (icon >= 0)
        gfx_icon(icon, x + 8, 90, ink);
    gfx_text(&gfx_font_mono, x + pad, 91, t, ink);
    return x + w + 10;
}

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    const int y = 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float rx[34], ry[34];
        float cx = (float)(x - 13), cy = (float)(y + 13);
        for (int i = 0; i < 34; i++) {
            rx[i] = cx + 12.0f * cosf(i * 6.28318f / 32.0f);
            ry[i] = cy + 12.0f * sinf(i * 6.28318f / 32.0f);
        }
        gfx_stroke(rx, ry, 34, 1.2f, LABEL);
        gfx_icon(key_icon, (int)cx - 7, (int)cy - 7, ACID);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

static void draw_tools_icon(int x, int y, int size, unsigned color)
{
    float cx = x + size * 0.5f;
    float cy = y + size * 0.5f;
    float r  = size * 0.38f;
    float a  = (color == ACID) ? 0.95f : 0.65f;
    gfx_alpha((int)(a * 0x80));

    /* 1. Haste da Chave de Boca (45 graus) */
    float x1 = cx - r * 0.75f, y1 = cy + r * 0.75f;
    float x2 = cx + r * 0.45f, y2 = cy - r * 0.45f;
    for (float off = -1.5f; off <= 1.5f; off += 0.75f) {
        gfx_line(x1 + off, y1 - off, x2 + off, y2 - off, color, a, a);
    }

    /* Cabeça da Chave de Boca */
    float hx = x2 + r * 0.28f, hy = y2 - r * 0.28f;
    float rx[24], ry[24];
    for (int k = 0; k < 18; k++) {
        float ang = 0.55f + k * (4.15f / 17.0f);
        rx[k] = hx + (r * 0.35f) * cosf(ang);
        ry[k] = hy + (r * 0.35f) * sinf(ang);
    }
    gfx_stroke(rx, ry, 18, 2.0f, color);

    /* 2. Haste da Chave de Fenda (-45 graus) */
    float sx1 = cx - r * 0.72f, sy1 = cy - r * 0.72f;
    float sx2 = cx + r * 0.62f, sy2 = cy + r * 0.62f;
    for (float off = -1.0f; off <= 1.0f; off += 1.0f) {
        gfx_line(sx1 + off, sy1 + off, sx2 + off, sy2 + off, color, a, a);
    }

    /* Ponta chata da chave de fenda */
    gfx_line(sx1 - 2.5f, sy1 + 2.5f, sx1 + 2.5f, sy1 - 2.5f, color, a, a);

    /* Cabo retangular da chave de fenda */
    gfx_rect((int)(sx2 - 4), (int)(sy2 - 4), 9, 9, color);
}

static void draw_store_icon(int x, int y, int size, unsigned color)
{
    float cx = x + size * 0.5f;
    float cy = y + size * 0.5f;
    float a  = (color == ACID) ? 0.95f : 0.65f;
    gfx_alpha((int)(a * 0x80));

    /* Corpo da sacola de compras estilo PlayStation Store */
    float bw = size * 0.64f;
    float bh = size * 0.52f;
    float bx = cx - bw * 0.5f;
    float by = cy - bh * 0.5f + size * 0.10f;

    frame2((int)bx, (int)by, (int)bw, (int)bh, color);

    /* Alça superior da sacola (arco / meio círculo) */
    float hr = size * 0.20f;
    float hcx = cx;
    float hcy = by;
    float rx[24], ry[24];
    for (int k = 0; k < 17; k++) {
        float ang = 3.14159f + k * (3.14159f / 16.0f);
        rx[k] = hcx + hr * cosf(ang);
        ry[k] = hcy + hr * sinf(ang);
    }
    gfx_stroke(rx, ry, 17, 2.0f, color);

    /* Emblema central estilizado */
    float tw = bw * 0.38f;
    float th = bh * 0.30f;
    frame1((int)(cx - tw * 0.5f), (int)(by + (bh - th) * 0.5f), (int)tw, (int)th, color);
}

static void draw_retro_controller_icon(int x, int y, int size, unsigned color)
{
    float cx = x + size * 0.5f;
    float cy = y + size * 0.5f;
    float a  = (color == ACID) ? 0.95f : 0.65f;
    gfx_alpha((int)(a * 0x80));

    /* Corpo retangular do controle com estilo retro SNES/PS */
    float bw = size * 0.82f;
    float bh = size * 0.44f;
    float bx = cx - bw * 0.5f;
    float by = cy - bh * 0.5f;

    frame2((int)bx, (int)by, (int)bw, (int)bh, color);

    /* D-PAD à esquerda (cruz direcional) */
    float dw = size * 0.08f;
    float dl = size * 0.22f;
    float dcx = bx + bw * 0.24f;
    float dcy = cy;
    gfx_rect((int)(dcx - dl * 0.5f), (int)(dcy - dw * 0.5f), (int)dl, (int)dw, color);
    gfx_rect((int)(dcx - dw * 0.5f), (int)(dcy - dl * 0.5f), (int)dw, (int)dl, color);

    /* Botões de Ação à direita (4 botões losango) */
    float bcx = bx + bw * 0.76f;
    float bcy = cy;
    float br  = size * 0.045f;
    float boff = size * 0.09f;

    gfx_rect((int)(bcx - br), (int)(bcy - boff - br), (int)(br * 2), (int)(br * 2), color);
    gfx_rect((int)(bcx - br), (int)(bcy + boff - br), (int)(br * 2), (int)(br * 2), color);
    gfx_rect((int)(bcx - boff - br), (int)(bcy - br), (int)(br * 2), (int)(br * 2), color);
    gfx_rect((int)(bcx + boff - br), (int)(bcy - br), (int)(br * 2), (int)(br * 2), color);

    /* Select e Start centrais */
    float sw = size * 0.07f;
    float sh = size * 0.035f;
    gfx_rect((int)(cx - sw - 2), (int)(cy - sh * 0.5f), (int)sw, (int)sh, color);
    gfx_rect((int)(cx + 2),      (int)(cy - sh * 0.5f), (int)sw, (int)sh, color);
}

/* ─── Renderização de Card Individual no Carrossel ────────────────────────── */

static void draw_hub_card(int index, float rel_pos)
{
    float abs_rel = fabsf(rel_pos);
    float k = 1.0f - abs_rel;
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;

    /* Centro horizontal relativo ao scroll suave */
    float cx = 640.0f + rel_pos * CARD_SPACING;
    if (cx < -220.0f || cx > (float)GFX_W + 220.0f)
        return;

    float w = CARD_SIDE_W + k * (CARD_FOCUS_W - CARD_SIDE_W);
    float h = CARD_SIDE_H + k * (CARD_FOCUS_H - CARD_SIDE_H);
    float cy = (float)CARD_CY - k * 10.0f;

    int rx = (int)(cx - w * 0.5f);
    int ry = (int)(cy - h * 0.5f);
    int rw = (int)w;
    int rh = (int)h;

    int is_active = (index == s_selected);

    /* Alpha gradual: cards laterais mais discretos, card ativo luminoso */
    int card_alpha = is_active ? 0x80 : (0x54 + (int)(k * 0x24));
    gfx_alpha(card_alpha);

    /* Fundo do card em painel elevado */
    gfx_rect(rx, ry, rw, rh, PANEL);

    /* Trama diagonal interna suave NULD */
    gfx_scissor(rx, ry, rx + rw - 1, ry + rh - 1);
    unsigned stripe_col = is_active ? ACID : TEXT;
    int stripe_a = is_active ? 0x0C : 0x06;
    for (int d = -rh; d < rw; d += 16) {
        gfx_line((float)(rx + d), (float)(ry + rh), (float)(rx + d + rh), (float)ry, stripe_col, stripe_a, stripe_a);
    }
    gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);
    gfx_alpha(card_alpha);

    /* Barra de Topo do Card */
    int top_bar_h = (int)(28.0f + k * 4.0f);
    gfx_rect(rx, ry, rw, top_bar_h, BG);

    if (is_active) {
        /* CARD EM FOCO (CENTRAL) */
        gfx_rect(rx, ry + top_bar_h - 1, rw, 2, ACID);
        gfx_text(&gfx_font_mono, rx + 14, ry + 7, "PLAYSTATION 2", ACID);

        /* Borda dupla neon ACID */
        frame2(rx, ry, rw, rh, ACID);

        /* Brackets HUD característicos do NULD ao redor do card */
        splash_hud(rx - 8, ry - 8, rw + 16, rh + 16, 24);
    } else {
        /* CARD LATERAL */
        gfx_rect(rx, ry + top_bar_h - 1, rw, 1, EDGE);
        gfx_text(&gfx_font_mono, rx + 12, ry + 6, "PS2 HUB", LABEL);

        /* Borda simples EDGE */
        frame1(rx, ry, rw, rh, EDGE);
    }

    /* Ícone */
    float icon_sz = 52.0f + k * 18.0f;
    int isz = (int)icon_sz;
    int ic_x = rx + (rw - isz) / 2;
    int ic_y = ry + top_bar_h + 14 + (rh - top_bar_h - 66 - isz) / 2;
    unsigned ic_col = is_active ? ACID : LABEL;

    if (s_items[index].screen == SCREEN_UTILITIES) {
        draw_tools_icon(ic_x, ic_y, isz, ic_col);
    } else if (s_items[index].screen == SCREEN_STORE) {
        draw_store_icon(ic_x, ic_y, isz, ic_col);
    } else if (s_items[index].screen == SCREEN_EMULATORS) {
        draw_retro_controller_icon(ic_x, ic_y, isz, ic_col);
    } else {
        gfx_icon_scaled(s_items[index].icon_id, ic_x, ic_y, isz, isz, ic_col, ic_col);
    }

    /* Título do Card */
    const char *card_title = i18n(s_hub_keys[index][0]);
    int tw = gfx_text_width(&gfx_font_ui, card_title);
    int tx = rx + (rw - tw) / 2;
    int ty = ry + rh - 38;
    gfx_text(&gfx_font_ui, tx, ty, card_title, is_active ? TEXT : TEXT2);

    /* Indicador inferior em ACID para card ativo */
    if (is_active) {
        int ind_w = (int)(26.0f + k * 14.0f);
        gfx_rect(rx + (rw - ind_w) / 2, ry + rh - 15, ind_w, 2, ACID);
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

    /* Interpolação contínua e suave do carrossel (Lerp 60fps) */
    s_anim_pos += ((float)s_selected - s_anim_pos) * 0.22f;
    if (fabsf((float)s_selected - s_anim_pos) < 0.002f) {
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
    /* 1. FUNDO NULD: OLED profundo (BG) com perspective floor 3D animado */
    splash_floor(s_time_sec / 3.0f, TEXT, 0x12);

    /* 2. HEADER NULD: Emblema circular com corte acid (splash_mark) + Título + Badges */
    splash_mark(92.0f, 73.0f, 24.0f);

    gfx_text(&gfx_font_title, 140, 34, "PS2 HUB", TEXT);

    int bx = 140;
    bx = tag(bx, "SISTEMA", -1, EDGE, TEXT2, 0);
    bx = tag(bx, "NULD & wLE", -1, EDGE, ACID, 0);
    bx = tag(bx, "720p", UI_CHIP_18, EDGE, TEXT, 0);
    (void)bx;

    /* Status do sistema à direita */
    const char *status_str = "16:10:41   IOP: 36.8MHz";
    int sw = gfx_text_width(&gfx_font_mono, status_str);
    gfx_text(&gfx_font_mono, GFX_W - 64 - sw, 34, status_str, TEXT2);

    /* Linha divisora horizontal padrão NULD (y = 138) */
    gfx_rect(64, 138, GFX_W - 128, 1, EDGE);

    /* 3. CARROSSEL NULD (5 Ícones Principais) */
    /* Z-Ordering: Primeiro desenha os cards laterais */
    for (int i = 0; i < NUM_ITEMS; i++) {
        if (i == s_selected) continue;
        float rel = (float)i - s_anim_pos;
        draw_hub_card(i, rel);
    }

    /* Em seguida, desenha o card focado por cima com HUD e neon */
    float sel_rel = (float)s_selected - s_anim_pos;
    draw_hub_card(s_selected, sel_rel);

    /* 4. PAGINAÇÃO NULD (Pílula em ACID para o item ativo, retângulos discretos para os demais) */
    float dots_y = CARD_CY + (CARD_FOCUS_H / 2.0f) + 24.0f;
    float dots_total_w = (NUM_ITEMS - 1) * (18.0f + 8.0f) + 38.0f;
    float dot_x = (GFX_W - dots_total_w) / 2.0f;

    for (int i = 0; i < NUM_ITEMS; i++) {
        if (i == s_selected) {
            gfx_rect((int)dot_x, (int)dots_y, 38, 5, ACID);
            dot_x += 38.0f + 8.0f;
        } else {
            gfx_rect((int)dot_x, (int)dots_y, 18, 5, ROW);
            frame1((int)dot_x, (int)dots_y, 18, 5, EDGE);
            dot_x += 18.0f + 8.0f;
        }
    }

    /* 5. SUBTÍTULO DINÂMICO CENTRALIZADO DO ITEM SELECIONADO */
    const char *sub = i18n(s_hub_keys[s_selected][1]);
    int sub_w = gfx_text_width(&gfx_font_ui, sub);
    gfx_text(&gfx_font_ui, (GFX_W - sub_w) / 2, (int)dots_y + 18, sub, TEXT);

    /* 6. RODAPÉ DE NAVEGAÇÃO NULD / wLaunchELF Modern */
    /* Contador de posição à esquerda (01 / 05) */
    char counter_str[32];
    snprintf(counter_str, sizeof(counter_str), "%02d / %02d", s_selected + 1, NUM_ITEMS);
    gfx_text(&gfx_font_mono, 64, 658, counter_str, LABEL);

    /* Dicas de botões à direita com círculos PlayStation */
    int rx = GFX_W - 64;
    rx = hint(rx, -1, "L1/R1", i18n("hint.navigate"));
    hint(rx, UI_CROSS_14, NULL, i18n("hint.open"));
}
