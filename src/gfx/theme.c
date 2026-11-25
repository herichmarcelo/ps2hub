/*
 * theme.c — Sistema Completo de Temas do PS2 HUB (Compatível NULD v1.3)
 *
 * Suporta 12 temas nativos pré-definidos e até 20 temas customizados da
 * comunidade carregados dinamicamente da pasta THEMES/ em qualquer mídia.
 */

#include "gfx/theme.h"
#include "gfx/gfx.h"
#include "gfx/cover.h"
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
        0, 0, 0
    },
    {
        "nuld", "NULD", "nuld", "",
        { 0x06070A, 0x0C0E12, 0x161A21, 0x2A303A, 0x4A515C, 0xE6E8EC, 0xA9B0BA, 0x8A919C, 0xC8FF2E, 0x1A1D23, 0x06070A },
        0, 0, 0
    },
    {
        "cristal", "Cristal", "cristal", "",
        { 0x0B0A14, 0x15122A, 0x2E2A48, 0x6A6880, 0x4A4860, 0xFFFFFF, 0xEFECF6, 0xDAD5E8, 0xFFB454, 0x26233A, 0x15101F },
        0, 1, 0
    },
    {
        "aurora", "Aurora", "aurora", "",
        { 0x03050F, 0x080C1A, 0x18233F, 0x3A4058, 0x39405C, 0xEEF2FF, 0xCBD2EC, 0xAEB7D6, 0x7CF5D6, 0x121A30, 0x070A14 },
        0, 0, 0
    },
    {
        "liquid", "Liquid", "liquid", "",
        { 0x050E24, 0x1A1440, 0x3A3470, 0x9A94C0, 0x6A6590, 0xFFFFFF, 0xF0EDFA, 0xD6D6F0, 0x7FF0E0, 0x3A3560, 0x0B1F45 },
        0, 0, 0
    },
    {
        "onda", "Onda", "onda", "",
        { 0x101622, 0x0A0E18, 0x2A3244, 0x8A90A0, 0x5A6070, 0xFFFFFF, 0xEEF1F8, 0xD5DBEA, 0xFFFFFF, 0x303848, 0x101622 },
        0, 0, 0
    },
    {
        "orbit", "Orbit", "orbit", "",
        { 0x04060E, 0x0D1736, 0x1B3050, 0x3C6A8C, 0x3A4670, 0xEEF3FF, 0xC4CFEA, 0xA9B6D3, 0x7FE7FF, 0x16224A, 0x04060E },
        0, 0, 0
    },
    {
        "techstep", "Techstep", "techstep", "",
        { 0x0A0A0A, 0x0A0A0A, 0x242420, 0xF4F4F0, 0x6A6A62, 0xF4F4F0, 0xF4F4F0, 0xB8B8B0, 0xFFD60A, 0x2A2A26, 0x0A0A0A },
        0, 0, 0
    },
    {
        "wireframe", "Wireframe", "wireframe", "",
        { 0x00030A, 0x00080E, 0x0A2A34, 0x1C7384, 0x2A5560, 0xE8FBFF, 0xB6E6F0, 0x8CC7D4, 0x39E6FF, 0x0A2630, 0x00090C },
        0, 0, 0
    },
    {
        "neuro", "Neuro", "neuro", "",
        { 0x0B0A0A, 0x131211, 0x1D1A18, 0x34302C, 0x4A4540, 0xF2EFEA, 0xC2BCB3, 0x9A948B, 0xFF6224, 0x24201D, 0x0A0A0A },
        0, 0, 0
    },
    {
        "fosforo", "Fosforo", "fosforo", "",
        { 0x010703, 0x021408, 0x0E3A1C, 0x2A8046, 0x1E5A30, 0x6BFF96, 0x4FE07C, 0x3DB965, 0x6BFF96, 0x0A2A14, 0x021006 },
        0, 0, 0
    },
    {
        "papel", "Papel", "papel", "",
        { 0xF1EEE7, 0xFBFAF6, 0xFFFFFF, 0xCFC9BD, 0xB0AA9E, 0x1B1A17, 0x45423B, 0x666158, 0xB4442C, 0xE4DFD4, 0xF4F1EA },
        0, 0, 0
    }
};

/* Caminhos de busca da pasta THEMES/ */
static const char *s_search_roots[] = {
    "mass:/THEMES",
    "mass0:/THEMES",
    "mass1:/THEMES",
    "host:THEMES",
    "mc0:/THEMES",
    "mc1:/THEMES",
    "hdd0:+HUB/THEMES",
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

static void parse_custom_theme_ini(const char *ini_path, const char *folder_name, const char *img_path)
{
    if (s_theme_count >= THEME_MAX_TOTAL) return;

    FILE *f = fopen(ini_path, "r");
    if (!f) return;

    /* Base default: NULD */
    char name[THEME_MAX_NAME] = {0};
    char base[THEME_MAX_KEY] = "nuld";
    snprintf(name, sizeof(name), "%s", folder_name);

    ThemePalette pal = s_builtin_themes[1].pal;
    int is_cover_accent = 0;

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
        }
    }
    fclose(f);

    /* Adiciona novo tema à lista */
    ThemeDef *th = &s_themes[s_theme_count];
    snprintf(th->key, sizeof(th->key), "%.31s", folder_name);
    snprintf(th->name, sizeof(th->name), "%.31s", name[0] ? name : folder_name);
    snprintf(th->base, sizeof(th->base), "%.31s", base);
    th->pal = pal;
    th->is_custom = 1;
    th->accent_is_cover = is_cover_accent;

    if (img_path && img_path[0]) {
        snprintf(th->image_path, sizeof(th->image_path), "%s", img_path);
        th->has_image = 1;
    } else {
        th->image_path[0] = '\0';
        th->has_image = 0;
    }

    s_theme_count++;
    log_info("Tema: customizado '%s' (%s, base: %s, img: %d) carregado com sucesso",
             th->name, th->key, th->base, th->has_image);
}

void theme_scan(void)
{
    /* Mantém os 12 built-in */
    s_theme_count = 12;

    for (int r = 0; s_search_roots[r] != NULL; r++) {
        DIR *d = opendir(s_search_roots[r]);
        if (!d) continue;

        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && s_theme_count < THEME_MAX_TOTAL) {
            if (ent->d_name[0] == '.' || strlen(ent->d_name) > 31) continue;

            /* Ignora se conflitar com nome de tema built-in */
            int builtin_conflict = 0;
            for (int b = 0; b < 12; b++) {
                if (strcasecmp(s_builtin_themes[b].key, ent->d_name) == 0) {
                    builtin_conflict = 1;
                    break;
                }
            }
            if (builtin_conflict) continue;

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

            parse_custom_theme_ini(ini_file, ent->d_name, img_file);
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

void theme_tick(float dt)
{
    (void)dt;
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
