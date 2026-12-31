/* Codigo (serial) das ISOs ja lidas. Achar o codigo obriga a abrir a ISO e seguir ate o SYSTEM.CNF; no console isso
 * era a maior parte do boot. O arquivo guarda o codigo de cada ISO e so as novas ou mudadas sao abertas.
 * A chave e nome + tamanho + data, sem a unidade: mass0: e mass1: trocam de lugar entre um boot e outro. */
#include "games/iso_cache.h"
#include "games/game.h"
#include "irx/irx_modules.h"
#include "util/ini.h"
#include "util/log.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_MAX (MAX_GAMES * 2) /* sobra para o pendrive ou o cartao que nao esta ligado hoje */
#define CACHE_NAME "jogos_lidos.txt"
#define CACHE_HEAD "# PS2 HUB - codigos das ISOs ja lidas (v1). Pode apagar: o HUB le tudo de novo.\n"

typedef struct {
    u64 name; /* FNV-1a do nome do arquivo */
    u64 size;
    u32 mtime;
    u8 seen;  /* apareceu desde que o HUB ligou */
    char id[15];
} CacheRow;

static CacheRow s_rows[CACHE_MAX];
static int s_n = 0, s_loaded = 0, s_dirty = 0, s_hits = 0, s_reads = 0;

static u64 name_hash(const char *s)
{
    u64 h = 14695981039346656037ULL;
    while (*s) h = (h ^ (u8)*s++) * 1099511628211ULL;
    return h;
}

static int id_ok(const char *id)
{
    size_t n = strlen(id);
    if (n < 4 || n >= sizeof(s_rows[0].id)) return 0;
    for (; *id; id++)
        if (!isalnum((unsigned char)*id) && *id != '_' && *id != '.' && *id != '-') return 0;
    return 1;
}

/* Pasta do HUB; com o HUB no Memory Card vai para o pendrive (o cartao e lento e gasta) */
static void cache_path(char *out, size_t len)
{
    char home[256];
    ini_boot_root(home, sizeof(home));
    size_t n = strlen(home);
    const char *sep = (n && (home[n - 1] == '/' || strcmp(home, "host:") == 0)) ? "" : "/";
    snprintf(out, len, "%s%s%s", home, sep, CACHE_NAME);
}

/* "nome tamanho data codigo ." em hexadecimal. O ponto no fim mostra que a linha nao foi cortada no meio. */
static int parse_row(char *line, CacheRow *r)
{
    char *p = line, *e;
    memset(r, 0, sizeof(*r));
    r->name = strtoull(p, &e, 16);
    if (e == p || *e != ' ') return 0;
    p = e + 1;
    r->size = strtoull(p, &e, 16);
    if (e == p || *e != ' ') return 0;
    p = e + 1;
    r->mtime = (u32)strtoul(p, &e, 16);
    if (e == p || *e != ' ') return 0;
    p = e + 1;
    e = strchr(p, ' ');
    if (!e || e[1] != '.') return 0;
    *e = '\0';
    if (!id_ok(p)) return 0;
    strcpy(r->id, p);
    return 1;
}

static void cache_load(void)
{
    char path[300], line[128];
    s_loaded = 1;
    cache_path(path, sizeof(path));
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    FILE *f = fopen(path, "r");
    if (f) {
        if (fgets(line, sizeof(line), f) && strcmp(line, CACHE_HEAD) == 0)
            while (s_n < CACHE_MAX && fgets(line, sizeof(line), f))
                if (parse_row(line, &s_rows[s_n])) s_n++;
        fclose(f);
    }
    if (bus) sio2_unlock();
    log_info("ISOs lidas: %d codigo(s) guardados em %s", s_n, path);
}

static CacheRow *find(u64 name, u64 size, u32 mtime)
{
    for (int i = 0; i < s_n; i++)
        if (s_rows[i].name == name && s_rows[i].size == size && s_rows[i].mtime == mtime) return &s_rows[i];
    return NULL;
}

int iso_cache_get(const char *filename, u64 size, u32 mtime, char *id, int max_len)
{
    if (!s_loaded) cache_load();
    CacheRow *r = size ? find(name_hash(filename), size, mtime) : NULL;
    if (!r) return 0;
    r->seen = 1;
    s_hits++;
    snprintf(id, max_len, "%s", r->id);
    return 1;
}

void iso_cache_put(const char *filename, u64 size, u32 mtime, const char *id)
{
    s_reads++;
    if (!size || !id_ok(id)) return;
    u64 name = name_hash(filename);
    CacheRow *r = NULL;
    for (int i = 0; i < s_n && !r; i++) /* so a data mudou: fica no lugar da antiga */
        if (s_rows[i].name == name && s_rows[i].size == size) r = &s_rows[i];
    if (!r && s_n < CACHE_MAX) r = &s_rows[s_n++];
    if (!r)
        for (int i = 0; i < s_n && !r; i++)
            if (!s_rows[i].seen) r = &s_rows[i];
    if (!r) return;
    r->name = name;
    r->size = size;
    r->mtime = mtime;
    r->seen = 1;
    snprintf(r->id, sizeof(r->id), "%s", id);
    s_dirty = 1;
}

void iso_cache_flush(void)
{
    if (s_hits || s_reads) log_info("ISOs lidas: %d do arquivo, %d abertas agora", s_hits, s_reads);
    s_hits = s_reads = 0;
    if (!s_dirty) return;
    s_dirty = 0;
    char path[300];
    cache_path(path, sizeof(path));
    int bus = sio2_path_uses_bus(path), bad = 1;
    if (bus) sio2_lock();
    FILE *f = fopen(path, "w");
    if (f) {
        fputs(CACHE_HEAD, f);
        for (int i = 0; i < s_n; i++)
            fprintf(f, "%08x%08x %x%08x %x %s .\n", (unsigned)(s_rows[i].name >> 32), (unsigned)s_rows[i].name,
                    (unsigned)(s_rows[i].size >> 32), (unsigned)s_rows[i].size, (unsigned)s_rows[i].mtime, s_rows[i].id);
        bad = ferror(f) != 0;
        bad |= fclose(f) != 0;
    }
    if (bus) sio2_unlock();
    if (bad) log_warn("ISOs lidas: nao foi possivel gravar %s", path);
    else log_info("ISOs lidas: %d codigo(s) gravados em %s", s_n, path);
}
