#include "ui/screens.h"
#include "app.h"
#include "fs/filer.h"
#include "games/neutrino.h"
#include "gfx/gs.h"
#include "gfx/shapes.h"
#include "gfx/text.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "util/i18n.h"
#include "util/log.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <dirent.h>

#define MAX_APPS 32

typedef struct {
    char name[48];
    char category[24];
    char path[128];
    char version[16];
    u32 size_kb;
    int is_special_filer;
} AppItem;

static AppItem s_apps[MAX_APPS];
static int s_app_count = 0;
static int s_selected_app = 0;

static void add_app(const char *name, const char *cat, const char *path, const char *ver, u32 size_kb, int is_filer)
{
    if (s_app_count >= MAX_APPS)
        return;

    AppItem *app = &s_apps[s_app_count++];
    strncpy(app->name, name, sizeof(app->name) - 1);
    strncpy(app->category, cat, sizeof(app->category) - 1);
    strncpy(app->path, path, sizeof(app->path) - 1);
    strncpy(app->version, ver, sizeof(app->version) - 1);
    app->size_kb = size_kb;
    app->is_special_filer = is_filer;
}

static void scan_apps_folder(const char *dir_path)
{
    DIR *d = opendir(dir_path);
    if (!d)
        return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && s_app_count < MAX_APPS) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        const char *dot = strrchr(ent->d_name, '.');
        if (dot && strcasecmp(dot, ".elf") == 0) {
            char name[48];
            snprintf(name, sizeof(name), "%.47s", ent->d_name);
            char *dpos = strrchr(name, '.');
            if (dpos) *dpos = '\0';

            char full_path[256];
            snprintf(full_path, sizeof(full_path), "%.120s/%.120s", dir_path, ent->d_name);
            add_app(name, "Aplicativo", full_path, "1.0", 1200, 0);
        }
    }
    closedir(d);
}

void apps_init(void)
{
    s_app_count = 0;
    s_selected_app = 0;

    /* 1. Item em destaque: Gerenciador de Arquivos wLaunchELF Modern */
    add_app("wLaunchELF Modern (Dual-Pane)", "Sistema / Arquivos", "internal:filemanager", "v4.43x", 940, 1);

    /* 2. Títulos populares embutidos/detectados */
    char opl_p[256];
    if (opl_find_elf(opl_p, sizeof(opl_p)) == 0) {
        add_app("Open PS2 Loader (OPL)", "Jogos / Loader", opl_p, "v1.2.0", 1850, 0);
    } else {
        add_app("Open PS2 Loader (OPL)", "Jogos / Loader", "mass:/SYS-LOAD/opl/OPNPS2LD.ELF", "v1.2.0", 1850, 0);
    }
    add_app("RetroArch PS2", "Emuladores", "mass:/APPS/RetroArch_PS2.elf", "v1.17", 4300, 0);
    add_app("Simple Media System (SMS)", "Multimidia", "mass:/APPS/SMS.ELF", "v2.9", 820, 0);
    add_app("FreeMcBoot Configurator", "Sistema", "mc0:/SYS-CONF/FMCB_CFG.ELF", "v1.966", 350, 0);
    add_app("GSM Selector", "Video", "mass:/APPS/GSM.ELF", "v0.38", 210, 0);

    /* Varre pastas reais APPS/ em USB e Memory Card */
    scan_apps_folder("mass:/APPS");
    scan_apps_folder("mass0:/APPS");
    scan_apps_folder("mc0:/APPS");
    scan_apps_folder("host:APPS");
}

void apps_update(float dt)
{
    (void)dt;
    if (s_app_count == 0)
        return;

    if (pad_pressed(PAD_DOWN) && s_selected_app < s_app_count - 1)
        s_selected_app++;
    if (pad_pressed(PAD_UP) && s_selected_app > 0)
        s_selected_app--;

    /* [X] Executar aplicativo selecionado */
    if (pad_pressed(PAD_CROSS)) {
        AppItem *app = &s_apps[s_selected_app];
        if (app->is_special_filer) {
            app_goto(SCREEN_FILEMANAGER);
        } else {
            log_info("Iniciando app: %s (%s)", app->name, app->path);
            filer_launch_elf(app->path);
        }
    }
}

void apps_draw(void)
{
    float sx = gfx_safe_x();
    float sy = gfx_safe_y();
    float w = (float)gfx_width();
    float h = (float)gfx_height();
    int i;

    /* Topo: Botão Voltar (O) e Título */
    gfx_round_rect_bordered(sx, sy + 4.0f, 44.0f, 22.0f, 6.0f, 1.0f, 2, THEME_TILE, THEME_TILE_BORDER);
    gfx_text(sx + 22.0f, sy + 6.0f, 0.36f, THEME_TEXT_PRIM, GFX_ALIGN_CENTER, "O");
    gfx_text(sx + 56.0f, sy + 4.0f, 0.52f, THEME_TEXT_PRIM, GFX_ALIGN_LEFT, i18n("apps.title"));

    char count_buf[24];
    snprintf(count_buf, sizeof(count_buf), "%d instalados", s_app_count);
    gfx_text(w - sx, sy + 8.0f, 0.34f, THEME_TEXT_SEC, GFX_ALIGN_RIGHT, count_buf);

    /* Área da Lista de Aplicativos */
    float list_x = sx;
    float list_y = sy + 38.0f;
    float list_w = w - sx * 2.0f - 180.0f;
    float card_h = 38.0f;
    float gap_y = 6.0f;

    for (i = 0; i < s_app_count && i < 6; i++) {
        float cy = list_y + i * (card_h + gap_y);
        int is_sel = (i == s_selected_app);
        AppItem *app = &s_apps[i];

        u64 bg = is_sel ? GS_SETREG_RGBAQ(0x15, 0x24, 0x3E, 0x00, 0x00) : THEME_PANEL;
        u64 border = is_sel ? app_accent() : THEME_PANEL_BORDER;

        gfx_round_rect_bordered(list_x, cy, list_w, card_h, 6.0f, is_sel ? 1.5f : 1.0f, 2, bg, border);

        /* Ícone da caixa */
        if (app->is_special_filer) {
            gfx_fill_round_rect(list_x + 8.0f, cy + 6.0f, 26.0f, 26.0f, 4.0f, 3, GS_SETREG_RGBAQ(0x00, 0xE6, 0x76, 0x00, 0x00));
            gfx_text(list_x + 21.0f, cy + 10.0f, 0.32f, GS_SETREG_RGBAQ(0x06, 0x10, 0x1F, 0x80, 0x00), GFX_ALIGN_CENTER, "WLE");
        } else {
            gfx_fill_round_rect(list_x + 8.0f, cy + 6.0f, 26.0f, 26.0f, 4.0f, 3, GS_SETREG_RGBAQ(0x29, 0xB6, 0xF6, 0x00, 0x00));
            gfx_text(list_x + 21.0f, cy + 10.0f, 0.32f, THEME_TEXT_WHITE, GFX_ALIGN_CENTER, "APP");
        }

        /* Nome e Categoria */
        gfx_text(list_x + 42.0f, cy + 6.0f, 0.38f, is_sel ? THEME_TEXT_WHITE : THEME_TEXT_PRIM, GFX_ALIGN_LEFT, app->name);
        gfx_text(list_x + 42.0f, cy + 22.0f, 0.30f, THEME_TEXT_SEC, GFX_ALIGN_LEFT, app->category);

        /* Versão à direita */
        gfx_text(list_x + list_w - 14.0f, cy + 12.0f, 0.32f, THEME_TEXT_SEC, GFX_ALIGN_RIGHT, app->version);
    }

    /* Painel lateral direito com detalhes do app selecionado */
    float px = w - sx - 168.0f;
    float py = list_y;
    float pw = 168.0f;
    float ph = h - py - sy - 28.0f;

    gfx_round_rect_bordered(px, py, pw, ph, 8.0f, 1.0f, 2, THEME_PANEL, THEME_PANEL_BORDER);

    if (s_selected_app < s_app_count) {
        AppItem *app = &s_apps[s_selected_app];

        /* Caixa de ícone grande */
        gfx_fill_round_rect(px + pw * 0.5f - 24.0f, py + 16.0f, 48.0f, 48.0f, 8.0f, 3,
                            app->is_special_filer ? GS_SETREG_RGBAQ(0x00, 0xE6, 0x76, 0x00, 0x00) : app_accent());
        gfx_text(px + pw * 0.5f, py + 28.0f, 0.48f,
                 app->is_special_filer ? GS_SETREG_RGBAQ(0x06, 0x10, 0x1F, 0x80, 0x00) : THEME_TEXT_WHITE,
                 GFX_ALIGN_CENTER, app->is_special_filer ? "WLE" : "ELF");

        gfx_text(px + pw * 0.5f, py + 74.0f, 0.36f, THEME_TEXT_PRIM, GFX_ALIGN_CENTER, app->name);
        gfx_text(px + pw * 0.5f, py + 92.0f, 0.30f, THEME_TEXT_SEC, GFX_ALIGN_CENTER, app->category);

        float dy = py + 120.0f;
        gfx_text(px + 12.0f, dy, 0.30f, THEME_TEXT_SEC, GFX_ALIGN_LEFT, "Versao:");
        gfx_text(px + pw - 12.0f, dy, 0.30f, THEME_TEXT_PRIM, GFX_ALIGN_RIGHT, app->version);

        dy += 18.0f;
        char sz_buf[24];
        snprintf(sz_buf, sizeof(sz_buf), "%u KB", (unsigned int)app->size_kb);
        gfx_text(px + 12.0f, dy, 0.30f, THEME_TEXT_SEC, GFX_ALIGN_LEFT, "Tamanho:");
        gfx_text(px + pw - 12.0f, dy, 0.30f, THEME_TEXT_PRIM, GFX_ALIGN_RIGHT, sz_buf);

        /* Botão Iniciar */
        float btn_w = pw - 24.0f;
        float btn_h = 28.0f;
        float btn_y = py + ph - btn_h - 14.0f;
        gfx_fill_round_rect(px + 12.0f, btn_y, btn_w, btn_h, 6.0f, 3, app_accent());
        gfx_text(px + pw * 0.5f, btn_y + 6.0f, 0.40f, THEME_TEXT_ON_ACC, GFX_ALIGN_CENTER,
                 app->is_special_filer ? "X  ABRIR" : "X  INICIAR");
    }

    /* Rodapé com dicas */
    gfx_text(w * 0.5f, h - sy - 14.0f, 0.34f, THEME_TEXT_SEC, GFX_ALIGN_CENTER,
             "X Iniciar    O Voltar    Cima/Baixo Navegar");
}
