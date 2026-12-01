#include "games/save_icon.h"
#include "games/covers_mgr.h"
#include "gfx/gfx.h"
#include "net/http_client.h"
#include "net/net_manager.h"
#include "util/ini.h"
#include "util/log.h"

#include <dirent.h>
#include <kernel.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define SAVE_ICON_MAGIC       "I3D1"
#define SAVE_ICON_MAX_VERTS   3072
#define SAVE_ICON_RAM_SLOTS   4
#define SAVE_ICON_QUEUE_CAP   16
#define SAVE_ICON_CACHE_MAX_FILES 64
#define SAVE_ICON_CACHE_MAX_BYTES (4u * 1024u * 1024u)
#define SAVE_ICON_INDEX_MAX_BYTES (128 * 1024)
#define SAVE_ICON_FILE_MAX_BYTES  (128 * 1024)

typedef struct __attribute__((packed)) {
    char           magic[4];
    unsigned short nv;
    unsigned short has_tex;
    float          cx, cy, cz;
    float          half;
    float          light_dir[3][3];
    float          light_col[3][3];
    float          ambient[3];
} I3dHeader;

typedef struct __attribute__((packed)) {
    short         x, y, z;
    short         nx, ny, nz;
    short         u, v;
    unsigned char r, g, b, a;
} I3dVert;

typedef struct {
    char            game_id[32];
    int             nv;
    int             has_tex;
    float           cx, cy, cz, half;
    float           light_dir[3][3];
    float           light_col[3][3];
    float           ambient[3];
    unsigned short *tex;   /* 128x128 CT16 (64-byte aligned) ou NULL */
    I3dVert        *verts; /* nv vertices */
    unsigned        lru_seq;
} SaveIconRam;

static SaveIconRam s_ram[SAVE_ICON_RAM_SLOTS];
static unsigned    s_lru_counter = 1;

static char s_queue[SAVE_ICON_QUEUE_CAP][32];
static volatile int s_q_head = 0;
static volatile int s_q_tail = 0;
static volatile int s_paused = 0;
static volatile int s_tid = -1;
static unsigned char s_thread_stack[0x4000] __attribute__((aligned(16)));

static char *s_index_buf = NULL;
static int   s_index_len = 0;
static int   s_index_tried = 0;

static char  s_cache_dir[128] = {0};

/* ─── Resolucao de pasta ICONS/ no USB / HDD ───────────────────────────────── */

static const char *get_cache_dir(void)
{
    if (s_cache_dir[0]) return s_cache_dir;

    static const char *s_roots[] = {
        "mass:/ICONS",
        "mass0:/ICONS",
        "mass1:/ICONS",
        "hdd0:+OPL/ICONS",
        "host:ICONS",
#ifdef DEBUG_BUILD
        "debug/ICONS",
#endif
        NULL
    };

    for (int i = 0; s_roots[i]; i++) {
        DIR *d = opendir(s_roots[i]);
        if (d) {
            closedir(d);
            snprintf(s_cache_dir, sizeof(s_cache_dir), "%s", s_roots[i]);
            return s_cache_dir;
        }
    }

    /* Tenta criar ICONS na raiz disponivel */
    static const char *s_parents[] = {
        "mass:/ICONS",
        "mass0:/ICONS",
#ifdef DEBUG_BUILD
        "debug/ICONS",
#endif
        NULL
    };
    for (int i = 0; s_parents[i]; i++) {
        if (mkdir(s_parents[i], 0777) == 0) {
            snprintf(s_cache_dir, sizeof(s_cache_dir), "%s", s_parents[i]);
            log_info("SaveIcon: pasta de cache criada em '%s'", s_cache_dir);
            return s_cache_dir;
        }
    }
    return NULL;
}

static void normalize_id(const char *in, char *out, int max_len)
{
    /* Padroniza para OPL (ex: SLUS-20946 -> SLUS_209.46) */
    covers_serial_to_opl(in, out, max_len);
}

static void build_cache_path(const char *norm_id, char *out, int max_len)
{
    const char *dir = get_cache_dir();
    if (!dir) { out[0] = '\0'; return; }
    snprintf(out, max_len, "%s/%s.i3d", dir, norm_id);
}

/* ─── Limite de Cache (max 64 arquivos e 4 MB) ─────────────────────────────── */

static void enforce_cache_limits(void)
{
    const char *dir = get_cache_dir();
    if (!dir) return;

    for (int pass = 0; pass < 8; pass++) {
        DIR *d = opendir(dir);
        if (!d) return;

        int count = 0;
        u32 total_bytes = 0;
        char oldest_name[384] = {0};
        time_t oldest_mtime = 0;

        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            size_t nlen = strlen(ent->d_name);
            if (nlen < 5 || strcasecmp(ent->d_name + nlen - 4, ".i3d") != 0)
                continue;
            char fpath[384];
            snprintf(fpath, sizeof(fpath), "%s/%s", dir, ent->d_name);
            struct stat st;
            if (stat(fpath, &st) == 0) {
                count++;
                total_bytes += (u32)st.st_size;
                if (!oldest_name[0] || st.st_mtime < oldest_mtime) {
                    oldest_mtime = st.st_mtime;
                    snprintf(oldest_name, sizeof(oldest_name), "%s", fpath);
                }
            }
        }
        closedir(d);

        if (count < SAVE_ICON_CACHE_MAX_FILES && total_bytes < SAVE_ICON_CACHE_MAX_BYTES)
            break;
        if (!oldest_name[0]) break;
        log_info("SaveIcon: cache cheio (%d arq, %u bytes), removendo '%s'", count, total_bytes, oldest_name);
        remove(oldest_name);
    }
}

/* ─── Indice remoto/local (index.txt) ──────────────────────────────────────── */

static int index_contains(const char *norm_id)
{
    if (!s_index_buf || s_index_len <= 0 || !norm_id || !norm_id[0]) return 0;

    char alt_id[32];
    covers_serial_to_dash(norm_id, alt_id, sizeof(alt_id));

    const char *p = s_index_buf;
    const char *end = s_index_buf + s_index_len;
    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        int len = nl ? (int)(nl - p) : (int)(end - p);
        while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
        if (len > 0 && len < 31) {
            char line[32];
            memcpy(line, p, (size_t)len);
            line[len] = '\0';
            if (strcasecmp(line, norm_id) == 0 || strcasecmp(line, alt_id) == 0)
                return 1;
        }
        if (!nl) break;
        p = nl + 1;
    }
    return 0;
}

static void ensure_index_loaded(void)
{
    if (s_index_tried) return;
    s_index_tried = 1;

    const char *dir = get_cache_dir();
    char idx_path[192] = {0};
    if (dir) {
        snprintf(idx_path, sizeof(idx_path), "%s/index.txt", dir);
        FILE *f = fopen(idx_path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > 0 && sz < SAVE_ICON_INDEX_MAX_BYTES) {
                s_index_buf = (char *)malloc((size_t)sz + 1);
                if (s_index_buf) {
                    size_t rd = fread(s_index_buf, 1, (size_t)sz, f);
                    s_index_buf[rd] = '\0';
                    s_index_len = (int)rd;
                    log_info("SaveIcon: index.txt carregado do cache (%d bytes)", s_index_len);
                }
            }
            fclose(f);
        }
    }

    LauncherConfig *cfg = ini_get();
    if (!cfg || !cfg->save_icons_download || !cfg->save_icons_url[0]) return;
    if (!net_manager_is_connected() || s_paused) return;

    char url[320];
    size_t ulen = strlen(cfg->save_icons_url);
    snprintf(url, sizeof(url), "%s%sindex.txt",
             cfg->save_icons_url, (ulen > 0 && cfg->save_icons_url[ulen - 1] == '/') ? "" : "/");

    char *net_buf = (char *)malloc(SAVE_ICON_INDEX_MAX_BYTES);
    if (!net_buf) return;

    int body_off = 0, body_len = 0;
    log_info("SaveIcon: baixando indice '%s'", url);
    int st = http_get_url(url, net_buf, SAVE_ICON_INDEX_MAX_BYTES, &body_off, &body_len);
    if (st == 200 && body_len > 0) {
        if (s_index_buf) free(s_index_buf);
        s_index_buf = (char *)malloc((size_t)body_len + 1);
        if (s_index_buf) {
            memcpy(s_index_buf, net_buf + body_off, (size_t)body_len);
            s_index_buf[body_len] = '\0';
            s_index_len = body_len;
        }
        if (idx_path[0]) {
            FILE *wf = fopen(idx_path, "wb");
            if (wf) {
                fwrite(net_buf + body_off, 1, (size_t)body_len, wf);
                fclose(wf);
            }
        }
        log_info("SaveIcon: index.txt atualizado da rede (%d bytes)", body_len);
    } else {
        log_warn("SaveIcon: falha ao baixar index.txt (status=%d)", st);
    }
    free(net_buf);
}

/* ─── Parser .i3d e Cache RAM ──────────────────────────────────────────────── */

static void free_ram_slot(SaveIconRam *sl)
{
    if (sl->tex)   { free(sl->tex);   sl->tex = NULL; }
    if (sl->verts) { free(sl->verts); sl->verts = NULL; }
    sl->game_id[0] = '\0';
    sl->nv = 0;
}

static SaveIconRam *find_ram_slot(const char *norm_id)
{
    for (int i = 0; i < SAVE_ICON_RAM_SLOTS; i++) {
        if (s_ram[i].game_id[0] && strcasecmp(s_ram[i].game_id, norm_id) == 0) {
            s_ram[i].lru_seq = ++s_lru_counter;
            return &s_ram[i];
        }
    }
    return NULL;
}

static SaveIconRam *alloc_ram_slot(void)
{
    int best = 0;
    for (int i = 0; i < SAVE_ICON_RAM_SLOTS; i++) {
        if (!s_ram[i].game_id[0]) return &s_ram[i];
        if (s_ram[i].lru_seq < s_ram[best].lru_seq) best = i;
    }
    free_ram_slot(&s_ram[best]);
    return &s_ram[best];
}

static int load_i3d_from_buf(const char *norm_id, const unsigned char *data, int len)
{
    if (!data || len < (int)sizeof(I3dHeader)) return 0;
    const I3dHeader *hdr = (const I3dHeader *)data;
    if (memcmp(hdr->magic, SAVE_ICON_MAGIC, 4) != 0) return 0;
    if (hdr->nv < 3 || (hdr->nv % 3) != 0 || hdr->nv > SAVE_ICON_MAX_VERTS) return 0;
    if (hdr->half <= 0.0001f) return 0;

    int tex_bytes = hdr->has_tex ? (128 * 128 * 2) : 0;
    int vert_bytes = (int)hdr->nv * (int)sizeof(I3dVert);
    if (len < (int)sizeof(I3dHeader) + tex_bytes + vert_bytes) return 0;

    SaveIconRam *sl = alloc_ram_slot();
    if (hdr->has_tex) {
        sl->tex = (unsigned short *)memalign(64, (size_t)tex_bytes);
        if (!sl->tex) { free_ram_slot(sl); return 0; }
        memcpy(sl->tex, data + sizeof(I3dHeader), (size_t)tex_bytes);
        SyncDCache(sl->tex, (unsigned char *)sl->tex + tex_bytes);
    }
    sl->verts = (I3dVert *)malloc((size_t)vert_bytes);
    if (!sl->verts) { free_ram_slot(sl); return 0; }
    memcpy(sl->verts, data + sizeof(I3dHeader) + tex_bytes, (size_t)vert_bytes);

    snprintf(sl->game_id, sizeof(sl->game_id), "%s", norm_id);
    sl->nv = hdr->nv;
    sl->has_tex = hdr->has_tex;
    sl->cx = hdr->cx; sl->cy = hdr->cy; sl->cz = hdr->cz;
    sl->half = hdr->half;
    memcpy(sl->light_dir, hdr->light_dir, sizeof(sl->light_dir));
    memcpy(sl->light_col, hdr->light_col, sizeof(sl->light_col));
    memcpy(sl->ambient, hdr->ambient, sizeof(sl->ambient));
    sl->lru_seq = ++s_lru_counter;
    return 1;
}

static int load_i3d_from_disk(const char *norm_id)
{
    char path[256];
    build_cache_path(norm_id, path, sizeof(path));
    if (!path[0]) return 0;

    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= (long)sizeof(I3dHeader) || sz > SAVE_ICON_FILE_MAX_BYTES) {
        fclose(f);
        return 0;
    }
    unsigned char *buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) { fclose(f); return 0; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);

    int ok = load_i3d_from_buf(norm_id, buf, (int)rd);
    free(buf);
    return ok;
}

/* ─── Thread de Segundo Plano (Nao Bloqueante) ────────────────────────────── */

static void save_icon_thread(void *arg)
{
    (void)arg;
    for (;;) {
        if (s_paused || s_q_head == s_q_tail) {
            usleep(50000); /* 50ms */
            continue;
        }

        char norm_id[32];
        snprintf(norm_id, sizeof(norm_id), "%s", s_queue[s_q_head]);
        s_q_head = (s_q_head + 1) % SAVE_ICON_QUEUE_CAP;

        if (find_ram_slot(norm_id)) continue;
        if (load_i3d_from_disk(norm_id)) continue;

        LauncherConfig *cfg = ini_get();
        if (!cfg || !cfg->save_icons_download || !cfg->save_icons_url[0]) continue;
        if (!net_manager_is_connected() || s_paused) continue;

        ensure_index_loaded();
        if (!index_contains(norm_id)) continue;

        char url[320];
        size_t ulen = strlen(cfg->save_icons_url);
        snprintf(url, sizeof(url), "%s%sicons/%s.i3d",
                 cfg->save_icons_url,
                 (ulen > 0 && cfg->save_icons_url[ulen - 1] == '/') ? "" : "/",
                 norm_id);

        char *dl_buf = (char *)malloc(SAVE_ICON_FILE_MAX_BYTES);
        if (!dl_buf) continue;

        int body_off = 0, body_len = 0;
        log_info("SaveIcon: baixando '%s'", url);
        int st = http_get_url(url, dl_buf, SAVE_ICON_FILE_MAX_BYTES, &body_off, &body_len);
        if (st == 200 && body_len > (int)sizeof(I3dHeader)) {
            enforce_cache_limits();
            char path[256];
            build_cache_path(norm_id, path, sizeof(path));
            if (path[0]) {
                FILE *wf = fopen(path, "wb");
                if (wf) {
                    fwrite(dl_buf + body_off, 1, (size_t)body_len, wf);
                    fclose(wf);
                }
            }
            load_i3d_from_buf(norm_id, (const unsigned char *)(dl_buf + body_off), body_len);
            log_info("SaveIcon: '%s.i3d' salvo em cache (%d bytes)", norm_id, body_len);
        } else {
            log_warn("SaveIcon: falha ao baixar '%s' (status=%d)", norm_id, st);
        }
        free(dl_buf);
    }
}

void save_icon_init(void)
{
    if (s_tid >= 0) return;
    memset(s_ram, 0, sizeof(s_ram));

    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = save_icon_thread;
    th.stack = s_thread_stack;
    th.stack_size = sizeof(s_thread_stack);
    th.gp_reg = &_gp;
    th.initial_priority = 48;
    s_tid = CreateThread(&th);
    if (s_tid >= 0) {
        StartThread(s_tid, NULL);
        log_info("SaveIcon: thread iniciada (tid=%d)", s_tid);
    }
}

void save_icon_set_paused(int paused)
{
    s_paused = paused ? 1 : 0;
}

void save_icon_request(const char *game_id)
{
    if (!game_id || !game_id[0] || s_paused) return;
    char norm_id[32];
    normalize_id(game_id, norm_id, sizeof(norm_id));
    if (find_ram_slot(norm_id)) return;

    int next = (s_q_tail + 1) % SAVE_ICON_QUEUE_CAP;
    if (next == s_q_head) return; /* fila cheia */
    for (int i = s_q_head; i != s_q_tail; i = (i + 1) % SAVE_ICON_QUEUE_CAP) {
        if (strcasecmp(s_queue[i], norm_id) == 0) return;
    }
    snprintf(s_queue[s_q_tail], sizeof(s_queue[0]), "%s", norm_id);
    s_q_tail = next;
}

void save_icon_tick(void)
{
    /* Reservado caso seja necessario despacho na UI thread */
}

/* ─── Renderizacao 3D na GS (64x64) via gfx_mesh ──────────────────────────── */

typedef struct { float z; int i; } TriSort;
static int cmp_tri_far_first(const void *a, const void *b)
{
    float d = ((const TriSort *)a)->z - ((const TriSort *)b)->z;
    return (d < 0.0f) ? -1 : (d > 0.0f) ? 1 : 0;
}

int save_icon_draw(const char *game_id, int x, int y, float angle)
{
    if (!game_id || !game_id[0]) return 0;
    char norm_id[32];
    normalize_id(game_id, norm_id, sizeof(norm_id));

    SaveIconRam *ic = find_ram_slot(norm_id);
    if (!ic) return 0;

    static gfx_vtx tmp[SAVE_ICON_MAX_VERTS];
    static gfx_vtx out[SAVE_ICON_MAX_VERTS];
    static TriSort keys[SAVE_ICON_MAX_VERTS / 3];

    float c = cosf(angle), s = sinf(angle);
    float k = 32.0f / ic->half;

    for (int i = 0; i < ic->nv; i++) {
        const I3dVert *v = &ic->verts[i];
        float px = (float)v->x / 4096.0f - ic->cx;
        float py = -((float)v->y / 4096.0f - ic->cy);
        float pz = -((float)v->z / 4096.0f - ic->cz);

        float rx = px * c + pz * s;
        float rz = -px * s + pz * c;

        float nx = (float)v->nx, ny = -(float)v->ny, nz = -(float)v->nz;
        float m = sqrtf(nx * nx + ny * ny + nz * nz);
        if (m > 0.0f) { nx /= m; ny /= m; nz /= m; }
        float rnx = nx * c + nz * s;
        float rnz = -nx * s + nz * c;

        float lum[3] = { ic->ambient[0], ic->ambient[1], ic->ambient[2] };
        for (int l = 0; l < 3; l++) {
            float d = ic->light_dir[l][0] * rnx + ic->light_dir[l][1] * ny + ic->light_dir[l][2] * rnz;
            if (d > 0.0f) {
                for (int ch = 0; ch < 3; ch++) lum[ch] += d * ic->light_col[l][ch];
            }
        }

        unsigned char rgb[3];
        unsigned char base_c[3] = { v->r, v->g, v->b };
        for (int ch = 0; ch < 3; ch++) {
            float g = ((float)base_c[ch] / 255.0f) * lum[ch] * 128.0f; /* GS: 0x80 = 1.0 */
            int iv = (int)(g + 0.5f);
            if (iv < 0) iv = 0;
            if (iv > 255) iv = 255;
            rgb[ch] = (unsigned char)iv;
        }

        tmp[i].x = 32.0f + rx * k;
        tmp[i].y = 32.0f - py * k;
        tmp[i].z = (rz / ic->half + 1.0f) * 0.5f;
        tmp[i].u = ((float)v->u / 4096.0f) * 128.0f;
        tmp[i].v = ((float)v->v / 4096.0f) * 128.0f;
        tmp[i].r = rgb[0];
        tmp[i].g = rgb[1];
        tmp[i].b = rgb[2];
    }

    int nt = ic->nv / 3;
    for (int t = 0; t < nt; t++) {
        keys[t].i = t * 3;
        keys[t].z = (tmp[t * 3].z + tmp[t * 3 + 1].z + tmp[t * 3 + 2].z) / 3.0f;
    }
    qsort(keys, (size_t)nt, sizeof(TriSort), cmp_tri_far_first);
    for (int t = 0; t < nt; t++) {
        out[t * 3 + 0] = tmp[keys[t].i + 0];
        out[t * 3 + 1] = tmp[keys[t].i + 1];
        out[t * 3 + 2] = tmp[keys[t].i + 2];
    }

    return gfx_mesh(ic->tex, out, ic->nv, x, y);
}
