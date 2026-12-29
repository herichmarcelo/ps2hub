#include "games/save_icon.h"
#include "games/covers_mgr.h"
#include "fs/vmc_fs.h"
#include "gfx/gfx.h"
#include "irx/irx_modules.h"
#include "net/http_client.h"
#include "net/net_manager.h"
#include "util/ini.h"
#include "util/log.h"
#include "ui/games.h"

#include <ctype.h>
#include <dirent.h>
#include <kernel.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SAVE_ICON_MAGIC       "I3D1"
#define SAVE_ICON_MAX_VERTS   6144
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
    float           col_scale; /* 0 = ainda nao medido; 2 quando as cores dos vertices usam 0x80 como 1.0 */
} SaveIconRam;

static SaveIconRam s_ram[SAVE_ICON_RAM_SLOTS];
static unsigned    s_lru_counter = 1;

static char s_queue[SAVE_ICON_QUEUE_CAP][32];
static volatile int s_q_head = 0;
static volatile int s_q_tail = 0;
static volatile int s_paused = 0;
static volatile int s_tid = -1;
static volatile int s_stop = 0;   /* partida de jogo: parar no proximo ponto sem trava */
static volatile int s_parked = 0; /* parada em SleepThread, sem trava nenhuma: pode ser apagada */
static unsigned char s_thread_stack[0x4000] __attribute__((aligned(16)));

static char *s_index_buf = NULL;
static int   s_index_len = 0;
static int   s_index_tried = 0;

static char  s_cache_dir[128] = {0};

/* ─── Resolucao de pasta ICONS/ no USB / HDD ───────────────────────────────── */

extern char g_boot_path[256];

static const char *get_cache_dir(void)
{
    if (s_cache_dir[0]) return s_cache_dir;

    int is_mmce = (strncmp(g_boot_path, "mmce", 4) == 0);
    int is_host = (strncmp(g_boot_path, "host", 4) == 0);

    static const char *s_roots[8];
    int n = 0;
    if (is_mmce) s_roots[n++] = "mmce0:/ICONS";
    s_roots[n++] = "mass:/ICONS";
    s_roots[n++] = "mass0:/ICONS";
    s_roots[n++] = "mass1:/ICONS";
    if (is_host) s_roots[n++] = "host:ICONS";
#ifdef DEBUG_BUILD
    if (is_host) s_roots[n++] = "debug/ICONS";
#endif
    s_roots[n] = NULL;

    for (int i = 0; s_roots[i]; i++) {
        DIR *d = opendir(s_roots[i]);
        if (d) {
            closedir(d);
            snprintf(s_cache_dir, sizeof(s_cache_dir), "%s", s_roots[i]);
            return s_cache_dir;
        }
    }

    /* Tenta criar ICONS na raiz disponivel */
    const char *s_parents[6];
    int np = 0;
    if (is_mmce) s_parents[np++] = "mmce0:/ICONS";
    s_parents[np++] = "mass:/ICONS";
    s_parents[np++] = "mass0:/ICONS";
#ifdef DEBUG_BUILD
    if (is_host) s_parents[np++] = "debug/ICONS";
#endif
    s_parents[np] = NULL;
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
    sl->col_scale = 0.0f;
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

/* ─── Extracao Nativa de Icone 3D de Save PS2 (icon.sys + .ico/.icn) ──────── */

static void strip_alnum_upper(const char *in, char *out, int max_len)
{
    int j = 0;
    for (int i = 0; in[i] && j < max_len - 1; i++) {
        if (isalnum((unsigned char)in[i])) {
            out[j++] = (char)toupper((unsigned char)in[i]);
        }
    }
    out[j] = '\0';
}

static int save_dir_matches_id(const char *dir_name, const char *clean_id)
{
    if (!dir_name || !clean_id || !clean_id[0]) return 0;
    char clean_dir[64];
    strip_alnum_upper(dir_name, clean_dir, sizeof(clean_dir));
    return strstr(clean_dir, clean_id) != NULL;
}

static int ps2_icon_sys_parse(const unsigned char *d, int n, SaveIconRam *ic, char *list_name, int name_n)
{
    if (!d || n < 964 || memcmp(d, "PS2D", 4) != 0) return 0;
    for (int i = 0; i < 3; i++) {
        for (int c = 0; c < 3; c++) {
            memcpy(&ic->light_dir[i][c], d + 0x50 + i * 16 + c * 4, 4);
            memcpy(&ic->light_col[i][c], d + 0x80 + i * 16 + c * 4, 4);
        }
    }
    for (int c = 0; c < 3; c++) {
        memcpy(&ic->ambient[c], d + 0xB0 + c * 4, 4);
    }
    for (int i = 0; i < 3; i++) {
        float *l = ic->light_dir[i];
        float m = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
        if (m > 1e-4f) { l[0] /= m; l[1] /= m; l[2] /= m; }
    }
    int k = 0;
    for (; k < name_n - 1 && k < 64 && d[0x104 + k]; k++) {
        list_name[k] = (char)d[0x104 + k];
    }
    list_name[k] = '\0';
    return k > 0;
}

static int ps2_icon_rle(const unsigned char *d, int n, int *o_ptr, unsigned short *tex)
{
    int o = *o_ptr;
    if (o > n - 4) return 0;
    unsigned int size = 0;
    memcpy(&size, d + o, 4);
    o += 4;
    if ((size & 1u) || size > (unsigned int)(n - o)) return 0;
    int end = o + (int)size;
    int out = 0;
    while (o < end) {
        if (end - o < 2) return 0;
        unsigned code = (unsigned)d[o] | ((unsigned)d[o + 1] << 8);
        o += 2;
        int lit = (code & 0x8000u) != 0;
        int cnt = lit ? (int)(0x10000u - code) : (int)code;
        int bytes = lit ? cnt * 2 : 2;
        if (out + cnt > 128 * 128 || end - o < bytes) return 0;
        for (int i = 0; i < cnt; i++) {
            memcpy(&tex[out + i], d + o + (lit ? i * 2 : 0), 2);
        }
        o += cnt ? bytes : 0;
        out += cnt;
    }
    *o_ptr = o;
    return out == 128 * 128;
}

static int load_ps2_icon_into_ram(const char *norm_id,
                                  const unsigned char *sys_d, int sys_n,
                                  const unsigned char *ico_d, int ico_n)
{
    SaveIconRam tmp_ic;
    memset(&tmp_ic, 0, sizeof(tmp_ic));
    char dummy[68];
    if (!ps2_icon_sys_parse(sys_d, sys_n, &tmp_ic, dummy, sizeof(dummy))) return 0;

    if (!ico_d || ico_n < 20) return 0;
    unsigned int magic = 0, shapes = 0, type = 0, nv_u = 0;
    memcpy(&magic,  ico_d + 0,  4);
    memcpy(&shapes, ico_d + 4,  4);
    memcpy(&type,   ico_d + 8,  4);
    memcpy(&nv_u,   ico_d + 16, 4);
    if (magic != 0x010000u) return 0;

    int nv = (int)nv_u;
    if (shapes < 1 || shapes > 64 || nv < 3 || (nv % 3) != 0 || nv > SAVE_ICON_MAX_VERTS) return 0;
    int stride = 8 * (int)shapes + 16;
    if (20 + nv * stride > ico_n) return 0;

    I3dVert *verts = (I3dVert *)malloc((size_t)nv * sizeof(I3dVert));
    if (!verts) return 0;

    int o = 20;
    float lo[3] = { 1e9f, 1e9f, 1e9f };
    float hi[3] = { -1e9f, -1e9f, -1e9f };
    for (int i = 0; i < nv; i++) {
        short pos[3], nrm[3], uv[2];
        unsigned char rgba[4];
        memcpy(pos, ico_d + o, 6); /* shape 0 */
        o += 8 * (int)shapes;
        memcpy(nrm,  ico_d + o, 6); o += 8;
        memcpy(uv,   ico_d + o, 4); o += 4;
        memcpy(rgba, ico_d + o, 4); o += 4;

        verts[i].x  = pos[0]; verts[i].y  = pos[1]; verts[i].z  = pos[2];
        verts[i].nx = nrm[0]; verts[i].ny = nrm[1]; verts[i].nz = nrm[2];
        verts[i].u  = uv[0];  verts[i].v  = uv[1];
        verts[i].r  = rgba[0]; verts[i].g = rgba[1]; verts[i].b = rgba[2]; verts[i].a = rgba[3];

        for (int k = 0; k < 3; k++) {
            float p = (float)pos[k] / 4096.0f;
            if (p < lo[k]) lo[k] = p;
            if (p > hi[k]) hi[k] = p;
        }
    }

    if (o + 20 > ico_n) { free(verts); return 0; }
    unsigned int anim_id = 0, nf = 0;
    memcpy(&anim_id, ico_d + o, 4);
    memcpy(&nf, ico_d + o + 16, 4);
    o += 20;
    if (anim_id != 1 || nf > 1024) { free(verts); return 0; }
    for (unsigned int f = 0; f < nf; f++) {
        if (o + 16 > ico_n) { free(verts); return 0; }
        unsigned int keys_u = 0;
        memcpy(&keys_u, ico_d + o + 4, 4);
        o += 16;
        int keys = (int)keys_u - 1;
        if (keys < 0) keys = 0;
        if (keys > 4096 || o + keys * 8 > ico_n) { free(verts); return 0; }
        o += keys * 8;
    }

    unsigned short *tex = NULL;
    int has_tex = (type & 4u) ? 1 : 0;
    if (has_tex) {
        tex = (unsigned short *)memalign(64, 128 * 128 * 2);
        if (!tex) { free(verts); return 0; }
        if (type & 8u) {
            if (!ps2_icon_rle(ico_d, ico_n, &o, tex)) {
                free(tex);
                free(verts);
                return 0;
            }
        } else if (o + 128 * 128 * 2 <= ico_n) {
            memcpy(tex, ico_d + o, 128 * 128 * 2);
        } else {
            free(tex);
            free(verts);
            return 0;
        }
        SyncDCache(tex, (unsigned char *)tex + 128 * 128 * 2);
    }

    float cx = (lo[0] + hi[0]) * 0.5f;
    float cy = (lo[1] + hi[1]) * 0.5f;
    float cz = (lo[2] + hi[2]) * 0.5f;
    float xz = 0.0f, h = (hi[1] - lo[1]) * 0.5f;
    for (int i = 0; i < nv; i++) {
        float px = (float)verts[i].x / 4096.0f - cx;
        float pz = (float)verts[i].z / 4096.0f - cz;
        float d  = sqrtf(px * px + pz * pz);
        if (d > xz) xz = d;
    }
    float half = (xz > h) ? xz : h;
    if (half < 0.001f) half = 1.0f;

    SaveIconRam *sl = alloc_ram_slot();
    snprintf(sl->game_id, sizeof(sl->game_id), "%s", norm_id);
    sl->nv      = nv;
    sl->has_tex = has_tex;
    sl->cx      = cx;
    sl->cy      = cy;
    sl->cz      = cz;
    sl->half    = half;
    memcpy(sl->light_dir, tmp_ic.light_dir, sizeof(sl->light_dir));
    memcpy(sl->light_col, tmp_ic.light_col, sizeof(sl->light_col));
    memcpy(sl->ambient,   tmp_ic.ambient,   sizeof(sl->ambient));
    sl->tex     = tex;
    sl->verts   = verts;
    sl->lru_seq = ++s_lru_counter;
    log_info("SaveIcon: icone 3D extraido do save '%s' (%d verts, tex=%d)", norm_id, nv, has_tex);
    return 1;
}

static unsigned char *read_entire_file(const char *path, int *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 512 * 1024) { fclose(f); return NULL; }
    unsigned char *buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    *out_len = (int)rd;
    return buf;
}

/* Icone 3D de uma pasta de save dentro de uma VMC ja aberta (icon.sys e o .ico que ele aponta) */
static int load_dir_icon(VmcFsHandle *vfs, const VmcSaveEntry *se, const char *norm_id)
{
    int ok = 0;
    char sys_rel[96];
    snprintf(sys_rel, sizeof(sys_rel), "%s/icon.sys", se->dir_name);
    uint32_t sys_sz = 0;
    unsigned char *sys_d = (unsigned char *)vmc_fs_read_file(vfs, sys_rel, &sys_sz);
    if (!sys_d) return 0;

    SaveIconRam tmp_ic;
    char icon_name[68];
    if (ps2_icon_sys_parse(sys_d, (int)sys_sz, &tmp_ic, icon_name, sizeof(icon_name))) {
        char ico_rel[160];
        snprintf(ico_rel, sizeof(ico_rel), "%s/%s", se->dir_name, icon_name);
        uint32_t ico_sz = 0;
        unsigned char *ico_d = (unsigned char *)vmc_fs_read_file(vfs, ico_rel, &ico_sz);
        if (!ico_d && se->icon_file[0]) {
            snprintf(ico_rel, sizeof(ico_rel), "%s/%s", se->dir_name, se->icon_file);
            ico_d = (unsigned char *)vmc_fs_read_file(vfs, ico_rel, &ico_sz);
        }
        if (ico_d) {
            ok = load_ps2_icon_into_ram(norm_id, sys_d, (int)sys_sz, ico_d, (int)ico_sz);
            free(ico_d);
        }
    }
    free(sys_d);
    return ok;
}

static int try_load_from_vmc(const char *vmc_path, const char *norm_id, const char *clean_id, int allow_any)
{
    VmcFsHandle *vfs = vmc_fs_open(vmc_path);
    if (!vfs) return 0;

    VmcSaveEntry *saves = (VmcSaveEntry *)malloc(sizeof(VmcSaveEntry) * 64);
    if (!saves) { vmc_fs_close(vfs); return 0; }

    int ok = 0;
    int n = vmc_fs_list_saves(vfs, saves, 64);
    for (int pass = 0; pass < (allow_any ? 2 : 1) && !ok; pass++) {
        for (int i = 0; i < n && !ok; i++) {
            if (pass == 0 && !save_dir_matches_id(saves[i].dir_name, clean_id)) continue;
            ok = load_dir_icon(vfs, &saves[i], norm_id);
        }
    }

    free(saves);
    vmc_fs_close(vfs);
    return ok;
}

static int load_ps2_save_icon_local(const char *norm_id)
{
    char clean_id[32];
    strip_alnum_upper(norm_id, clean_id, sizeof(clean_id));
    if (!clean_id[0]) return 0;

    static const char *s_vmc_roots[] = { "mass:/VMC", "mass0:/VMC", "host:VMC", NULL, NULL };
    static char s_vmc_mx[16];
    int mx_unit = mx4sio_get_unit();
    if (mx_unit > 0 && !s_vmc_roots[3]) { /* jogos do MX4SIO guardam a VMC no proprio cartao */
        snprintf(s_vmc_mx, sizeof(s_vmc_mx), "mass%d:/VMC", mx_unit);
        s_vmc_roots[3] = s_vmc_mx;
    }
    for (int r = 0; r < 4 && s_vmc_roots[r] && !s_stop; r++) {
        char vpath[256];
        snprintf(vpath, sizeof(vpath), "%s/%s.bin", s_vmc_roots[r], norm_id);
        log_info("SaveIcon: tentando VMC %s", vpath);
        if (try_load_from_vmc(vpath, norm_id, clean_id, 1)) return 1;

        snprintf(vpath, sizeof(vpath), "%s/PS2HUB.bin", s_vmc_roots[r]);
        log_info("SaveIcon: tentando VMC %s", vpath);
        if (try_load_from_vmc(vpath, norm_id, clean_id, 0)) return 1;
    }
    if (s_stop) return 0; /* partida de jogo */
    log_info("SaveIcon: VMCs sem icone para %s", norm_id);

    static const char *s_mc_roots[] = { "mc0:", "mc1:", NULL };
    for (int m = 0; s_mc_roots[m] && !s_stop; m++) {
        /* Com o driver do MX4SIO o slot 2 nao responde como Memory Card */
        if (m == 1 && mx4sio_is_loaded()) continue;
        /* Com o mmceman ativo, ler Memory Card via mcman disputa o SIO2: no SCPH-90001 a busca
         * de icone travou (teste da 1.0.78). Nao le nenhum mcN: enquanto o MMCE estiver ativo. */
        if (mmce_is_loaded()) continue;
        char root_dir[16];
        snprintf(root_dir, sizeof(root_dir), "%s/", s_mc_roots[m]);
        log_info("SaveIcon: abrindo %s", root_dir);
        DIR *d = opendir(root_dir);
        if (!d) continue;

        struct dirent *ent;
        int ok = 0;
        while (!s_stop && (ent = readdir(d)) != NULL && !ok) {
            if (ent->d_name[0] == '.') continue;
            if (!save_dir_matches_id(ent->d_name, clean_id)) continue;

            char sys_path[256];
            snprintf(sys_path, sizeof(sys_path), "%s/%s/icon.sys", s_mc_roots[m], ent->d_name);
            int sys_sz = 0;
            unsigned char *sys_d = read_entire_file(sys_path, &sys_sz);
            if (!sys_d) continue;

            SaveIconRam tmp_ic;
            char icon_name[68];
            if (ps2_icon_sys_parse(sys_d, sys_sz, &tmp_ic, icon_name, sizeof(icon_name))) {
                char ico_path[320];
                snprintf(ico_path, sizeof(ico_path), "%s/%s/%s", s_mc_roots[m], ent->d_name, icon_name);
                int ico_sz = 0;
                unsigned char *ico_d = read_entire_file(ico_path, &ico_sz);
                if (ico_d) {
                    ok = load_ps2_icon_into_ram(norm_id, sys_d, sys_sz, ico_d, ico_sz);
                    free(ico_d);
                }
            }
            free(sys_d);
        }
        closedir(d);
        if (ok) return 1;
    }

    return 0;
}

static char s_miss_ids[32][32];
static int  s_miss_head = 0;

static int is_miss_cached(const char *norm_id)
{
    for (int i = 0; i < 32; i++) {
        if (s_miss_ids[i][0] && strcasecmp(s_miss_ids[i], norm_id) == 0) return 1;
    }
    return 0;
}

static void mark_miss_cached(const char *norm_id)
{
    snprintf(s_miss_ids[s_miss_head], sizeof(s_miss_ids[0]), "%s", norm_id);
    s_miss_head = (s_miss_head + 1) % 32;
}

/* ─── Icone de um save escolhido no VMC Manager ──────────────────────────────
 * A chave da RAM e "V" + hash do caminho da VMC + nome da pasta: nao se mistura com os IDs de jogo
 * e o mesmo save em cartoes diferentes tem icones separados. */
#define SAVE_ICON_VQ_CAP 4
typedef struct { char key[32]; char vmc[256]; char dir[36]; } VmcIconJob;
static VmcIconJob   s_vq[SAVE_ICON_VQ_CAP];
static volatile int s_vq_head = 0, s_vq_tail = 0;

static void vmc_save_key(const char *vmc_path, const char *dir_name, char *out, int n)
{
    unsigned h = 5381;
    for (const unsigned char *p = (const unsigned char *)vmc_path; *p; p++) h = h * 33u + *p;
    snprintf(out, n, "V%08X%.22s", h, dir_name);
}

static int load_vmc_save_icon(const VmcIconJob *j)
{
    VmcFsHandle *vfs = vmc_fs_open(j->vmc);
    if (!vfs) return 0;
    VmcSaveEntry *saves = (VmcSaveEntry *)malloc(sizeof(VmcSaveEntry) * 64);
    int ok = 0;
    if (saves) {
        int n = vmc_fs_list_saves(vfs, saves, 64);
        for (int i = 0; i < n && !ok; i++)
            if (strcmp(saves[i].dir_name, j->dir) == 0) ok = load_dir_icon(vfs, &saves[i], j->key);
        free(saves);
    }
    vmc_fs_close(vfs);
    return ok;
}

/* ─── Thread de Segundo Plano (Nao Bloqueante) ────────────────────────────── */

static void save_icon_thread(void *arg)
{
    (void)arg;
    for (;;) {
        if (s_stop) { /* partida de jogo: aqui nao ha trava presa nem acesso a arquivo */
            s_parked = 1;
            for (;;) SleepThread();
        }
        if (!s_paused && s_vq_head != s_vq_tail) {
            VmcIconJob job = s_vq[s_vq_head];
            s_vq_head = (s_vq_head + 1) % SAVE_ICON_VQ_CAP;
            if (find_ram_slot(job.key) || is_miss_cached(job.key)) continue;
            sio2_lock();
            int vok = load_vmc_save_icon(&job);
            sio2_unlock();
            log_info("VMC Manager: icone 3D de '%s' em %s: %s", job.dir, job.vmc, vok ? "ok" : "nao achou");
            if (!vok) mark_miss_cached(job.key);
            continue;
        }
        if (s_paused || s_q_head == s_q_tail) {
            usleep(50000); /* 50ms */
            continue;
        }

        char norm_id[32];
        snprintf(norm_id, sizeof(norm_id), "%s", s_queue[s_q_head]);
        s_q_head = (s_q_head + 1) % SAVE_ICON_QUEUE_CAP;

        if (find_ram_slot(norm_id) || is_miss_cached(norm_id)) continue;
        /* Leitura de Memory Card/MMCE/MX4SIO: uma tarefa por vez no SIO2 (a varredura de
         * jogos usa a mesma trava). Estas funcoes nao pegam a trava de novo. */
        log_info("Jogos: icone %s inicio", norm_id);
        sio2_lock();
        int found = load_ps2_save_icon_local(norm_id) || load_i3d_from_disk(norm_id);
        sio2_unlock();
        log_info("Jogos: icone %s fim (%s)", norm_id, found ? "ok" : "nao achou");
        if (found) continue;

        LauncherConfig *cfg = ini_get();
        if (!cfg || !cfg->save_icons_download || !cfg->save_icons_url[0]) {
            mark_miss_cached(norm_id);
            continue;
        }
        if (!net_manager_is_connected() || s_paused) {
            mark_miss_cached(norm_id);
            continue;
        }

        ensure_index_loaded();
        if (!index_contains(norm_id)) {
            mark_miss_cached(norm_id);
            continue;
        }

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
            sio2_lock(); /* a pasta de cache pode estar no MMCE */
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
            sio2_unlock();
            load_i3d_from_buf(norm_id, (const unsigned char *)(dl_buf + body_off), body_len);
            log_info("SaveIcon: '%s.i3d' salvo em cache (%d bytes)", norm_id, body_len);
        } else {
            log_warn("SaveIcon: falha ao baixar '%s' (status=%d)", norm_id, st);
        }
        free(dl_buf);
    }
}

static void save_icon_start_thread(void)
{
    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = save_icon_thread;
    th.stack = s_thread_stack;
    th.stack_size = sizeof(s_thread_stack);
    th.gp_reg = &_gp;
    th.initial_priority = 0x50; /* abaixo da tela (0x40) e das capas (0x48): busca lenta nao congela a UI */
    s_tid = CreateThread(&th);
    if (s_tid >= 0) {
        StartThread(s_tid, NULL);
        log_info("SaveIcon: thread iniciada (tid=%d)", s_tid);
    }
}

void save_icon_init(void)
{
    if (s_tid >= 0) return;
    memset(s_ram, 0, sizeof(s_ram));
    save_icon_start_thread();
}

void save_icon_request(const char *game_id)
{
    if (!game_id || !game_id[0] || s_paused || g_games_diag) return; /* L1: modo diagnostico */
    char norm_id[32];
    normalize_id(game_id, norm_id, sizeof(norm_id));
    if (find_ram_slot(norm_id) || is_miss_cached(norm_id)) return;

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

static int draw_ram_icon(SaveIconRam *ic, int x, int y, float angle);

int save_icon_draw(const char *game_id, int x, int y, float angle)
{
    if (!game_id || !game_id[0]) return 0;
    char norm_id[32];
    normalize_id(game_id, norm_id, sizeof(norm_id));

    SaveIconRam *ic = find_ram_slot(norm_id);
    if (!ic) return 0;
    return draw_ram_icon(ic, x, y, angle);
}

void save_icon_request_vmc_save(const char *vmc_path, const char *dir_name)
{
    if (!vmc_path || !vmc_path[0] || !dir_name || !dir_name[0] || s_paused) return;
    char key[32];
    vmc_save_key(vmc_path, dir_name, key, sizeof(key));
    if (find_ram_slot(key) || is_miss_cached(key)) return;
    for (int i = s_vq_head; i != s_vq_tail; i = (i + 1) % SAVE_ICON_VQ_CAP)
        if (strcmp(s_vq[i].key, key) == 0) return;
    int next = (s_vq_tail + 1) % SAVE_ICON_VQ_CAP;
    if (next == s_vq_head) return; /* cheia: pede de novo no proximo quadro (so a thread anda a cabeca) */
    VmcIconJob *j = &s_vq[s_vq_tail];
    snprintf(j->key, sizeof(j->key), "%s", key);
    snprintf(j->vmc, sizeof(j->vmc), "%s", vmc_path);
    snprintf(j->dir, sizeof(j->dir), "%s", dir_name);
    s_vq_tail = next;
}

int save_icon_draw_vmc_save(const char *vmc_path, const char *dir_name, int x, int y, float angle)
{
    if (!vmc_path || !dir_name) return 0;
    char key[32];
    vmc_save_key(vmc_path, dir_name, key, sizeof(key));
    SaveIconRam *ic = find_ram_slot(key);
    return ic ? draw_ram_icon(ic, x, y, angle) : 0;
}

static int draw_ram_icon(SaveIconRam *ic, int x, int y, float angle)
{

    static gfx_vtx tmp[SAVE_ICON_MAX_VERTS];
    static gfx_vtx out[SAVE_ICON_MAX_VERTS];
    static TriSort keys[SAVE_ICON_MAX_VERTS / 3];

    float c = cosf(angle), s = sinf(angle);
    float k = 32.0f / ic->half;

    /* Clareza (2026-12-17, icone escuro no VMC Manager): nos .ico do PS2 a cor do vertice costuma ir ate 0x80,
     * que e o 1.0 do GS. Dividir por 255 deixava tudo pela metade. Se nenhum vertice passa de 0x80, 0x80 vale 1.0. */
    if (ic->col_scale <= 0.0f) {
        int mx = 0;
        for (int i = 0; i < ic->nv; i++) {
            const I3dVert *v = &ic->verts[i];
            if (v->r > mx) mx = v->r;
            if (v->g > mx) mx = v->g;
            if (v->b > mx) mx = v->b;
        }
        ic->col_scale = (mx > 0 && mx <= 0x80) ? 2.0f : 1.0f;
    }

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
        /* O lado de costas para as luzes do icon.sys ficava quase preto: um minimo de luz (valor escolhido a olho) */
        for (int ch = 0; ch < 3; ch++)
            if (lum[ch] < 0.45f) lum[ch] = 0.45f;

        unsigned char rgb[3];
        unsigned char base_c[3] = { v->r, v->g, v->b };
        for (int ch = 0; ch < 3; ch++) {
            float g = ((float)base_c[ch] / 255.0f) * ic->col_scale * lum[ch] * 128.0f; /* GS: 0x80 = 1.0 */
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

static int save_icon_ms_since(clock_t t0)
{
    return (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC);
}

void save_icon_shutdown(void)
{
    /* Partida (launch_stop_tasks): a thread para sozinha no inicio do laco, sem trava, e so entao
     * e apagada. Derrubar no meio de um acesso a arquivo prende as travas do SIO2 e do fileXio e
     * trava o HUB (foto do vigia, 1.0.83). A principal dorme enquanto espera (prioridade 1). */
    s_paused = 1;
    s_stop = 1;
    if (s_tid >= 0) {
        clock_t t0 = clock();
        while (!s_parked && save_icon_ms_since(t0) < 10000) usleep(10000);
        int tid = s_tid;
        if (s_parked) {
            TerminateThread(tid); /* parada em SleepThread, sem trava nenhuma */
            DeleteThread(tid);
            s_tid = -1;
            log_info("Partida: tarefa de icones parada com seguranca em %d ms (tid=%d)", save_icon_ms_since(t0), tid);
        } else {
            log_warn("Partida: tarefa de icones nao parou em %d ms (tid=%d); segue sem ser derrubada",
                     save_icon_ms_since(t0), tid);
        }
    }
}

void save_icon_resume(void)
{
    if (!s_stop) return;
    s_stop = 0;
    if (s_parked && s_tid >= 0) { /* parou depois do limite de espera */
        TerminateThread(s_tid);
        DeleteThread(s_tid);
        s_tid = -1;
    }
    s_parked = 0;
    s_paused = 0;
    if (s_tid < 0) save_icon_start_thread();
}
