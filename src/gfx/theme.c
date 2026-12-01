/*
 * theme.c — Sistema Completo de Temas do PS2 HUB (Compatível NULD v1.3)
 *
 * Suporta 12 temas nativos pré-definidos e até 20 temas customizados da
 * comunidade carregados dinamicamente da pasta THEMES/ em qualquer mídia.
 */

#include "gfx/theme.h"
#include "gfx/gfx.h"
#include "gfx/cover.h"
#include "gfx/sly_hub_icons_data.h"
#include "util/ini.h"
#include "util/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <dirent.h>
#include <kernel.h>
#include <math.h>

ThemePalette g_theme_pal;

static ThemeDef s_themes[THEME_MAX_TOTAL];
static int      s_theme_count = 0;
static int      s_cur_theme_idx = 1; /* Default: NULD */

static unsigned short *s_theme_bg_img = NULL;
static unsigned short *s_aurora_pic = NULL;
static int             s_theme_bg_loaded_idx = -1;
static int             s_theme_has_bg_img = 0;

static float s_acc_curr[3] = { 200.0f, 255.0f, 46.0f };
static float s_acc_goal[3] = { 200.0f, 255.0f, 46.0f };
static unsigned s_last_cov_id = 0;

/* ─── 12 Temas Nativos (Oficiais NULD v1.3) ─── */
static const ThemeDef s_builtin_themes[12] = {
    {
        "torres", "Torres", "torres", "",
        { 0x01030F, 0x050C2E, 0x16296B, 0x4962A5, 0x3A4A80, 0xE8EEFF, 0xC3D0F5, 0xA6B8EA, 0x8FD8FF, 0x13235A, 0x031236 },
        0, 0, 0, 1, 0
    },
    {
        "nuld", "NULD", "nuld", "",
        { 0x06070A, 0x0C0E12, 0x161A21, 0x2A303A, 0x4A515C, 0xE6E8EC, 0xA9B0BA, 0x8A919C, 0xC8FF2E, 0x1A1D23, 0x06070A },
        0, 0, 0, 1, 0
    },
    {
        "cristal", "Cristal", "cristal", "",
        { 0x0B0A14, 0x15122A, 0x2E2A48, 0x6A6880, 0x4A4860, 0xFFFFFF, 0xEFECF6, 0xDAD5E8, 0xFFB454, 0x26233A, 0x15101F },
        0, 1, 0, 1, 0
    },
    {
        "aurora", "Aurora", "aurora", "",
        { 0x03050F, 0x080C1A, 0x18233F, 0x3A4058, 0x39405C, 0xEEF2FF, 0xCBD2EC, 0xAEB7D6, 0x7CF5D6, 0x121A30, 0x070A14 },
        0, 0, 0, 1, 0
    },
    {
        "liquid", "Liquid", "liquid", "",
        { 0x050E24, 0x1A1440, 0x3A3470, 0x9A94C0, 0x6A6590, 0xFFFFFF, 0xF0EDFA, 0xD6D6F0, 0x7FF0E0, 0x3A3560, 0x0B1F45 },
        0, 0, 0, 1, 0
    },
    {
        "onda", "Onda", "onda", "",
        { 0x101622, 0x0A0E18, 0x2A3244, 0x8A90A0, 0x5A6070, 0xFFFFFF, 0xEEF1F8, 0xD5DBEA, 0xFFFFFF, 0x303848, 0x101622 },
        0, 0, 0, 1, 0
    },
    {
        "orbit", "Orbit", "orbit", "",
        { 0x04060E, 0x0D1736, 0x1B3050, 0x3C6A8C, 0x3A4670, 0xEEF3FF, 0xC4CFEA, 0xA9B6D3, 0x7FE7FF, 0x16224A, 0x04060E },
        0, 0, 0, 1, 0
    },
    {
        "techstep", "Techstep", "techstep", "",
        { 0x0A0A0A, 0x0A0A0A, 0x242420, 0xF4F4F0, 0x6A6A62, 0xF4F4F0, 0xF4F4F0, 0xB8B8B0, 0xFFD60A, 0x2A2A26, 0x0A0A0A },
        0, 0, 0, 1, 0
    },
    {
        "wireframe", "Wireframe", "wireframe", "",
        { 0x00030A, 0x00080E, 0x0A2A34, 0x1C7384, 0x2A5560, 0xE8FBFF, 0xB6E6F0, 0x8CC7D4, 0x39E6FF, 0x0A2630, 0x00090C },
        0, 0, 0, 1, 0
    },
    {
        "neuro", "Neuro", "neuro", "",
        { 0x0B0A0A, 0x131211, 0x1D1A18, 0x34302C, 0x4A4540, 0xF2EFEA, 0xC2BCB3, 0x9A948B, 0xFF6224, 0x24201D, 0x0A0A0A },
        0, 0, 0, 1, 0
    },
    {
        "fosforo", "Fosforo", "fosforo", "",
        { 0x010703, 0x021408, 0x0E3A1C, 0x2A8046, 0x1E5A30, 0x6BFF96, 0x4FE07C, 0x3DB965, 0x6BFF96, 0x0A2A14, 0x021006 },
        0, 0, 0, 1, 0
    },
    {
        "papel", "Papel", "papel", "",
        { 0xF1EEE7, 0xFBFAF6, 0xFFFFFF, 0xCFC9BD, 0xB0AA9E, 0x1B1A17, 0x45423B, 0x666158, 0xB4442C, 0xE4DFD4, 0xF4F1EA },
        0, 0, 0, 1, 0
    }
};

/* Caminhos de busca da pasta THEMES/ e THEME/ */
static const char *s_search_roots[] = {
    "mass:/THEMES",
    "mass0:/THEMES",
    "mass1:/THEMES",
    "mass:/THEME",
    "mass0:/THEME",
    "mass1:/THEME",
    "mass:/nuld/themes",
    "mass0:/nuld/themes",
    "host:THEMES",
    "host:THEME",
    "mc0:/THEMES",
    "mc1:/THEMES",
    "mc0:/THEME",
    "mc1:/THEME",
    "hdd0:+HUB/THEMES",
    "hdd0:+HUB/THEME",
    NULL
};

static unsigned parse_hex_color(const char *s, unsigned def_col)
{
    if (!s || !s[0]) return def_col;
    while (*s == ' ' || *s == '#' || *s == '\t') s++;
    char *end = NULL;
    unsigned v = (unsigned)strtoul(s, &end, 16);
    if (end && (end - s) == 6) return v;
    return def_col;
}

typedef struct {
    const unsigned char *rgb;
    int w, h;
} RgbSource;

static void theme_bg_dither_cb(int x, int y, float *c, void *u)
{
    const RgbSource *s = (const RgbSource *)u;
    int src_x = x * s->w / GFX_W;
    int src_y = y * s->h / GFX_H;
    if (src_x >= s->w) src_x = s->w - 1;
    if (src_y >= s->h) src_y = s->h - 1;
    const unsigned char *p = s->rgb + (src_y * s->w + src_x) * 3;
    c[0] = (float)p[0];
    c[1] = (float)p[1];
    c[2] = (float)p[2];
}

static void theme_unload_bg_image(void)
{
    s_theme_has_bg_img = 0;
    s_theme_bg_loaded_idx = -1;
    if (s_theme_bg_img) {
        free(s_theme_bg_img);
        s_theme_bg_img = NULL;
    }
}

static void theme_load_bg_image(int idx)
{
    if (idx < 0 || idx >= s_theme_count) return;
    if (s_theme_bg_loaded_idx == idx && s_theme_has_bg_img) return;

    ThemeDef *th = &s_themes[idx];
    if (!th->has_image || !th->image_path[0]) {
        theme_unload_bg_image();
        return;
    }

    FILE *f = fopen(th->image_path, "rb");
    if (!f) {
        log_warn("Tema: impossivel abrir imagem de fundo '%s'", th->image_path);
        theme_unload_bg_image();
        return;
    }

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    rewind(f);

    if (sz <= 0 || sz > (4 * 1024 * 1024)) {
        log_warn("Tema: arquivo de imagem invalido ou muito grande (%ld bytes)", sz);
        fclose(f);
        theme_unload_bg_image();
        return;
    }

    unsigned char *raw = (unsigned char *)malloc(sz);
    if (!raw) {
        fclose(f);
        theme_unload_bg_image();
        return;
    }

    if (fread(raw, 1, sz, f) != (size_t)sz) {
        free(raw);
        fclose(f);
        theme_unload_bg_image();
        return;
    }
    fclose(f);

    int img_w = 0, img_h = 0;
    unsigned char *rgb = cover_rgb(raw, (int)sz, &img_w, &img_h);
    free(raw);

    if (!rgb) {
        log_warn("Tema: decodificacao de '%s' falhou", th->image_path);
        theme_unload_bg_image();
        return;
    }

    if (!s_theme_bg_img) {
        s_theme_bg_img = (unsigned short *)memalign(64, GFX_W * GFX_H * 2);
    }

    if (!s_theme_bg_img) {
        log_error("Tema: falha ao alocar buffer GS para imagem de fundo");
        free(rgb);
        theme_unload_bg_image();
        return;
    }

    unsigned short *lin = (unsigned short *)malloc(GFX_W * GFX_H * 2);
    if (!lin) {
        free(rgb);
        theme_unload_bg_image();
        return;
    }

    RgbSource src = { rgb, img_w, img_h };
    gfx_fs_dither(lin, GFX_W, GFX_H, theme_bg_dither_cb, &src);
    gfx_tiles_from(s_theme_bg_img, lin, GFX_W, GFX_H);
    SyncDCache(s_theme_bg_img, s_theme_bg_img + (GFX_W * GFX_H));

    free(lin);
    free(rgb);

    s_theme_bg_loaded_idx = idx;
    s_theme_has_bg_img = 1;
    log_info("Tema: fundo '%s' carregado com sucesso (1280x720 dithered)", th->image_path);
}

static void parse_custom_theme_ini(const char *ini_path, const char *folder_name, const char *img_path, int target_idx)
{
    if (target_idx < 0 && s_theme_count >= THEME_MAX_TOTAL) return;

    FILE *f = fopen(ini_path, "r");
    if (!f) return;

    /* Base default: NULD ou o tema built-in sendo customizado */
    char name[THEME_MAX_NAME] = {0};
    char base[THEME_MAX_KEY] = "nuld";
    snprintf(name, sizeof(name), "%s", folder_name);

    ThemePalette pal = (target_idx >= 0 && target_idx < 12) ? s_themes[target_idx].pal : s_builtin_themes[1].pal;
    int is_cover_accent = (target_idx >= 0 && target_idx < 12) ? s_themes[target_idx].accent_is_cover : 0;
    int hub_cards_val = -1; /* -1 = não especificado no INI */
    int hub_icon_size_val = 0; /* 0 = tamanho padrão */
    if (target_idx >= 0 && target_idx < 12) {
        snprintf(base, sizeof(base), "%s", s_themes[target_idx].base);
    }

    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == ';' || *p == '#' || *p == '[' || *p == '\0' || *p == '\r' || *p == '\n') continue;

        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = p;
        char *val = eq + 1;

        /* Trim key */
        int klen = strlen(key);
        while (klen > 0 && (key[klen - 1] == ' ' || key[klen - 1] == '\t')) key[--klen] = '\0';

        /* Trim val */
        while (*val == ' ' || *val == '\t') val++;
        char *comment = strchr(val, ';');
        if (comment) *comment = '\0';
        comment = strchr(val, '#');
        if (comment) *comment = '\0';
        int vlen = strlen(val);
        while (vlen > 0 && (val[vlen - 1] == ' ' || val[vlen - 1] == '\t' || val[vlen - 1] == '\r' || val[vlen - 1] == '\n'))
            val[--vlen] = '\0';

        if (strcasecmp(key, "nombre") == 0 || strcasecmp(key, "name") == 0) {
            snprintf(name, sizeof(name), "%.31s", val);
        } else if (strcasecmp(key, "base") == 0) {
            snprintf(base, sizeof(base), "%.31s", val);
            for (int i = 0; i < 12; i++) {
                if (strcasecmp(s_builtin_themes[i].key, base) == 0) {
                    pal = s_builtin_themes[i].pal;
                    break;
                }
            }
        } else if (strcasecmp(key, "fondo") == 0 || strcasecmp(key, "bg") == 0) {
            pal.bg = parse_hex_color(val, pal.bg);
        } else if (strcasecmp(key, "panel") == 0) {
            pal.panel = parse_hex_color(val, pal.panel);
        } else if (strcasecmp(key, "fila") == 0 || strcasecmp(key, "row") == 0) {
            pal.row = parse_hex_color(val, pal.row);
        } else if (strcasecmp(key, "borde") == 0 || strcasecmp(key, "edge") == 0) {
            pal.edge = parse_hex_color(val, pal.edge);
        } else if (strcasecmp(key, "tenue") == 0 || strcasecmp(key, "dim") == 0) {
            pal.dim = parse_hex_color(val, pal.dim);
        } else if (strcasecmp(key, "texto") == 0 || strcasecmp(key, "text") == 0) {
            pal.text = parse_hex_color(val, pal.text);
        } else if (strcasecmp(key, "texto2") == 0 || strcasecmp(key, "text2") == 0) {
            pal.text2 = parse_hex_color(val, pal.text2);
        } else if (strcasecmp(key, "etiqueta") == 0 || strcasecmp(key, "label") == 0) {
            pal.label = parse_hex_color(val, pal.label);
        } else if (strcasecmp(key, "acento") == 0 || strcasecmp(key, "accent") == 0) {
            if (strcasecmp(val, "portada") == 0 || strcasecmp(val, "cover") == 0) {
                is_cover_accent = 1;
            } else {
                pal.accent = parse_hex_color(val, pal.accent);
                is_cover_accent = 0;
            }
        } else if (strcasecmp(key, "acero") == 0 || strcasecmp(key, "steel") == 0) {
            pal.steel = parse_hex_color(val, pal.steel);
        } else if (strcasecmp(key, "inverso") == 0 || strcasecmp(key, "inv") == 0) {
            pal.inv = parse_hex_color(val, pal.inv);
        } else if (strcasecmp(key, "hub_cards") == 0 || strcasecmp(key, "cards") == 0 ||
                   strcasecmp(key, "card_box") == 0 || strcasecmp(key, "hub_box") == 0 ||
                   strcasecmp(key, "show_card") == 0 || strcasecmp(key, "cartoes") == 0) {
            if (strcasecmp(val, "0") == 0 || strcasecmp(val, "false") == 0 ||
                strcasecmp(val, "no") == 0 || strcasecmp(val, "off") == 0 ||
                strcasecmp(val, "desligado") == 0) {
                hub_cards_val = 0;
            } else {
                hub_cards_val = 1;
            }
        } else if (strcasecmp(key, "hub_icons_only") == 0 || strcasecmp(key, "icon_only") == 0 ||
                   strcasecmp(key, "icons_only") == 0 || strcasecmp(key, "solo_iconos") == 0) {
            if (strcasecmp(val, "1") == 0 || strcasecmp(val, "true") == 0 ||
                strcasecmp(val, "yes") == 0 || strcasecmp(val, "on") == 0) {
                hub_cards_val = 0;
            } else {
                hub_cards_val = 1;
            }
        } else if (strcasecmp(key, "hub_icon_size") == 0 || strcasecmp(key, "icon_size") == 0 ||
                   strcasecmp(key, "tamanho_icone") == 0 || strcasecmp(key, "icon_sz") == 0) {
            hub_icon_size_val = atoi(val);
            if (hub_icon_size_val < 32) hub_icon_size_val = 32;
            if (hub_icon_size_val > 140) hub_icon_size_val = 140;
        }
    }
    fclose(f);

    /* Adiciona ou atualiza tema */
    ThemeDef *th = (target_idx >= 0 && target_idx < 12) ? &s_themes[target_idx] : &s_themes[s_theme_count];
    snprintf(th->key, sizeof(th->key), "%.31s", folder_name);
    snprintf(th->name, sizeof(th->name), "%.31s", name[0] ? name : folder_name);
    snprintf(th->base, sizeof(th->base), "%.31s", base);
    th->pal = pal;
    th->is_custom = (target_idx >= 0 && target_idx < 12) ? 0 : 1;
    th->accent_is_cover = is_cover_accent;
    th->hub_icon_size = hub_icon_size_val;

    if (hub_cards_val >= 0) {
        th->hub_cards = hub_cards_val;
    } else {
        if (strcasecmp(folder_name, "slycooper") == 0 || strcasecmp(folder_name, "sly_cooper") == 0 ||
            strcasecmp(folder_name, "slycopper") == 0) {
            th->hub_cards = 0;
        } else {
            th->hub_cards = (target_idx >= 0 && target_idx < 12) ? s_themes[target_idx].hub_cards : 1;
        }
    }

    if (img_path && img_path[0]) {
        snprintf(th->image_path, sizeof(th->image_path), "%s", img_path);
        th->has_image = 1;
    } else {
        th->image_path[0] = '\0';
        th->has_image = 0;
    }

    if (target_idx < 0) {
        s_theme_count++;
    }
    log_info("Tema: %s '%s' (%s, base: %s, img: %d) carregado com sucesso",
             (target_idx >= 0) ? "customizacao de" : "customizado",
             th->name, th->key, th->base, th->has_image);
}

void theme_scan(void)
{
    /* Restaura e mantém os 12 temas nativos limpos antes de re-escanear */
    for (int i = 0; i < 12; i++) {
        s_themes[i] = s_builtin_themes[i];
    }
    s_theme_count = 12;

    for (int r = 0; s_search_roots[r] != NULL; r++) {
        DIR *d = opendir(s_search_roots[r]);
        if (!d) continue;

        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && s_theme_count < THEME_MAX_TOTAL) {
            if (ent->d_name[0] == '.' || strlen(ent->d_name) > 31) continue;

            /* Verifica se customiza um tema built-in */
            int builtin_idx = -1;
            for (int b = 0; b < 12; b++) {
                if (strcasecmp(s_builtin_themes[b].key, ent->d_name) == 0) {
                    builtin_idx = b;
                    break;
                }
            }

            /* Ignora se já tivermos carregado um tema com essa mesma chave */
            int already_loaded = 0;
            for (int i = 12; i < s_theme_count; i++) {
                if (strcasecmp(s_themes[i].key, ent->d_name) == 0) {
                    already_loaded = 1;
                    break;
                }
            }
            if (already_loaded) continue;

            char ini_file[128];
            snprintf(ini_file, sizeof(ini_file), "%s/%s/theme.ini", s_search_roots[r], ent->d_name);

            FILE *test_f = fopen(ini_file, "r");
            if (!test_f) continue;
            fclose(test_f);

            /* Procura fundo.jpg ou fondo.png */
            char img_file[128] = {0};
            char test_img[128];
            snprintf(test_img, sizeof(test_img), "%s/%s/fondo.jpg", s_search_roots[r], ent->d_name);
            FILE *img_f = fopen(test_img, "rb");
            if (img_f) {
                fclose(img_f);
                snprintf(img_file, sizeof(img_file), "%s", test_img);
            } else {
                snprintf(test_img, sizeof(test_img), "%s/%s/fondo.png", s_search_roots[r], ent->d_name);
                img_f = fopen(test_img, "rb");
                if (img_f) {
                    fclose(img_f);
                    snprintf(img_file, sizeof(img_file), "%s", test_img);
                }
            }

            parse_custom_theme_ini(ini_file, ent->d_name, img_file, builtin_idx);
        }
        closedir(d);
    }
}

void theme_init(void)
{
    /* 1. Inicializa com os 12 temas nativos */
    for (int i = 0; i < 12; i++) {
        s_themes[i] = s_builtin_themes[i];
    }
    s_theme_count = 12;
    s_cur_theme_idx = 1; /* Padrão: NULD */

    /* 2. Escaneia pastas THEMES/ nos dispositivos */
    theme_scan();

    /* 3. Aplica tema configurado no launcher.ini */
    const LauncherConfig *cfg = ini_get();
    if (cfg && cfg->theme[0]) {
        theme_set_current_by_key(cfg->theme);
    } else {
        theme_set_current_by_index(1); /* NULD */
    }

    log_info("Tema: inicializado com %d temas disponiveis. Ativo: '%s'",
             s_theme_count, s_themes[s_cur_theme_idx].name);
}

int theme_get_count(void)
{
    return s_theme_count;
}

const ThemeDef *theme_get(int idx)
{
    if (idx < 0 || idx >= s_theme_count) return &s_themes[1];
    return &s_themes[idx];
}

const ThemeDef *theme_get_current(void)
{
    return &s_themes[s_cur_theme_idx];
}

int theme_get_current_index(void)
{
    return s_cur_theme_idx;
}

static int theme_try_load_custom_icons_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static unsigned char icon_buf[32768 + 1024] __attribute__((aligned(64)));
    size_t rd = fread(icon_buf, 1, sizeof(icon_buf), f);
    fclose(f);
    if (rd != sizeof(icon_buf)) {
        log_warn("Tema: arquivo de icones incompleto '%s' (%u bytes)", path, (unsigned)rd);
        return 0;
    }
    const unsigned char *pix = icon_buf;
    const unsigned *clut = (const unsigned *)(icon_buf + 32768);
    int ok = gfx_hub_icons_upload(pix, GS_PSM_8, clut, 1);
    if (ok) {
        log_info("Tema: icones customizados carregados de '%s'", path);
    }
    return ok;
}

void theme_apply_hub_icons(int idx)
{
    if (idx < 0 || idx >= s_theme_count) {
        gfx_hub_icons_reset();
        return;
    }

    const ThemeDef *th = &s_themes[idx];
    char bin_path[160];

    /* 1. Se tem image_path, tenta encontrar no mesmo diretório */
    if (th->image_path[0]) {
        snprintf(bin_path, sizeof(bin_path), "%s", th->image_path);
        char *slash = strrchr(bin_path, '/');
        if (slash) {
            snprintf(slash + 1, sizeof(bin_path) - (slash - bin_path + 1), "hub_icons.bin");
            if (theme_try_load_custom_icons_file(bin_path)) return;
        }
    }

    /* 2. Procura nas raízes de busca com a chave do tema */
    for (int r = 0; s_search_roots[r] != NULL; r++) {
        snprintf(bin_path, sizeof(bin_path), "%s/%s/hub_icons.bin", s_search_roots[r], th->key);
        if (theme_try_load_custom_icons_file(bin_path)) return;
    }

    /* 3. Se for o tema Sly Cooper, usa o atlas nativo embutido */
    if (theme_is_sly_cooper()) {
        gfx_hub_icons_upload(sly_hub_icons_atlas, GS_PSM_8, sly_hub_icons_clut, 1);
        log_info("Tema: icones nativos do Sly Cooper ativados");
        return;
    }

    /* 4. Fallback padrão: atlas monocromático padrão do Hub */
    gfx_hub_icons_reset();
}

int theme_set_current_by_index(int idx)
{
    if (idx < 0 || idx >= s_theme_count) return -1;
    s_cur_theme_idx = idx;
    g_theme_pal = s_themes[idx].pal;

    s_acc_goal[0] = (float)((g_theme_pal.accent >> 16) & 0xFF);
    s_acc_goal[1] = (float)((g_theme_pal.accent >> 8) & 0xFF);
    s_acc_goal[2] = (float)(g_theme_pal.accent & 0xFF);
    s_acc_curr[0] = s_acc_goal[0];
    s_acc_curr[1] = s_acc_goal[1];
    s_acc_curr[2] = s_acc_goal[2];

    if (s_themes[idx].has_image) {
        theme_load_bg_image(idx);
    } else {
        theme_unload_bg_image();
    }

    if (!theme_has_animated_bg() && s_aurora_pic) {
        free(s_aurora_pic);
        s_aurora_pic = NULL;
    }

    theme_apply_hub_icons(idx);

    return 0;
}

int theme_set_current_by_key(const char *key)
{
    if (!key || !key[0]) return -1;
    for (int i = 0; i < s_theme_count; i++) {
        if (strcasecmp(s_themes[i].key, key) == 0) {
            return theme_set_current_by_index(i);
        }
    }
    return theme_set_current_by_index(1); /* Fallback: NULD */
}

void theme_cover_update(const unsigned short *pix, int w, int h)
{
    if (!s_themes[s_cur_theme_idx].accent_is_cover) return;
    if (!pix || w < 32 || h < 32) return;

    unsigned cov_id = (unsigned)pix ^ (pix[w * h / 2] << 16) ^ (pix[w * h / 3]) ^ ((unsigned)w << 8);
    if (cov_id == s_last_cov_id) return;
    s_last_cov_id = cov_id;

    float sr = 0, sg = 0, sb = 0, sw = 0;
    int step_x = w / 32;
    int step_y = h / 32;
    if (step_x < 1) step_x = 1;
    if (step_y < 1) step_y = 1;

    for (int y = 0; y < h; y += step_y) {
        for (int x = 0; x < w; x += step_x) {
            unsigned p = pix[y * w + x];
            float r = (float)(p & 31);
            float g = (float)((p >> 5) & 31);
            float b = (float)((p >> 10) & 31);

            float hi = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
            float lo = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
            float sat = (hi > 0) ? ((hi - lo) / hi) : 0.0f;
            float k = (sat * sat * hi / 31.0f) + 0.001f;

            sr += r * 8.0f * k;
            sg += g * 8.0f * k;
            sb += b * 8.0f * k;
            sw += k;
        }
    }

    if (sw > 0.0f) {
        sr /= sw;
        sg /= sw;
        sb /= sw;

        float hi = (sr > sg) ? ((sr > sb) ? sr : sb) : ((sg > sb) ? sg : sb);
        float lo = (sr < sg) ? ((sr < sb) ? sr : sb) : ((sg < sb) ? sg : sb);
        if (hi < 1.0f) hi = 1.0f;

        float sat = (hi - lo) / hi;
        float push = (sat < 0.5f) ? (0.5f / (sat + 0.01f)) : 1.0f;
        if (push > 2.5f) push = 2.5f;

        float c[3] = { sr, sg, sb };
        for (int j = 0; j < 3; j++) {
            float v = (hi - (hi - c[j]) * push) * 235.0f / hi;
            if (v < 0.0f) v = 0.0f;
            if (v > 255.0f) v = 255.0f;
            s_acc_goal[j] = v + (255.0f - v) * 0.12f;
        }
    }
}

/* ─── Motor Procedural Aurora Borealis (Portado de NULD v1.3) ─── */
#define AURORA_TAU 6.2831853f
static float s_aurora_now = 0.0f;

static inline float aurora_clampf(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
static inline float aurora_mix(float a, float b, float k) { return a + (b - a) * k; }
static inline float aurora_frac(float x) { x -= (int)x; return x < 0.0f ? x + 1.0f : x; }
static inline float aurora_fsin(float x) {
    x = aurora_frac(x * (1.0f / AURORA_TAU));
    return x < 0.5f ? 16.0f * x * (0.5f - x) : -16.0f * (x - 0.5f) * (1.0f - x);
}
static inline float aurora_rnd(int i, int j)
{
    unsigned h = (unsigned)i * 374761393u + (unsigned)j * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65536.0f;
}
static inline unsigned aurora_rgb3(float r, float g, float b)
{
    r = r < 0.0f ? 0.0f : r > 255.0f ? 255.0f : r;
    g = g < 0.0f ? 0.0f : g > 255.0f ? 255.0f : g;
    b = b < 0.0f ? 0.0f : b > 255.0f ? 255.0f : b;
    return ((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)b;
}
static inline unsigned aurora_scale(unsigned c, float k)
{
    k = aurora_clampf(k);
    return aurora_rgb3((float)((c >> 16) & 255) * k, (float)((c >> 8) & 255) * k, (float)(c & 255) * k);
}
static inline void aurora_lights_on(void) { gfx_dither(1); gfx_add(1); gfx_alpha(0x80); }
static inline void aurora_lights_off(void) { gfx_add(0); gfx_dither(0); gfx_alpha(0x80); }

static void aurora_col_cb(int x, int y, float *c, void *u)
{
    (void)x; (void)u;
    c[0] = aurora_mix(3.0f, 10.0f, (float)y / 719.0f);
    c[1] = aurora_mix(5.0f, 18.0f, (float)y / 719.0f);
    c[2] = aurora_mix(15.0f, 38.0f, (float)y / 719.0f);
}

static void aurora_ensure_init(void)
{
    if (s_aurora_pic) return;
    s_aurora_pic = (unsigned short *)memalign(64, 64 * GFX_H * 2);
    if (!s_aurora_pic) return;
    gfx_fs_dither(s_aurora_pic, 64, GFX_H, aurora_col_cb, NULL);
    SyncDCache(s_aurora_pic, s_aurora_pic + (64 * GFX_H));
}

static void aurora_draw_sky(float fx)
{
    aurora_ensure_init();
    if (s_aurora_pic) {
        gfx_alpha(0x80);
        gfx_dither(0);
        gfx_hstrip(s_aurora_pic, 64, GFX_H, 0);
    } else {
        gfx_alpha(0x80);
        gfx_rect(0, 0, GFX_W, GFX_H, 0x060B1A);
    }

    /* 60 estrelas piscando com brilho senoidal em tempo real */
    for (int i = 0; i < 60; i++) {
        float tw = fabsf(aurora_fsin(s_aurora_now * (0.4f + aurora_rnd(i, 7)) + (float)i));
        int a = (int)(0x80 * (0.25f + 0.45f * tw));
        gfx_alpha(a);
        int sz = 1 + (i % 7 == 0);
        gfx_rect((int)(aurora_rnd(i, 8) * GFX_W), (int)(aurora_rnd(i, 9) * 520), sz, sz, 0xDCE6FF);
    }

    aurora_lights_on();
    static const struct { unsigned c, hot; float y, h, a; } cur[3] = {
        {0x1EF0AA, 0x78FFE6, 606.0f, 470.0f, 0.72f},
        {0x7850FF, 0xD28CFF, 566.0f, 430.0f, 0.62f},
        {0xFF50A0, 0xFF8CDC, 624.0f, 360.0f, 0.34f}
    };

    for (int ci = 0; ci < 3; ci++) {
        static float ys[4][65], xy[260];
        static unsigned cs[4][65], sc[130];
        for (int n = 0; n < 65; n++) {
            float x = (float)(n * 20);
            float wob = aurora_fsin(x * 0.0041f + s_aurora_now * 0.21f + ci * 2.1f)
                      + 0.5f * aurora_fsin(x * 0.0113f - s_aurora_now * 0.17f + ci)
                      + 0.25f * aurora_fsin(x * 0.031f + s_aurora_now * 0.4f);
            float hh = cur[ci].h * (0.75f + 0.25f * aurora_fsin(x * 0.007f + s_aurora_now * 0.13f + ci * 4));
            float fold = 0.5f + 0.5f * aurora_fsin(x * 0.017f + s_aurora_now * 0.5f + ci * 3);
            float a = cur[ci].a * fx * (0.3f + 0.7f * fold * fold);
            float yb = cur[ci].y + wob * 46.0f;
            ys[0][n] = yb - hh;
            ys[1][n] = yb - hh * 0.28f;
            ys[2][n] = yb - hh * 0.07f;
            ys[3][n] = yb;
            cs[0][n] = cs[3][n] = 0;
            cs[1][n] = aurora_scale(cur[ci].c, a * 0.5f);
            cs[2][n] = aurora_scale(cur[ci].hot, a * 0.95f);
        }
        for (int b = 0; b < 3; b++) {
            for (int n = 0; n < 65; n++) {
                xy[4 * n]     = (float)(n * 20);
                xy[4 * n + 1] = ys[b][n];
                xy[4 * n + 2] = (float)(n * 20);
                xy[4 * n + 3] = ys[b + 1][n];
                sc[2 * n]     = cs[b][n];
                sc[2 * n + 1] = cs[b + 1][n];
            }
            gfx_strip(xy, sc, 130);
        }
    }
    aurora_lights_off();
}

int theme_has_animated_bg(void)
{
    if (s_theme_has_bg_img) return 0;
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *base = s_themes[s_cur_theme_idx].base[0] ? s_themes[s_cur_theme_idx].base : s_themes[s_cur_theme_idx].key;
    if (strcasecmp(base, "aurora") == 0) return 1;
    return 0;
}

int theme_is_sly_cooper(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *k = s_themes[s_cur_theme_idx].key;
    /* Match estrito pelas chaves oficiais/toleradas do tema Sly Cooper */
    if (k && (strcasecmp(k, "slycooper") == 0 || strcasecmp(k, "slycopper") == 0 ||
              strcasecmp(k, "sly_cooper") == 0 || strcasecmp(k, "sly-cooper") == 0 ||
              strcasecmp(k, "sly_copper") == 0 || strcasecmp(k, "sly-copper") == 0)) {
        return 1;
    }
    return 0;
}

int theme_is_curved(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *base = s_themes[s_cur_theme_idx].base[0] ? s_themes[s_cur_theme_idx].base : s_themes[s_cur_theme_idx].key;
    if (strcasecmp(base, "aurora") == 0 || strcasecmp(base, "liquid") == 0 || strcasecmp(base, "cristal") == 0 ||
        theme_is_sly_cooper()) return 1;
    return 0;
}

int theme_has_footer_bar(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *base = s_themes[s_cur_theme_idx].base[0] ? s_themes[s_cur_theme_idx].base : s_themes[s_cur_theme_idx].key;
    if (strcasecmp(base, "aurora") == 0 || strcasecmp(base, "techstep") == 0 || strcasecmp(base, "liquid") == 0 ||
        theme_is_sly_cooper()) return 1;
    return 0;
}

int theme_has_hub_cards(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 1;
    if (theme_is_sly_cooper()) {
        /* No Sly Cooper: exibe caixas somente se explicitamente ativado com hub_cards = 1 */
        return (s_themes[s_cur_theme_idx].hub_cards == 1) ? 1 : 0;
    }
    return (s_themes[s_cur_theme_idx].hub_cards == 0) ? 0 : 1;
}

int theme_hub_icon_size(void)
{
    if (s_cur_theme_idx >= 0 && s_cur_theme_idx < s_theme_count) {
        if (s_themes[s_cur_theme_idx].hub_icon_size > 0) {
            return s_themes[s_cur_theme_idx].hub_icon_size;
        }
    }
    /* Padrão refinado: 82px ativo para modo ícone limpo (HD 1:1), 74px para modo com cartões */
    return theme_has_hub_cards() ? 74 : 82;
}

void theme_draw_sly_mask(float cx, float cy, float r, unsigned outline_col, unsigned eye_col, int fill)
{
    (void)outline_col; (void)eye_col; (void)fill;
    int w = (int)(r * 2.3f);
    int h = (int)(r * 1.45f);
    int x = (int)(cx - w * 0.5f);
    int y = (int)(cy - h * 0.5f);
    gfx_sly_logo(x, y, w, h);
}

void theme_halo(int x, int y, int w, int h, unsigned rgb, int grow)
{
    gfx_dither(1);
    gfx_alpha(0x50);
    gfx_glow(x - grow, y - grow, w + 2 * grow, h + 2 * grow, rgb, rgb);
    gfx_dither(0);
    gfx_alpha(0x80);
}

void theme_tick(float dt)
{
    s_aurora_now += (dt > 0.0f) ? dt : (1.0f / 60.0f);
    if (s_themes[s_cur_theme_idx].accent_is_cover) {
        for (int j = 0; j < 3; j++) {
            s_acc_curr[j] += (s_acc_goal[j] - s_acc_curr[j]) * 0.08f;
        }
        unsigned r = (unsigned)s_acc_curr[0];
        unsigned g = (unsigned)s_acc_curr[1];
        unsigned b = (unsigned)s_acc_curr[2];
        if (r > 255) r = 255;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
        g_theme_pal.accent = (r << 16) | (g << 8) | b;
    }
}

void theme_draw_bg(void)
{
    if (s_theme_has_bg_img && s_theme_bg_img) {
        gfx_alpha(0x80);
        gfx_dither(0);
        gfx_image_tiled(s_theme_bg_img, GFX_W, GFX_H, 0, 0);
    } else if (theme_has_animated_bg()) {
        aurora_draw_sky(1.0f);
    } else {
        gfx_alpha(0x80);
        gfx_rect(0, 0, GFX_W, GFX_H, BG);
    }
}

int theme_has_bg_image(void)
{
    return s_theme_has_bg_img;
}

unsigned theme_accent(void)
{
    return g_theme_pal.accent;
}

unsigned theme_accent_contrast_text(void)
{
    unsigned acc = g_theme_pal.accent;
    float r = (float)((acc >> 16) & 0xFF) / 255.0f;
    float g = (float)((acc >> 8) & 0xFF) / 255.0f;
    float b = (float)(acc & 0xFF) / 255.0f;
    float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    return (lum > 0.45f) ? g_theme_pal.inv : 0xFFFFFF;
}
