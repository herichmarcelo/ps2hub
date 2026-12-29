/*
 * store.c — Loja PS2 HUB (Interface NULD 720p HD com Visualização em Grade)
 *
 * Suporte aprimorado:
 *   1. Buffer de rede dinâmico e configurável (store_buffer_kb: 48..256 KB, padrão 128 KB).
 *   2. Paginação assíncrona (?page=N&limit=M) com detecção automática do fim da grade.
 *   3. Verificação de revisão (/catalogo.rev) com cache em disco persistente e modo offline.
 *   4. Cache LRU de capas limitado a 12 texturas ativas (libera as menos usadas).
 *   5. Robustez de rede com mensagens detalhadas de erro e auto-reconexão.
 *   6. Thread de segundo plano dedicada (PS2SDK EE) para garantir 60 FPS cravados.
 */

#include "ui/ui_text.h"
#include "ui/screens.h"
#include "ui/downloads.h"
#include "app.h"
#include "util/ini.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/cover.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "net/net_manager.h"
#include "net/http_client.h"
#include "fs/hdd_manager.h"
#include "irx/irx_modules.h"
#include "util/log.h"
#include "util/i18n.h"

#include <tamtypes.h>
#include <kernel.h>
#include <libpad.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <time.h>
#include <math.h>

extern void *_gp;
extern char g_boot_path[256];

/* ─── Categorias da Loja ───────────────────────────────────────────────────── */
typedef enum {
    CAT_PS2_GAMES = 0,
    CAT_PS1_GAMES,
    CAT_EMULATORS,
    CAT_HOMEBREW,
    CAT_THEMES,
    CAT_LANGUAGES,
    CAT_DOWNLOADS,
    CAT_COUNT
} StoreCatId;

typedef struct {
    const char *title;
    const char *code;
    int         icon_id;
    const char *desc;
} StoreCategory;

static const StoreCategory s_categories[CAT_COUNT] = {
    { "Jogos PS2",   "ps2",   UI_DVD_18,     "ISOs e backups PlayStation 2" },
    { "Jogos PS1",   "ps1",   UI_CD_18,      "Classicos PS1 / POPStarter" },
    { "Emuladores",  "emu",   UI_CHIP_18,    "RetroArch, NES, SNES, GBA" },
    { "Homebrew",    "brew",  UI_PLAY_18,    "Utilitarios e apps da comunidade" },
    { "Temas",       "theme", UI_SPARKLE_24, "Paletas e estilos visuais NULD" },
    { "Idiomas",     "lang",  UI_NET_18,     "Pacotes de traducao adicionais" },
    { "Downloads",   "dl",    UI_USB_18,     "Fila de downloads e pacotes" }
};

/* ─── Estrutura de Itens Dinâmicos do Catálogo ────────────────────────────── */
#define MAX_STORE_ITEMS 640

typedef struct {
    char id[36];
    char title[64];
    char author[32];
    char version[16];
    char category[24];
    char size[24];
    char desc[256];
    char download_url[160];
    char thumb_url[160];
    void *thumb_pixels;     /* Textura alinhada gerenciada pelo cache LRU */
    int  thumb_w;
    int  thumb_h;
    signed char thumb_loading; /* 0=nao, 1=carregando, -1=falha definitiva */
    unsigned char is_new;
} StoreItem;

static StoreItem s_items[MAX_STORE_ITEMS];
static int       s_items_count    = 0;
static int       s_catalog_total  = 0;
static int       s_current_page   = 1;
static int       s_has_more       = 0;

/* Revisão e Cache */
static char      s_catalog_rev[32]  = {0};
static char      s_cache_date[16]   = {0};
static int       s_loaded_from_cache = 0;
static int       s_is_offline       = 0;
static int       s_prev_net_state   = 0;
static int       s_sync_dispatched  = 0;

/* Buffer Dinâmico de Rede */
static char     *s_net_buf          = NULL;
static int       s_net_buf_sz       = 0;

/* ─── Cache LRU de Texturas de Capas (Máximo 12 capas) ─────────────────────── */
#define STORE_LRU_MAX_COVERS 12

typedef struct {
    int item_idx;
    unsigned short *pixels;
    int w;
    int h;
    u32 last_used_frame;
} StoreLruSlot;

static StoreLruSlot s_lru_slots[STORE_LRU_MAX_COVERS];

/* ─── Estado de Navegação da Loja ─────────────────────────────────────────── */
typedef enum {
    PANEL_SIDEBAR = 0,   /* Foco nas categorias à esquerda */
    PANEL_GRID    = 1    /* Foco na grade de itens à direita */
} StorePanel;

static StorePanel s_active_panel = PANEL_SIDEBAR;
static int        s_cat_idx      = 0;
static int        s_grid_sel     = 0;
static int        s_grid_top_row = 0;
static int        s_frame        = 0;

/* Modal de Detalhes do Item Selecionado */
static int        s_detail_open  = 0;
static StoreItem *s_detail_item  = NULL;

/* Feedback Toast */
static char       s_toast[160]   = {0};
static int        s_toast_cnt    = 0;

/* Grade: 3 Colunas x 2 Linhas visíveis (6 itens por tela) */
#define GCOLS 3
#define GROWS 2
#define TILE_W 278
#define TILE_H 216
#define TILE_SPACING_X 18
#define TILE_SPACING_Y 16
#define GRID_X0 336
#define GRID_Y0 152

/* ─── Thread de Segundo Plano da Loja (PS2SDK EE) ─────────────────────────── */
static u8 s_store_th_stack[64 * 1024] __attribute__((aligned(16)));
static int s_store_tid  = -1;
static int s_store_sema = -1;
static int s_lru_sema   = -1;
static volatile int s_store_th_running = 0;
static volatile int s_store_th_stop = 0;

typedef enum {
    CMD_STORE_IDLE = 0,
    CMD_STORE_CHECK_REV_AND_SYNC, /* Checa /catalogo.rev; se mudou, baixa página 1 */
    CMD_STORE_FORCE_SYNC,         /* Força download da página 1 (quando usuário aperta △) */
    CMD_STORE_FETCH_PAGE,         /* Baixa a próxima página do catálogo */
    CMD_STORE_FETCH_THUMB         /* Baixa 1 thumbnail para o cache LRU */
} StoreThreadCmd;

static volatile StoreThreadCmd s_pending_cmd    = CMD_STORE_IDLE;
static volatile int            s_cmd_page       = 1;
static volatile int            s_cmd_thumb_idx  = -1;
static volatile int            s_cmd_busy       = 0;

/* ─── Declarações Prévia de Funções ───────────────────────────────────────── */
static void store_lru_clear(void);
static void parse_json_catalog(const char *json, int len, int append_mode);
static void store_ensure_net_buf(void);
static void store_build_page_url(char *out_url, int max_len, int page, int page_size);
static void store_build_rev_url(char *out_url, int max_len);
static const char *store_get_cache_dir(void);
static int  store_load_cache(void);
static void store_save_cache(const char *json_data, int json_len);
static void store_start_worker_thread(void);
static void store_dispatch_cmd(StoreThreadCmd cmd);
static void store_sync_server(void);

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

/* ─── Gerenciamento do Cache LRU de Capas ──────────────────────────────────── */

static void store_lru_clear(void)
{
    if (s_lru_sema >= 0) WaitSema(s_lru_sema);
    for (int i = 0; i < STORE_LRU_MAX_COVERS; i++) {
        if (s_lru_slots[i].pixels) {
            free(s_lru_slots[i].pixels);
            s_lru_slots[i].pixels = NULL;
        }
        s_lru_slots[i].item_idx = -1;
        s_lru_slots[i].last_used_frame = 0;
    }
    for (int i = 0; i < s_items_count; i++) {
        s_items[i].thumb_pixels = NULL;
    }
    if (s_lru_sema >= 0) SignalSema(s_lru_sema);
}

static unsigned short *store_lru_get(int item_idx, int *out_w, int *out_h)
{
    if (item_idx < 0 || item_idx >= s_items_count) return NULL;
    if (s_lru_sema >= 0) WaitSema(s_lru_sema);
    unsigned short *found = NULL;
    for (int i = 0; i < STORE_LRU_MAX_COVERS; i++) {
        if (s_lru_slots[i].item_idx == item_idx && s_lru_slots[i].pixels) {
            s_lru_slots[i].last_used_frame = s_frame;
            if (out_w) *out_w = s_lru_slots[i].w;
            if (out_h) *out_h = s_lru_slots[i].h;
            found = s_lru_slots[i].pixels;
            break;
        }
    }
    if (s_lru_sema >= 0) SignalSema(s_lru_sema);
    return found;
}

static void store_lru_put(int item_idx, unsigned short *pixels, int w, int h)
{
    if (item_idx < 0 || !pixels) return;
    if (s_lru_sema >= 0) WaitSema(s_lru_sema);

    /* 1. Procura se já está no cache */
    for (int i = 0; i < STORE_LRU_MAX_COVERS; i++) {
        if (s_lru_slots[i].item_idx == item_idx) {
            if (s_lru_slots[i].pixels && s_lru_slots[i].pixels != pixels) {
                free(s_lru_slots[i].pixels);
            }
            s_lru_slots[i].pixels = pixels;
            s_lru_slots[i].w = w;
            s_lru_slots[i].h = h;
            s_lru_slots[i].last_used_frame = s_frame;
            s_items[item_idx].thumb_pixels = pixels;
            if (s_lru_sema >= 0) SignalSema(s_lru_sema);
            return;
        }
    }

    /* 2. Procura slot vazio */
    int victim = -1;
    for (int i = 0; i < STORE_LRU_MAX_COVERS; i++) {
        if (!s_lru_slots[i].pixels || s_lru_slots[i].item_idx == -1) {
            victim = i;
            break;
        }
    }

    /* 3. Se cheio, descarta o Menos Recentemente Usado (LRU) */
    if (victim < 0) {
        victim = 0;
        u32 oldest_frame = s_lru_slots[0].last_used_frame;
        for (int i = 1; i < STORE_LRU_MAX_COVERS; i++) {
            if (s_lru_slots[i].last_used_frame < oldest_frame) {
                oldest_frame = s_lru_slots[i].last_used_frame;
                victim = i;
            }
        }
        if (s_lru_slots[victim].pixels) {
            int old_idx = s_lru_slots[victim].item_idx;
            if (old_idx >= 0 && old_idx < s_items_count) {
                s_items[old_idx].thumb_pixels = NULL;
            }
            free(s_lru_slots[victim].pixels);
            s_lru_slots[victim].pixels = NULL;
        }
    }

    s_lru_slots[victim].item_idx = item_idx;
    s_lru_slots[victim].pixels = pixels;
    s_lru_slots[victim].w = w;
    s_lru_slots[victim].h = h;
    s_lru_slots[victim].last_used_frame = s_frame;
    s_items[item_idx].thumb_pixels = pixels;

    if (s_lru_sema >= 0) SignalSema(s_lru_sema);
}

/* ─── Filtro de Categoria e Acesso aos Itens ──────────────────────────────── */

static int item_matches_cat(const StoreItem *it, StoreCatId cat)
{
    if (!it) return 0;
    const char *c = it->category;
    switch (cat) {
        case CAT_PS2_GAMES:
            return (strcasecmp(c, "Jogos PS2") == 0 ||
                    strcasecmp(c, "PS2") == 0 ||
                    strcasecmp(c, "ps2") == 0 ||
                    strcasecmp(c, "game") == 0 ||
                    strcasecmp(c, "games") == 0 ||
                    strcasecmp(c, "jogos") == 0 ||
                    strcasecmp(c, "jogos_ps2") == 0);
        case CAT_PS1_GAMES:
            return (strcasecmp(c, "Jogos PS1") == 0 ||
                    strcasecmp(c, "PS1") == 0 ||
                    strcasecmp(c, "ps1") == 0 ||
                    strcasecmp(c, "popstarter") == 0 ||
                    strcasecmp(c, "pops") == 0 ||
                    strcasecmp(c, "jogos_ps1") == 0);
        case CAT_EMULATORS:
            return (strcasecmp(c, "Emuladores") == 0 ||
                    strcasecmp(c, "Emulador") == 0 ||
                    strcasecmp(c, "emu") == 0 ||
                    strcasecmp(c, "emulators") == 0 ||
                    strcasecmp(c, "emulator") == 0);
        case CAT_HOMEBREW:
            return (strcasecmp(c, "Homebrew") == 0 ||
                    strcasecmp(c, "Ferramentas") == 0 ||
                    strcasecmp(c, "Apps") == 0 ||
                    strcasecmp(c, "app") == 0 ||
                    strcasecmp(c, "brew") == 0 ||
                    strcasecmp(c, "util") == 0 ||
                    strcasecmp(c, "tools") == 0);
        case CAT_THEMES:
            return (strcasecmp(c, "Temas") == 0 ||
                    strcasecmp(c, "Tema") == 0 ||
                    strcasecmp(c, "theme") == 0 ||
                    strcasecmp(c, "themes") == 0);
        case CAT_LANGUAGES:
            return (strcasecmp(c, "Idiomas") == 0 ||
                    strcasecmp(c, "Idioma") == 0 ||
                    strcasecmp(c, "lang") == 0 ||
                    strcasecmp(c, "languages") == 0 ||
                    strcasecmp(c, "language") == 0);
        case CAT_DOWNLOADS:
            return 0;
        default:
            return 0;
    }
}

static int get_active_cat_count(void)
{
    if (s_cat_idx == CAT_DOWNLOADS)
        return downloads_get_count();

    int count = 0;
    for (int i = 0; i < s_items_count; i++) {
        if (item_matches_cat(&s_items[i], s_cat_idx))
            count++;
    }
    return count;
}

static int get_active_cat_item_idx(int target_idx)
{
    if (target_idx < 0) return -1;
    int curr = 0;
    for (int i = 0; i < s_items_count; i++) {
        if (item_matches_cat(&s_items[i], s_cat_idx)) {
            if (curr == target_idx)
                return i;
            curr++;
        }
    }
    return -1;
}

static StoreItem *get_active_cat_item(int target_idx)
{
    int idx = get_active_cat_item_idx(target_idx);
    if (idx >= 0 && idx < s_items_count)
        return &s_items[idx];
    return NULL;
}

/* ─── Helpers de Extração JSON ────────────────────────────────────────────── */

static void extract_json_str(const char *obj_start, const char *obj_end, const char *key, char *dest, int dest_sz)
{
    char pattern[40];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *k = strstr(obj_start, pattern);
    if (!k || k >= obj_end) return;

    const char *colon = strchr(k + strlen(pattern), ':');
    if (!colon || colon >= obj_end) return;

    const char *v = colon + 1;
    while (v < obj_end && (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n')) v++;
    if (v >= obj_end) return;

    if (*v == '\"') {
        v++;
        const char *end = strchr(v, '\"');
        if (end && end <= obj_end) {
            int len = end - v;
            if (len >= dest_sz) len = dest_sz - 1;
            strncpy(dest, v, len);
            dest[len] = '\0';
        }
    }
}

static void extract_json_size(const char *obj_start, const char *obj_end, char *dest, int dest_sz)
{
    const char *keys[] = { "tamanho", "size", NULL };
    for (int i = 0; keys[i]; i++) {
        char pattern[40];
        snprintf(pattern, sizeof(pattern), "\"%s\"", keys[i]);
        const char *k = strstr(obj_start, pattern);
        if (!k || k >= obj_end) continue;

        const char *colon = strchr(k + strlen(pattern), ':');
        if (!colon || colon >= obj_end) continue;

        const char *v = colon + 1;
        while (v < obj_end && (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n')) v++;
        if (v >= obj_end) continue;

        if (*v == '\"') {
            v++;
            const char *end = strchr(v, '\"');
            if (end && end <= obj_end) {
                int len = end - v;
                if (len >= dest_sz) len = dest_sz - 1;
                strncpy(dest, v, len);
                dest[len] = '\0';
                return;
            }
        } else if (*v >= '0' && *v <= '9') {
            unsigned long long bytes = 0;
            while (v < obj_end && (*v >= '0' && *v <= '9')) {
                bytes = bytes * 10 + (*v - '0');
                v++;
            }
            if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
                snprintf(dest, dest_sz, "%.1f GB", (float)bytes / (1024.0f * 1024.0f * 1024.0f));
            } else if (bytes >= 1024ULL * 1024ULL) {
                snprintf(dest, dest_sz, "%.1f MB", (float)bytes / (1024.0f * 1024.0f));
            } else if (bytes >= 1024ULL) {
                snprintf(dest, dest_sz, "%llu KB", bytes / 1024ULL);
            } else if (bytes > 0) {
                snprintf(dest, dest_sz, "%llu B", bytes);
            } else {
                snprintf(dest, dest_sz, "—");
            }
            return;
        }
    }
}

/* ─── Normalização e Parsing do Catálogo JSON ─────────────────────────────── */

static void parse_json_catalog(const char *json, int len, int append_mode)
{
    (void)len;
    if (!json) return;

    if (!append_mode) {
        store_lru_clear();
        s_items_count = 0;
    }

    /* 1. Campos de paginação do servidor novo */
    const char *total_k = strstr(json, "\"total\"");
    if (total_k) {
        const char *col = strchr(total_k + 7, ':');
        if (col) {
            s_catalog_total = atoi(col + 1);
        }
    }

    const char *page_k = strstr(json, "\"pagina\"");
    if (!page_k) page_k = strstr(json, "\"page\"");
    if (page_k) {
        const char *col = strchr(page_k + 6, ':');
        if (col) {
            s_current_page = atoi(col + 1);
        }
    }

    const char *hasmore_k = strstr(json, "\"tem_mais\"");
    if (!hasmore_k) hasmore_k = strstr(json, "\"has_more\"");
    if (hasmore_k) {
        const char *col = strchr(hasmore_k + 8, ':');
        if (col) {
            while (*col == ':' || *col == ' ' || *col == '\t') col++;
            s_has_more = (strncmp(col, "true", 4) == 0);
        }
    }

    /* 2. Localiza início dos itens */
    const char *p = strstr(json, "\"itens\"");
    if (!p) p = strstr(json, "\"items\"");
    if (!p) p = strstr(json, "\"catalogo\"");
    if (!p) p = json;

    const char *arr = strchr(p, '[');
    if (arr) p = arr + 1;

    while ((p = strchr(p, '{')) != NULL && s_items_count < MAX_STORE_ITEMS) {
        const char *obj_start = p + 1;
        const char *obj_end = strchr(obj_start, '}');
        if (!obj_end) break;

        char temp_id[36] = {0};
        extract_json_str(obj_start, obj_end, "id", temp_id, sizeof(temp_id));
        if (temp_id[0] == '\0') extract_json_str(obj_start, obj_end, "slug", temp_id, sizeof(temp_id));

        /* Evita itens duplicados ao anexar páginas */
        if (temp_id[0] != '\0') {
            int exists = 0;
            for (int e = 0; e < s_items_count; e++) {
                if (strcmp(s_items[e].id, temp_id) == 0) {
                    exists = 1;
                    break;
                }
            }
            if (exists) {
                p = obj_end + 1;
                continue;
            }
        }

        StoreItem *item = &s_items[s_items_count];
        memset(item, 0, sizeof(StoreItem));
        snprintf(item->id, sizeof(item->id), "%s", temp_id);

        extract_json_str(obj_start, obj_end, "nome", item->title, sizeof(item->title));
        if (item->title[0] == '\0') extract_json_str(obj_start, obj_end, "name", item->title, sizeof(item->title));
        if (item->title[0] == '\0') extract_json_str(obj_start, obj_end, "title", item->title, sizeof(item->title));

        extract_json_str(obj_start, obj_end, "autor", item->author, sizeof(item->author));
        if (item->author[0] == '\0') extract_json_str(obj_start, obj_end, "author", item->author, sizeof(item->author));

        extract_json_str(obj_start, obj_end, "versao", item->version, sizeof(item->version));
        if (item->version[0] == '\0') extract_json_str(obj_start, obj_end, "version", item->version, sizeof(item->version));

        extract_json_str(obj_start, obj_end, "categoria", item->category, sizeof(item->category));
        if (item->category[0] == '\0') extract_json_str(obj_start, obj_end, "tipo", item->category, sizeof(item->category));
        if (item->category[0] == '\0') extract_json_str(obj_start, obj_end, "category", item->category, sizeof(item->category));
        if (item->category[0] == '\0') extract_json_str(obj_start, obj_end, "type", item->category, sizeof(item->category));

        extract_json_str(obj_start, obj_end, "descricao", item->desc, sizeof(item->desc));
        if (item->desc[0] == '\0') extract_json_str(obj_start, obj_end, "description", item->desc, sizeof(item->desc));
        if (item->desc[0] == '\0') extract_json_str(obj_start, obj_end, "desc", item->desc, sizeof(item->desc));

        extract_json_str(obj_start, obj_end, "url", item->download_url, sizeof(item->download_url));
        if (item->download_url[0] == '\0') extract_json_str(obj_start, obj_end, "download_url", item->download_url, sizeof(item->download_url));

        extract_json_str(obj_start, obj_end, "capa", item->thumb_url, sizeof(item->thumb_url));
        if (item->thumb_url[0] == '\0') extract_json_str(obj_start, obj_end, "cover", item->thumb_url, sizeof(item->thumb_url));
        if (item->thumb_url[0] == '\0') extract_json_str(obj_start, obj_end, "thumb", item->thumb_url, sizeof(item->thumb_url));
        if (item->thumb_url[0] == '\0') extract_json_str(obj_start, obj_end, "image", item->thumb_url, sizeof(item->thumb_url));

        extract_json_size(obj_start, obj_end, item->size, sizeof(item->size));

        /* Normalização de URLs para Servidor Local / LAN */
        const LauncherConfig *cfg = ini_get();
        if (cfg && cfg->store_repo_type == 1) {
            const char *srv_ip = cfg->store_server_ip[0] ? cfg->store_server_ip : "192.168.1.100";
            int srv_port = cfg->store_server_port > 0 ? cfg->store_server_port : 8080;

            if (item->thumb_url[0] == '\0' && item->id[0] != '\0') {
                char id_slug[36];
                snprintf(id_slug, sizeof(id_slug), "%s", item->id);
                snprintf(item->thumb_url, sizeof(item->thumb_url), "http://%s:%d/cover/%s.png", srv_ip, srv_port, id_slug);
            }

            #define NORMALIZE_LOCAL_URL(field) do { \
                if (field[0] == '/') { \
                    char tmp[160]; \
                    snprintf(tmp, sizeof(tmp), "http://%s:%d%s", srv_ip, srv_port, field); \
                    snprintf(field, sizeof(field), "%s", tmp); \
                } else if (strncmp(field, "http://localhost:", 17) == 0 || \
                           strncmp(field, "http://127.0.0.1:", 17) == 0) { \
                    const char *slash = strchr(field + 17, '/'); \
                    char tmp[160]; \
                    snprintf(tmp, sizeof(tmp), "http://%s:%d%s", srv_ip, srv_port, slash ? slash : "/"); \
                    snprintf(field, sizeof(field), "%s", tmp); \
                } \
            } while(0)

            NORMALIZE_LOCAL_URL(item->download_url);
            NORMALIZE_LOCAL_URL(item->thumb_url);

            #undef NORMALIZE_LOCAL_URL
        }

        if (item->title[0] != '\0') {
            s_items_count++;
        }
        p = obj_end + 1;
    }

    if (s_catalog_total <= 0 || !total_k) {
        s_catalog_total = s_items_count;
        s_has_more = 0;
        s_current_page = 1;
    }
}

/* ─── Gerenciamento do Buffer de Rede Configurável ────────────────────────── */

static void store_ensure_net_buf(void)
{
    if (s_net_buf) return;

    const LauncherConfig *cfg = ini_get();
    int kb = (cfg && cfg->store_buffer_kb >= 48 && cfg->store_buffer_kb <= 256)
             ? cfg->store_buffer_kb : 128;

    s_net_buf_sz = kb * 1024;
    s_net_buf = (char *)malloc(s_net_buf_sz);

    if (!s_net_buf) {
        log_warn("Store: malloc falhou para %d KB, caindo para 48 KB", kb);
        s_net_buf_sz = 48 * 1024;
        s_net_buf = (char *)malloc(s_net_buf_sz);
        if (s_net_buf) {
            snprintf(s_toast, sizeof(s_toast), "Aviso: Memoria reduzida (buffer 48 KB)");
            s_toast_cnt = 180;
        } else {
            log_error("Store: falha critica de alocacao do buffer de rede");
        }
    } else {
        log_info("Store: buffer de rede alocado (%d KB)", s_net_buf_sz / 1024);
    }
}

void store_cleanup(void)
{
    /* Encerra a thread de trabalho se ativa */
    if (s_store_th_running) {
        s_store_th_stop = 1;
        if (s_store_sema >= 0) {
            SignalSema(s_store_sema);
        }
        int wait_cycles = 0;
        while (s_store_th_running && wait_cycles < 20) {
            RotateThreadReadyQueue(0x49);
            usleep(10000);
            wait_cycles++;
        }
        if (s_store_tid >= 0) {
            TerminateThread(s_store_tid);
            DeleteThread(s_store_tid);
            s_store_tid = -1;
        }
    }

    if (s_store_sema >= 0) {
        DeleteSema(s_store_sema);
        s_store_sema = -1;
    }

    if (s_lru_sema >= 0) {
        DeleteSema(s_lru_sema);
        s_lru_sema = -1;
    }

    s_store_th_running = 0;
    s_cmd_busy = 0;
    s_pending_cmd = CMD_STORE_IDLE;

    /* Libera buffer de rede */
    if (s_net_buf) {
        free(s_net_buf);
        s_net_buf = NULL;
        s_net_buf_sz = 0;
        log_info("Store: buffer de rede liberado");
    }

    /* Libera texturas do cache LRU */
    store_lru_clear();
}

/* ─── Cache em Disco do Catálogo e Revisão ────────────────────────────────── */

static const char *store_get_cache_dir(void)
{
    static char s_cache_dir[64] = {0};
    if (s_cache_dir[0] != '\0') return s_cache_dir;

    /* 1. Emulador PCSX2 / Dev host: detectado diretamente via g_boot_path ou host:launcher.ini */
    if (strncmp(g_boot_path, "host:", 5) == 0 || strncmp(g_boot_path, "host0:", 6) == 0) {
        snprintf(s_cache_dir, sizeof(s_cache_dir), "host:");
        log_info("Store: cache em disco configurado em host:");
        return s_cache_dir;
    }

    FILE *test_host = fopen("host:launcher.ini", "r");
    if (test_host) {
        fclose(test_host);
        snprintf(s_cache_dir, sizeof(s_cache_dir), "host:");
        log_info("Store: cache em disco detectado em host:");
        return s_cache_dir;
    }

    /* 2. Se o HDD interno estiver montado e pronto */
    if (hdd_manager_get_state() == HDD_STATE_READY) {
        snprintf(s_cache_dir, sizeof(s_cache_dir), "hdd0:+OPL/PS2_HUB");
        log_info("Store: cache em disco configurado no HDD (+OPL/PS2_HUB)");
        return s_cache_dir;
    }

    /* 3. Se bootou de dispositivo USB mass: */
    if (strncmp(g_boot_path, "mass:", 5) == 0 || strncmp(g_boot_path, "mass0:", 6) == 0) {
        snprintf(s_cache_dir, sizeof(s_cache_dir), "mass:/PS2_HUB");
        log_info("Store: cache em disco configurado no USB (mass:/PS2_HUB)");
        return s_cache_dir;
    }

    /* 4. Fallback universal e seguro: Memory Card mc0: */
    snprintf(s_cache_dir, sizeof(s_cache_dir), "mc0:/SYS-CONF");
    log_info("Store: cache em disco configurado no Memory Card (mc0:/SYS-CONF)");
    return s_cache_dir;
}

static void store_save_cache(const char *json_data, int json_len)
{
    if (!json_data || json_len <= 0) return;

    const char *dir = store_get_cache_dir();
    if (strncmp(dir, "hdd0:", 5) == 0 || strncmp(dir, "mass:", 5) == 0) {
        mkdir(dir, 0777);
    }

    char path_json[160], path_meta[160];
    if (strcmp(dir, "host:") == 0) {
        snprintf(path_json, sizeof(path_json), "host:catalog_cache.json");
        snprintf(path_meta, sizeof(path_meta), "host:catalog_cache.meta");
    } else {
        snprintf(path_json, sizeof(path_json), "%s/catalog_cache.json", dir);
        snprintf(path_meta, sizeof(path_meta), "%s/catalog_cache.meta", dir);
    }

    FILE *fj = fopen(path_json, "wb");
    if (fj) {
        fwrite(json_data, 1, json_len, fj);
        fclose(fj);
    }

    FILE *fm = fopen(path_meta, "w");
    if (fm) {
        const LauncherConfig *cfg = ini_get();
        time_t t = time(NULL);
        struct tm *tm_info = localtime(&t);
        char date_str[16] = "22/11";
        if (tm_info) {
            snprintf(date_str, sizeof(date_str), "%02d/%02d", tm_info->tm_mday, tm_info->tm_mon + 1);
        }
        fprintf(fm, "rev=%s\n", s_catalog_rev[0] ? s_catalog_rev : "1");
        fprintf(fm, "date=%s\n", date_str);
        fprintf(fm, "origin=%d:%s:%d\n", cfg->store_repo_type, cfg->store_server_ip, cfg->store_server_port);
        fprintf(fm, "total=%d\n", s_catalog_total);
        fclose(fm);
        snprintf(s_cache_date, sizeof(s_cache_date), "%s", date_str);
    }
}

static int store_load_cache(void)
{
    const char *dir = store_get_cache_dir();
    char path_json[160], path_meta[160];
    if (strcmp(dir, "host:") == 0) {
        snprintf(path_json, sizeof(path_json), "host:catalog_cache.json");
        snprintf(path_meta, sizeof(path_meta), "host:catalog_cache.meta");
    } else {
        snprintf(path_json, sizeof(path_json), "%s/catalog_cache.json", dir);
        snprintf(path_meta, sizeof(path_meta), "%s/catalog_cache.meta", dir);
    }

    log_info("Store: verificando cache em %s...", path_meta);
    FILE *fm = fopen(path_meta, "r");
    if (!fm) {
        log_info("Store: nenhum cache previo encontrado em disco");
        return 0;
    }

    char line[128];
    char meta_rev[32] = {0};
    char meta_date[16] = {0};
    char meta_origin[64] = {0};

    while (fgets(line, sizeof(line), fm)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        char *nl = strchr(v, '\r'); if (nl) *nl = '\0';
        nl = strchr(v, '\n'); if (nl) *nl = '\0';

        if (strcmp(k, "rev") == 0) snprintf(meta_rev, sizeof(meta_rev), "%s", v);
        else if (strcmp(k, "date") == 0) snprintf(meta_date, sizeof(meta_date), "%s", v);
        else if (strcmp(k, "origin") == 0) snprintf(meta_origin, sizeof(meta_origin), "%s", v);
    }
    fclose(fm);

    /* Valida se a origem do cache corresponde à configuração atual */
    const LauncherConfig *cfg = ini_get();
    char cur_origin[64];
    snprintf(cur_origin, sizeof(cur_origin), "%d:%s:%d",
             cfg->store_repo_type, cfg->store_server_ip, cfg->store_server_port);

    if (strcmp(meta_origin, cur_origin) != 0) {
        log_info("Store: mudanca de origem detectada. Limpando cache antigo.");
        unlink(path_json);
        unlink(path_meta);
        return 0;
    }

    FILE *fj = fopen(path_json, "rb");
    if (!fj) return 0;

    fseek(fj, 0, SEEK_END);
    long sz = ftell(fj);
    fseek(fj, 0, SEEK_SET);

    store_ensure_net_buf();
    if (!s_net_buf || sz <= 0 || sz >= s_net_buf_sz) {
        fclose(fj);
        return 0;
    }

    int rd = fread(s_net_buf, 1, sz, fj);
    fclose(fj);
    if (rd > 0) {
        s_net_buf[rd] = '\0';
        snprintf(s_catalog_rev, sizeof(s_catalog_rev), "%s", meta_rev);
        snprintf(s_cache_date, sizeof(s_cache_date), "%s", meta_date[0] ? meta_date : "22/11");
        s_items_count = 0;
        parse_json_catalog(s_net_buf, rd, 0);
        s_loaded_from_cache = 1;
        log_info("Store: cache carregado (%d itens, rev=%s, data=%s)", s_items_count, s_catalog_rev, s_cache_date);
        return 1;
    }
    return 0;
}

/* ─── Construção de URLs com Paginação e Revisão ──────────────────────────── */

static void store_build_page_url(char *out_url, int max_len, int page, int page_size)
{
    const LauncherConfig *cfg = ini_get();
    if (cfg && cfg->store_repo_type == 1) {
        /* Servidor Local LAN */
        const char *ip = (cfg->store_server_ip[0]) ? cfg->store_server_ip : "192.168.1.100";
        int port = (cfg->store_server_port > 0) ? cfg->store_server_port : 8080;
        const char *api = (cfg->store_api_path[0]) ? cfg->store_api_path : "/catalogo.json";
        const char *sep = strchr(api, '?') ? "&" : "?";
        if (api[0] == '/') {
            snprintf(out_url, max_len, "http://%s:%d%s%spage=%d&limit=%d", ip, port, api, sep, page, page_size);
        } else {
            snprintf(out_url, max_len, "http://%s:%d/%s%spage=%d&limit=%d", ip, port, api, sep, page, page_size);
        }
    } else if (cfg && cfg->store_repo_type == 2 && cfg->catalog_url[0]) {
        /* Personalizado */
        const char *sep = strchr(cfg->catalog_url, '?') ? "&" : "?";
        snprintf(out_url, max_len, "%.200s%spage=%d&limit=%d", cfg->catalog_url, sep, page, page_size);
    } else {
        /* Oficial GitHub CDN (estático) */
        snprintf(out_url, max_len, "https://raw.githubusercontent.com/ps2homebrew/store-repo/main/catalog.json");
    }
}

static void store_build_rev_url(char *out_url, int max_len)
{
    const LauncherConfig *cfg = ini_get();
    if (cfg && cfg->store_repo_type == 1) {
        const char *ip = (cfg->store_server_ip[0]) ? cfg->store_server_ip : "192.168.1.100";
        int port = (cfg->store_server_port > 0) ? cfg->store_server_port : 8080;
        snprintf(out_url, max_len, "http://%s:%d/catalogo.rev", ip, port);
    } else if (cfg && cfg->store_repo_type == 2 && cfg->catalog_url[0]) {
        snprintf(out_url, max_len, "%.200s.rev", cfg->catalog_url);
    } else {
        snprintf(out_url, max_len, "https://raw.githubusercontent.com/ps2homebrew/store-repo/main/catalog.rev");
    }
}

/* ─── Download e Processamento de Capa Pequena / Thumbnail ─────────────────── */

static void store_fetch_thumb(int item_idx)
{
    if (item_idx < 0 || item_idx >= s_items_count) return;
    StoreItem *item = &s_items[item_idx];
    if (!item || item->thumb_pixels || item->thumb_loading) return;
    if (!item->thumb_url[0] || !net_manager_is_connected()) return;

    item->thumb_loading = 1;

    static unsigned char img_buf[68 * 1024]; /* Limite de segurança de 64 KB */
    int body_off = 0, body_len = 0;
    int status = http_get_url(item->thumb_url, (char *)img_buf, sizeof(img_buf) - 1, &body_off, &body_len);

    /* Limita o tamanho aceito da imagem (recusar > 64 KB) */
    if (status == 200 && body_len > 0 && body_len <= 64 * 1024) {
        int iw = 0, ih = 0;
        unsigned char *rgb = cover_rgb(img_buf + body_off, body_len, &iw, &ih);
        if (rgb) {
            /* Limita dimensões a <= 256 px */
            if (iw > 256 || ih > 256) {
                log_warn("Store: capa de '%s' rejeitada por exceder 256px (%dx%d)", item->title, iw, ih);
                free(rgb);
                item->thumb_loading = -1;
                return;
            }
            free(rgb);
        }

        unsigned short *big_px = (unsigned short *)memalign(64, COVER_W * COVER_H * 2);
        unsigned short *sml_px = (unsigned short *)memalign(64, COVER_SW * COVER_SH * 2);
        if (big_px && sml_px) {
            if (cover_from_image(img_buf + body_off, body_len, big_px, sml_px, 0)) {
                free(sml_px);
                store_lru_put(item_idx, big_px, COVER_W, COVER_H);
                item->thumb_loading = 0;
                return;
            } else {
                free(big_px);
                free(sml_px);
            }
        } else {
            if (big_px) free(big_px);
            if (sml_px) free(sml_px);
        }
    } else {
        log_warn("Store: falha HTTP ao baixar capa de %s (%s, body_len=%d)",
                 item->title, http_client_errstr(status), body_len);
    }

    item->thumb_loading = -1; /* Marca como falha para não repetir a cada frame */
}

/* ─── Thread Worker da Loja ───────────────────────────────────────────────── */

static void store_worker_thread_func(void *arg)
{
    (void)arg;
    log_info("Store: thread worker iniciada");

    while (!s_store_th_stop) {
        if (s_store_sema >= 0) {
            WaitSema(s_store_sema);
        }
        if (s_store_th_stop) break;

        if (!s_cmd_busy || s_pending_cmd == CMD_STORE_IDLE) {
            continue;
        }

        store_ensure_net_buf();
        if (!s_net_buf) {
            s_cmd_busy = 0;
            s_pending_cmd = CMD_STORE_IDLE;
            continue;
        }

        StoreThreadCmd cmd = s_pending_cmd;

        /* ── TAREFA A: Sincronização / Revisão de Catálogo ────────────────── */
        if (cmd == CMD_STORE_CHECK_REV_AND_SYNC || cmd == CMD_STORE_FORCE_SYNC) {
            int skip_catalog_download = 0;

            if (cmd == CMD_STORE_CHECK_REV_AND_SYNC) {
                /* Verifica /catalogo.rev no servidor */
                char rev_url[256];
                store_build_rev_url(rev_url, sizeof(rev_url));
                int body_off = 0, body_len = 0;
                static char rev_buf[2048];
                int rst = http_get_url(rev_url, rev_buf, sizeof(rev_buf) - 1, &body_off, &body_len);

                if (rst == 200 && body_len > 0) {
                    rev_buf[body_off + body_len] = '\0';
                    char server_rev[32] = {0};
                    const char *p = rev_buf + body_off;
                    while (*p == ' ' || *p == '\r' || *p == '\n') p++;
                    int rlen = 0;
                    while (p[rlen] && p[rlen] != '\r' && p[rlen] != '\n' && rlen < 31) rlen++;
                    memcpy(server_rev, p, rlen);
                    server_rev[rlen] = '\0';

                    if (s_loaded_from_cache && s_items_count > 0 &&
                        strcmp(server_rev, s_catalog_rev) == 0) {
                        log_info("Store: revisao inalterada (%s). Usando cache.", server_rev);
                        snprintf(s_toast, sizeof(s_toast), "Catalogo atualizado (rev %s)", server_rev);
                        s_toast_cnt = 160;
                        s_is_offline = 0;
                        skip_catalog_download = 1;
                    } else {
                        snprintf(s_catalog_rev, sizeof(s_catalog_rev), "%s", server_rev);
                    }
                }
            }

            if (!skip_catalog_download) {
                const LauncherConfig *cfg = ini_get();
                int page_sz = (cfg && cfg->store_page_size >= 5) ? cfg->store_page_size : 30;
                char page_url[256];
                store_build_page_url(page_url, sizeof(page_url), 1, page_sz);

                log_info("Store: requisitando pagina 1 de %s", page_url);
                int body_off = 0, body_len = 0;
                int st = http_get_url(page_url, s_net_buf, s_net_buf_sz - 1, &body_off, &body_len);

                if (st == 200 && body_len > 0) {
                    s_net_buf[body_off + body_len] = '\0';
                    parse_json_catalog(s_net_buf + body_off, body_len, 0 /* substitui */);
                    store_save_cache(s_net_buf + body_off, body_len);
                    s_is_offline = 0;
                    snprintf(s_toast, sizeof(s_toast), "Catalogo atualizado: %d de %d itens!", s_items_count, s_catalog_total);
                    s_toast_cnt = 200;
                    sound_play(SFX_CONFIRM, 85);
                } else {
                    if (s_loaded_from_cache && s_items_count > 0) {
                        s_is_offline = 1;
                        snprintf(s_toast, sizeof(s_toast), "offline – dados de %s", s_cache_date);
                        s_toast_cnt = 220;
                    } else {
                        snprintf(s_toast, sizeof(s_toast), "%s", http_client_errstr(st));
                        s_toast_cnt = 200;
                        sound_play(SFX_EDGE, 80);
                    }
                }
            }
        }
        /* ── TAREFA B: Busca da Próxima Página (Paginação) ────────────────── */
        else if (cmd == CMD_STORE_FETCH_PAGE) {
            const LauncherConfig *cfg = ini_get();
            int page_sz = (cfg && cfg->store_page_size >= 5) ? cfg->store_page_size : 30;
            char page_url[256];
            store_build_page_url(page_url, sizeof(page_url), s_cmd_page, page_sz);

            log_info("Store: paginando pagina %d (%s)", s_cmd_page, page_url);
            int body_off = 0, body_len = 0;
            int st = http_get_url(page_url, s_net_buf, s_net_buf_sz - 1, &body_off, &body_len);

            if (st == 200 && body_len > 0) {
                s_net_buf[body_off + body_len] = '\0';
                parse_json_catalog(s_net_buf + body_off, body_len, 1 /* append */);
                store_save_cache(s_net_buf + body_off, body_len);
                snprintf(s_toast, sizeof(s_toast), "Carregado: %d de %d itens", s_items_count, s_catalog_total);
                s_toast_cnt = 160;
            } else {
                log_warn("Store: erro ao paginar (%s)", http_client_errstr(st));
            }
        }
        /* ── TAREFA C: Download de Miniatura / Capa ────────────────────────── */
        else if (cmd == CMD_STORE_FETCH_THUMB) {
            store_fetch_thumb(s_cmd_thumb_idx);
        }

        s_cmd_busy = 0;
        s_pending_cmd = CMD_STORE_IDLE;
    }

    s_store_th_running = 0;
    ExitDeleteThread();
}

static void store_start_worker_thread(void)
{
    if (s_store_th_running) return;

    if (s_store_sema < 0) {
        ee_sema_t sema = { .init_count = 0, .max_count = 1 };
        s_store_sema = CreateSema(&sema);
    }
    if (s_lru_sema < 0) {
        ee_sema_t lru_sema = { .init_count = 1, .max_count = 1 };
        s_lru_sema = CreateSema(&lru_sema);
    }

    s_store_th_running = 1;
    s_store_th_stop = 0;

    ee_thread_t th = {
        .func             = (void *)store_worker_thread_func,
        .stack            = s_store_th_stack,
        .stack_size       = sizeof(s_store_th_stack),
        .gp_reg           = &_gp,
        .initial_priority = 0x49 /* Prioridade adequada para não competir com renderização */
    };

    s_store_tid = CreateThread(&th);
    if (s_store_tid >= 0) {
        StartThread(s_store_tid, NULL);
        log_info("Store: worker thread iniciada (tid=%d, sema=%d)", s_store_tid, s_store_sema);
    } else {
        s_store_th_running = 0;
        log_error("Store: falha ao criar thread de rede");
    }
}

static void store_dispatch_cmd(StoreThreadCmd cmd)
{
    if (s_cmd_busy || !s_store_th_running) return;
    s_pending_cmd = cmd;
    s_cmd_busy = 1;
    if (s_store_sema >= 0) {
        SignalSema(s_store_sema);
    }
}

static void store_sync_server(void)
{
    if (!net_manager_is_connected()) {
        net_manager_ensure_started();
        sound_play(SFX_EDGE, 80);
        snprintf(s_toast, sizeof(s_toast), "Conectando a rede... Tente novamente em instantes.");
        s_toast_cnt = 200;
        return;
    }

    /* Reseta tentativas de thumbnail para permitir nova busca */
    for (int i = 0; i < s_items_count; i++) {
        if (s_items[i].thumb_loading == -1) {
            s_items[i].thumb_loading = 0;
        }
    }

    snprintf(s_toast, sizeof(s_toast), "Sincronizando catalogo com o servidor...");
    s_toast_cnt = 200;
    sound_play(SFX_CONFIRM, 70);

    store_dispatch_cmd(CMD_STORE_FORCE_SYNC);
}

static void store_start_download(const StoreItem *item)
{
    if (!item) return;

    sound_play(SFX_CONFIRM, 85);
    static const char *s_store_dests[] = {
        "mass:/APPS/",
        "mass1:/APPS/",
        "mc0:/APPS/",
        "hdd0:+OPL/APPS/"
    };
    const LauncherConfig *cfg = ini_get();
    const char *dest = (cfg && cfg->store_dest >= 0 && cfg->store_dest < 4)
                       ? s_store_dests[cfg->store_dest] : "mass:/APPS/";
    char mx_dest[24];
    if (cfg && cfg->store_dest == 1 && mx4sio_get_unit() >= 0) { /* a unidade do MX4SIO nem sempre e mass1: */
        snprintf(mx_dest, sizeof(mx_dest), "mass%d:/APPS/", mx4sio_get_unit());
        dest = mx_dest;
    }

    downloads_add(item->title, item->download_url, dest, item->size);
    snprintf(s_toast, sizeof(s_toast), "Download iniciado (%s): %s", dest, item->title);
    s_toast_cnt = 220;
    log_info("Store: download iniciado diretamente para %s: %s (%s)", dest, item->title, item->download_url);
}

/* ─── API Pública ─────────────────────────────────────────────────────────── */

void store_init(void)
{
    s_frame = 0;
    log_info("Store: tela em desenvolvimento aberta");
}

void store_update(float dt)
{
    (void)dt;
    s_frame++;
    if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_CONFIRM, 85);
        app_goto(SCREEN_HOME);
    }
}

static void store_update_legacy(float dt)
{
    (void)dt;
    s_frame++;

    if (s_frame == 1) {
        log_info("Store: store_update Frame 1 ativo");
    }

    if (s_toast_cnt > 0)
        s_toast_cnt--;

    /* Dispara sincronização com o servidor assim que a rede estiver pronta e frame >= 3 */
    int cur_net = net_manager_is_connected();
    if (cur_net && !s_cmd_busy && !s_sync_dispatched && s_frame >= 3) {
        s_sync_dispatched = 1;
        log_info("Store: rede conectada! Disparando sincronizacao do catalogo com servidor...");
        store_dispatch_cmd(CMD_STORE_CHECK_REV_AND_SYNC);
    } else if (!s_prev_net_state && cur_net && !s_cmd_busy) {
        log_info("Store: rede reconectada! Atualizando catalogo...");
        store_dispatch_cmd(CMD_STORE_CHECK_REV_AND_SYNC);
    }
    s_prev_net_state = cur_net;

    /* ── Paginação Automática: Perto do fim da lista (últimos 6 itens) ────── */
    if (!s_cmd_busy && s_has_more && s_cat_idx != CAT_DOWNLOADS && cur_net) {
        int cat_total = get_active_cat_count();
        if (cat_total > 0 && (s_grid_sel >= cat_total - 6 || cat_total <= 6)) {
            s_cmd_page = s_current_page + 1;
            store_dispatch_cmd(CMD_STORE_FETCH_PAGE);
        }
    }

    /* ── Carregamento de capas sob demanda com Cache LRU e Pré-busca ─────── */
    if (!s_cmd_busy && !s_detail_open && cur_net && s_cat_idx != CAT_DOWNLOADS) {
        int cat_total = get_active_cat_count();
        if (cat_total > 0) {
            int start_idx = s_grid_top_row * GCOLS;
            int candidate = -1;

            /* 1. Prioridade: 6 itens visíveis na tela */
            for (int v = 0; v < GCOLS * GROWS && (start_idx + v) < cat_total; v++) {
                int real_i = get_active_cat_item_idx(start_idx + v);
                if (real_i >= 0) {
                    StoreItem *it = &s_items[real_i];
                    if (it->thumb_url[0] && !store_lru_get(real_i, NULL, NULL) && it->thumb_loading == 0) {
                        candidate = real_i;
                        break;
                    }
                }
            }

            /* 2. Pré-busca: Linha acima da janela visível (até 3 itens) */
            if (candidate < 0 && s_grid_top_row > 0) {
                int above_start = (s_grid_top_row - 1) * GCOLS;
                for (int v = 0; v < GCOLS && (above_start + v) < cat_total; v++) {
                    int real_i = get_active_cat_item_idx(above_start + v);
                    if (real_i >= 0) {
                        StoreItem *it = &s_items[real_i];
                        if (it->thumb_url[0] && !store_lru_get(real_i, NULL, NULL) && it->thumb_loading == 0) {
                            candidate = real_i;
                            break;
                        }
                    }
                }
            }

            /* 3. Pré-busca: Linha abaixo da janela visível (até 3 itens) */
            if (candidate < 0 && (s_grid_top_row + GROWS) * GCOLS < cat_total) {
                int below_start = (s_grid_top_row + GROWS) * GCOLS;
                for (int v = 0; v < GCOLS && (below_start + v) < cat_total; v++) {
                    int real_i = get_active_cat_item_idx(below_start + v);
                    if (real_i >= 0) {
                        StoreItem *it = &s_items[real_i];
                        if (it->thumb_url[0] && !store_lru_get(real_i, NULL, NULL) && it->thumb_loading == 0) {
                            candidate = real_i;
                            break;
                        }
                    }
                }
            }

            /* Envia no máximo 1 download de miniatura por ciclo */
            if (candidate >= 0) {
                s_cmd_thumb_idx = candidate;
                store_dispatch_cmd(CMD_STORE_FETCH_THUMB);
            }
        }
    }

    /* ── A) MODAL DE DETALHES DO ITEM ABERTO ────────────────────────────── */
    if (s_detail_open) {
        if (s_detail_item && !s_cmd_busy && cur_net &&
            !store_lru_get(get_active_cat_item_idx(s_grid_sel), NULL, NULL) &&
            s_detail_item->thumb_loading == 0) {
            s_cmd_thumb_idx = get_active_cat_item_idx(s_grid_sel);
            store_dispatch_cmd(CMD_STORE_FETCH_THUMB);
        }

        /* ○ → Fecha o modal de detalhes e volta para a grade */
        if (pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_PANEL, 70);
            s_detail_open = 0;
            return;
        }

        /* X → Adiciona aos downloads e fecha o modal */
        if (pad_pressed(PAD_CROSS) && s_detail_item) {
            store_start_download(s_detail_item);
            s_detail_open = 0;
            return;
        }
        return;
    }

    /* ── B) NAVEGAÇÃO GERAL DA LOJA ─────────────────────────────────────── */

    /* △ → Sincronizar catálogo com o servidor via rede */
    if (pad_pressed(PAD_TRIANGLE)) {
        store_sync_server();
        return;
    }

    /* L1 e R1 alternam rapidamente as categorias à esquerda */
    if (pad_pressed(PAD_L1)) {
        sound_play(SFX_PANEL, 70);
        s_cat_idx = (s_cat_idx + CAT_COUNT - 1) % CAT_COUNT;
        s_grid_sel = 0;
        s_grid_top_row = 0;
    }
    if (pad_pressed(PAD_R1)) {
        sound_play(SFX_PANEL, 70);
        s_cat_idx = (s_cat_idx + 1) % CAT_COUNT;
        s_grid_sel = 0;
        s_grid_top_row = 0;
    }

    /* ○ → Volta de painel ou retorna ao Hub */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        if (s_active_panel == PANEL_GRID) {
            s_active_panel = PANEL_SIDEBAR;
        } else {
            app_goto(SCREEN_HOME);
        }
        return;
    }

    int cat_total = get_active_cat_count();

    /* ── PAINEL 1: BARRA LATERAL DE CATEGORIAS (ESQUERDA) ───────────────── */
    if (s_active_panel == PANEL_SIDEBAR) {
        if (pad_pressed(PAD_UP)) {
            if (s_cat_idx > 0) {
                s_cat_idx--;
                s_grid_sel = 0;
                s_grid_top_row = 0;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_cat_idx < CAT_COUNT - 1) {
                s_cat_idx++;
                s_grid_sel = 0;
                s_grid_top_row = 0;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }

        /* Direita ou X entra na grade de itens à direita */
        if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 70);
            s_active_panel = PANEL_GRID;
            s_grid_sel = 0;
            s_grid_top_row = 0;
        }
    }
    /* ── PAINEL 2: GRADE DE ITENS (DIREITA) ─────────────────────────────── */
    else if (s_active_panel == PANEL_GRID) {
        if (s_cat_idx == CAT_DOWNLOADS) {
            /* Categoria de Downloads: X abre a tela dedicada */
            if (pad_pressed(PAD_CROSS)) {
                downloads_set_from_store(1);
                app_goto(SCREEN_DOWNLOADS);
                return;
            }
            if (pad_pressed(PAD_LEFT)) {
                s_active_panel = PANEL_SIDEBAR;
                sound_play(SFX_PANEL, 70);
            }
            return;
        }

        if (cat_total > 0) {
            if (pad_pressed(PAD_LEFT)) {
                if (s_grid_sel % GCOLS > 0) {
                    s_grid_sel--;
                    sound_play(SFX_MOVE, 70);
                } else {
                    /* Volta o foco para a barra lateral esquerda */
                    s_active_panel = PANEL_SIDEBAR;
                    sound_play(SFX_PANEL, 70);
                }
            }
            if (pad_pressed(PAD_RIGHT)) {
                if (s_grid_sel % GCOLS < GCOLS - 1 && s_grid_sel + 1 < cat_total) {
                    s_grid_sel++;
                    sound_play(SFX_MOVE, 70);
                } else {
                    sound_play(SFX_EDGE, 80);
                }
            }
            if (pad_pressed(PAD_UP)) {
                if (s_grid_sel >= GCOLS) {
                    s_grid_sel -= GCOLS;
                    sound_play(SFX_MOVE, 70);
                    if (s_grid_sel / GCOLS < s_grid_top_row)
                        s_grid_top_row = s_grid_sel / GCOLS;
                } else {
                    sound_play(SFX_EDGE, 80);
                }
            }
            if (pad_pressed(PAD_DOWN)) {
                if (s_grid_sel + GCOLS < cat_total) {
                    s_grid_sel += GCOLS;
                    sound_play(SFX_MOVE, 70);
                    if (s_grid_sel / GCOLS >= s_grid_top_row + GROWS)
                        s_grid_top_row = s_grid_sel / GCOLS - GROWS + 1;
                } else {
                    sound_play(SFX_EDGE, 80);
                }
            }

            /* [X] Iniciar Download diretamente */
            if (pad_pressed(PAD_CROSS)) {
                StoreItem *item = get_active_cat_item(s_grid_sel);
                if (item) {
                    store_start_download(item);
                }
            }

            /* [□] Ver detalhes do pacote */
            if (pad_pressed(PAD_SQUARE)) {
                StoreItem *item = get_active_cat_item(s_grid_sel);
                if (item) {
                    s_detail_item = item;
                    s_detail_open = 1;
                    sound_play(SFX_CONFIRM, 80);
                }
            }
        } else {
            /* Se estiver vazio, Esquerda volta para a barra lateral */
            if (pad_pressed(PAD_LEFT)) {
                s_active_panel = PANEL_SIDEBAR;
                sound_play(SFX_PANEL, 70);
            }
        }
    }
}

void store_draw(void)
{
    if (theme_is_dragonball() || theme_is_techstep_layout() || theme_has_bg_image() || theme_has_animated_bg()) {
        theme_draw_bg();
    } else {
        splash_floor(s_frame / 120.0f, TEXT, 0x12);
    }

    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 124;
    int footer_y = compact ? (gh - 48) : 640;
    splash_mark(compact ? (float)(margin + 16) : 92.0f, compact ? 42.0f : 73.0f, compact ? 16.0f : 24.0f);

    int tx0 = compact ? (margin + 42) : 140;
    gfx_text(&gfx_font_title, tx0, compact ? ui_title_y() : 34, "Loja PS2 HUB", TEXT);
    ui_text(&gfx_font_ui, tx0, compact ? 50 : 78, gw - margin - tx0, "Homebrews, Jogos e Utilitarios para PlayStation 2", TEXT2);
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    int cw = (gw < 720) ? (gw - 40) : 680, ch = compact ? 180 : 220;
    int cx = (gw - cw) / 2;
    int cy = header_h + (footer_y - header_h - ch) / 2;
    gfx_alpha(0x76);
    gfx_rect(cx, cy, cw, ch, PANEL);
    gfx_alpha(0x80);
    frame1(cx, cy, cw, ch, ACID);
    gfx_rect(cx, cy, 4, ch, ACID);

    const char *t1 = "EM DESENVOLVIMENTO";
    int w1 = gfx_text_width(&gfx_font_title, t1);
    gfx_text(&gfx_font_title, cx + (cw - w1) / 2, cy + (compact ? 26 : 44), t1, ACID);
    ui_center(&gfx_font_ui, cx + 16, cy + (compact ? 78 : 104), cw - 32, "A Loja PS2 HUB estara disponivel em uma proxima atualizacao.", TEXT);

    const char *btn_lbl = "Pressione X para retornar ao menu";
    int bw = gfx_text_width(&gfx_font_mono, btn_lbl);
    int bx = cx + (cw - (bw + 34)) / 2;
    int by_btn = cy + (compact ? 128 : 155);
    theme_draw_ps_hint_icon(UI_CROSS_14, (float)(bx + 13), (float)(by_btn + 7), LABEL, ACID);
    gfx_text(&gfx_font_mono, bx + 34, by_btn, btn_lbl, TEXT2);

    if (theme_has_footer_bar()) {
        gfx_alpha(0x70);
        gfx_rect(0, footer_y, gw, gh - footer_y, BG);
        gfx_alpha(0x80);
        gfx_rect(0, footer_y, gw, 1, EDGE);
    }
    hint(gw - margin, UI_CROSS_14, NULL, "Voltar");
}

static void store_draw_legacy(void)
{
    if (s_frame == 1) {
        log_info("Store: interface renderizada com sucesso (Frame 1)");
    }

    /* 1. FUNDO NULD: OLED profundo (BG) com perspective floor 3D animado */
    splash_floor(s_frame / 120.0f, TEXT, 0x12);
    splash_mark(92.0f, 73.0f, 24.0f);

    /* 2. HEADER NULD */
    gfx_text(&gfx_font_title, 140, 34, "Loja PS2 HUB", TEXT);

    /* Indicador "N de TOTAL itens" no topo */
    char items_status_buf[64];
    if (s_catalog_total > 0) {
        snprintf(items_status_buf, sizeof(items_status_buf), "%d de %d itens", s_items_count, s_catalog_total);
    } else {
        snprintf(items_status_buf, sizeof(items_status_buf), "%d itens", s_items_count);
    }
    int gw = gfx_w();
    int gh = gfx_h();
    int isw = gfx_text_width(&gfx_font_mono, items_status_buf);
    gfx_text(&gfx_font_mono, gw - 64 - isw, 42, items_status_buf, ACID);

    /* Subtítulo ou status de carregamento discreto */
    if (s_cmd_busy && s_pending_cmd == CMD_STORE_FETCH_PAGE) {
        gfx_text(&gfx_font_ui, 140, 78, "Carregando mais itens...", ACID);
    } else if (s_cmd_busy) {
        gfx_text(&gfx_font_ui, 140, 78, "Sincronizando com o servidor...", TEXT2);
    } else {
        gfx_text(&gfx_font_ui, 140, 78, "Homebrews, Jogos e Utilitarios para PlayStation 2", TEXT2);
    }

    /* Linha divisória horizontal superior */
    gfx_rect(64, 124, gw - 128, 1, EDGE);

    /* 3. PAINEL ESQUERDO: BARRA LATERAL DE CATEGORIAS (240px de largura) */
    int side_x = 64;
    int side_y = 152;
    int side_w = 240;
    int cat_item_h = 56;

    for (int i = 0; i < CAT_COUNT; i++) {
        int iy = side_y + i * (cat_item_h + 8);
        int is_active = (i == s_cat_idx);
        int is_focused = (s_active_panel == PANEL_SIDEBAR && is_active);

        gfx_alpha(0x80);
        gfx_rect(side_x, iy, side_w, cat_item_h, is_active ? ROW : PANEL);

        if (is_focused) {
            frame2(side_x, iy, side_w, cat_item_h, ACID);
            splash_hud(side_x - 4, iy - 4, side_w + 8, cat_item_h + 8, 14);
            gfx_rect(side_x, iy, 4, cat_item_h, ACID);
        } else if (is_active) {
            frame1(side_x, iy, side_w, cat_item_h, ACID);
            gfx_rect(side_x, iy, 4, cat_item_h, ACID);
        } else {
            frame1(side_x, iy, side_w, cat_item_h, EDGE);
        }

        gfx_icon(s_categories[i].icon_id, side_x + 16, iy + 18, is_active ? ACID : LABEL);
        gfx_text(&gfx_font_ui, side_x + 48, iy + 16, s_categories[i].title, is_active ? TEXT : TEXT2);
    }

    /* Linha divisória vertical separando categorias do grid */
    gfx_rect(GRID_X0 - 18, 152, 1, 460, EDGE);

    /* 4. PAINEL DIREITO: GRADE DE ITENS (GRID VIEW) */
    int grid_area_x = GRID_X0;
    int grid_area_y = GRID_Y0;
    int grid_area_w = gw - 64 - GRID_X0;
    int grid_area_h = 460;

    /* A) SE FOR A CATEGORIA DOWNLOADS */
    if (s_cat_idx == CAT_DOWNLOADS) {
        gfx_alpha(0x80);
        gfx_rect(grid_area_x, grid_area_y, grid_area_w, grid_area_h, PANEL);
        frame1(grid_area_x, grid_area_y, grid_area_w, grid_area_h, EDGE);

        gfx_icon(UI_USB_18, grid_area_x + 40, grid_area_y + 40, ACID);
        gfx_text(&gfx_font_title, grid_area_x + 76, grid_area_y + 36, "Fila de Downloads", TEXT);

        char dl_info[96];
        snprintf(dl_info, sizeof(dl_info), "Voce tem %d download(s) em andamento ou no historico.", downloads_get_count());
        gfx_text(&gfx_font_ui, grid_area_x + 40, grid_area_y + 90, dl_info, TEXT2);

        int btn_y = grid_area_y + 240;
        int btn_w = 420;
        gfx_rect(grid_area_x + 40, btn_y, btn_w, 48, ACID);
        if (s_active_panel == PANEL_GRID) {
            splash_hud(grid_area_x + 36, btn_y - 4, btn_w + 8, 56, 16);
        }
        gfx_icon(UI_CROSS_14, grid_area_x + 60, btn_y + 17, BG);
        gfx_text(&gfx_font_ui, grid_area_x + 88, btn_y + 14, "Abrir Gerenciador de Downloads", BG);
    }
    /* B) SE FOR QUALQUER CATEGORIA DE CONTEÚDO */
    else {
        int cat_total = get_active_cat_count();

        if (cat_total == 0) {
            /* ESTADO LIMPO / SEM DADOS */
            gfx_alpha(0x80);
            gfx_rect(grid_area_x, grid_area_y, grid_area_w, grid_area_h, PANEL);
            frame1(grid_area_x, grid_area_y, grid_area_w, grid_area_h, EDGE);

            int cx = grid_area_x + grid_area_w / 2;
            int cy = grid_area_y + 140;

            gfx_icon_scaled(s_categories[s_cat_idx].icon_id, cx - 32, cy - 32, 64, 64, LABEL, LABEL);

            char empty_title[64];
            snprintf(empty_title, sizeof(empty_title), "Nenhum pacote carregado em '%s'", s_categories[s_cat_idx].title);
            int ew = gfx_text_width(&gfx_font_title, empty_title);
            gfx_text(&gfx_font_title, cx - ew / 2, cy + 54, empty_title, TEXT);

            const char *empty_desc = "Conecte o PS2 a rede e pressione [ /\\ ] para sincronizar o catalogo.";
            int edw = gfx_text_width(&gfx_font_ui, empty_desc);
            gfx_text(&gfx_font_ui, cx - edw / 2, cy + 96, empty_desc, TEXT2);

            char server_info[160];
            const LauncherConfig *cfg = ini_get();
            const char *cur_url = (cfg && cfg->catalog_url[0]) ? cfg->catalog_url : "https://ps2homebrew/store-repo";
            snprintf(server_info, sizeof(server_info), "Servidor: %s", cur_url);
            int siw = gfx_text_width(&gfx_font_mono, server_info);
            gfx_text(&gfx_font_mono, cx - siw / 2, cy + 138, server_info, LABEL);

            /* Botão [△] Sincronizar */
            int sb_w = 260;
            int sb_x = cx - sb_w / 2;
            int sb_y = cy + 180;
            gfx_rect(sb_x, sb_y, sb_w, 40, ROW);
            frame1(sb_x, sb_y, sb_w, 40, ACID);
            gfx_icon(UI_TRIANGLE_14, sb_x + 20, sb_y + 13, ACID);
            gfx_text(&gfx_font_ui, sb_x + 44, sb_y + 10, "Sincronizar Catalogo", TEXT);
        } else {
            /* VISUALIZAÇÃO EM GRADE (GRID VIEW) DE 3 COLUNAS X 2 LINHAS */
            int start_idx = s_grid_top_row * GCOLS;
            int end_idx   = start_idx + (GCOLS * GROWS);

            for (int i = start_idx; i < end_idx && i < cat_total; i++) {
                int real_idx = get_active_cat_item_idx(i);
                if (real_idx < 0) continue;
                StoreItem *item = &s_items[real_idx];

                int slot = i - start_idx;
                int col  = slot % GCOLS;
                int row  = slot / GCOLS;

                int tx = GRID_X0 + col * (TILE_W + TILE_SPACING_X);
                int ty = GRID_Y0 + row * (TILE_H + TILE_SPACING_Y);
                int is_tile_sel = (s_active_panel == PANEL_GRID && i == s_grid_sel);

                gfx_alpha(0x80);
                gfx_rect(tx, ty, TILE_W, TILE_H, is_tile_sel ? ROW : PANEL);

                if (is_tile_sel) {
                    frame2(tx, ty, TILE_W, TILE_H, ACID);
                    splash_hud(tx - 6, ty - 6, TILE_W + 12, TILE_H + 12, 18);
                    gfx_rect(tx + 12, ty + TILE_H - 6, TILE_W - 24, 2, ACID);
                } else {
                    frame1(tx, ty, TILE_W, TILE_H, EDGE);
                }

                /* Slot de Pequena Capa / Thumbnail com Cache LRU */
                int thumb_x = tx + 12;
                int thumb_y = ty + 12;
                int thumb_w = 96;
                int thumb_h = 136;

                int tw = 0, th = 0;
                unsigned short *lru_px = store_lru_get(real_idx, &tw, &th);

                if (lru_px) {
                    gfx_fit_image(&thumb_x, &thumb_y, &thumb_w, &thumb_h);
                    gfx_image(lru_px, tw, th, thumb_x, thumb_y, thumb_w, thumb_h);
                    frame1(thumb_x, thumb_y, thumb_w, thumb_h, is_tile_sel ? ACID : EDGE);
                } else {
                    /* Placeholder elegante NULD */
                    gfx_rect(thumb_x, thumb_y, thumb_w, thumb_h, 0x0A0D14);
                    gfx_scissor(thumb_x, thumb_y, thumb_x + thumb_w - 1, thumb_y + thumb_h - 1);
                    for (int d = -thumb_h; d < thumb_w; d += 12) {
                        gfx_line((float)(thumb_x + d), (float)(thumb_y + thumb_h), (float)(thumb_x + d + thumb_h), (float)thumb_y, TEXT, 0x06, 0x06);
                    }
                    gfx_scissor(0, 0, gw - 1, gh - 1);
                    gfx_alpha(0x80);

                    gfx_icon_scaled(s_categories[s_cat_idx].icon_id, thumb_x + (thumb_w - 32) / 2, thumb_y + (thumb_h - 32) / 2, 32, 32, is_tile_sel ? ACID : LABEL, is_tile_sel ? ACID : LABEL);
                    frame1(thumb_x, thumb_y, thumb_w, thumb_h, EDGE);
                }

                /* Informações do Card (quebra por palavra + segurança UTF-8) */
                int info_x = tx + 118;
                char t1[24] = {0}, t2[24] = {0};
                const char *src_t = item->title;
                int tlen = (int)strlen(src_t);
                if (tlen <= 14) {
                    snprintf(t1, sizeof(t1), "%s", src_t);
                } else {
                    int split = 14;
                    /* Evita cortar no meio de sequência UTF-8 */
                    while (split > 0 && ((unsigned char)src_t[split] & 0xC0) == 0x80) split--;
                    /* Tenta recuar para último espaço */
                    int sp = split;
                    while (sp > 4 && src_t[sp] != ' ') sp--;
                    if (src_t[sp] == ' ') split = sp;
                    if (split <= 0) split = 14;
                    snprintf(t1, sizeof(t1), "%.*s", split, src_t);
                    const char *rest = src_t + split;
                    while (*rest == ' ') rest++;
                    int rlen = (int)strlen(rest);
                    int rlim = (rlen > 14) ? 14 : rlen;
                    while (rlim > 0 && ((unsigned char)rest[rlim] & 0xC0) == 0x80) rlim--;
                    snprintf(t2, sizeof(t2), "%.*s", rlim, rest);
                }

                gfx_text(&gfx_font_ui, info_x, ty + 16, t1, is_tile_sel ? TEXT : TEXT2);
                if (t2[0])
                    gfx_text(&gfx_font_ui, info_x, ty + 36, t2, is_tile_sel ? TEXT : TEXT2);

                char auth_buf[32];
                snprintf(auth_buf, sizeof(auth_buf), "%.16s", item->author[0] ? item->author : "Homebrew");
                gfx_text(&gfx_font_mono, info_x, ty + 62, auth_buf, LABEL);

                if (item->version[0]) {
                    int vw = gfx_text_width(&gfx_font_mono, item->version) + 10;
                    frame1(info_x, ty + 84, vw, 18, is_tile_sel ? ACID : EDGE);
                    gfx_text(&gfx_font_mono, info_x + 5, ty + 86, item->version, is_tile_sel ? ACID : LABEL);
                }

                if (item->size[0]) {
                    gfx_text(&gfx_font_mono, info_x, ty + 110, item->size, TEXT2);
                }

                /* Rodapé do card */
                gfx_rect(tx + 12, ty + 160, TILE_W - 24, 1, EDGE);
                gfx_icon(UI_CROSS_14, tx + 16, ty + 176, is_tile_sel ? ACID : LABEL);
                gfx_text(&gfx_font_ui, tx + 36, ty + 172, "Baixar Pacote", is_tile_sel ? ACID : TEXT2);

                if (item->is_new) {
                    int nw = gfx_text_width(&gfx_font_mono, "NOVO") + 8;
                    gfx_rect(tx + TILE_W - nw - 14, ty + 174, nw, 16, ACID);
                    gfx_text(&gfx_font_mono, tx + TILE_W - nw - 10, ty + 175, "NOVO", BG);
                }
            }
        }
    }

    /* 5. MODAL DE DETALHES */
    if (s_detail_open && s_detail_item) {
        gfx_alpha(0xA8);
        gfx_rect(0, 0, gw, gh, 0x020306);

        int mod_w = (gw < 880) ? (gw - 32) : 840;
        int mod_h = (gh < 520) ? (gh - 48) : 472;
        int mod_x = (gw - mod_w) / 2;
        int mod_y = (gh - mod_h) / 2;

        gfx_alpha(0x95);
        gfx_rect(mod_x, mod_y, mod_w, mod_h, 0x0A0D14);
        frame2(mod_x, mod_y, mod_w, mod_h, ACID);
        splash_hud(mod_x - 10, mod_y - 10, mod_w + 20, mod_h + 20, 26);

        gfx_rect(mod_x, mod_y, mod_w, 36, BG);
        gfx_rect(mod_x, mod_y + 35, mod_w, 2, ACID);
        gfx_text(&gfx_font_mono, mod_x + 16, mod_y + 9, "DETALHES DO PACOTE - PS2 HUB STORE", ACID);

        int col1_x = mod_x + 32;
        int col1_y = mod_y + 60;
        int col1_w = 200;
        int col1_h = 280;

        int d_idx = get_active_cat_item_idx(s_grid_sel);
        int tw = 0, th = 0;
        unsigned short *lru_px = store_lru_get(d_idx, &tw, &th);

        if (lru_px) {
            int fx = col1_x, fy = col1_y, fw = col1_w, fh = col1_h;
            gfx_fit_image(&fx, &fy, &fw, &fh);
            gfx_image(lru_px, tw, th, fx, fy, fw, fh);
            frame2(fx, fy, fw, fh, ACID);
        } else {
            gfx_rect(col1_x, col1_y, col1_w, col1_h, 0x06080D);
            frame1(col1_x, col1_y, col1_w, col1_h, EDGE);

            gfx_icon_scaled(s_categories[s_cat_idx].icon_id, col1_x + (col1_w - 48) / 2, col1_y + 80, 48, 48, ACID, ACID);
            const char *thumb_st = s_detail_item->thumb_loading ? "Baixando capa..." : "Buscando no servidor...";
            int tw_txt = gfx_text_width(&gfx_font_mono, thumb_st);
            gfx_text(&gfx_font_mono, col1_x + (col1_w - tw_txt) / 2, col1_y + 150, thumb_st, LABEL);
        }

        char size_buf[48];
        snprintf(size_buf, sizeof(size_buf), "Tamanho: %s", s_detail_item->size[0] ? s_detail_item->size : "N/D");
        gfx_text(&gfx_font_mono, col1_x, col1_y + col1_h + 16, size_buf, TEXT2);

        char ver_buf[48];
        snprintf(ver_buf, sizeof(ver_buf), "Versao: %s", s_detail_item->version[0] ? s_detail_item->version : "1.0");
        gfx_text(&gfx_font_mono, col1_x, col1_y + col1_h + 38, ver_buf, ACID);

        int col2_x = col1_x + col1_w + 36;
        int col2_y = col1_y;
        int col2_w = mod_w - (col2_x - mod_x) - 32;

        gfx_text(&gfx_font_title, col2_x, col2_y, s_detail_item->title, TEXT);

        char meta_str[96];
        snprintf(meta_str, sizeof(meta_str), "Desenvolvido por: %s   •   Categoria: %s",
                 s_detail_item->author[0] ? s_detail_item->author : "Comunidade",
                 s_categories[s_cat_idx].title);
        gfx_text(&gfx_font_mono, col2_x, col2_y + 40, meta_str, LABEL);

        gfx_rect(col2_x, col2_y + 64, col2_w, 1, EDGE);
        gfx_text(&gfx_font_mono, col2_x, col2_y + 80, "DESCRICAO DO JOGO / HOMEBREW:", ACID);

        const char *desc = s_detail_item->desc[0] ? s_detail_item->desc : "Sem descricao disponivel para este item.";
        char l1[64] = {0}, l2[64] = {0}, l3[64] = {0};
        snprintf(l1, sizeof(l1), "%.50s", desc);
        if (strlen(desc) > 50) snprintf(l2, sizeof(l2), "%.50s", desc + 50);
        if (strlen(desc) > 100) snprintf(l3, sizeof(l3), "%.50s", desc + 100);

        gfx_text(&gfx_font_ui, col2_x, col2_y + 110, l1, TEXT2);
        if (l2[0]) gfx_text(&gfx_font_ui, col2_x, col2_y + 134, l2, TEXT2);
        if (l3[0]) gfx_text(&gfx_font_ui, col2_x, col2_y + 158, l3, TEXT2);

        int act_y = mod_y + mod_h - 72;
        int act_w = col2_w;
        gfx_rect(col2_x, act_y, act_w, 46, ACID);
        splash_hud(col2_x - 4, act_y - 4, act_w + 8, 54, 16);

        int ic_txt_w = gfx_text_width(&gfx_font_ui, "Pressione X para Baixar / Enviar para a Fila") + 28;
        int itx = col2_x + (act_w - ic_txt_w) / 2;
        gfx_icon(UI_CROSS_14, itx, act_y + 16, BG);
        gfx_text(&gfx_font_ui, itx + 24, act_y + 12, "Pressione X para Baixar / Enviar para a Fila", BG);
    }

    /* 6. NOTIFICAÇÃO TOAST */
    if (s_toast_cnt > 0) {
        int tw_box = gfx_text_width(&gfx_font_ui, s_toast) + 48;
        int tx_pos = (gw - tw_box) / 2;
        gfx_alpha(0x90);
        gfx_rect(tx_pos, 592, tw_box, 36, 0x141822);
        frame2(tx_pos, 592, tw_box, 36, ACID);
        gfx_text(&gfx_font_ui, tx_pos + 24, 600, s_toast, TEXT);
    }

    /* 7. INFORMAÇÕES DE ORIGEM E REVISÃO NO RODAPÉ */
    char footer_status[160];
    const LauncherConfig *cfg = ini_get();
    const char *rev_display = s_catalog_rev[0] ? s_catalog_rev : "1";

    if (cfg && cfg->store_repo_type == 1) {
        const char *srv_ip = cfg->store_server_ip[0] ? cfg->store_server_ip : "192.168.1.100";
        if (s_is_offline) {
            snprintf(footer_status, sizeof(footer_status), "LAN %s • rev %s • %d itens • offline – dados de %s",
                     srv_ip, rev_display, s_items_count, s_cache_date[0] ? s_cache_date : "22/11");
        } else {
            snprintf(footer_status, sizeof(footer_status), "LAN %s • rev %s • %d itens",
                     srv_ip, rev_display, s_catalog_total > 0 ? s_catalog_total : s_items_count);
        }
    } else if (cfg && cfg->store_repo_type == 2) {
        if (s_is_offline) {
            snprintf(footer_status, sizeof(footer_status), "Custom • rev %s • %d itens • offline – dados de %s",
                     rev_display, s_items_count, s_cache_date[0] ? s_cache_date : "22/11");
        } else {
            snprintf(footer_status, sizeof(footer_status), "Custom • rev %s • %d itens",
                     rev_display, s_catalog_total > 0 ? s_catalog_total : s_items_count);
        }
    } else {
        if (s_is_offline) {
            snprintf(footer_status, sizeof(footer_status), "Oficial GitHub • rev %s • %d itens • offline – dados de %s",
                     rev_display, s_items_count, s_cache_date[0] ? s_cache_date : "22/11");
        } else {
            snprintf(footer_status, sizeof(footer_status), "Oficial GitHub • rev %s • %d itens",
                     rev_display, s_catalog_total > 0 ? s_catalog_total : s_items_count);
        }
    }
    gfx_text(&gfx_font_mono, 64, 632, footer_status, s_is_offline ? 0xFF9F43 : LABEL);

    /* 8. RODAPÉ DE NAVEGAÇÃO */
    gfx_alpha(0x80);
    int rx = gw - 64;
    if (s_detail_open) {
        rx = hint(rx, UI_CROSS_14, NULL, "Baixar Pacote");
        rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
    } else {
        if (s_active_panel == PANEL_GRID) {
            rx = hint(rx, UI_CROSS_14, NULL, "Baixar Pacote");
            rx = hint(rx, UI_SQUARE_14, NULL, "Detalhes");
            rx = hint(rx, UI_CIRCLE_14, NULL, "Categorias");
        } else {
            rx = hint(rx, UI_CROSS_14, NULL, "Acessar Categoria");
            rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar ao Hub");
        }
        rx = hint(rx, UI_TRIANGLE_14, NULL, "Sincronizar Servidor");

        gfx_text(&gfx_font_mono, 64, 655, "L1 / R1", ACID);
        gfx_text(&gfx_font_ui, 64 + gfx_text_width(&gfx_font_mono, "L1 / R1") + 10, 655, "Trocar Categoria", TEXT2);
    }
}
