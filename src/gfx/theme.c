/*
 * theme.c — Sistema Completo de Temas do PS2 HUB (Compatível NULD v1.3)
 *
 * Suporta 13 temas nativos pré-definidos e até 19 temas customizados da
 * comunidade carregados da pasta THEMES/, primeiro na pasta onde o HUB está instalado.
 */

#include "gfx/theme.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/cover.h"
#include "gfx/sly_hub_icons_data.h"
#include "irx/irx_modules.h"
#include "util/ini.h"
#include "util/log.h"
#include "util/watchdog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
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

/* ─── Temas Nativos (Oficiais NULD v1.3 + PS2 HUB) ─── */
static const ThemeDef s_builtin_themes[] = {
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
        "dragonball", "Dragon Ball", "dragonball", "",
        { 0x0A1633, 0x0A1633, 0x162954, 0xF4F4F0, 0x5A72A6, 0xFFFFFF, 0xD6E4FF, 0x9EB8E8, 0xFF6B00, 0x1E356B, 0x0A1633 },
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
#define THEME_BUILTIN_COUNT ((int)(sizeof(s_builtin_themes) / sizeof(s_builtin_themes[0])))

/* Lugares fixos da pasta THEMES/ e THEME/, depois da casa do HUB e do MMCE (theme_roots_build) */
static const char *const s_fixed_roots[] = {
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

/* Pastas de temas achadas neste boot, na ordem de prioridade */
#define THEME_ROOTS_MAX 24
static char s_roots[THEME_ROOTS_MAX][THEME_MAX_PATH - THEME_MAX_KEY - 16];
static int s_roots_n = 0;

/* "mass:" e "mass0:" sao o mesmo pendrive: sem isso a mesma pasta seria lida duas vezes */
static int theme_same_place(const char *a, const char *b)
{
    if (strncasecmp(a, "mass:", 5) == 0 && strncasecmp(b, "mass0:", 6) == 0) return strcasecmp(a + 5, b + 6) == 0;
    if (strncasecmp(a, "mass0:", 6) == 0 && strncasecmp(b, "mass:", 5) == 0) return strcasecmp(a + 6, b + 5) == 0;
    return strcasecmp(a, b) == 0;
}

static void theme_root_add(const char *path)
{
    if (s_roots_n >= THEME_ROOTS_MAX || strlen(path) >= sizeof(s_roots[0])) return;
    for (int i = 0; i < s_roots_n; i++)
        if (theme_same_place(s_roots[i], path)) return;
    snprintf(s_roots[s_roots_n++], sizeof(s_roots[0]), "%s", path);
}

/* Ordem da busca: a casa do HUB (ate a 1.0.87 ela nao estava na lista, e no MMCE nenhum tema aparecia), o MMCE e os
 * lugares fixos */
static void theme_roots_build(const char *home)
{
    char p[300];
    const char *sep = strcmp(home, "host:") == 0 ? "" : "/";
    s_roots_n = 0;
    snprintf(p, sizeof(p), "%s%sTHEMES", home, sep);
    theme_root_add(p);
    snprintf(p, sizeof(p), "%s%sTHEME", home, sep);
    theme_root_add(p);
    if (mmce_is_loaded()) {
        theme_root_add("mmce0:/THEMES");
        theme_root_add("mmce0:/THEME");
    }
    for (int i = 0; s_fixed_roots[i]; i++)
        theme_root_add(s_fixed_roots[i]);
}

/* As funcoes de arquivo abaixo pegam a trava do barramento (MMCE, MX4SIO, memory card) por operacao: a tela de
 * Configuracoes troca de tema com as capas e os icones lendo o mesmo cartao. A trava nao e reentrante. */
#define THEME_NAMES_MAX 64
static int theme_list_dir(const char *root, char (*names)[THEME_MAX_KEY])
{
    int bus = sio2_path_uses_bus(root), n = 0;
    if (bus) sio2_lock();
    DIR *d = opendir(root);
    if (d) {
        struct dirent *ent;
        while (n < THEME_NAMES_MAX && (ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.' || strlen(ent->d_name) >= THEME_MAX_KEY) continue;
            snprintf(names[n++], THEME_MAX_KEY, "%s", ent->d_name);
        }
        closedir(d);
    }
    if (bus) sio2_unlock();
    return d ? n : -1;
}

static int theme_file_exists(const char *path)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    int fd = open(path, O_RDONLY);
    if (fd >= 0) close(fd);
    if (bus) sio2_unlock();
    return fd >= 0;
}

/* Le o arquivo inteiro (com um zero no fim). NULL se nao abrir, passar de max ou a leitura parar no meio. Em blocos,
 * soltando a trava entre eles e avisando o vigia: a maior imagem do pacote tem 2,8 MB. */
#define THEME_READ_BLOCK (32 * 1024)
static unsigned char *theme_read_file(const char *path, long max, long *out_size)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    int fd = open(path, O_RDONLY);
    long size = fd >= 0 ? (long)lseek(fd, 0, SEEK_END) : -1;
    if (fd >= 0) lseek(fd, 0, SEEK_SET);
    if (bus) sio2_unlock();
    if (fd < 0) return NULL;

    unsigned char *buf = NULL;
    long got = 0;
    if (size <= 0 || size > max) {
        log_warn("Tema: '%s' vazio ou grande demais (%ld bytes)", path, size);
    } else if (!(buf = (unsigned char *)memalign(64, size + 1))) {
        log_error("Tema: sem memoria para ler '%s' (%ld bytes)", path, size);
    } else {
        while (got < size) {
            int want = size - got < THEME_READ_BLOCK ? (int)(size - got) : THEME_READ_BLOCK;
            if (bus) sio2_lock();
            int r = read(fd, buf + got, want);
            if (bus) sio2_unlock();
            if (r <= 0) break;
            got += r;
            watchdog_main_tick();
        }
    }
    if (bus) sio2_lock();
    close(fd);
    if (bus) sio2_unlock();
    if (buf && got != size) {
        log_warn("Tema: leitura de '%s' parou em %ld de %ld bytes", path, got, size);
        free(buf);
        buf = NULL;
    }
    if (!buf) return NULL;
    buf[size] = 0;
    *out_size = size;
    return buf;
}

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
    int dst_w, dst_h;
} RgbSource;

static int s_theme_bg_w = 0;
static int s_theme_bg_h = 0;

static void theme_bg_dither_cb(int x, int y, float *c, void *u)
{
    const RgbSource *s = (const RgbSource *)u;
    int src_x = x * s->w / s->dst_w;
    int src_y = y * s->h / s->dst_h;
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
    s_theme_bg_w = 0;
    s_theme_bg_h = 0;
    if (s_theme_bg_img) {
        free(s_theme_bg_img);
        s_theme_bg_img = NULL;
    }
}

static void theme_load_bg_image(int idx)
{
    int gw = gfx_pix_w(); /* montada no tamanho da saida: a imagem pontilhada nao pode ser esticada */
    int gh = gfx_pix_h();
    if (idx < 0 || idx >= s_theme_count) return;
    if (s_theme_bg_loaded_idx == idx && s_theme_has_bg_img && s_theme_bg_w == gw && s_theme_bg_h == gh) return;

    ThemeDef *th = &s_themes[idx];
    if (!th->has_image || !th->image_path[0]) {
        theme_unload_bg_image();
        return;
    }

    watchdog_step_main("Tema: lendo a imagem de fundo");
    clock_t t0 = clock();
    long sz = 0;
    unsigned char *raw = theme_read_file(th->image_path, 4 * 1024 * 1024, &sz);
    if (!raw) {
        log_warn("Tema: nao foi possivel ler a imagem de fundo '%s'", th->image_path);
        theme_unload_bg_image();
        return;
    }
    int read_ms = (int)((clock() - t0) * 1000 / CLOCKS_PER_SEC);

    watchdog_step_main("Tema: montando a imagem de fundo");
    int img_w = 0, img_h = 0;
    unsigned char *rgb = cover_rgb(raw, (int)sz, &img_w, &img_h);
    free(raw);
    watchdog_main_tick();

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

    unsigned short *lin = (unsigned short *)malloc(gw * gh * 2);
    if (!lin) {
        free(rgb);
        theme_unload_bg_image();
        return;
    }

    RgbSource src = { rgb, img_w, img_h, gw, gh };
    gfx_fs_dither(lin, gw, gh, theme_bg_dither_cb, &src);
    gfx_tiles_from(s_theme_bg_img, lin, gw, gh);
    SyncDCache(s_theme_bg_img, s_theme_bg_img + (gw * gh));

    free(lin);
    free(rgb);

    s_theme_bg_loaded_idx = idx;
    s_theme_bg_w = gw;
    s_theme_bg_h = gh;
    s_theme_has_bg_img = 1;
    watchdog_main_tick();
    log_info("Tema: fundo '%s' carregado com sucesso (%dx%d dithered), leitura de %ld bytes em %d ms, total %d ms",
             th->image_path, gw, gh, sz, read_ms, (int)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
}

/* text: conteudo do theme.ini, terminado em zero; dir: pasta onde ele foi achado */
static void parse_custom_theme_ini(const char *text, const char *folder_name, const char *dir, const char *img_path,
                                   int target_idx)
{
    if (target_idx < 0 && s_theme_count >= THEME_MAX_TOTAL) return;

    /* Base default: NULD ou o tema built-in sendo customizado */
    char name[THEME_MAX_NAME] = {0};
    char base[THEME_MAX_KEY] = "nuld";
    snprintf(name, sizeof(name), "%s", folder_name);

    ThemePalette pal = (target_idx >= 0 && target_idx < THEME_BUILTIN_COUNT) ? s_themes[target_idx].pal : s_builtin_themes[1].pal;
    int is_cover_accent = (target_idx >= 0 && target_idx < THEME_BUILTIN_COUNT) ? s_themes[target_idx].accent_is_cover : 0;
    int hub_cards_val = -1; /* -1 = não especificado no INI */
    int hub_icon_size_val = 0; /* 0 = tamanho padrão */
    if (target_idx >= 0 && target_idx < THEME_BUILTIN_COUNT) {
        snprintf(base, sizeof(base), "%s", s_themes[target_idx].base);
    }

    char line[128];
    while (*text) {
        size_t len = strcspn(text, "\n"), keep = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
        memcpy(line, text, keep);
        line[keep] = '\0';
        text += len + (text[len] == '\n');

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
            for (int i = 0; i < THEME_BUILTIN_COUNT; i++) {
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

    /* Adiciona ou atualiza tema */
    ThemeDef *th = (target_idx >= 0 && target_idx < THEME_BUILTIN_COUNT) ? &s_themes[target_idx] : &s_themes[s_theme_count];
    snprintf(th->key, sizeof(th->key), "%.31s", folder_name);
    snprintf(th->name, sizeof(th->name), "%.31s", name[0] ? name : folder_name);
    snprintf(th->base, sizeof(th->base), "%.31s", base);
    th->pal = pal;
    th->is_custom = (target_idx >= 0 && target_idx < THEME_BUILTIN_COUNT) ? 0 : 1;
    th->accent_is_cover = is_cover_accent;
    th->hub_icon_size = hub_icon_size_val;
    snprintf(th->dir, sizeof(th->dir), "%s", dir);

    if (hub_cards_val >= 0) {
        th->hub_cards = hub_cards_val;
    } else {
        if (strcasecmp(folder_name, "slycooper") == 0 || strcasecmp(folder_name, "sly_cooper") == 0 ||
            strcasecmp(folder_name, "slycopper") == 0) {
            th->hub_cards = 0;
        } else {
            th->hub_cards = (target_idx >= 0 && target_idx < THEME_BUILTIN_COUNT) ? s_themes[target_idx].hub_cards : 1;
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
    /* Restaura e mantém os temas nativos limpos antes de re-escanear */
    for (int i = 0; i < THEME_BUILTIN_COUNT; i++) {
        s_themes[i] = s_builtin_themes[i];
    }
    s_theme_count = THEME_BUILTIN_COUNT;

    char home[256];
    ini_boot_root(home, sizeof(home));
    theme_roots_build(home);

    static char names[THEME_NAMES_MAX][THEME_MAX_KEY];
    int found = 0; /* pastas que existem: so elas ficam em s_roots, para a busca de icones depois */
    for (int r = 0; r < s_roots_n; r++) {
        clock_t t0 = clock();
        int n = theme_list_dir(s_roots[r], names);
        if (n < 0) continue;

        int loaded = 0;
        for (int k = 0; k < n && s_theme_count < THEME_MAX_TOTAL; k++) {
            /* Verifica se customiza um tema built-in */
            int builtin_idx = -1;
            for (int b = 0; b < THEME_BUILTIN_COUNT; b++) {
                if (strcasecmp(s_builtin_themes[b].key, names[k]) == 0) {
                    builtin_idx = b;
                    break;
                }
            }

            /* O mesmo tema em dois lugares: vale o primeiro achado */
            int already_loaded = builtin_idx >= 0 && s_themes[builtin_idx].dir[0];
            for (int i = THEME_BUILTIN_COUNT; i < s_theme_count && !already_loaded; i++)
                already_loaded = strcasecmp(s_themes[i].key, names[k]) == 0;
            if (already_loaded) continue;

            char dir[THEME_MAX_PATH - 16], path[THEME_MAX_PATH], img_file[THEME_MAX_PATH] = "";
            if (snprintf(dir, sizeof(dir), "%s/%s", s_roots[r], names[k]) >= (int)sizeof(dir)) continue;
            snprintf(path, sizeof(path), "%s/theme.ini", dir);
            long sz = 0;
            char *text = theme_file_exists(path) ? (char *)theme_read_file(path, 64 * 1024, &sz) : NULL;
            if (!text) continue;

            static const char *const k_imgs[] = { "fondo.jpg", "fondo.png" };
            for (int i = 0; i < 2 && !img_file[0]; i++) {
                snprintf(path, sizeof(path), "%s/%s", dir, k_imgs[i]);
                if (theme_file_exists(path)) snprintf(img_file, sizeof(img_file), "%s", path);
            }

            parse_custom_theme_ini(text, names[k], dir, img_file, builtin_idx);
            free(text);
            loaded++;
        }
        log_info("Tema: %d tema(s) em '%s' (%d ms)", loaded, s_roots[r],
                 (int)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
        if (found != r) memcpy(s_roots[found], s_roots[r], sizeof(s_roots[0]));
        found++;
    }
    s_roots_n = found;
    if (!found) log_warn("Tema: nenhuma pasta THEMES achada. O HUB procurou primeiro em '%s'", home);
}

void theme_init(void)
{
    /* 1. Inicializa com os temas nativos */
    for (int i = 0; i < THEME_BUILTIN_COUNT; i++) {
        s_themes[i] = s_builtin_themes[i];
    }
    s_theme_count = THEME_BUILTIN_COUNT;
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
    const long need = 32768 + 1024; /* 256x128 em 8 bits + 256 cores */
    long sz = 0;
    unsigned char *buf = theme_file_exists(path) ? theme_read_file(path, 1024 * 1024, &sz) : NULL;
    if (!buf) return 0;
    int ok = 0;
    if (sz < need)
        log_warn("Tema: arquivo de icones incompleto '%s' (%ld bytes)", path, sz);
    else
        ok = gfx_hub_icons_upload(buf, GS_PSM_8, (const unsigned *)(buf + 32768), 1);
    free(buf);
    if (ok) log_info("Tema: icones customizados carregados de '%s'", path);
    return ok;
}

void theme_apply_hub_icons(int idx)
{
    if (idx < 0 || idx >= s_theme_count) {
        gfx_hub_icons_reset();
        return;
    }

    const ThemeDef *th = &s_themes[idx];
    char bin_path[THEME_MAX_PATH + 16];

    /* 1. Tema de uma pasta THEMES: os icones ficam junto do theme.ini */
    if (th->dir[0]) {
        snprintf(bin_path, sizeof(bin_path), "%s/hub_icons.bin", th->dir);
        if (theme_try_load_custom_icons_file(bin_path)) return;
    }

    /* 2. Tema do programa: as pastas THEMES achadas podem ter so os icones dele */
    for (int r = 0; !th->dir[0] && r < s_roots_n; r++) {
        int n = snprintf(bin_path, sizeof(bin_path), "%s/%s/hub_icons.bin", s_roots[r], th->key);
        if (n < (int)sizeof(bin_path) && theme_try_load_custom_icons_file(bin_path)) return;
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
    int gh = gfx_pix_h();
    float k = (gh > 1) ? ((float)y / (float)(gh - 1)) : 0.0f;
    c[0] = aurora_mix(3.0f, 10.0f, k);
    c[1] = aurora_mix(5.0f, 18.0f, k);
    c[2] = aurora_mix(15.0f, 38.0f, k);
}

static int s_aurora_h = 0;

static void aurora_ensure_init(void)
{
    int gh = gfx_pix_h();
    if (s_aurora_pic && s_aurora_h == gh) return;
    if (!s_aurora_pic) s_aurora_pic = (unsigned short *)memalign(64, 64 * GFX_H * 2);
    if (!s_aurora_pic) return;
    gfx_fs_dither(s_aurora_pic, 64, gh, aurora_col_cb, NULL);
    SyncDCache(s_aurora_pic, s_aurora_pic + (64 * gh));
    s_aurora_h = gh;
}

static void aurora_draw_sky(float fx)
{
    int gw = gfx_w();
    int gh = gfx_h();
    float sy = (float)gh / (float)GFX_H;
    aurora_ensure_init();
    if (s_aurora_pic) {
        gfx_alpha(0x80);
        gfx_dither(0);
        gfx_hstrip(s_aurora_pic, 64, gfx_pix_h(), 0);
    } else {
        gfx_alpha(0x80);
        gfx_rect(0, 0, gw, gh, 0x060B1A);
    }

    /* 60 estrelas piscando com brilho senoidal em tempo real */
    for (int i = 0; i < 60; i++) {
        float tw = fabsf(aurora_fsin(s_aurora_now * (0.4f + aurora_rnd(i, 7)) + (float)i));
        int a = (int)(0x80 * (0.25f + 0.45f * tw));
        gfx_alpha(a);
        int sz = 1 + (i % 7 == 0);
        gfx_rect((int)(aurora_rnd(i, 8) * gw), (int)(aurora_rnd(i, 9) * (520.0f * sy)), sz, sz, 0xDCE6FF);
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
            float x = (float)n * (float)gw / 64.0f;
            float wob = aurora_fsin(x * 0.0041f + s_aurora_now * 0.21f + ci * 2.1f)
                      + 0.5f * aurora_fsin(x * 0.0113f - s_aurora_now * 0.17f + ci)
                      + 0.25f * aurora_fsin(x * 0.031f + s_aurora_now * 0.4f);
            float hh = cur[ci].h * sy * (0.75f + 0.25f * aurora_fsin(x * 0.007f + s_aurora_now * 0.13f + ci * 4));
            float fold = 0.5f + 0.5f * aurora_fsin(x * 0.017f + s_aurora_now * 0.5f + ci * 3);
            float a = cur[ci].a * fx * (0.3f + 0.7f * fold * fold);
            float yb = (cur[ci].y + wob * 46.0f) * sy;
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
                float x = (float)n * (float)gw / 64.0f;
                xy[4 * n]     = x;
                xy[4 * n + 1] = ys[b][n];
                xy[4 * n + 2] = x;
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

int theme_is_techstep(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *base = s_themes[s_cur_theme_idx].base[0] ? s_themes[s_cur_theme_idx].base : s_themes[s_cur_theme_idx].key;
    return (base && strcasecmp(base, "techstep") == 0) ? 1 : 0;
}

int theme_is_dragonball(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *base = s_themes[s_cur_theme_idx].base[0] ? s_themes[s_cur_theme_idx].base : s_themes[s_cur_theme_idx].key;
    return (base && strcasecmp(base, "dragonball") == 0) ? 1 : 0;
}

int theme_is_dragonball_z(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *k = s_themes[s_cur_theme_idx].key;
    return (k && (strcasecmp(k, "dragonballz") == 0 || strcasecmp(k, "dragonball") == 0)) ? 1 : 0;
}

int theme_is_techstep_layout(void)
{
    return theme_is_techstep();
}

int theme_is_curved(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *base = s_themes[s_cur_theme_idx].base[0] ? s_themes[s_cur_theme_idx].base : s_themes[s_cur_theme_idx].key;
    if (strcasecmp(base, "aurora") == 0 || strcasecmp(base, "liquid") == 0 || strcasecmp(base, "cristal") == 0 ||
        strcasecmp(base, "dragonball") == 0 || theme_is_sly_cooper()) return 1;
    return 0;
}

int theme_has_footer_bar(void)
{
    if (s_cur_theme_idx < 0 || s_cur_theme_idx >= s_theme_count) return 0;
    const char *base = s_themes[s_cur_theme_idx].base[0] ? s_themes[s_cur_theme_idx].base : s_themes[s_cur_theme_idx].key;
    if (strcasecmp(base, "aurora") == 0 || strcasecmp(base, "liquid") == 0 ||
        strcasecmp(base, "dragonball") == 0 || theme_is_sly_cooper()) {
        return theme_is_dragonball_z() ? 0 : 1;
    }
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

typedef struct {
    float dr, dg, db;
    float br, bg, bb;
    float mr, mg, mb;
    float hr, hg, hb;
} TechstepPaletteSpec;

static unsigned short *s_techstep_pic = NULL;

static int s_techstep_h = 0;

static void techstep_col_cb(int x, int y, float *c, void *u)
{
    const TechstepPaletteSpec *sp = (const TechstepPaletteSpec *)u;
    int gh = gfx_h();
    /* as divisoes em linhas de pixel: y aqui e linha da saida, nao ponto */
    int top_h = gfx_pix_y((gh < 600) ? 84 : 138);
    int ticker_y = gfx_pix_y((gh < 600) ? (gh - 64) : 614);
    int ticker_bot = gfx_pix_y(((gh < 600) ? (gh - 64) : 614) + 26);
    if (y < top_h || y >= ticker_bot) {
        c[0] = sp->dr; c[1] = sp->dg; c[2] = sp->db;
        return;
    }
    if (y >= ticker_y) {
        if (y == ticker_y || y == ticker_bot - 1) {
            c[0] = sp->br; c[1] = sp->bg; c[2] = sp->bb;
        } else {
            c[0] = sp->dr; c[1] = sp->dg; c[2] = sp->db;
        }
        return;
    }

    /* Corpo vibrante com retícula halftone em grade hexagonal/alternada */
    int cell = 16;
    int row = (y - top_h) / cell;
    int px = (x + ((row & 1) ? (cell / 2) : 0)) % cell;
    int py = (y - top_h) % cell;
    float dx = (float)px - (cell * 0.5f - 0.5f);
    float dy = (float)py - (cell * 0.5f - 0.5f);
    float dist = sqrtf(dx * dx + dy * dy);

    int mid_y = (top_h + ticker_y) / 2;
    int half_h = (ticker_y - top_h) / 2;
    if (half_h < 1) half_h = 1;
    float norm_y = fabsf((float)(y - mid_y) / (float)half_h);
    if (norm_y > 1.0f) norm_y = 1.0f;
    float radius = 2.0f + 3.6f * (norm_y * norm_y);

    float k = 0.0f;
    if (dist < radius - 0.6f) {
        k = 1.0f;
    } else if (dist < radius + 0.6f) {
        k = (radius + 0.6f - dist) / 1.2f;
    }

    c[0] = aurora_mix(sp->mr, sp->hr, k);
    c[1] = aurora_mix(sp->mg, sp->hg, k);
    c[2] = aurora_mix(sp->mb, sp->hb, k);
}

static void techstep_ensure_init(int is_dbz)
{
    (void)is_dbz;
    int gh = gfx_pix_h();
    int key = gh | gfx_h() << 12; /* no 480p a altura em pixels e a mesma com o menu inteiro ou com a letra grande */
    if (s_techstep_pic && s_techstep_h == key) return;
    if (!s_techstep_pic) s_techstep_pic = (unsigned short *)memalign(64, 64 * GFX_H * 2);
    if (!s_techstep_pic) return;

    static const TechstepPaletteSpec k_tech = {
        10.0f, 10.0f, 10.0f,
        42.0f, 42.0f, 38.0f,
        255.0f, 214.0f, 10.0f,
        223.0f, 179.0f, 0.0f
    };
    gfx_fs_dither(s_techstep_pic, 64, gh, techstep_col_cb, (void *)&k_tech);
    SyncDCache(s_techstep_pic, s_techstep_pic + (64 * gh));
    s_techstep_h = key;
}

static void techstep_hazard(int y0, unsigned dark_col)
{
    /* Listras escuras marchando horizontalmente a 30 px/s, 12 px de altura */
    int gw = gfx_w();
    float off = 24.0f * aurora_frac(s_aurora_now * 30.0f / 24.0f);
    unsigned k[4] = {dark_col, dark_col, dark_col, dark_col};
    gfx_alpha(0x80);
    for (int x = -24; x < gw + 24; x += 24) {
        float xy[8] = {
            (float)x + off, (float)y0,
            (float)x + off + 12.0f, (float)y0,
            (float)x + off - 12.0f, (float)(y0 + 12),
            (float)x + off, (float)(y0 + 12)
        };
        gfx_strip(xy, k, 4);
    }
}

static void techstep_draw_bg(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int top_h = (gh < 600) ? 84 : 138;
    int ticker_y = (gh < 600) ? (gh - 64) : 614;
    int ticker_bot = ticker_y + 26;
    int is_dbz = theme_is_dragonball();
    unsigned dark_col   = is_dbz ? 0x0A1633 : 0x0A0A0A;
    unsigned main_col   = is_dbz ? 0xFF6B00 : 0xFFD60A;
    unsigned ticker_col = is_dbz ? 0xFFD60A : 0xB8B8B0;
    unsigned short *pic = (techstep_ensure_init(is_dbz), s_techstep_pic);

    if (pic) {
        gfx_alpha(0x80);
        gfx_dither(0);
        gfx_hstrip(pic, 64, gfx_pix_h(), 0);
    } else {
        gfx_alpha(0x80);
        gfx_rect(0, 0, gw, top_h, dark_col);
        gfx_rect(0, top_h, gw, ticker_y - top_h, main_col);
        gfx_rect(0, ticker_y, gw, gh - ticker_y, dark_col);
    }

    techstep_hazard(top_h, dark_col);

    /* Régua técnica inferior + quadrado piscando a 174 BPM */
    int rx0 = compact ? (gw / 3) : 540;
    int rx1 = gw - (compact ? 24 : 64);
    int ry  = ticker_y - 20;
    if (rx1 > rx0 + 120) {
        gfx_alpha(0x80);
        gfx_rect(rx0, ry, rx1 - rx0, 2, dark_col);
        for (int tx = rx0; tx <= rx1; tx += 52) {
            gfx_rect(tx, ry - 8, 2, 8, dark_col);
        }
        if (aurora_frac(s_aurora_now * 174.0f / 60.0f) < 0.5f) {
            gfx_rect(rx1 - 10, ry - 20, 10, 10, dark_col);
        }
    }
#ifndef APP_VERSION
#define APP_VERSION "1.0.42"
#endif

    if (!compact) {
        gfx_text(&gfx_font_mono, rx0, ry + 4, "LIBRARY // PS2 HUB v" APP_VERSION, dark_col);
        const char *r_lbl = is_dbz ? "HD 720P // KI OVER 9000" : "HD 720P // 174 BPM";
        int rw = gfx_text_width(&gfx_font_mono, r_lbl);
        gfx_text(&gfx_font_mono, rx1 - rw, ry + 4, r_lbl, dark_col);
    }

    /* Faixa ticker industrial animada */
    const char *ticker = is_dbz
        ? "///   KAME HOUSE   ///   PS2 HUB v" APP_VERSION "   ///   DRAGON BALL   ///   KI OVER 9000   ///   SMB2 READY   "
        : "///   174 BPM   ///   PS2 HUB v" APP_VERSION "   ///   TECHSTEP   ///   SMB2 READY   ";
    int tw = gfx_text_width(&gfx_font_mono, ticker);
    if (tw > 0) {
        int off = ((int)(s_aurora_now * 48.0f)) % tw;
        gfx_scissor(0, ticker_y + 1, gw - 1, ticker_bot - 2);
        for (int x = -off; x < gw; x += tw) {
            gfx_text(&gfx_font_mono, x, ticker_y + 7, ticker, ticker_col);
        }
        gfx_scissor(0, 0, gw - 1, gh - 1);
    }
}

void theme_draw_techstep_sel(int x, int y, int w, int h, int is_sel, int front)
{
    unsigned dark_col = theme_is_dragonball() ? 0x0A1633 : 0x0A0A0A;
    int b = (aurora_frac(s_aurora_now * 174.0f / 60.0f) < 0.14f ? 5 : 0) + (12 * w / 256);
    gfx_alpha(0x80);
    if (!front) {
        gfx_rect(x + b, y + b, w, h, dark_col);
    } else if (is_sel) {
        gfx_rect(x - 2, y - 2, w + 4, 2, dark_col);
        gfx_rect(x - 2, y + h, w + 4, 2, dark_col);
        gfx_rect(x - 2, y, 2, h, dark_col);
        gfx_rect(x + w, y, 2, h, dark_col);
    }
}

void theme_draw_techstep_num(int num, int x, int y, int h, unsigned rgb)
{
    /* Desenha dígitos geométricos grandes estilo stencil/7-segmentos em marca d'água */
    static const unsigned char seg_mask[10] = {
        0x3F, /* 0 */
        0x06, /* 1 */
        0x5B, /* 2 */
        0x4F, /* 3 */
        0x66, /* 4 */
        0x6D, /* 5 */
        0x7D, /* 6 */
        0x07, /* 7 */
        0x7F, /* 8 */
        0x6F  /* 9 */
    };
    char buf[8];
    if (num < 0) num = 0;
    if (num > 999) num = 999;
    snprintf(buf, sizeof(buf), "%02d", num);

    int w = (h * 58) / 100;
    int t = (h * 18) / 100;
    if (t < 8) t = 8;
    int gap = w / 4;
    int half = h / 2;

    gfx_alpha(0x80);
    for (int i = 0; buf[i]; i++) {
        int d = buf[i] - '0';
        if (d < 0 || d > 9) continue;
        unsigned char m = seg_mask[d];
        int dx = x + i * (w + gap);
        if (m & 0x01) gfx_rect(dx, y, w, t, rgb);                       /* A: topo */
        if (m & 0x02) gfx_rect(dx + w - t, y, t, half + t / 2, rgb);     /* B: sup dir */
        if (m & 0x04) gfx_rect(dx + w - t, y + half - t / 2, t, half + t / 2, rgb); /* C: inf dir */
        if (m & 0x08) gfx_rect(dx, y + h - t, w, t, rgb);               /* D: base */
        if (m & 0x10) gfx_rect(dx, y + half - t / 2, t, half + t / 2, rgb); /* E: inf esq */
        if (m & 0x20) gfx_rect(dx, y, t, half + t / 2, rgb);             /* F: sup esq */
        if (m & 0x40) gfx_rect(dx, y + half - t / 2, w, t, rgb);         /* G: meio */
    }
}

static unsigned short *s_dragonball_pic = NULL;

static int s_dragonball_h = 0;

static void dragonball_col_cb(int x, int y, float *c, void *u)
{
    (void)x; (void)u;
    int gh = gfx_pix_h();
    float k = (gh > 1) ? ((float)y / (float)(gh - 1)) : 0.0f;
    /* Azul marinho profundo do gi (#050D24) até azul royal (#0E2761) */
    c[0] = aurora_mix(5.0f,  14.0f, k);
    c[1] = aurora_mix(13.0f, 39.0f, k);
    c[2] = aurora_mix(36.0f, 97.0f, k);
}

static void dragonball_ensure_init(void)
{
    int gh = gfx_pix_h();
    if (s_dragonball_pic && s_dragonball_h == gh) return;
    if (!s_dragonball_pic) s_dragonball_pic = (unsigned short *)memalign(64, 64 * GFX_H * 2);
    if (!s_dragonball_pic) return;
    gfx_fs_dither(s_dragonball_pic, 64, gh, dragonball_col_cb, NULL);
    SyncDCache(s_dragonball_pic, s_dragonball_pic + (64 * gh));
    s_dragonball_h = gh;
}

static void dragonball_draw_star(float cx, float cy, float r, unsigned col)
{
    /* Estrela de 4 pontas/diamante estilizada dentro da esfera */
    float xy[8] = {
        cx, cy - r,
        cx + r * 0.7f, cy,
        cx - r * 0.7f, cy,
        cx, cy + r
    };
    unsigned c[4] = {col, col, col, col};
    gfx_strip(xy, c, 4);
}

static void dragonball_draw_bg(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    float sy = (float)gh / (float)GFX_H;
    float sc_r = (gh < 600) ? 0.65f : 1.0f;
    dragonball_ensure_init();
    if (s_dragonball_pic) {
        gfx_alpha(0x80);
        gfx_dither(0);
        gfx_hstrip(s_dragonball_pic, 64, gfx_pix_h(), 0);
    } else {
        gfx_alpha(0x80);
        gfx_rect(0, 0, gw, gh, 0x08163A);
    }

    /* Esfera do Dragão de 4 Estrelas em marca d'água sutil no fundo direito */
    {
        float bx = (float)gw * 0.8125f, by = (float)gh * 0.50f;
        int r1 = (int)(130.0f * sc_r), r2 = (int)(108.0f * sc_r);
        gfx_alpha(0x1E);
        gfx_rrect((int)(bx - r1), (int)(by - r1), r1 * 2, r1 * 2, r1, 0xFF6B00, 0xFFB400);
        gfx_alpha(0x28);
        gfx_rrect((int)(bx - r2), (int)(by - r2), r2 * 2, r2 * 2, r2, 0xFFD60A, 0xFF6B00);
        /* Brilho especular superior esquerdo da esfera */
        gfx_alpha(0x32);
        gfx_rrect((int)(bx - 76.0f * sc_r), (int)(by - 88.0f * sc_r), (int)(58.0f * sc_r), (int)(30.0f * sc_r), (int)(15.0f * sc_r), 0xFFF2B2, 0xFFD60A);
        /* 4 estrelas vermelhas da esfera do vovô Gohan */
        gfx_alpha(0x40);
        dragonball_draw_star(bx - 36.0f * sc_r, by - 26.0f * sc_r, 14.0f * sc_r, 0xD82800);
        dragonball_draw_star(bx + 36.0f * sc_r, by - 26.0f * sc_r, 14.0f * sc_r, 0xD82800);
        dragonball_draw_star(bx - 36.0f * sc_r, by + 34.0f * sc_r, 14.0f * sc_r, 0xD82800);
        dragonball_draw_star(bx + 36.0f * sc_r, by + 34.0f * sc_r, 14.0f * sc_r, 0xD82800);
    }

    /* 60 faíscas de Ki douradas e laranjas subindo continuamente */
    for (int i = 0; i < 60; i++) {
        float speed = 0.08f + aurora_rnd(i, 3) * 0.14f;
        float py = 1.0f - aurora_frac(aurora_rnd(i, 5) + s_aurora_now * speed);
        float px = aurora_rnd(i, 8) * gw + aurora_fsin(s_aurora_now * 1.4f + (float)i) * 14.0f;
        float pulse = 0.45f + 0.55f * fabsf(aurora_fsin(s_aurora_now * (0.8f + aurora_rnd(i, 7)) + (float)i));
        int sz = (i % 5 == 0) ? 3 : 2;
        unsigned col = (i % 3 == 0) ? 0xFFD60A : ((i % 3 == 1) ? 0xFF7A18 : 0x5CB8FF);
        gfx_alpha((int)(0x80 * 0.65f * pulse));
        gfx_rect((int)px, (int)(py * (float)(gh - 30)), sz, sz + 2, col);
    }

    /* Ondas de Ki aditivas em Laranja Kame, Dourado SSJ e Azul Ki */
    aurora_lights_on();
    static const struct { unsigned c, hot; float y, h, a; } ki[3] = {
        {0xFF6B00, 0xFFB84D, 628.0f, 410.0f, 0.58f},
        {0xFFB400, 0xFFE866, 650.0f, 340.0f, 0.44f},
        {0x1A6BFF, 0x6EC2FF, 588.0f, 390.0f, 0.48f}
    };
    for (int ci = 0; ci < 3; ci++) {
        static float ys[4][65], xy[260];
        static unsigned cs[4][65], sc[130];
        for (int n = 0; n < 65; n++) {
            float x = (float)n * (float)gw / 64.0f;
            float wob = aurora_fsin(x * 0.0046f + s_aurora_now * 0.34f + ci * 2.0f)
                      + 0.5f * aurora_fsin(x * 0.012f - s_aurora_now * 0.24f + ci)
                      + 0.25f * aurora_fsin(x * 0.030f + s_aurora_now * 0.55f);
            float hh = ki[ci].h * sy * (0.72f + 0.28f * aurora_fsin(x * 0.008f + s_aurora_now * 0.2f + ci * 3));
            float surge = 0.5f + 0.5f * aurora_fsin(x * 0.015f - s_aurora_now * 0.7f + ci * 2);
            float a = ki[ci].a * (0.32f + 0.68f * surge * surge);
            float yb = (ki[ci].y + wob * 42.0f) * sy;
            ys[0][n] = yb - hh;
            ys[1][n] = yb - hh * 0.30f;
            ys[2][n] = yb - hh * 0.08f;
            ys[3][n] = yb;
            cs[0][n] = cs[3][n] = 0;
            cs[1][n] = aurora_scale(ki[ci].c, a * 0.50f);
            cs[2][n] = aurora_scale(ki[ci].hot, a * 0.92f);
        }
        for (int b = 0; b < 3; b++) {
            for (int n = 0; n < 65; n++) {
                float x = (float)n * (float)gw / 64.0f;
                xy[4 * n]     = x;
                xy[4 * n + 1] = ys[b][n];
                xy[4 * n + 2] = x;
                xy[4 * n + 3] = ys[b + 1][n];
                sc[2 * n]     = cs[b][n];
                sc[2 * n + 1] = cs[b + 1][n];
            }
            gfx_strip(xy, sc, 130);
        }
    }
    aurora_lights_off();
}

static void dragonball_draw_chrome_overlay(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int top_h = (gh < 600) ? 84 : 134;
    int ticker_y = (gh < 600) ? (gh - 64) : 614;
    int footer_y = ticker_y + 26;

    /* Gradiente sutil escuro no topo para legibilidade do título sobre o wallpaper */
    gfx_alpha(0x55);
    gfx_grad(0, 0, gw, top_h, 0x050D22, 0x050D22, 1);

    /* Faixa ticker preta com bordas douradas (#FFD60A) + rodapé escuro */
    gfx_alpha(0x78);
    gfx_rect(0, ticker_y, gw, 26, 0x080A10);
    gfx_rect(0, footer_y, gw, gh - footer_y, 0x050A18);
    gfx_alpha(0x80);
    gfx_rect(0, ticker_y, gw, 2, 0xFFD60A);
    gfx_rect(0, footer_y - 2, gw, 2, 0xFFD60A);

    const char *ticker = "///   174 BPM   ///   PS2 HUB v" APP_VERSION "   ///   DRAGON BALL Z   ///   SMB2 READY   ";
    int tw = gfx_text_width(&gfx_font_mono, ticker);
    if (tw > 0) {
        int off = ((int)(s_aurora_now * 48.0f)) % tw;
        gfx_scissor(0, ticker_y + 2, gw - 1, footer_y - 3);
        for (int x = -off; x < gw; x += tw) {
            gfx_text(&gfx_font_mono, x, ticker_y + 7, ticker, 0xFFD60A);
        }
        gfx_scissor(0, 0, gw - 1, gh - 1);
    }
}

void theme_draw_bg(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    if (s_theme_has_bg_img && s_theme_bg_img) {
        if (s_theme_bg_w != gfx_pix_w() || s_theme_bg_h != gfx_pix_h()) {
            theme_load_bg_image(s_theme_bg_loaded_idx);
        }
        if (s_theme_has_bg_img && s_theme_bg_img) {
            gfx_alpha(0x80);
            gfx_dither(0);
            gfx_image_tiled(s_theme_bg_img, s_theme_bg_w, s_theme_bg_h, 0, 0);
        }
        if (theme_is_dragonball_z()) {
            dragonball_draw_chrome_overlay();
        }
    } else if (theme_is_dragonball()) {
        dragonball_draw_bg();
        dragonball_draw_chrome_overlay();
    } else if (theme_is_techstep_layout()) {
        techstep_draw_bg();
    } else if (theme_has_animated_bg()) {
        aurora_draw_sky(1.0f);
    } else {
        gfx_alpha(0x80);
        gfx_rect(0, 0, gw, gh, BG);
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

void theme_draw_ps_hint_icon(int key_icon, float cx, float cy, unsigned default_ring, unsigned default_icon)
{
    float rx[34], ry[34];
    for (int i = 0; i < 34; i++) {
        float ang = (float)i * (6.2831853f / 32.0f);
        rx[i] = cx + 12.0f * cosf(ang);
        ry[i] = cy + 12.0f * sinf(ang);
    }
    unsigned ring_col = default_ring;
    unsigned icon_col = default_icon;
    if (theme_is_dragonball_z()) {
        gfx_icon(UI_DISC_26, (int)cx - 13, (int)cy - 13, 0x384352);
        ring_col = 0x242C36;
        if (key_icon == UI_CROSS_14)         icon_col = 0x5F7CA8;
        else if (key_icon == UI_CIRCLE_14)   icon_col = 0xD63E46;
        else if (key_icon == UI_TRIANGLE_14) icon_col = 0x4FC1B0;
        else if (key_icon == UI_SQUARE_14)   icon_col = 0xD84C7A;
    } else if (theme_is_sly_cooper()) {
        ring_col = 0x00A2FF;
        if (key_icon == UI_CROSS_14)         icon_col = 0x38BDF8;
        else if (key_icon == UI_CIRCLE_14)   icon_col = 0xF87171;
        else if (key_icon == UI_TRIANGLE_14) icon_col = 0x4ADE80;
        else if (key_icon == UI_SQUARE_14)   icon_col = 0xC084FC;
    }
    gfx_stroke(rx, ry, 34, 1.2f, ring_col);
    gfx_icon(key_icon, (int)cx - 7, (int)cy - 7, icon_col);
}
