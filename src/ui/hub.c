/*
 * hub.c — Tela inicial do PS2 HUB
 *
 * Em cima: o ultimo jogo aberto (capa grande, nome e unidade) e as capas dos jogados ha pouco.
 * Embaixo: as seis telas em cartoes, todas a vista. Numa fila quando cabe; em 640..800 pontos, em duas filas de 3.
 * Topo: unidades com jogos e relogio. As alturas do topo e do rodape sao as das outras telas: os temas Techstep e
 * Dragon Ball desenham faixas proprias ali.
 */

#include "net/update.h"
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
#include "games/favorites.h"
#include "games/scan.h"
#include "irx/irx_modules.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define NUM_ITEMS 6
#define RECENT_MAX_SHOW 5 /* o destaque e ate 4 capas pequenas */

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
static float s_hx = -1.0f, s_hy = 0.0f; /* fundo do cartao escolhido: desliza ate ele */
static int   s_zone = 0;                 /* 0 = cartoes, 1 = capas */
static int   s_pick = 0;                 /* capa escolhida: 0 = ultimo jogo */
static float s_time_sec = 0.0f;

/* ─── Helpers Gráficos NULD ────────────────────────────────────────────────── */

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 1, rgb);
    gfx_rect(x,         y + h - 1, w, 1, rgb);
    gfx_rect(x,         y,         1, h, rgb);
    gfx_rect(x + w - 1, y,         1, h, rgb);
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

/* ─── Jogos do topo ────────────────────────────────────────────────────────── */

/* Copias: a lista de jogos pode ser refeita (cartao que chega depois, "varrer de novo" pelo celular) */
static GameItem s_rec[RECENT_MAX_SHOW];
static int      s_rec_n = 0, s_total = -1;
static unsigned s_gen = 0;
static int      s_dev_n[DEV_MMCE + 1];

static void recents_refresh(void)
{
    int total = games_get_count(PLATFORM_ALL);
    if (total != s_total)
        favs_load(); /* a unidade com recentes.txt pode ter chegado agora */
    if (total == s_total && s_gen == favs_generation())
        return;
    s_total = total;
    s_gen = favs_generation();

    memset(s_dev_n, 0, sizeof(s_dev_n));
    for (int i = 0; i < total; i++) {
        const GameItem *g = games_get_at(PLATFORM_ALL, i);
        if (g && (unsigned)g->device <= DEV_MMCE) s_dev_n[g->device]++;
    }

    s_rec_n = 0;
    for (int r = 0; r < favs_recent_count() && s_rec_n < RECENT_MAX_SHOW; r++) {
        const char *rk = favs_recent_at(r);
        if (!rk || strncmp(rk, "EMU|", 4) == 0) continue; /* ROMs ficam em Emuladores */
        for (int i = 0; i < total; i++) {
            const GameItem *g = games_get_at(PLATFORM_ALL, i);
            char key[FAV_KEY_LEN];
            favs_key(NULL, g, key, sizeof(key));
            if (g && strcmp(key, rk) == 0) {
                s_rec[s_rec_n++] = *g;
                break;
            }
        }
    }
    if (s_pick >= s_rec_n) s_pick = 0;
    if (s_rec_n == 0) s_zone = 0;
}

static int recents_shown(void)
{
    int max = gfx_w() < 900 ? 4 : RECENT_MAX_SHOW;
    return s_rec_n < max ? s_rec_n : max;
}

static int is_up(char c) { return c >= 'A' && c <= 'Z'; }
static int is_num(char c) { return c >= '0' && c <= '9'; }

/* "SLUS_206.24.Nome (BR) (site).iso" vira "Nome": o codigo e as marcas ja aparecem em Meus Jogos */
static void clean_title(const GameItem *g, char *out, int n)
{
    const char *t = g->title;
    if (strlen(t) > 12 && is_up(t[0]) && is_up(t[1]) && is_up(t[2]) && is_up(t[3]) && !is_num(t[4]) && !is_up(t[4]) &&
        is_num(t[5]) && is_num(t[6]) && is_num(t[7]) && t[8] == '.' && is_num(t[9]) && is_num(t[10]) && !is_num(t[11]))
        t += 12;
    while (*t == ' ' || *t == '-') t++;
    snprintf(out, n, "%s", t);
    char *p = strstr(out, " (");
    if (p && p > out) *p = '\0';
}

static const char *dev_name(GameDevice d)
{
    switch (d) {
    case DEV_USB:    return "USB";
    case DEV_HDD:    return "HDD";
    case DEV_MX4SIO: return "MX4SIO";
    case DEV_SMB:    return i18n("home.network");
    case DEV_MMCE:   return "MMCE";
    default:         return "";
    }
}

/* Abre pelo mesmo caminho do X em Meus Jogos (opcoes do jogo, motor, avisos de erro), como o "Jogar" do celular */
static void play_recent(int i)
{
    if (i < 0 || i >= s_rec_n) return;
    char path[GAME_PATH_LEN];
    snprintf(path, sizeof(path), "%s", s_rec[i].path);
    log_info("Hub: jogar de novo %s", path);
    sound_play(SFX_CONFIRM, 85);
    games_enter_normal();
    app_goto(SCREEN_GAMES);
    if (games_select_path(path))
        games_play_selected();
    else
        log_warn("Hub: %s nao esta mais em Meus Jogos", path);
}

/* ─── Medidas ──────────────────────────────────────────────────────────────── */

typedef struct {
    int gw, gh, m, compact, cols;
    int hero_y, hero_h, hero_w;
    int cards_y, card_w, card_h, gap;
    int footer_y;
} HubLayout;

static void layout(HubLayout *l)
{
    l->gw = gfx_w();
    l->gh = gfx_h();
    l->compact = (l->gw < 1000 || l->gh < 600);
    l->m = l->compact ? ((l->gw < 800) ? 24 : 40) : 64;
    l->cols = (l->gw < 900) ? 3 : NUM_ITEMS;
    l->gap = (l->gw < 900) ? 8 : l->compact ? 10 : 16;
    l->footer_y = l->compact ? (l->gh - 64) : 636;
    int top = (l->compact ? 84 : 138) + (theme_is_techstep_layout() ? 20 : l->compact ? 8 : 6); /* Techstep: faixa listrada */
    int bottom = l->footer_y - ((theme_is_techstep_layout() || theme_is_dragonball()) ? (l->compact ? 32 : 60) : (l->compact ? 12 : 22));
    int rows = NUM_ITEMS / l->cols;
    l->card_w = (l->gw - 2 * l->m - (l->cols - 1) * l->gap) / l->cols;
    l->card_h = rows > 1 ? (l->gh < 470 ? 52 : 60) : l->compact ? 118 : 150;
    l->cards_y = bottom - rows * l->card_h - (rows - 1) * l->gap;
    l->hero_y = top;
    l->hero_h = l->cards_y - top - (l->compact ? 14 : 20);
    l->hero_w = l->hero_h * 256 / 368;
}

static void card_pos(const HubLayout *l, int i, int *x, int *y)
{
    *x = l->m + (i % l->cols) * (l->card_w + l->gap);
    *y = l->cards_y + (i / l->cols) * (l->card_h + l->gap);
}

static void box(int x, int y, int w, int h, int r, unsigned rgb)
{
    if (theme_is_curved()) gfx_rrect(x, y, w, h, r, rgb, rgb);
    else gfx_rect(x, y, w, h, rgb);
}

/* ─── Cartoes ──────────────────────────────────────────────────────────────── */

static void draw_cards(const HubLayout *l)
{
    int icons_color = !theme_has_hub_cards(); /* tema com icones coloridos: o fundo cheio esconderia o desenho */
    int fill = (s_zone == 0 && !icons_color);
    int tech = theme_is_techstep_layout(); /* fundo da cor de destaque: o cartao escolhido fica claro com borda escura */

    for (int i = 0; i < NUM_ITEMS; i++) {
        int x, y;
        card_pos(l, i, &x, &y);
        gfx_alpha(0x80);
        box(x, y, l->card_w, l->card_h, 12, EDGE);
        box(x + 1, y + 1, l->card_w - 2, l->card_h - 2, 11, PANEL);
    }

    int hx = (int)roundf(s_hx), hy = (int)roundf(s_hy);
    box(hx - 2, hy - 2, l->card_w + 4, l->card_h + 4, 14, tech ? PANEL : s_zone == 0 ? ACID : LABEL);
    if (tech && fill)
        box(hx + 2, hy + 2, l->card_w - 4, l->card_h - 4, 10, TEXT);
    if (!fill)
        box(hx + 1, hy + 1, l->card_w - 2, l->card_h - 2, 11, ROW);

    for (int i = 0; i < NUM_ITEMS; i++) {
        int x, y;
        card_pos(l, i, &x, &y);
        int over = fabsf(s_hx - (float)x) < l->card_w * 0.5f && fabsf(s_hy - (float)y) < l->card_h * 0.5f;
        unsigned ink = over ? (fill ? INVERSO : TEXT) : TEXT2;
        unsigned icon = over ? (fill ? INVERSO : ACID) : LABEL;
        const char *t = i18n(s_hub_keys[i][0]);
        if (l->cols == 3) { /* duas filas: icone ao lado do nome */
            int isz = l->card_h - 24;
            gfx_hub_icon(i, x + 10, y + 12, isz, icon);
            ui_text(&gfx_font_ui, x + isz + 20, ui_mid(&gfx_font_ui, y, l->card_h), l->card_w - isz - 26, t, ink);
        } else {
            int isz = l->compact ? 48 : 68;
            int th = gfx_text_height(&gfx_font_ui);
            int iy = y + (l->card_h - isz - 12 - th) / 2;
            gfx_hub_icon(i, x + (l->card_w - isz) / 2, iy, isz, icon);
            ui_center(&gfx_font_ui, x + 4, iy + isz + 12, l->card_w - 8, t, ink);
        }
    }
}

/* ─── Destaque: ultimo jogo e jogados ha pouco ─────────────────────────────── */

static void cover_box(const GameItem *g, int x, int y, int w, int h, int sel, int big)
{
    int dy = 0;
    if (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS) { /* capa quadrada */
        dy = big ? 0 : (h - w) / 2;
        h = w;
    }
    if (sel) {
        int fx = x, fy = y + dy, fw = w, fh = h;
        gfx_fit_image(&fx, &fy, &fw, &fh); /* em 480i a capa sai mais estreita que a caixa */
        gfx_alpha(0x80);
        box(fx - 4, fy - 4, fw + 8, fh + 8, 8, ACID);
    }
    games_draw_cover(g, x, y + dy, w, h, big);
    gfx_alpha(0x80);
}

static void draw_hero(const HubLayout *l)
{
    int tech = theme_is_techstep_layout(); /* fundo claro no meio da tela */
    unsigned ink = tech ? PANEL : TEXT, ink2 = tech ? PANEL : TEXT2;
    int th = gfx_text_height(&gfx_font_ui), tt = gfx_text_height(&gfx_font_title);

    if (s_rec_n == 0) {
        int y = l->hero_y + (l->hero_h - tt - 2 * th - 14) / 2;
        int w = l->gw - 2 * l->m;
        ui_head(l->m, y, w, i18n("home.welcome"), ink);
        ui_text_wrap(&gfx_font_ui, l->m, y + tt + 14, w, th + 4, 2,
                     i18n(s_total > 0 ? "home.welcome_games" : "home.welcome_none"), ink2);
        return;
    }

    /* Capas pequenas, encostadas na direita */
    int n = recents_shown();
    int sh = l->hero_h * 55 / 100, sw = sh * 256 / 368, sgap = l->compact ? 10 : 14;
    int strip_x = l->gw - l->m;
    if (n > 1) {
        /* O nome e o botao tem largura garantida: em 576p a capa grande e larga e as pequenas encolhem */
        int minw = 46 + gfx_text_width(&gfx_font_ui, i18n("home.again")) + 18;
        if (minw < l->gw * 29 / 100) minw = l->gw * 29 / 100;
        int room = l->gw - 2 * l->m - l->hero_w - (l->compact ? 18 + 16 : 32 + 32) - minw;
        int maxw = (room - (n - 2) * sgap) / (n - 1);
        if (sw > maxw && maxw >= 40) {
            sw = maxw;
            sh = sw * 368 / 256;
        }
        strip_x -= (n - 1) * sw + (n - 2) * sgap;
        const char *lab = i18n("home.recent");
        int lw = gfx_text_width(&gfx_font_ui, lab);
        int lx = (lw > l->gw - l->m - strip_x) ? l->gw - l->m - lw : strip_x;
        gfx_text(&gfx_font_ui, lx, l->hero_y, lab, ink2);
        for (int i = 1; i < n; i++)
            cover_box(&s_rec[i], strip_x + (i - 1) * (sw + sgap), l->hero_y + th + 12, sw, sh, s_zone == 1 && s_pick == i, 0);
        if (lx < strip_x) strip_x = lx;
    }

    /* Destaque: o jogo escolhido entre as capas, ou o ultimo aberto */
    const GameItem *g = &s_rec[s_zone == 1 ? s_pick : 0];
    cover_box(g, l->m, l->hero_y, l->hero_w, l->hero_h, s_zone == 1 && s_pick == 0, 1);

    int x = l->m + l->hero_w + (l->compact ? 18 : 32);
    int w = strip_x - x - (l->compact ? 16 : 32);
    char name[GAME_TITLE_LEN], meta[64];
    clean_title(g, name, sizeof(name));
    const char *dev = dev_name(g->device);
    const char *plat = g->platform == PLATFORM_PS1 ? "PS1" : g->platform == PLATFORM_APPS ? "App" : "PS2";
    snprintf(meta, sizeof(meta), dev[0] ? "%s - %s" : "%s", plat, dev);

    int btn_h = l->compact ? 32 : 44;
    int y = l->hero_y + (l->compact ? 2 : 14);
    ui_text(&gfx_font_ui, x, y, w, i18n((s_zone == 1 && s_pick > 0) ? "home.recent" : "home.last"), ink2);
    y += th + (l->compact ? 4 : 10);
    y += tt * ui_text_wrap(&gfx_font_title, x, y, w, tt, 2, name, ink);
    y += l->compact ? 4 : 10;
    if (y + th <= l->hero_y + l->hero_h - btn_h - 4)
        ui_text(&gfx_font_ui, x, y, w, meta, ink2);

    /* Botao: quadrado joga de novo de qualquer cartao; nas capas quem abre e o X */
    const char *lab = i18n(s_zone == 1 ? "hint.launch" : "home.again");
    int by = l->hero_y + l->hero_h - btn_h;
    int bw = 46 + gfx_text_width(&gfx_font_ui, lab) + 18;
    if (bw > w) bw = w;
    gfx_alpha(0x80);
    box(x, by, bw, btn_h, btn_h / 2, s_zone == 1 ? ACID : EDGE);
    box(x + 2, by + 2, bw - 4, btn_h - 4, btn_h / 2 - 2, PANEL);
    theme_draw_ps_hint_icon(s_zone == 1 ? UI_CROSS_14 : UI_SQUARE_14, (float)(x + 24), (float)(by + btn_h / 2), LABEL, ACID);
    ui_text(&gfx_font_ui, x + 46, ui_mid(&gfx_font_ui, by, btn_h), bw - 56, lab, TEXT);
}

/* ─── Topo ─────────────────────────────────────────────────────────────────── */

static void draw_header(const HubLayout *l)
{
    int hh = l->compact ? 84 : 138;
    int tt = gfx_text_height(&gfx_font_title);
    int tx = l->compact ? l->m + 44 : 140;
    splash_mark(l->compact ? (float)(l->m + 16) : 92.0f, (float)hh * 0.5f, l->compact ? 16.0f : 24.0f);
    gfx_text(&gfx_font_title, tx, (hh - tt) / 2, "PS2 HUB", TEXT);
    int limit = tx + gfx_text_width(&gfx_font_title, "PS2 HUB") + 20;

    char clk[24];
    time_t now = time(NULL);
    struct tm *tm = (now != (time_t)-1) ? localtime(&now) : NULL;
    if (tm && tm->tm_year >= 100)
        snprintf(clk, sizeof(clk), "%02d:%02d", tm->tm_hour, tm->tm_min);
    else
        snprintf(clk, sizeof(clk), "v%s", APP_VERSION);
    int y = ui_mid(&gfx_font_ui, 0, hh);
    int x = l->gw - l->m - gfx_text_width(&gfx_font_ui, clk);
    gfx_text(&gfx_font_ui, x, y, clk, TEXT);

    /* Unidades: ponto aceso = tem jogos. MX4SIO e MMCE so aparecem com o driver carregado ou com jogos */
    static const GameDevice order[5] = { DEV_MMCE, DEV_MX4SIO, DEV_SMB, DEV_HDD, DEV_USB };
    for (int i = 0; i < 5; i++) {
        GameDevice d = order[i];
        int cnt = s_dev_n[d];
        if (!cnt && !(d == DEV_USB || (d == DEV_MX4SIO && mx4sio_is_loaded()) || (d == DEV_MMCE && mmce_is_loaded())))
            continue;
        const char *nm = dev_name(d);
        int nx = x - (l->compact ? 20 : 30) - gfx_text_width(&gfx_font_ui, nm);
        if (nx - 16 < limit) break;
        x = nx - 16;
        gfx_text(&gfx_font_ui, nx, y, nm, cnt ? TEXT2 : LABEL);
        gfx_rrect(x, hh / 2 - 4, 8, 8, 4, cnt ? ACID : DIM, cnt ? ACID : DIM);
    }
}

/* ─── API pública ─────────────────────────────────────────────────────────── */

void hub_init(void)
{
    s_selected = 0;
    s_zone = 0;
    s_pick = 0;
    s_hx = -1.0f;
    s_time_sec = 0.0f;
    log_info("Hub: tela inicial pronta (%d cartoes)", NUM_ITEMS);
}

static void step_card(int to, int ok)
{
    if (ok) s_selected = to;
    sound_play(ok ? SFX_MOVE : SFX_EDGE, ok ? 70 : 80);
}

void hub_update(float dt)
{
    (void)dt;
    HubLayout l;
    s_time_sec += 0.025f;
    recents_refresh();
    layout(&l);

    static int told = 0;
    if (update_should_tell()) {
        if (!told) sound_play(SFX_PANEL, 80);
        told = 1;
        if (pad_pressed(PAD_SELECT)) {
            sound_play(SFX_CONFIRM, 85);
            app_goto(SCREEN_UPDATE);
            return;
        }
    }

    int right = pad_pressed(PAD_RIGHT) || pad_pressed(PAD_R1), left = pad_pressed(PAD_LEFT) || pad_pressed(PAD_L1);
    if (s_zone == 1) {
        int n = recents_shown();
        if (s_pick >= n) s_pick = 0;
        if (right || left) {
            int to = s_pick + (right ? 1 : -1), ok = to >= 0 && to < n;
            if (ok) s_pick = to;
            sound_play(ok ? SFX_MOVE : SFX_EDGE, ok ? 70 : 80);
        }
        if (pad_pressed(PAD_DOWN) || pad_pressed(PAD_CIRCLE)) {
            s_zone = 0;
            sound_play(SFX_MOVE, 70);
        } else if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_SQUARE)) {
            play_recent(s_pick);
            return;
        }
    } else {
        if (right) step_card(s_selected + 1, s_selected < NUM_ITEMS - 1);
        else if (left) step_card(s_selected - 1, s_selected > 0);
        else if (pad_pressed(PAD_DOWN) && l.cols < NUM_ITEMS) step_card(s_selected + l.cols, s_selected + l.cols < NUM_ITEMS);
        else if (pad_pressed(PAD_UP)) {
            if (s_selected >= l.cols) step_card(s_selected - l.cols, 1);
            else if (s_rec_n > 0) {
                s_zone = 1;
                s_pick = 0;
                sound_play(SFX_MOVE, 70);
            } else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_SQUARE) && s_rec_n > 0) {
            play_recent(0);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            log_info("Hub: navegando para tela %d", (int)s_items[s_selected].screen);
            if (s_items[s_selected].screen == SCREEN_GAMES)
                games_enter_normal();
            app_goto(s_items[s_selected].screen);
        }
    }

    int tx, ty;
    card_pos(&l, s_selected, &tx, &ty);
    if (s_hx < 0.0f || fabsf(s_hx - (float)tx) + fabsf(s_hy - (float)ty) < 0.6f) {
        s_hx = (float)tx;
        s_hy = (float)ty;
    } else {
        s_hx += ((float)tx - s_hx) * 0.3f;
        s_hy += ((float)ty - s_hy) * 0.3f;
    }
}

void hub_draw(void)
{
    static int mode = -1;
    HubLayout l;
    layout(&l);
    int now_mode = l.gw * 10000 + l.gh;
    if (now_mode != mode || s_hx < 0.0f) { /* a tela mudou de tamanho: o destaque ja comeca no lugar certo */
        int tx, ty;
        card_pos(&l, s_selected, &tx, &ty);
        s_hx = (float)tx;
        s_hy = (float)ty;
        mode = now_mode;
    }

    if (theme_is_dragonball() || theme_is_techstep_layout() || theme_has_bg_image() || theme_has_animated_bg()) {
        theme_draw_bg();
        if (!theme_is_techstep_layout()) { /* escurece o meio para as letras aparecerem sobre a figura */
            int y0 = l.compact ? 84 : 138;
            gfx_alpha(theme_has_bg_image() ? 0x58 : 0x40);
            gfx_rect(0, y0, l.gw, l.footer_y - y0, BG);
            gfx_alpha(0x80);
        }
    } else {
        splash_floor(s_time_sec / 3.0f, TEXT, 0x12);
    }
    if (theme_has_footer_bar()) {
        gfx_alpha(0x70);
        gfx_rect(0, l.footer_y, l.gw, l.gh - l.footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_line(0, l.footer_y, l.gw, l.footer_y, EDGE, 0.4f, 0.4f);
    }

    draw_header(&l);
    draw_hero(&l);
    draw_cards(&l);

    int rx = l.gw - l.m;
    if (s_zone == 1) {
        rx = hint(rx, UI_CIRCLE_14, NULL, i18n("hint.back"));
        rx = hint(rx, UI_CROSS_14, NULL, i18n("hint.launch"));
    } else {
        if (s_rec_n > 0) rx = hint(rx, UI_SQUARE_14, NULL, i18n("home.again"));
        rx = hint(rx, UI_CROSS_14, NULL, i18n("hint.open"));
    }
    if (update_should_tell()) {
        char up[80];
        snprintf(up, sizeof(up), i18n("home.update"), update_manifest()->version);
        ui_text(&gfx_font_ui, l.m, (l.compact ? l.gh - 36 : 652) + 3, rx - l.m, up, ACID);
    } else if (s_total > 0) {
        char cnt[64];
        snprintf(cnt, sizeof(cnt), i18n(s_total == 1 ? "home.count_one" : "home.count"), s_total);
        ui_text(&gfx_font_ui, l.m, (l.compact ? l.gh - 36 : 652) + 3, rx - l.m, cnt, TEXT2);
    }
}
