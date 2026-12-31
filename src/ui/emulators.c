/*
 * emulators.c — Submenu de Seleção de Consoles do PS2 HUB
 *
 * Exibe a lista de consoles descobertos (SNES, etc.) em padrão NULD:
 *   - Lado Esquerdo: Lista de consoles, contagem de ROMs e status do motor.
 *   - Lado Direito: Painel detalhado do console (motor ELF, formatos, caminho e stub).
 *
 * Ao selecionar com [X] → chama games_enter_emulator(id) e abre SCREEN_GAMES.
 * Ao pressionar [O] → volta ao Hub inicial (SCREEN_HOME).
 */

#include "ui/ui_text.h"
#include "ui/emulators.h"
#include "ui/screens.h"
#include "ui/games.h"
#include "app.h"
#include "games/emu_manager.h"
#include "games/popstarter.h"
#include "games/ember.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/ini.h"
#include "util/i18n.h"
#include "util/log.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <strings.h>
#include <dirent.h>

static int   s_sel = 0;
static float s_anim_sel = 0.0f;
static float s_time_sec = 0.0f;
static int   s_warn_modal = 0;
static int   s_stub_ok = 0;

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

static const float s_circ_dx[34] = {
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f
};
static const float s_circ_dy[34] = {
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f
};

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    int gh = gfx_h();
    const int y = (gh < 600) ? (gh - 34) : 652;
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

/* ─── SELECT: escolher o executavel (ELF) do emulador ───────────────────────
 * Um navegador de pastas simples (pastas e .elf), comecando em <raiz>/SYS-LOAD.
 * A escolha vai para o launcher.ini (emu_motor_<ID>). No PSX ha dois motores:
 * primeiro se escolhe qual (POPStarter ou Ember), depois o arquivo.
 * Na lista de jogos do PSX, o triangulo escolhe qual dos dois usar em cada jogo. */
#define PICK_MAX 96
static int  s_pick_open = 0;      /* 0 fechado, 1 PSX: escolhendo o motor, 2 navegando */
static int  s_pick_target = 0;    /* PSX: 0 POPStarter, 1 Ember */
static char s_pick_id[32];
static char s_pick_cname[64];
static char s_pick_root[32];
static char s_pick_dir[256];
static char s_pick_name[PICK_MAX][96];
static char s_pick_isdir[PICK_MAX];
static int  s_pick_n = 0, s_pick_sel = 0;
static char s_pick_msg[200];
static int  s_pick_msg_timer = 0;

static int pick_is_psx(const char *id)
{
    return id && (strcasecmp(id, "POPS") == 0 || strcasecmp(id, "PS1") == 0);
}

static int pick_ends_elf(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && strcasecmp(n + l - 4, ".elf") == 0;
}

static void pick_join(char *out, size_t n, const char *dir, const char *name)
{
    size_t l = strlen(dir);
    if (l > 0 && (dir[l - 1] == '/' || dir[l - 1] == ':'))
        snprintf(out, n, "%s%s", dir, name);
    else
        snprintf(out, n, "%s/%s", dir, name);
}

/* "mass:/EMULADORES/SNES" -> "mass:/"; sem dispositivo -> "mass:/" */
static void pick_root_of(const char *path, char *out, size_t n)
{
    const char *c = path ? strchr(path, ':') : NULL;
    if (!c) { snprintf(out, n, "mass:/"); return; }
    snprintf(out, n, "%.*s:/", (int)(c - path), path);
}

static void pick_load(const char *dir)
{
    snprintf(s_pick_dir, sizeof(s_pick_dir), "%s", dir);
    s_pick_n = 0;
    s_pick_sel = 0;
    DIR *d = opendir(dir);
    if (!d) {
        log_warn("Emulators: pasta nao abre: %s", dir);
        return;
    }
    struct dirent *de;
    while ((de = readdir(d)) != NULL && s_pick_n < PICK_MAX) {
        if (de->d_name[0] == '.') continue;
        int is_dir = 0;
        if (!pick_ends_elf(de->d_name)) {
            char full[384];
            pick_join(full, sizeof(full), dir, de->d_name);
            DIR *t = opendir(full);
            if (!t) continue;          /* arquivo que nao e .elf: nao aparece */
            closedir(t);
            is_dir = 1;
        }
        snprintf(s_pick_name[s_pick_n], sizeof(s_pick_name[0]), "%s", de->d_name);
        s_pick_isdir[s_pick_n] = (char)is_dir;
        s_pick_n++;
    }
    closedir(d);

    /* pastas primeiro, depois .elf; cada grupo em ordem alfabetica */
    for (int i = 1; i < s_pick_n; i++) {
        for (int j = i; j > 0; j--) {
            int a_dir = s_pick_isdir[j - 1], b_dir = s_pick_isdir[j];
            int swap = (b_dir && !a_dir) ||
                       (a_dir == b_dir && strcasecmp(s_pick_name[j - 1], s_pick_name[j]) > 0);
            if (!swap) break;
            char tn[96];
            memcpy(tn, s_pick_name[j - 1], sizeof(tn));
            memcpy(s_pick_name[j - 1], s_pick_name[j], sizeof(tn));
            memcpy(s_pick_name[j], tn, sizeof(tn));
            char td = s_pick_isdir[j - 1];
            s_pick_isdir[j - 1] = s_pick_isdir[j];
            s_pick_isdir[j] = td;
        }
    }
}

/* Pasta onde o navegador comeca: a do executavel atual, ou <raiz>/SYS-LOAD */
static void pick_start_browser(const char *current)
{
    char start[256] = "";
    if (current && current[0]) {
        snprintf(start, sizeof(start), "%s", current);
        char *sl = strrchr(start, '/');
        if (sl) *sl = '\0'; else start[0] = '\0';
        DIR *t = start[0] ? opendir(start) : NULL;
        if (t) closedir(t); else start[0] = '\0';
    }
    if (!start[0]) pick_join(start, sizeof(start), s_pick_root, "SYS-LOAD");
    DIR *t = opendir(start);
    if (t) closedir(t); else snprintf(start, sizeof(start), "%s", s_pick_root);
    pick_load(start);
    s_pick_open = 2;
}

static void pick_current(char *out, size_t n)
{
    out[0] = '\0';
    if (pick_is_psx(s_pick_id)) {
        if (s_pick_target == 1) {
            if (ember_find_elf(out, (int)n) != 0) out[0] = '\0';
        } else {
            PopsValidation pv;
            popstarter_validate(NULL, &pv);
            if (pv.popstarter_elf_ok) snprintf(out, n, "%s", pv.popstarter_elf_path);
        }
    } else {
        const EmuConsole *c = emu_find_console(s_pick_id);
        if (c && c->motor_elf[0]) snprintf(out, n, "%s", c->motor_elf);
    }
}

static void pick_open(const EmuConsole *c)
{
    snprintf(s_pick_id, sizeof(s_pick_id), "%s", c->id);
    snprintf(s_pick_cname, sizeof(s_pick_cname), "%s", c->name);
    pick_root_of(c->dir_path[0] ? c->dir_path : c->motor_elf, s_pick_root, sizeof(s_pick_root));
    s_pick_target = 0;
    if (pick_is_psx(c->id)) {
        s_pick_open = 1;               /* primeiro: qual motor do PSX */
    } else {
        char cur[256];
        pick_current(cur, sizeof(cur));
        pick_start_browser(cur);
    }
}

static void pick_apply(const char *path)
{
    LauncherConfig *cfg = ini_get();
    if (pick_is_psx(s_pick_id) && s_pick_target == 1) {
        ini_set_emu_motor("EMBER", path);
        snprintf(s_pick_msg, sizeof(s_pick_msg), "Ember: %s", path);
    } else if (pick_is_psx(s_pick_id)) {
        /* o POPStarter procura POPS.ELF, IOPRP252.IMG e POPS_IOX.PAK na mesma pasta */
        ini_set_emu_motor("POPS", path);
        if (cfg) {
            snprintf(cfg->pops_engine_dir, sizeof(cfg->pops_engine_dir), "%s", path);
            char *sl = strrchr(cfg->pops_engine_dir, '/');
            if (sl) *sl = '\0';
        }
        const char *base = strrchr(path, '/');
        base = base ? base + 1 : path;
        if (strcasecmp(base, "POPSTARTER.ELF") == 0)
            snprintf(s_pick_msg, sizeof(s_pick_msg), "POPStarter: %s", path);
        else
            snprintf(s_pick_msg, sizeof(s_pick_msg), "Pasta do POPS: %s (o arquivo precisa se chamar POPSTARTER.ELF)",
                     cfg ? cfg->pops_engine_dir : path);
    } else {
        ini_set_emu_motor(s_pick_id, path);
        snprintf(s_pick_msg, sizeof(s_pick_msg), "%s: %s", s_pick_id, path);
    }
    if (cfg) ini_save(cfg);
    log_info("Emulators: executavel escolhido para %s%s: %s", s_pick_id,
             pick_is_psx(s_pick_id) ? (s_pick_target ? " (Ember)" : " (POPStarter)") : "", path);
    s_pick_msg_timer = 240;
    s_pick_open = 0;

    /* recarrega os consoles e volta a selecionar o mesmo */
    emu_manager_rescan();
    int cnt = emu_get_console_count();
    for (int i = 0; i < cnt; i++) {
        const EmuConsole *c = emu_get_console(i);
        if (c && strcasecmp(c->id, s_pick_id) == 0) { s_sel = i; break; }
    }
}

/* 1 = a janela tratou o controle neste quadro */
static int pick_update(void)
{
    if (!s_pick_open) return 0;

    if (s_pick_open == 1) {            /* PSX: POPStarter ou Ember */
        if (pad_pressed(PAD_UP) || pad_pressed(PAD_DOWN)) {
            s_pick_target = !s_pick_target;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 80);
            char cur[256];
            pick_current(cur, sizeof(cur));
            pick_start_browser(cur);
        } else if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_SELECT)) {
            sound_play(SFX_EDGE, 75);
            s_pick_open = 0;
        }
        return 1;
    }

    if (pad_pressed(PAD_UP)) {
        if (s_pick_sel > 0) { s_pick_sel--; sound_play(SFX_MOVE, 70); }
        else sound_play(SFX_EDGE, 80);
    }
    if (pad_pressed(PAD_DOWN)) {
        if (s_pick_sel < s_pick_n - 1) { s_pick_sel++; sound_play(SFX_MOVE, 70); }
        else sound_play(SFX_EDGE, 80);
    }
    if (pad_pressed(PAD_LEFT)) { s_pick_sel -= 8; if (s_pick_sel < 0) s_pick_sel = 0; }
    if (pad_pressed(PAD_RIGHT)) { s_pick_sel += 8; if (s_pick_sel > s_pick_n - 1) s_pick_sel = s_pick_n > 0 ? s_pick_n - 1 : 0; }

    if (pad_pressed(PAD_CROSS) && s_pick_n > 0) {
        char full[256];
        pick_join(full, sizeof(full), s_pick_dir, s_pick_name[s_pick_sel]);
        sound_play(SFX_CONFIRM, 80);
        if (s_pick_isdir[s_pick_sel]) pick_load(full);
        else pick_apply(full);
        return 1;
    }
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        if (strcasecmp(s_pick_dir, s_pick_root) == 0) {
            s_pick_open = 0;           /* na raiz: fecha */
        } else {
            char up[256];
            snprintf(up, sizeof(up), "%s", s_pick_dir);
            size_t l = strlen(up);
            if (l > 0 && up[l - 1] == '/') up[--l] = '\0';
            char *sl = strrchr(up, '/');
            if (sl && sl > up && sl[-1] == ':') sl[1] = '\0';   /* "mass:/X" -> "mass:/" */
            else if (sl) *sl = '\0';
            else snprintf(up, sizeof(up), "%s", s_pick_root);
            char prev[96] = "";
            const char *bn = strrchr(s_pick_dir, '/');
            if (bn) snprintf(prev, sizeof(prev), "%s", bn + 1);
            pick_load(up);
            for (int i = 0; i < s_pick_n; i++)
                if (strcasecmp(s_pick_name[i], prev) == 0) { s_pick_sel = i; break; }
        }
        return 1;
    }
    if (pad_pressed(PAD_SELECT) || pad_pressed(PAD_TRIANGLE)) {
        sound_play(SFX_EDGE, 75);
        s_pick_open = 0;
    }
    return 1;
}

static void pick_draw(int gw, int gh)
{
    if (s_pick_msg_timer > 0) {
        s_pick_msg_timer--;
        if (!s_pick_open) {
            int mw = gw - 160;
            int my = gh - 110;
            gfx_alpha(0x80);
            gfx_rect(80, my, mw, 34, PANEL);
            frame1(80, my, mw, 34, ACID);
            ui_text(&gfx_font_mono, 92, my + 8, mw - 24, s_pick_msg, ACID);
        }
    }
    if (!s_pick_open) return;

    gfx_alpha(0x50);
    gfx_rect(0, 0, gw, gh, 0x000000);
    gfx_alpha(0x80);

    int pw = gw - 120; if (pw > 820) pw = 820;
    int ph = gh - 100; if (ph > 520) ph = 520;
    int px = (gw - pw) / 2, py = (gh - ph) / 2;
    gfx_rect(px, py, pw, ph, BG);
    frame2(px, py, pw, ph, ACID);

    char title[128];
    snprintf(title, sizeof(title), "EXECUTAVEL DO EMULADOR - %s", s_pick_cname);
    ui_text(&gfx_font_ui, px + 20, py + 14, pw - 40, title, TEXT);
    gfx_rect(px + 20, py + 48, pw - 40, 1, EDGE);

    if (s_pick_open == 1) {
        gfx_text(&gfx_font_mono, px + 20, py + 62, "O PSX tem dois motores. Qual executavel quer escolher?", LABEL);
        for (int r = 0; r < 2; r++) {
            int ry = py + 96 + r * 70;
            int sel = (r == s_pick_target);
            if (sel) { gfx_rect(px + 20, ry, pw - 40, 58, ROW); gfx_rect(px + 20, ry, 4, 58, ACID); }
            gfx_text(&gfx_font_ui, px + 36, ry + 6, r ? "Ember (ember.elf)" : "POPStarter (POPSTARTER.ELF)", sel ? TEXT : LABEL);
            char cur[256];
            int keep = s_pick_target;
            s_pick_target = r;
            pick_current(cur, sizeof(cur));
            s_pick_target = keep;
            ui_text(&gfx_font_mono, px + 36, ry + 34, pw - 72, cur[0] ? cur : "nao encontrado",
                    cur[0] ? 0x4ADE80 : 0xFF9FB0);
        }
        ui_text(&gfx_font_mono, px + 20, py + ph - 56, pw - 40,
                "Na lista de jogos do PSX, o triangulo escolhe qual dos dois usar em cada jogo.", LABEL);
        gfx_text(&gfx_font_mono, px + 20, py + ph - 30, "[X] escolher arquivo   [O] fechar", ACID);
        return;
    }

    ui_text(&gfx_font_mono, px + 20, py + 58, pw - 40, s_pick_dir, ACID);
    int list_y = py + 86;
    int row_h = 28;
    int vis = (ph - 86 - 44) / row_h;
    if (vis < 1) vis = 1;
    int top = (s_pick_sel >= vis) ? s_pick_sel - vis + 1 : 0;

    if (s_pick_n == 0) {
        gfx_text(&gfx_font_mono, px + 20, list_y + 6, "Nenhuma pasta ou .elf aqui. [O] volta uma pasta.", 0xFF9FB0);
    }
    for (int i = 0; i < vis && top + i < s_pick_n; i++) {
        int idx = top + i;
        int ry = list_y + i * row_h;
        int sel = (idx == s_pick_sel);
        if (sel) { gfx_rect(px + 20, ry, pw - 40, row_h - 2, ROW); gfx_rect(px + 20, ry, 4, row_h - 2, ACID); }
        const char *tag = s_pick_isdir[idx] ? "[DIR]" : "[ELF]";
        gfx_text(&gfx_font_mono, px + 32, ry + 5, tag, s_pick_isdir[idx] ? 0xFBBF24 : 0x4ADE80);
        ui_text(&gfx_font_mono, px + 96, ry + 5, pw - 130, s_pick_name[idx], sel ? TEXT : LABEL);
    }
    if (s_pick_n > vis) {
        char pos[32];
        snprintf(pos, sizeof(pos), "%d/%d", s_pick_sel + 1, s_pick_n);
        int w = gfx_text_width(&gfx_font_mono, pos);
        gfx_text(&gfx_font_mono, px + pw - 20 - w, py + ph - 30, pos, LABEL);
    }
    gfx_text(&gfx_font_mono, px + 20, py + ph - 30, "[X] abrir pasta / usar .elf   [O] voltar   [SELECT] fechar", ACID);
}

void emulators_init(void)
{
    if (!emu_manager_refresh()) emu_manager_init();
    s_sel = 0;
    s_anim_sel = 0.0f;
    s_warn_modal = 0;
    static int s_stub_checked = 0;
    if (!s_stub_checked) {
        s_stub_ok = emu_check_boot_stub(); /* Checa Memory Card apenas uma vez */
        s_stub_checked = 1;
    }

    /* Restaura o último console selecionado no config.ini */
    const LauncherConfig *cfg = ini_get();
    if (cfg && cfg->last_emu_console[0] != '\0') {
        int cnt = emu_get_console_count();
        for (int i = 0; i < cnt; i++) {
            const EmuConsole *c = emu_get_console(i);
            if (c && strcasecmp(c->id, cfg->last_emu_console) == 0) {
                s_sel = i;
                s_anim_sel = (float)i;
                break;
            }
        }
    }

    log_info("Emulators: tela inicializada");
}

void emulators_update(float dt)
{
    s_time_sec += dt;
    int total = emu_get_console_count();

    if (s_warn_modal) {
        if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_CIRCLE)) {
            s_warn_modal = 0;
            sound_play(SFX_CONFIRM, 80);
        }
        return;
    }

    if (pick_update()) return;

    /* HD, MX4SIO ou rede ficaram prontos com esta tela aberta: le de novo e fica no mesmo console */
    {
        const EmuConsole *cur = emu_get_console(s_sel);
        char id[32];
        snprintf(id, sizeof(id), "%s", cur ? cur->id : "");
        if (emu_manager_refresh()) {
            total = emu_get_console_count();
            s_sel = 0;
            for (int i = 0; i < total; i++)
                if (strcasecmp(emu_get_console(i)->id, id) == 0) s_sel = i;
        }
    }

    /* SELECT: escolher o executavel do emulador do console selecionado */
    if (pad_pressed(PAD_SELECT) && !pad_held(PAD_L2 | PAD_R2) && total > 0) {
        const EmuConsole *c = emu_get_console(s_sel);
        if (c) {
            sound_play(SFX_PANEL, 80);
            pick_open(c);
            return;
        }
    }

    /* Voltar ao Hub principal com Círculo */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_EDGE, 75);
        app_goto(SCREEN_HOME);
        return;
    }

    /* Re-escanear com Triângulo */
    if (pad_pressed(PAD_TRIANGLE)) {
        sound_play(SFX_PANEL, 80);
        emu_manager_rescan();
        s_sel = 0;
        return;
    }

    /* Navegação vertical entre consoles */
    if (total > 0) {
        if (pad_pressed(PAD_UP)) {
            if (s_sel > 0) {
                s_sel--;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_sel < total - 1) {
                s_sel++;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }

        /* [X] Abrir console selecionado */
        if (pad_pressed(PAD_CROSS)) {
            const EmuConsole *c = emu_get_console(s_sel);
            if (c) {
                sound_play(SFX_CONFIRM, 85);
                games_enter_emulator(c->id);
                app_goto(SCREEN_GAMES);
            }
        }
    }

    s_anim_sel += ((float)s_sel - s_anim_sel) * 0.25f;
}

void emulators_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 110;
    int footer_y = compact ? (gh - 48) : 636;

    /* 1. FUNDO NULD: Limpeza completa do framebuffer com OLED profundo e perspective floor 3D */
    gfx_alpha(0x80);
    gfx_scissor(0, 0, gw - 1, gh - 1);
    gfx_rect(0, 0, gw, gh, BG);
    splash_floor(s_time_sec / 3.0f, TEXT, 0x12);

    /* 2. Header Superior Padrão NULD */
    splash_mark(compact ? (float)(margin + 16) : 92.0f,
                compact ? 42.0f : 73.0f,
                compact ? 16.0f : 24.0f);
    gfx_text(&gfx_font_title, compact ? (margin + 42) : 140, compact ? ui_title_y() : 34, "Central de Emuladores", TEXT);
    gfx_text(&gfx_font_mono, compact ? (margin + 42) : 140, compact ? 48 : 86, "RETRO GAMING & NATIVE CORES", LABEL);

    /* Tag de Status de Armazenamento / Consoles */
    int total = emu_get_console_count();
    char st_tag[48];
    snprintf(st_tag, sizeof(st_tag), "%d CONSOLES", total);
    int tag_w = gfx_text_width(&gfx_font_mono, st_tag) + 20;
    int tag_x = gw - margin - tag_w;
    int tag_y = compact ? 18 : 52;
    if (theme_is_curved()) {
        gfx_rrect(tag_x, tag_y, tag_w, 24, 12, ACID, ACID);
        gfx_rrect(tag_x + 1, tag_y + 1, tag_w - 2, 22, 11, PANEL, PANEL);
    } else {
        gfx_rect(tag_x, tag_y, tag_w, 24, PANEL);
        frame1(tag_x, tag_y, tag_w, 24, EDGE);
    }
    gfx_text(&gfx_font_mono, tag_x + 10, tag_y + 4, st_tag, ACID);

    /* Linha divisória de topo */
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* 2. Coluna Esquerda: Lista de Consoles Disponíveis */
    int has_right = (gw >= 880);
    const int lx = margin, ly = header_h + (compact ? 12 : 26);
    const int lw = !has_right ? (gw - margin * 2) : compact ? 360 : ((gw - margin * 2 - 24) / 2);
    const int item_h = compact ? 58 : 76;

    if (total == 0) {
        gfx_rect(lx, ly, lw, 120, PANEL);
        frame1(lx, ly, lw, 120, EDGE);
        ui_text_wrap(&gfx_font_ui, lx + 24, ly + 24, lw - 48, 22, 2, "Nenhum console encontrado em EMULADORES/", LABEL);
        ui_text_wrap(&gfx_font_mono, lx + 24, ly + 74, lw - 48, 18, 2, "Crie a pasta EMULADORES/SNES no pendrive USB.", DIM);
    } else {
        /* A lista rola quando ha mais consoles do que cabe acima do rodape */
        int vis = (footer_y - ly - 4) / (item_h + 12);
        int top = (s_sel >= vis) ? s_sel - vis + 1 : 0;
        if (total > vis) {
            int track = vis * (item_h + 12) - 12;
            gfx_rect(lx + lw + 9, ly, 2, track, EDGE);
            gfx_rect(lx + lw + 9, ly + track * top / total, 2, track * vis / total, ACID);
        }
        for (int i = top; i < total && i < top + vis; i++) {
            const EmuConsole *c = emu_get_console(i);
            if (!c) continue;

            int y = ly + (i - top) * (item_h + 12);
            int is_sel = (i == s_sel);

            if (theme_is_curved()) {
                if (is_sel) {
                    theme_halo(lx, y, lw, item_h, ACID, 12);
                    gfx_alpha(0x75);
                    gfx_rrect(lx, y, lw, item_h, 12, ROW, ROW);
                    gfx_alpha(0x80);
                    gfx_rrect(lx, y, lw, item_h, 12, ACID, ACID);
                    gfx_rrect(lx + 1, y + 1, lw - 2, item_h - 2, 11, ROW, ROW);
                } else {
                    gfx_alpha(0x55);
                    gfx_rrect(lx, y, lw, item_h, 12, PANEL, PANEL);
                    gfx_alpha(0x80);
                    gfx_rrect(lx, y, lw, item_h, 12, EDGE, EDGE);
                    gfx_rrect(lx + 1, y + 1, lw - 2, item_h - 2, 11, PANEL, PANEL);
                }
            } else {
                gfx_rect(lx, y, lw, item_h, is_sel ? ROW : PANEL);
                if (is_sel) {
                    frame2(lx, y, lw, item_h, ACID);
                    splash_hud(lx - 4, y - 4, lw + 8, item_h + 8, 16);
                } else {
                    frame1(lx, y, lw, item_h, EDGE);
                }
            }

            /* Ícone de troféu/console */
            gfx_icon(UI_TROPHY_18, lx + 20, y + (compact ? 20 : 26), is_sel ? ACID : LABEL);

            /* Nome do Console e ID */
            /* Em telas baixas o selo fica na linha do nome, e o resumo ocupa a linha de baixo inteira */
            const char *badge = c->is_available ? "DISPONIVEL" : "OFFLINE";
            int bw = gfx_text_width(&gfx_font_mono, badge) + 16;
            int bx = lx + lw - bw - 16;
            ui_text(&gfx_font_ui, lx + 54, y + (compact ? 8 : 16), bx - 10 - (lx + 54), c->name, is_sel ? TEXT : TEXT2);

            char sub[128];
            int roms = c->game_count;
            snprintf(sub, sizeof(sub), "%s  |  %d Jogos  |  %s",
                     c->id, roms, c->is_available ? "Pronto" : "Sem Motor ELF");
            ui_text(&gfx_font_mono, lx + 54, y + (compact ? 34 : 44), (compact ? lx + lw - 16 : bx - 10) - (lx + 54), sub,
                    is_sel ? ACID : LABEL);

            /* Indicador de Status à Direita */
            unsigned bcolor = c->is_available ? ACID : 0xFF6B6B;
            int by = y + (compact ? 7 : (item_h - 22) / 2);
            if (theme_is_curved()) {
                gfx_rrect(bx, by, bw, 22, 11, is_sel ? bcolor : EDGE, is_sel ? bcolor : EDGE);
                gfx_rrect(bx + 1, by + 1, bw - 2, 20, 10, PANEL, PANEL);
            } else {
                frame1(bx, by, bw, 22, is_sel ? bcolor : EDGE);
            }
            gfx_text(&gfx_font_mono, bx + 8, by + 4, badge, bcolor);
        }
    }

    /* 3. Coluna Direita: Painel Técnico Detalhado */
    if (has_right) {
    const int rx = lx + lw + (compact ? 20 : 24), ry = ly, rw = gw - margin - rx, rh = compact ? (footer_y - ry - 10) : 470;
    /* As posicoes foram feitas para uma altura de 470: em telas baixas encolhem na mesma proporcao */
    #define PY(v) (compact ? (v) * rh / 470 : (v))
    const int pad = compact ? 16 : 24, ix = rx + pad, iw = rw - pad * 2;
    if (theme_is_curved()) {
        gfx_alpha(0x60);
        gfx_rrect(rx, ry, rw, rh, 14, PANEL, PANEL);
        gfx_alpha(0x80);
        gfx_rrect(rx, ry, rw, rh, 14, EDGE, EDGE);
        gfx_rrect(rx + 1, ry + 1, rw - 2, rh - 2, 13, PANEL, PANEL);
    } else {
        gfx_rect(rx, ry, rw, rh, PANEL);
        frame1(rx, ry, rw, rh, EDGE);
    }

    const EmuConsole *cur = emu_get_console(s_sel);
    if (cur) {
        /* Cabeçalho do Card da Direita */
        if (theme_is_curved()) {
            gfx_rrect(rx + 1, ry + 1, rw - 2, 35, 13, 0x060B1A, 0x060B1A);
            gfx_rect(rx, ry + 35, rw, 1, EDGE);
        } else {
            gfx_rect(rx, ry, rw, 36, BG);
            gfx_rect(rx, ry + 35, rw, 1, EDGE);
        }
        gfx_icon(UI_CHIP_18, rx + 16, ry + 9, ACID);
        gfx_text(&gfx_font_mono, rx + 44, ry + 10, "DETALHES DO SISTEMA", ACID);

        /* Título do Console */
        int title_y = ry + PY(56);
        if (compact && title_y > ry + PY(96) - gfx_text_height(&gfx_font_title))
            title_y = ry + PY(96) - gfx_text_height(&gfx_font_title);
        ui_text(&gfx_font_title, ix, title_y, iw, cur->name, TEXT);

        char meta_str[128];
        snprintf(meta_str, sizeof(meta_str), "ID: %s   |   EXT: %s", cur->id, cur->exts);
        ui_text(&gfx_font_mono, ix, ry + PY(96), iw, meta_str, LABEL);

        gfx_rect(ix, ry + (compact ? PY(96) + 21 : 120), iw, 1, EDGE);

        int is_pops_c = (strcasecmp(cur->id, "POPS") == 0 || strcasecmp(cur->id, "PS1") == 0);
        /* Caixas (topo, altura) em 720p, com painel de 470, e na arrumacao compacta, com painel de 392 */
        static const short pops_box[2][10] = {{148,28, 204,64, 296,28, 350,48, 406,52}, {124,24, 170,54, 246,24, 292,42, 342,42}};
        static const short emu_box[2][8]   = {{160,30, 230,30, 302,64, 384,60}, {132,26, 188,26, 244,50, 316,52}};
        const short *b = is_pops_c ? pops_box[compact] : emu_box[compact];
        #define BY(i) (ry + (compact ? b[(i) * 2] * rh / 392 : b[(i) * 2]))
        #define BH(i) (compact ? b[(i) * 2 + 1] * rh / 392 : b[(i) * 2 + 1])
        /* texto da linha l, de n linhas, da caixa i: em 720p fica onde sempre esteve (d pontos abaixo do topo) */
        #define TY(i, l, n, d) (compact ? ui_mid(&gfx_font_mono, BY(i) + 2 + (BH(i) - 4) * (l) / (n), (BH(i) - 4) / (n)) : BY(i) + (d))
        const int up = compact ? 19 : is_pops_c ? 20 : 22; /* o titulo fica acima da caixa */
        if (is_pops_c) {
            PopsValidation pv;
            popstarter_validate(NULL, &pv);

            /* 1. Motor POPSTARTER.ELF */
            gfx_text(&gfx_font_mono, ix, BY(0) - up, "EXECUTAVEL / MOTOR DO EMULADOR:", LABEL);
            gfx_rect(ix, BY(0), iw, BH(0), BG);
            frame1(ix, BY(0), iw, BH(0), pv.popstarter_elf_ok ? ACID : 0xFF5252);
            const char *tag_mot = pv.popstarter_elf_ok ? "[OK]" : "[AUSENTE]";
            int mw_tag = gfx_text_width(&gfx_font_mono, tag_mot);
            ui_text(&gfx_font_mono, ix + 10, TY(0, 0, 1, 7), iw - 30 - mw_tag, pv.popstarter_elf_path, pv.popstarter_elf_ok ? TEXT : 0xFF9FB0);
            gfx_text(&gfx_font_mono, ix + iw - 10 - mw_tag, TY(0, 0, 1, 7), tag_mot, pv.popstarter_elf_ok ? 0x4ADE80 : 0xFF5252);

            /* 2. Arquivos de Suporte Complementares */
            gfx_text(&gfx_font_mono, ix, BY(1) - up, "ARQUIVOS DE SUPORTE NECESSARIOS (SYS-LOAD/pops/):", LABEL);
            gfx_rect(ix, BY(1), iw, BH(1), BG);
            frame1(ix, BY(1), iw, BH(1), (pv.pops_elf_ok && pv.ioprp_ok && pv.pops_iox_ok) ? ACID : EDGE);
            const struct { const char *name; int ok; const char *missing; unsigned col; } files[3] = {
                {"POPS.ELF (Emulador):",    pv.pops_elf_ok, "AUSENTE", 0xFF5252},
                {"IOPRP252.IMG (BIOS):",    pv.ioprp_ok,    "AUSENTE", 0xFF5252},
                {"POPS_IOX.PAK (Drivers):", pv.pops_iox_ok, pv.has_wrong_pak ? "RENOMEIE POPS.PAK!" : "AUSENTE",
                                                            pv.has_wrong_pak ? 0xFF9F43 : 0xFF5252}};
            for (int i = 0; i < 3; i++) {
                gfx_text(&gfx_font_mono, ix + 10, TY(1, i, 3, 7 + 17 * i), files[i].name, LABEL);
                gfx_text(&gfx_font_mono, ix + 216, TY(1, i, 3, 7 + 17 * i), files[i].ok ? "OK" : files[i].missing,
                         files[i].ok ? 0x4ADE80 : files[i].col);
            }

            /* 3. Diretório de ROMs / Jogos VCD */
            gfx_text(&gfx_font_mono, ix, BY(2) - up, "DIRETORIO DE JOGOS (VCD):", LABEL);
            gfx_rect(ix, BY(2), iw, BH(2), BG);
            frame1(ix, BY(2), iw, BH(2), EDGE);
            const char *roms_disp = cur->roms_dir[0] ? cur->roms_dir : (cur->dir_path[0] ? cur->dir_path : "mass:/EMULADORES/POPS");
            ui_text(&gfx_font_mono, ix + 10, TY(2, 0, 1, 7), iw - 20, roms_disp, TEXT);

            /* 4. Retorno ao Hub */
            gfx_text(&gfx_font_mono, ix, BY(3) - (compact ? up : 18), "ATALHO DE RETORNO AO HUB:", LABEL);
            gfx_rect(ix, BY(3), iw, BH(3), BG);
            frame1(ix, BY(3), iw, BH(3), EDGE);
            gfx_text(&gfx_font_mono, ix + 10, TY(3, 0, 2, 7), "L2 + R2 + START + SELECT", ACID);
            if (s_stub_ok) {
                ui_text(&gfx_font_mono, ix + 10, TY(3, 1, 2, 27), iw - 20, compact ? "BOOT.ELF detectado em mc0:/BOOT (Retorno Seguro)" :
                        "Status do Stub: mc0:/BOOT/BOOT.ELF detectado (Retorno Seguro)", 0x3DD6A5);
            } else {
                ui_text(&gfx_font_mono, ix + 10, TY(3, 1, 2, 27), iw - 20, "Status: mc0:/BOOT/BOOT.ELF sera criado no primeiro boot", 0xFF9F43);
            }

            /* 5. Instruções */
            gfx_rect(ix, BY(4), iw, BH(4), ROW);
            frame1(ix, BY(4), iw, BH(4), EDGE);
            gfx_text(&gfx_font_mono, ix + 12, TY(4, 0, 2, 8), "Pressione [X] para entrar e listar todos os jogos.", TEXT);
            {
                char ember_path[256], ember_line[300];
                int ember_ok = (ember_find_elf(ember_path, sizeof(ember_path)) == 0);
                snprintf(ember_line, sizeof(ember_line), "Ember: %s", ember_ok ? ember_path : "nao encontrado ([SELECT] escolhe)");
                ui_text(&gfx_font_mono, ix + 12, TY(4, 1, 2, 28), iw - 24, ember_line, ember_ok ? 0x4ADE80 : 0xFF9F43);
            }
        } else {
            /* Motor ELF para outros consoles */
            gfx_text(&gfx_font_mono, ix, BY(0) - up, "EXECUTAVEL / MOTOR DO EMULADOR:", LABEL);
            gfx_rect(ix, BY(0), iw, BH(0), BG);
            frame1(ix, BY(0), iw, BH(0), cur->motor_elf[0] ? ACID : EDGE);
            const char *elf_display = cur->motor_elf[0] ? cur->motor_elf : "Nenhum ELF encontrado. [SELECT] escolhe o executavel";
            ui_text(&gfx_font_mono, ix + 10, TY(0, 0, 1, 8), iw - 20, elf_display, cur->motor_elf[0] ? TEXT : 0xFF9FB0);

            /* Diretório de ROMs */
            gfx_text(&gfx_font_mono, ix, BY(1) - up, "DIRETORIO DE ROMS:", LABEL);
            gfx_rect(ix, BY(1), iw, BH(1), BG);
            frame1(ix, BY(1), iw, BH(1), EDGE);
            const char *roms_disp = cur->roms_dir[0] ? cur->roms_dir : (cur->dir_path[0] ? cur->dir_path : "mass0:/EMULADORES/SNES/ROMS");
            ui_text(&gfx_font_mono, ix + 10, TY(1, 0, 1, 8), iw - 20, roms_disp, TEXT);

            /* Informações de Retorno ao Hub */
            gfx_text(&gfx_font_mono, ix, BY(2) - up, "ATALHO DE RETORNO AO HUB:", LABEL);
            gfx_rect(ix, BY(2), iw, BH(2), BG);
            frame1(ix, BY(2), iw, BH(2), EDGE);
            gfx_text(&gfx_font_mono, ix + 10, TY(2, 0, 2, 10), "L2 + R2 + START + SELECT", ACID);
            if (s_stub_ok) {
                ui_text(&gfx_font_mono, ix + 10, TY(2, 1, 2, 34), iw - 20, compact ? "BOOT.ELF detectado em mc0:/BOOT (Retorno Seguro)" :
                        "Status do Stub: mc0:/BOOT/BOOT.ELF detectado (Retorno Seguro)", 0x3DD6A5);
            } else {
                ui_text(&gfx_font_mono, ix + 10, TY(2, 1, 2, 34), iw - 20, "Aviso: mc0:/BOOT/BOOT.ELF nao existe (Cai no Browser PS2)", 0xFF9F43);
            }

            /* Instruções de Uso */
            gfx_rect(ix, BY(3), iw, BH(3), ROW);
            frame1(ix, BY(3), iw, BH(3), EDGE);
            gfx_text(&gfx_font_mono, ix + 12, TY(3, 0, 2, 12), "Pressione [X] para entrar e listar todos os jogos.", TEXT);
            ui_text(&gfx_font_mono, ix + 12, TY(3, 1, 2, 34), iw - 24, compact ? "O emulador abre a ROM direto, sem outras telas." :
                    "O emulador abrira a ROM diretamente sem telas intermediarias.", LABEL);
        }
        #undef BY
        #undef BH
        #undef TY
    }
    #undef PY
    } /* if (has_right) */

    /* 4. Rodapé de Navegação */
    if (theme_has_footer_bar()) {
        gfx_alpha(0x60);
        gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_rect(0, footer_y, gw, 1, EDGE);
    } else {
        gfx_rect(margin, footer_y + 2, gw - margin * 2, 1, EDGE);
    }
    int hx = gw - margin;
    hx = hint(hx, UI_CIRCLE_14, NULL, i18n("hint.back"));
    hx = hint(hx, UI_CROSS_14,  NULL, "Abrir Console");
    hx = hint(hx, UI_TRIANGLE_14, NULL, "Re-escanear");
    hx = hint(hx, -1, "SELECT", "Executavel");

    gfx_scissor(0, 0, gw - 1, gh - 1);
    pick_draw(gw, gh);
}
