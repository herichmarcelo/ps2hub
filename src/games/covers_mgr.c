#include "games/covers_mgr.h"
#include "games/scan.h"
#include "games/emu_manager.h"
#include "ui/games.h"
#include "gfx/cover.h"
#include "net/http_client.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "util/ini.h"
#include "util/log.h"
#include "util/i18n.h"
#include "irx/irx_modules.h"
#include "util/watchdog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <kernel.h>
#include <malloc.h>
#include <time.h>
#include <errno.h>

extern void *_gp;
extern char g_boot_path[256];

/* Detecta a raiz de armazenamento ativa priorizando o local do launcher.elf (g_boot_path) */
static const char *get_active_root(void) __attribute__((unused));
static const char *get_active_root(void)
{
    static char s_boot_root[256] = "";
    static const char *s_active_root = NULL;
    if (s_active_root && strcmp(s_active_root, "host:") != 0) return s_active_root;

    /* 1. Prioriza o dispositivo/diretório de onde launcher.elf foi carregado */
    if (g_boot_path[0] != '\0') {
        strncpy(s_boot_root, g_boot_path, sizeof(s_boot_root) - 1);
        s_boot_root[sizeof(s_boot_root) - 1] = '\0';

        char *slash = strrchr(s_boot_root, '/');
        if (!slash) slash = strrchr(s_boot_root, '\\');
        if (slash) {
            *slash = '\0';
        } else {
            char *colon = strchr(s_boot_root, ':');
            if (colon) *(colon + 1) = '\0';
        }

        if (s_boot_root[0] != '\0') {
            char test_dir[264];
            size_t blen = strlen(s_boot_root);
            if (strchr(s_boot_root, '/') == NULL && s_boot_root[blen - 1] == ':') {
                snprintf(test_dir, sizeof(test_dir), "%s/", s_boot_root);
            } else {
                snprintf(test_dir, sizeof(test_dir), "%s", s_boot_root);
            }
            DIR *bd = opendir(test_dir);
            if (!bd) bd = opendir(s_boot_root);
            if (bd) {
                closedir(bd);
                s_active_root = s_boot_root;
                return s_active_root;
            }
            /* Confia em prefixos de armazenamento reais mesmo se opendir na raiz falhar */
            if (strncmp(s_boot_root, "mmce", 4) == 0 ||
                strncmp(s_boot_root, "mass", 4) == 0 ||
                strncmp(s_boot_root, "hdd", 3) == 0) {
                s_active_root = s_boot_root;
                return s_active_root;
            }
        }
    }

    int is_mmce_boot = (strncmp(g_boot_path, "mmce", 4) == 0);
    static const char *const k_probes[] = { "mass:", "mass0:", "host:", NULL };
    if (is_mmce_boot) {
        static const char *const k_mmce_probes[] = { "mmce0:", "mmce1:", NULL };
        for (int i = 0; k_mmce_probes[i]; i++) {
            if (i == 1 && !mmce1_allowed()) break; /* slot 2 e do MX4SIO */
            char test_dir[24];
            snprintf(test_dir, sizeof(test_dir), "%s/", k_mmce_probes[i]);
            DIR *d = opendir(test_dir);
            if (!d) d = opendir(k_mmce_probes[i]);
            if (d) {
                closedir(d);
                s_active_root = k_mmce_probes[i];
                return s_active_root;
            }
        }
    }
    for (int i = 0; k_probes[i]; i++) {
        char test_dir[24];
        snprintf(test_dir, sizeof(test_dir), "%s/", k_probes[i]);
        DIR *d = opendir(test_dir);
        if (!d) d = opendir(k_probes[i]);
        if (d) {
            closedir(d);
            s_active_root = k_probes[i];
            return s_active_root;
        }
    }

    return "mass:";
}

/* Casa das capas dos jogos PS2 (modelo NULD, 1.0.85): a pasta de onde o launcher.elf foi carregado, a
 * mesma de SYS-CONF e SYS-LOAD. HUB em mmce0:/launcher.elf -> mmce0:/COVER; HUB no pendrive ->
 * mass0:/COVER. Memory card (8 MB) nunca guarda capas: vale mass0:, o padrao do NULD
 * (ref_nuld/launcher.c:132). */
static const char *covers_home(void)
{
    const char *r = get_active_root();
    if (!r || !r[0] || strncmp(r, "mc0:", 4) == 0 || strncmp(r, "mc1:", 4) == 0) return "mass0:";
    return r;
}

static int covers_ms_since(clock_t t0);

/* Monta lista deduplicada de raízes de busca de capas, começando pela raiz ativa */
static void build_cover_roots(const char **out, int max_out, int include_host, int include_smb)
{
    int count = 0;
    const char *active = get_active_root();
    const char *candidates[9];
    int n_cand = 0;

    int is_mmce_boot = (strncmp(g_boot_path, "mmce", 4) == 0);
    int is_host_boot = (strncmp(g_boot_path, "host", 4) == 0);

    candidates[n_cand++] = (active && active[0]) ? active : "mass:";
    candidates[n_cand++] = "mass:";
    candidates[n_cand++] = "mass0:";
    candidates[n_cand++] = "mass1:";
    if (is_mmce_boot) {
        candidates[n_cand++] = "mmce0:";
        if (mmce1_allowed()) candidates[n_cand++] = "mmce1:";
    }
    if (include_host && is_host_boot) candidates[n_cand++] = "host:";
    if (include_smb)  candidates[n_cand++] = "smb:";

    for (int i = 0; i < n_cand && count < max_out - 1; i++) {
        const char *c = candidates[i];
        if (!c || !c[0]) continue;
        int dup = 0;
        for (int j = 0; j < count; j++) {
            if (strcmp(out[j], c) == 0) {
                dup = 1;
                break;
            }
        }
        if (!dup) out[count++] = c;
    }
    out[count] = NULL;
}

/* Gera até 8 variações de nome/código (OPL, Dash, Underscore, Clean e Original) */
static int get_serial_candidates(const char *serial, char out_candidates[8][32]) __attribute__((unused));
static int get_serial_candidates(const char *serial, char out_candidates[8][32])
{
    int count = 0;
    if (!serial || !serial[0]) return 0;

    /* 1. Serial original exatamente como fornecido */
    strncpy(out_candidates[count++], serial, 31);
    out_candidates[count - 1][31] = '\0';

    /* Verifica prefixo de letras (ex: SLUS, SCES, SLPS, MALL, etc.) */
    int let_cnt = 0;
    while (serial[let_cnt] && isalpha((unsigned char)serial[let_cnt])) let_cnt++;

    if (let_cnt >= 2 && let_cnt <= 5) {
        char prefix[8];
        snprintf(prefix, sizeof(prefix), "%.*s", let_cnt, serial);
        for (int i = 0; prefix[i]; i++) prefix[i] = toupper((unsigned char)prefix[i]);

        /* Extrai dígitos */
        char digits[16];
        int d_cnt = 0;
        for (int i = let_cnt; serial[i] && d_cnt < (int)sizeof(digits) - 1; i++) {
            if (isdigit((unsigned char)serial[i])) {
                digits[d_cnt++] = serial[i];
            }
        }
        digits[d_cnt] = '\0';

        if (d_cnt >= 4) {
            char cand[32];
            /* Formato Dash: PREFIX-DIGITS (ex: SLUS-21065 ou SLPS-00004) */
            snprintf(cand, sizeof(cand), "%s-%s", prefix, digits);
            int exists = 0;
            for (int k = 0; k < count; k++) { if (strcmp(out_candidates[k], cand) == 0) exists = 1; }
            if (!exists && count < 8) snprintf(out_candidates[count++], 32, "%s", cand);

            /* Formato OPL: PREFIX_XXX.YY (se tiver 5 dígitos) */
            if (d_cnt == 5) {
                snprintf(cand, sizeof(cand), "%s_%.3s.%.2s", prefix, digits, digits + 3);
                exists = 0;
                for (int k = 0; k < count; k++) { if (strcmp(out_candidates[k], cand) == 0) exists = 1; }
                if (!exists && count < 8) snprintf(out_candidates[count++], 32, "%s", cand);
            }

            /* Formato Underscore: PREFIX_DIGITS (ex: SLPS_00004) */
            snprintf(cand, sizeof(cand), "%s_%s", prefix, digits);
            exists = 0;
            for (int k = 0; k < count; k++) { if (strcmp(out_candidates[k], cand) == 0) exists = 1; }
            if (!exists && count < 8) snprintf(out_candidates[count++], 32, "%s", cand);

            /* Formato Clean: PREFIXDIGITS (ex: SLPS00004) */
            snprintf(cand, sizeof(cand), "%s%s", prefix, digits);
            exists = 0;
            for (int k = 0; k < count; k++) { if (strcmp(out_candidates[k], cand) == 0) exists = 1; }
            if (!exists && count < 8) snprintf(out_candidates[count++], 32, "%s", cand);
        }
    }

    return count;
}

static volatile int s_covers_rev = 0;
static volatile int s_dl_state   = 0; /* 0=Inativo, 1=Conectando, 2=Baixando, 3=Concluido, <0=Erro */
static volatile int s_dl_done    = 0;
static volatile int s_dl_total   = 0;
static volatile int s_dl_got     = 0;

int covers_get_dl_status(int *out_done, int *out_total, int *out_got)
{
    if (out_done) *out_done = s_dl_done;
    if (out_total) *out_total = s_dl_total;
    if (out_got) *out_got = s_dl_got;
    return s_dl_state;
}

int covers_get_revision(void)
{
    return s_covers_rev;
}

int covers_is_valid_serial(const char *s)
{
    if (!s || strlen(s) < 8) return 0;
    if (strncmp(s, "PS2_", 4) == 0 ||
        strncmp(s, "APP_", 4) == 0 ||
        strncmp(s, "HDL_", 4) == 0 ||
        strncmp(s, "SMB_", 4) == 0 ||
        strncmp(s, "NO_ID", 5) == 0) {
        return 0;
    }
    int letters = 0;
    while (s[letters] && isalpha((unsigned char)s[letters])) letters++;
    if (letters < 3 || letters > 5) return 0;
    return 1;
}

void covers_serial_to_dash(const char *in, char *out, int max_len)
{
    if (!in || !out || max_len < 2) return;
    int len = strlen(in);

    /* Padrão OPL: 4 letras + '_' + 3 dígitos + '.' + 2 dígitos (ex: MALL_026.04 -> MALL-02604) */
    if (len >= 10 && in[4] == '_' && (in[8] == '.' || in[7] == '.')) {
        int j = 0;
        for (int i = 0; in[i] && j < max_len - 1; i++) {
            if (in[i] == '_') {
                out[j++] = '-';
            } else if (in[i] == '.') {
                /* Omite o ponto */
            } else {
                out[j++] = in[i];
            }
        }
        out[j] = '\0';
        return;
    }

    /* Padrão com traço mantido */
    strncpy(out, in, max_len - 1);
    out[max_len - 1] = '\0';
}

void covers_serial_to_opl(const char *in, char *out, int max_len)
{
    if (!in || !out || max_len < 2) return;
    int len = strlen(in);

    /* Padrão Dash: 4 letras + '-' + 5 dígitos (ex: MALL-02604 -> MALL_026.04) */
    if (len >= 10 && in[4] == '-' && in[5] >= '0' && in[5] <= '9') {
        snprintf(out, max_len, "%.4s_%.3s.%.2s", in, in + 5, in + 8);
        return;
    }

    strncpy(out, in, max_len - 1);
    out[max_len - 1] = '\0';
}

/* ─── Utilitário de Diretórios ────────────────────────────────────────────── */
static void ensure_dir_exists(const char *dir)
{
    if (!dir || !dir[0]) return;
    char tmp[256];
    strncpy(tmp, dir, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char orig = *p;
            *p = '\0';
            mkdir(tmp, 0777);
            *p = orig;
        }
    }
    mkdir(tmp, 0777);
}

/* ─── Cache de Falhas Definitivas de Capas (cover_failures.txt) ──────────────── */
typedef struct {
    char type[16];   /* "PS2", "SNES", "MEGADRIVE", etc. */
    char id[64];     /* Serial (ex: SLPS-02368) ou nome da ROM */
    char date[16];   /* "2026-11-24" */
    char reason[32]; /* "404_NOT_FOUND" */
} CoverFailureEntry;

#define MAX_COVER_FAILURES 512
static CoverFailureEntry s_failure_cache[MAX_COVER_FAILURES];
static int s_failure_count = 0;
static int s_failure_loaded = 0;

static const char *get_failure_cache_path(void)
{
    static char s_path[256] = "";
    if (s_path[0]) return s_path;
    const char *root = get_active_root();
    snprintf(s_path, sizeof(s_path), "%s/SYS-CONF/cover_failures.txt", root);
    return s_path;
}

static void covers_failure_cache_load(void)
{
    if (s_failure_loaded) return;
    s_failure_loaded = 1;
    s_failure_count = 0;

    const char *path = get_failure_cache_path();
    FILE *f = fopen(path, "r");
    if (!f) return;

    char line[160];
    while (fgets(line, sizeof(line), f) && s_failure_count < MAX_COVER_FAILURES) {
        char *nl = strchr(line, '\r'); if (nl) *nl = '\0';
        nl = strchr(line, '\n'); if (nl) *nl = '\0';
        if (!line[0] || line[0] == '#') continue;

        char type[16] = "", id[64] = "", date[16] = "", reason[32] = "";
        char *p1 = strchr(line, '|');
        if (!p1) continue;
        *p1 = '\0';
        snprintf(type, sizeof(type), "%.15s", line);

        char *p2 = strchr(p1 + 1, '|');
        if (!p2) continue;
        *p2 = '\0';
        snprintf(id, sizeof(id), "%s", p1 + 1);

        char *p3 = strchr(p2 + 1, '|');
        if (p3) {
            *p3 = '\0';
            snprintf(date, sizeof(date), "%s", p2 + 1);
            snprintf(reason, sizeof(reason), "%s", p3 + 1);
        } else {
            snprintf(date, sizeof(date), "%s", p2 + 1);
            snprintf(reason, sizeof(reason), "404_NOT_FOUND");
        }

        CoverFailureEntry *e = &s_failure_cache[s_failure_count++];
        snprintf(e->type, sizeof(e->type), "%s", type);
        snprintf(e->id, sizeof(e->id), "%s", id);
        snprintf(e->date, sizeof(e->date), "%s", date);
        snprintf(e->reason, sizeof(e->reason), "%s", reason);
    }
    fclose(f);
    log_info("covers_mgr: Cache de falhas carregado com %d itens de %s", s_failure_count, path);
}

int covers_failure_cache_has(const char *type, const char *id)
{
    if (!type || !id || !id[0]) return 0;
    covers_failure_cache_load();
    for (int i = 0; i < s_failure_count; i++) {
        if (strcasecmp(s_failure_cache[i].type, type) == 0 &&
            strcasecmp(s_failure_cache[i].id, id) == 0) {
            return 1;
        }
    }
    return 0;
}

void covers_failure_cache_add(const char *type, const char *id, const char *reason)
{
    if (!type || !id || !id[0]) return;
    covers_failure_cache_load();
    if (covers_failure_cache_has(type, id)) return;

    if (s_failure_count < MAX_COVER_FAILURES) {
        CoverFailureEntry *e = &s_failure_cache[s_failure_count++];
        strncpy(e->type, type, sizeof(e->type) - 1);
        strncpy(e->id, id, sizeof(e->id) - 1);
        strncpy(e->date, "2026-11-24", sizeof(e->date) - 1);
        strncpy(e->reason, reason ? reason : "404_NOT_FOUND", sizeof(e->reason) - 1);
    }

    const char *path = get_failure_cache_path();
    char dir[256];
    snprintf(dir, sizeof(dir), "%s/SYS-CONF", get_active_root());
    ensure_dir_exists(dir);

    FILE *f = fopen(path, "a");
    if (f) {
        fprintf(f, "%s|%s|2026-11-24|%s\n", type, id, reason ? reason : "404_NOT_FOUND");
        fclose(f);
        log_info("covers_mgr: Registrado no cache de falhas: %s|%s", type, id);
    }
}

void covers_failure_cache_remove(const char *type, const char *id)
{
    if (!type || !id || !id[0]) return;
    covers_failure_cache_load();

    int found = 0;
    for (int i = 0; i < s_failure_count; i++) {
        if (strcasecmp(s_failure_cache[i].type, type) == 0 &&
            strcasecmp(s_failure_cache[i].id, id) == 0) {
            for (int j = i; j < s_failure_count - 1; j++) {
                s_failure_cache[j] = s_failure_cache[j + 1];
            }
            s_failure_count--;
            found = 1;
            i--;
        }
    }

    if (!found) return;

    const char *path = get_failure_cache_path();
    FILE *f = fopen(path, "w");
    if (f) {
        for (int i = 0; i < s_failure_count; i++) {
            fprintf(f, "%s|%s|%s|%s\n",
                    s_failure_cache[i].type,
                    s_failure_cache[i].id,
                    s_failure_cache[i].date,
                    s_failure_cache[i].reason);
        }
        fclose(f);
        log_info("covers_mgr: Removido do cache de falhas: %s|%s", type, id);
    }
}

void covers_failure_cache_clear_type(const char *type)
{
    if (!type || !type[0]) return;
    covers_failure_cache_load();

    int found = 0;
    for (int i = 0; i < s_failure_count; i++) {
        if (strcasecmp(s_failure_cache[i].type, type) == 0) {
            for (int j = i; j < s_failure_count - 1; j++) {
                s_failure_cache[j] = s_failure_cache[j + 1];
            }
            s_failure_count--;
            found = 1;
            i--;
        }
    }

    if (!found) return;

    const char *path = get_failure_cache_path();
    FILE *f = fopen(path, "w");
    if (f) {
        for (int i = 0; i < s_failure_count; i++) {
            fprintf(f, "%s|%s|%s|%s\n",
                    s_failure_cache[i].type,
                    s_failure_cache[i].id,
                    s_failure_cache[i].date,
                    s_failure_cache[i].reason);
        }
        fclose(f);
        log_info("covers_mgr: Limpo cache de falhas para o tipo: %s", type);
    }
}

/* ─── Contagem de Arquivos .c16 Legados ────────────────────────────────────── */
int covers_count_legacy_c16(void)
{
    int total = 0;
    const char *active = get_active_root();
    int is_mmce_boot = (strncmp(g_boot_path, "mmce", 4) == 0);
    const char *roots[4] = {
        (active && active[0]) ? active : "mass:",
        is_mmce_boot ? NULL : "mass0:",
        NULL,
        NULL
    };
    if (roots[1] && strcmp(roots[0], roots[1]) == 0) roots[1] = NULL;
    for (int r = 0; roots[r]; r++) {
        char dir_path[256];
        const char *dirs[] = { "covers", "COVER", NULL };
        for (int d = 0; dirs[d]; d++) {
            snprintf(dir_path, sizeof(dir_path), "%s/%s", roots[r], dirs[d]);
            DIR *dp = opendir(dir_path);
            if (!dp) {
                snprintf(dir_path, sizeof(dir_path), "%s%s", roots[r], dirs[d]);
                dp = opendir(dir_path);
            }
            if (dp) {
                struct dirent *ent;
                while ((ent = readdir(dp)) != NULL) {
                    size_t nl = strlen(ent->d_name);
                    if (nl >= 4 && strcasecmp(ent->d_name + nl - 4, ".c16") == 0) {
                        total++;
                    }
                }
                closedir(dp);
            }
        }

        snprintf(dir_path, sizeof(dir_path), "%s/EMULADORES", roots[r]);
        DIR *emudp = opendir(dir_path);
        if (emudp) {
            struct dirent *emu_ent;
            while ((emu_ent = readdir(emudp)) != NULL) {
                if (emu_ent->d_name[0] == '.') continue;
                char emu_cov[384];
                snprintf(emu_cov, sizeof(emu_cov), "%s/EMULADORES/%s/COVER", roots[r], emu_ent->d_name);
                DIR *cov_dp = opendir(emu_cov);
                if (cov_dp) {
                    struct dirent *cov_ent;
                    while ((cov_ent = readdir(cov_dp)) != NULL) {
                        size_t nl = strlen(cov_ent->d_name);
                        if (nl >= 4 && strcasecmp(cov_ent->d_name + nl - 4, ".c16") == 0) {
                            total++;
                        }
                    }
                    closedir(cov_dp);
                }
            }
            closedir(emudp);
        }
    }
    log_info("covers_mgr: Arquivos .c16 legados encontrados no disco: %d (preservados e ignorados)", total);
    return total;
}

/* ─── Migração de PNGs de Emuladores de COVER para <CONSOLE>/COVER ──────────── */
void covers_migrate_emu_pngs(void)
{
    const char *active = get_active_root();
    int is_mmce_boot = (strncmp(g_boot_path, "mmce", 4) == 0);
    const char *roots[4] = {
        (active && active[0]) ? active : "mass:",
        is_mmce_boot ? NULL : "mass0:",
        NULL,
        NULL
    };
    if (roots[1] && strcmp(roots[0], roots[1]) == 0) roots[1] = NULL;
    int moved = 0, skipped = 0, unk = 0;

    for (int r = 0; roots[r]; r++) {
        const char *root = roots[r];
        char cover_dir[256];
        snprintf(cover_dir, sizeof(cover_dir), "%s/COVER", root);
        DIR *dp = opendir(cover_dir);
        if (!dp) {
            snprintf(cover_dir, sizeof(cover_dir), "%s/covers", root);
            dp = opendir(cover_dir);
        }
        if (!dp) continue;

        struct dirent *ent;
        while ((ent = readdir(dp)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl < 5 || strcasecmp(ent->d_name + nl - 4, ".png") != 0) continue;

            char stem[128];
            strncpy(stem, ent->d_name, sizeof(stem) - 1);
            stem[sizeof(stem) - 1] = '\0';
            stem[nl - 4] = '\0';

            if (covers_is_valid_serial(stem)) continue;

            char target_console[32] = "";
            char target_stem[128] = "";

            char emu_base[256];
            snprintf(emu_base, sizeof(emu_base), "%s/EMULADORES", root);
            DIR *emudp = opendir(emu_base);
            if (emudp) {
                struct dirent *eent;
                while ((eent = readdir(emudp)) != NULL) {
                    if (eent->d_name[0] == '.') continue;
                    size_t c_len = strlen(eent->d_name);
                    if (strncasecmp(stem, eent->d_name, c_len) == 0 && stem[c_len] == '_') {
                        strncpy(target_console, eent->d_name, sizeof(target_console) - 1);
                        strncpy(target_stem, stem + c_len + 1, sizeof(target_stem) - 1);
                        break;
                    }
                }
                closedir(emudp);
            }

            if (target_console[0] && target_stem[0]) {
                char target_dir[384], dst_path[512], src_path[512];
                snprintf(target_dir, sizeof(target_dir), "%s/EMULADORES/%s/COVER", root, target_console);
                ensure_dir_exists(target_dir);

                snprintf(src_path, sizeof(src_path), "%s/%s", cover_dir, ent->d_name);
                snprintf(dst_path, sizeof(dst_path), "%s/%s.png", target_dir, target_stem);

                FILE *fchk = fopen(dst_path, "rb");
                if (fchk) {
                    fclose(fchk);
                    log_warn("covers_mgr: Conflito ao migrar '%s', destino ja existe: %s (pulado)", src_path, dst_path);
                    skipped++;
                } else {
                    if (rename(src_path, dst_path) == 0) {
                        log_info("covers_mgr: Migrado: %s -> %s", src_path, dst_path);
                        moved++;
                    } else {
                        log_warn("covers_mgr: Falha ao mover %s -> %s", src_path, dst_path);
                        skipped++;
                    }
                }
            } else {
                log_info("covers_mgr: Arquivo nao identificado para migracao na pasta COVER: %s", ent->d_name);
                unk++;
            }
        }
        closedir(dp);
    }
    log_info("covers_mgr: Migracao concluida (movidos: %d, pulados/conflito: %d, nao identificados: %d)", moved, skipped, unk);
}

/* Pedido de parada (partida de jogo, covers_shutdown): buscas e tarefas de capas param entre um
 * arquivo e outro, sem trava presa. Derrubar a tarefa no meio de um acesso a arquivo prendia as
 * travas do SIO2 e do fileXio e travava o HUB (foto do vigia, 1.0.83). */
static volatile int s_covers_stop = 0;

/* ─── Localização Universal de Arquivos de Capa (.jpg / .png) ──────────────── */

static FILE *covers_find_file(const char *serial, char *out_found_path, size_t max_out)
{
    if (!serial || !serial[0]) return NULL;

    const LauncherConfig *cfg = ini_get();
    int has_smb1 = (smb_manager_is_connected() && cfg && cfg->smb_proto == 1);
    const char *roots[10];
    build_cover_roots(roots, 10, 1, has_smb1);

    const char *exts[] = { "png", "jpg", "jpeg", "PNG", "JPG", "JPEG", NULL };

    /* 1. Separa chave composta se houver separador '|' (ex: "ID|STEM" ou "SCES_538.16|Sly 3") */
    char part1[96] = "";
    char part2[96] = "";
    const char *pipe = strchr(serial, '|');
    if (pipe) {
        size_t p1_len = (size_t)(pipe - serial);
        if (p1_len >= sizeof(part1)) p1_len = sizeof(part1) - 1;
        strncpy(part1, serial, p1_len);
        part1[p1_len] = '\0';
        strncpy(part2, pipe + 1, sizeof(part2) - 1);
        part2[sizeof(part2) - 1] = '\0';
    } else {
        strncpy(part1, serial, sizeof(part1) - 1);
        part1[sizeof(part1) - 1] = '\0';
    }

    char emu_folder[32] = "POPS";
    if (games_is_emulator_mode()) {
        const char *cur_c = games_get_emulator_console();
        if (cur_c && cur_c[0]) {
            strncpy(emu_folder, cur_c, sizeof(emu_folder) - 1);
            emu_folder[sizeof(emu_folder) - 1] = '\0';
        }
    }

    /* Lista de candidatos para testar */
    char cand_buf[48][160];
    const char *candidates[48];
    int cand_count = 0;

    #define PUSH_CAND(str) do { \
        const char *_s = (str); \
        if (_s && _s[0] && cand_count < 47) { \
            int _exists = 0; \
            for (int _k = 0; _k < cand_count; _k++) { \
                if (strcasecmp(candidates[_k], _s) == 0) { _exists = 1; break; } \
            } \
            if (!_exists) { \
                strncpy(cand_buf[cand_count], _s, sizeof(cand_buf[0]) - 1); \
                cand_buf[cand_count][sizeof(cand_buf[0]) - 1] = '\0'; \
                candidates[cand_count] = cand_buf[cand_count]; \
                cand_count++; \
            } \
        } \
    } while (0)

    const char *parts[2] = { part1, part2 };
    int has_valid_serial = 0;
    int is_pops = (strcasecmp(emu_folder, "POPS") == 0 || strcasecmp(emu_folder, "PS1") == 0 ||
                   strstr(serial, "POPS") != NULL || strstr(serial, "pops") != NULL ||
                   strstr(serial, "PS1") != NULL || strstr(serial, "ps1") != NULL);

    char pops_rom_sub[128] = "";

    for (int p_idx = 0; p_idx < 2; p_idx++) {
        const char *raw = parts[p_idx];
        if (!raw || !raw[0]) continue;

        char clean[128];
        strncpy(clean, raw, sizeof(clean) - 1);
        clean[sizeof(clean) - 1] = '\0';

        /* Trim */
        char *s = clean;
        while (*s == ' ' || *s == '\t') s++;
        if (s != clean) memmove(clean, s, strlen(s) + 1);
        size_t slen = strlen(clean);
        while (slen > 0 && (clean[slen - 1] == ' ' || clean[slen - 1] == '\t')) clean[--slen] = '\0';

        /* Remove extensao se houver */
        char *dot = strrchr(clean, '.');
        if (dot && (strcasecmp(dot, ".cue") == 0 || strcasecmp(dot, ".vcd") == 0 ||
                    strcasecmp(dot, ".iso") == 0 || strcasecmp(dot, ".bin") == 0 ||
                    strcasecmp(dot, ".elf") == 0)) {
            *dot = '\0';
            slen = strlen(clean);
            while (slen > 0 && (clean[slen - 1] == ' ' || clean[slen - 1] == '\t')) clean[--slen] = '\0';
        }

        const char *stem = clean;
        /* Nos emuladores a chave e "SNES_<slug>|<arquivo>": "SNES_" tem 4 letras e passava por codigo de jogo
         * de PS2, e a busca ia so para <raiz>/COVER, nunca para EMULADORES/SNES/COVER (1.0.91) */
        int is_ser = !games_is_emulator_mode() && covers_is_valid_serial(clean);
        if (is_ser) has_valid_serial = 1;

        const char *under = strchr(clean, '_');
        if (under && !is_ser) {
            size_t pflen = (size_t)(under - clean);
            if (pflen < sizeof(emu_folder) && !games_is_emulator_mode()) {
                snprintf(emu_folder, sizeof(emu_folder), "%.*s", (int)pflen, clean);
            }
            stem = under + 1;
        }

        if (is_ser) {
            char c_dash[32], c_opl[32], c_dash_cov[36], c_opl_cov[36];
            covers_serial_to_dash(clean, c_dash, sizeof(c_dash));
            covers_serial_to_opl(clean, c_opl, sizeof(c_opl));
            snprintf(c_dash_cov, sizeof(c_dash_cov), "%s_COV", c_dash);
            snprintf(c_opl_cov, sizeof(c_opl_cov), "%s_COV", c_opl);

            PUSH_CAND(c_dash);
            PUSH_CAND(c_opl);
            PUSH_CAND(c_dash_cov);
            PUSH_CAND(c_opl_cov);
            PUSH_CAND(clean);
        }

        /* Variantes de nome/stem */
        char c_stem[128], c_spaces[128], c_unders[128], c_tags_removed[128];
        char c_cov_stem[136], c_cov_spaces[136], c_cov_unders[136];
        char c_vcd[136], c_vcd_cov[140], c_cue[136], c_cue_cov[140];

        strncpy(c_stem, stem, sizeof(c_stem) - 1); c_stem[sizeof(c_stem) - 1] = '\0';
        strncpy(c_spaces, stem, sizeof(c_spaces) - 1); c_spaces[sizeof(c_spaces) - 1] = '\0';
        strncpy(c_unders, stem, sizeof(c_unders) - 1); c_unders[sizeof(c_unders) - 1] = '\0';

        for (int i = 0; c_spaces[i]; i++) if (c_spaces[i] == '_') c_spaces[i] = ' ';
        for (int i = 0; c_unders[i]; i++) if (c_unders[i] == ' ') c_unders[i] = '_';

        if (is_pops && !pops_rom_sub[0]) {
            strncpy(pops_rom_sub, c_spaces, sizeof(pops_rom_sub) - 1);
        }

        size_t ti = 0; int in_p = 0, in_b = 0;
        for (size_t i = 0; c_spaces[i] && ti < sizeof(c_tags_removed) - 1; i++) {
            char ch = c_spaces[i];
            if (ch == '(') { in_p++; continue; }
            if (ch == ')') { if (in_p > 0) in_p--; continue; }
            if (ch == '[') { in_b++; continue; }
            if (ch == ']') { if (in_b > 0) in_b--; continue; }
            if (!in_p && !in_b) c_tags_removed[ti++] = ch;
        }
        while (ti > 0 && (c_tags_removed[ti - 1] == ' ' || c_tags_removed[ti - 1] == '\t')) ti--;
        c_tags_removed[ti] = '\0';

        snprintf(c_cov_stem, sizeof(c_cov_stem), "%s_COV", c_stem);
        snprintf(c_cov_spaces, sizeof(c_cov_spaces), "%s_COV", c_spaces);
        snprintf(c_cov_unders, sizeof(c_cov_unders), "%s_COV", c_unders);
        snprintf(c_vcd, sizeof(c_vcd), "%s.VCD", c_spaces);
        snprintf(c_vcd_cov, sizeof(c_vcd_cov), "%s.VCD_COV", c_spaces);
        snprintf(c_cue, sizeof(c_cue), "%s.cue", c_spaces);
        snprintf(c_cue_cov, sizeof(c_cue_cov), "%s.cue_COV", c_spaces);

        PUSH_CAND(c_spaces);
        PUSH_CAND(c_stem);
        PUSH_CAND(c_unders);
        if (c_tags_removed[0]) PUSH_CAND(c_tags_removed);
        PUSH_CAND(c_cov_spaces);
        PUSH_CAND(c_cov_stem);
        PUSH_CAND(c_cov_unders);
        PUSH_CAND(c_vcd);
        PUSH_CAND(c_vcd_cov);
        PUSH_CAND(c_cue);
        PUSH_CAND(c_cue_cov);
    }

    candidates[cand_count] = NULL;

    /* Diretórios a verificar */
    char dir_sub[64][384];
    int dir_count = 0;
    #define ADD_DIR(dpath) do { \
        if (dir_count < 63) { \
            strncpy(dir_sub[dir_count], (dpath), sizeof(dir_sub[0]) - 1); \
            dir_sub[dir_count][sizeof(dir_sub[0]) - 1] = '\0'; \
            dir_count++; \
        } \
    } while (0)

    for (int r = 0; roots[r]; r++) {
        const char *rt = roots[r];
        char b[320];
        if (is_pops) {
            snprintf(b, sizeof(b), "%s/EMULADORES/POPS/COVER", rt); ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/EMULADORES/POPS", rt);       ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/POPS/COVER", rt);            ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/POPS/ART", rt);              ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/POPS", rt);                  ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/ART", rt);                   ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/COVER", rt);                 ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/covers", rt);                ADD_DIR(b);
            if (pops_rom_sub[0]) {
                snprintf(b, sizeof(b), "%s/EMULADORES/POPS/ROMS/%s", rt, pops_rom_sub); ADD_DIR(b);
            }
            snprintf(b, sizeof(b), "%s/EMULADORES/PS1/COVER", rt);  ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/EMULADORES/PS1", rt);        ADD_DIR(b);
        } else if (!has_valid_serial) {
            snprintf(b, sizeof(b), "%s/EMULADORES/%s/COVER", rt, emu_folder); ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/EMULADORES/%s", rt, emu_folder);       ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/COVER", rt);                           ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/ART", rt);                             ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/covers", rt);                          ADD_DIR(b);
        } else {
            snprintf(b, sizeof(b), "%s/COVER", rt);  ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/ART", rt);    ADD_DIR(b);
            snprintf(b, sizeof(b), "%s/covers", rt); ADD_DIR(b);
        }
    }

    FILE *f = NULL;

    /* 1. Busca rápida direta por fopen (somente em pastas que existem) */
    for (int d = 0; d < dir_count && !f && !s_covers_stop; d++) {
        DIR *chk = opendir(dir_sub[d]);
        if (!chk) {
            dir_sub[d][0] = '\0';
            continue;
        }
        closedir(chk);
        for (int c = 0; c < cand_count && !f && !s_covers_stop; c++) {
            for (int ex = 0; exts[ex] && !f && !s_covers_stop; ex++) {
                char test_path[512];
                snprintf(test_path, sizeof(test_path), "%s/%s.%s", dir_sub[d], candidates[c], exts[ex]);
                f = fopen(test_path, "rb");
                if (f) {
                    if (out_found_path && max_out > 0) {
                        strncpy(out_found_path, test_path, max_out - 1);
                        out_found_path[max_out - 1] = '\0';
                    }
                    return f;
                }
            }
        }
    }

    /* 2. Fallback case-insensitive via opendir */
    for (int d = 0; d < dir_count && !f && !s_covers_stop; d++) {
        if (!dir_sub[d][0]) continue;
        DIR *dp = opendir(dir_sub[d]);
        if (!dp) continue;

        struct dirent *de;
        while (!s_covers_stop && (de = readdir(dp)) != NULL && !f) {
            if (de->d_name[0] == '.') continue;
            size_t nlen = strlen(de->d_name);
            if (nlen < 5) continue;

            const char *fdot = strrchr(de->d_name, '.');
            if (!fdot) continue;
            const char *fext = fdot + 1;

            int ext_match = 0;
            for (int ex = 0; exts[ex]; ex++) {
                if (strcasecmp(fext, exts[ex]) == 0) { ext_match = 1; break; }
            }
            if (!ext_match) continue;

            /* Base do arquivo sem extensão */
            char base[160];
            size_t blen = (size_t)(fdot - de->d_name);
            if (blen >= sizeof(base)) blen = sizeof(base) - 1;
            strncpy(base, de->d_name, blen);
            base[blen] = '\0';

            /* Compara com candidates case-insensitively */
            for (int c = 0; c < cand_count; c++) {
                if (strcasecmp(base, candidates[c]) == 0) {
                    char full_found[512];
                    snprintf(full_found, sizeof(full_found), "%s/%s", dir_sub[d], de->d_name);
                    f = fopen(full_found, "rb");
                    if (f) {
                        if (out_found_path && max_out > 0) {
                            strncpy(out_found_path, full_found, max_out - 1);
                            out_found_path[max_out - 1] = '\0';
                        }
                        break;
                    }
                }
            }
        }
        closedir(dp);
    }

    return f;
}

/* ─── Checagem de Capas Existentes (.jpg, .png e .c16) ────────────────────── */
static int covers_has_c16(const char *serial)
{
    if (!serial || !serial[0]) return 0;

    char part1[96] = "", part2[96] = "";
    const char *pipe = strchr(serial, '|');
    if (pipe) {
        size_t p1_len = (size_t)(pipe - serial);
        if (p1_len >= sizeof(part1)) p1_len = sizeof(part1) - 1;
        memcpy(part1, serial, p1_len);
        part1[p1_len] = '\0';
        snprintf(part2, sizeof(part2), "%s", pipe + 1);
    } else {
        snprintf(part1, sizeof(part1), "%s", serial);
    }

    char dash[32] = "", opl[32] = "";
    if (part1[0]) {
        covers_serial_to_dash(part1, dash, sizeof(dash));
        covers_serial_to_opl(part1, opl, sizeof(opl));
    }

    const char *active = get_active_root();
    int is_mmce_boot = (strncmp(g_boot_path, "mmce", 4) == 0);
    const char *roots[4] = {
        (active && active[0]) ? active : "mass:",
        is_mmce_boot ? NULL : "mass0:",
        NULL,
        NULL
    };
    if (roots[1] && strcmp(roots[0], roots[1]) == 0) roots[1] = NULL;
    const char *ids[4]   = { dash, opl, part1, part2 };
    const char *sfxs[2]  = { "", "_s" };

    for (int r = 0; roots[r]; r++) {
        for (int k = 0; k < 4; k++) {
            if (!ids[k][0]) continue;
            for (int s = 0; s < 2; s++) {
                char path[256];
                snprintf(path, sizeof(path), "%s/COVER/%s%s.c16", roots[r], ids[k], sfxs[s]);
                FILE *f = fopen(path, "rb");
                if (!f) continue;
                unsigned hdr[4] = {0};
                int valid = (fread(hdr, 16, 1, f) == 1 && memcmp(hdr, "C16\0", 4) == 0);
                fclose(f);
                if (valid) return 1;
            }
        }
    }
    return 0;
}

/* Conferencia antiga (imagens em varias pastas e dispositivos, depois .c16). So para a busca manual do
 * menu de PS1 do modo emulador; os jogos PS2 usam covers_has_cover (1 arquivo em <casa>/COVER). */
static int covers_has_cover_search(const char *serial)
{
    if (!serial || !serial[0]) return 0;
    char found_path[512];
    FILE *f = covers_find_file(serial, found_path, sizeof(found_path));
    if (f) {
        fclose(f);
        return 1;
    }
    return covers_has_c16(serial);
}

int covers_has_emu_cover(const char *cover_dir, const char *slug, const char *stem)
{
    (void)cover_dir;
    char found_path[512];
    FILE *f = NULL;
    if (stem && stem[0]) f = covers_find_file(stem, found_path, sizeof(found_path));
    if (!f && slug && slug[0]) f = covers_find_file(slug, found_path, sizeof(found_path));
    if (f) {
        fclose(f);
        return 1;
    }
    return 0;
}

/* ─── Gravação de Capas (JPG / PNG nativo, sem conversão para .c16) ─────────── */
int covers_save_png(const char *root, const char *serial, const void *data, size_t len)
{
    if (!root || !serial || !serial[0] || !data || len == 0) return 0;

    const char *ext = "jpg";
    if (len >= 8 && !memcmp(data, "\x89PNG\r\n\x1a\n", 8)) {
        ext = "png";
    }

    char dir[256], path[512];
    snprintf(dir, sizeof(dir), "%s/COVER", root);
    ensure_dir_exists(dir);

    char dash[32];
    covers_serial_to_dash(serial, dash, sizeof(dash));

    snprintf(path, sizeof(path), "%s/%s.%s", dir, dash, ext);
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(dir, sizeof(dir), "%s/covers", root);
        ensure_dir_exists(dir);
        snprintf(path, sizeof(path), "%s/%s.%s", dir, dash, ext);
        f = fopen(path, "wb");
    }

    if (f) {
        setvbuf(f, NULL, _IONBF, 0);
        size_t written = fwrite(data, 1, len, f);
        fclose(f);
        if (written == len) {
            log_info("covers_mgr: Capa salva: %s (%u bytes)", path, (unsigned)len);
            s_covers_rev++;
            return 1;
        }
        remove(path);
    }
    return 0;
}

int covers_save_emu_png(const char *cover_dir, const char *name, const void *data, size_t len)
{
    char dir_buf[256];
    if (!cover_dir || !cover_dir[0]) {
        snprintf(dir_buf, sizeof(dir_buf), "%s/EMULADORES/POPS/COVER", get_active_root());
        cover_dir = dir_buf;
    }
    if (!name || !name[0] || !data || len == 0) return 0;
    ensure_dir_exists(cover_dir);

    char path[512];
    snprintf(path, sizeof(path), "%s/%s.png", cover_dir, name);
    FILE *f = fopen(path, "wb");
    if (f) {
        setvbuf(f, NULL, _IONBF, 0);
        size_t written = fwrite(data, 1, len, f);
        fclose(f);
        if (written == len) {
            log_info("covers_mgr: Capa de emulador salva: %s (%u bytes)", path, (unsigned)len);
            s_covers_rev++;
            return 1;
        }
        remove(path);
    }
    return 0;
}

static int write_single_c16(const char *path, const void *px, unsigned w, unsigned h)
{
    if (!path || !px || w == 0 || h == 0) return 0;
    unsigned hdr[4] = {0, w, h, 0};
    memcpy(hdr, "C16\0", 4);
    errno = 0;
    FILE *f = fopen(path, "wb");
    if (!f) {
        log_warn("covers_mgr: .c16 nao criado (fopen, errno %d): %s", errno, path);
        return 0;
    }
    setvbuf(f, NULL, _IONBF, 0);
    size_t px_bytes = (size_t)w * (size_t)h * 2;
    int ok = (fwrite(hdr, 16, 1, f) == 1);
    if (!ok) log_warn("covers_mgr: .c16 cabecalho nao gravado (errno %d): %s", errno, path);
    if (ok && fwrite(px, px_bytes, 1, f) != 1) {
        ok = 0;
        log_warn("covers_mgr: .c16 pixels nao gravados (%u bytes, errno %d; disco cheio?): %s",
                 (unsigned)px_bytes, errno, path);
    }
    if (fclose(f) != 0 && ok) {
        ok = 0;
        log_warn("covers_mgr: .c16 nao fechado (fclose, errno %d): %s", errno, path);
    }
    if (!ok) remove(path);
    return ok;
}

int covers_save_c16(const char *root, const char *serial, const void *big_px, const void *small_px, int is_square)
{
    if (!root || !serial || !serial[0]) return 0;

    char dir[256], path[512];
    snprintf(dir, sizeof(dir), "%s/COVER", root);
    ensure_dir_exists(dir);

    /* serial ja e o nome do arquivo (SLUS-20624, ou o nome do jogo sem serial): sem conversao aqui,
     * para gravar exatamente o nome que a tela procura */
    int ok = 0;
    if (big_px) {
        unsigned bw = COVER_W;
        unsigned bh = COVER_TALL(is_square, COVER_W, COVER_H);
        snprintf(path, sizeof(path), "%s/%s.c16", dir, serial);
        if (!write_single_c16(path, big_px, bw, bh)) {
            log_warn("covers_mgr: falha ao gravar %s", path);
            return 0; /* sem o grande, o _s (marca de capa pronta) nao e gravado */
        }
        ok = 1;
    }
    if (small_px) {
        unsigned sw = COVER_SW;
        unsigned sh = COVER_TALL(is_square, COVER_SW, COVER_SH);
        snprintf(path, sizeof(path), "%s/%s_s.c16", dir, serial);
        ok = write_single_c16(path, small_px, sw, sh);
        if (!ok) log_warn("covers_mgr: falha ao gravar %s", path);
    }
    /* s_covers_rev nao muda aqui: quem grava recarrega so o card do jogo (covers_refresh_slots) ou,
     * nos caminhos antigos, incrementa s_covers_rev ele mesmo */
    if (ok) {
        log_info("covers_mgr: Capa .c16 salva em %s/%s[.c16 / _s.c16]", dir, serial);
    }
    return ok;
}

static int covers_save_downloaded_as_c16(const char *root, const char *serial, const void *img_data, size_t len, int is_square)
{
    if (!root || !serial || !serial[0] || !img_data || len == 0) return 0;

    int lh = COVER_TALL(is_square, COVER_W, COVER_H);
    int sh = COVER_TALL(is_square, COVER_SW, COVER_SH);
    unsigned short *big = (unsigned short *)memalign(64, (size_t)COVER_W * (size_t)lh * 2);
    unsigned short *small = (unsigned short *)memalign(64, (size_t)COVER_SW * (size_t)sh * 2);

    int saved = 0;
    if (big && small && cover_from_image((const unsigned char *)img_data, (int)len, big, small, is_square)) {
        saved = covers_save_c16(root, serial, big, small, is_square);
    }
    free(big);
    free(small);

    if (!saved) {
        saved = covers_save_png(root, serial, img_data, len);
    }
    return saved;
}

int covers_import_single_from_art(const char *serial, int is_square)
{
    (void)serial; (void)is_square;
    return 0;
}

void covers_import_all_from_art(void)
{
}

/* ─── Cache e Carregamento Assíncrono de Capas ────────────────────────────── */

#define COVERS_CACHE_SLOTS 32

typedef enum {
    COVER_SLOT_EMPTY = 0,
    COVER_SLOT_QUEUED,
    COVER_SLOT_LOADING,
    COVER_SLOT_READY,
    COVER_SLOT_FAILED
} CoverSlotState;

typedef struct {
    char           game_id[128];
    int            is_big;
    int            is_square;
    int            is_emu;    /* pedido do modo emulador: busca antiga; senao so <casa>/COVER (1.0.85) */
    CoverSlotState state;
    void          *pix;
    int            w;
    int            h;
    int            rev;
    int            last_frame;
} CoverCacheSlot;

static CoverCacheSlot s_cover_cache[COVERS_CACHE_SLOTS];
static int            s_cover_frame_counter = 0;

static char           s_cover_loader_stack[0x8000] __attribute__((aligned(16)));
static int            s_cover_loader_tid = -1;
static volatile int   s_loader_parked    = 0; /* parado em SleepThread, sem trava nenhuma */
static int            s_cover_sema       = -1;
static int            s_cover_lock       = -1;

/* ─── Capas dos jogos PS2: um lugar so, <casa>/COVER/<id>.c16 e <id>_s.c16 (modelo NULD, 1.0.85) ────────
 * Travas: sio2_lock nao e recursivo (irx/irx_loader.c). As funcoes "cruas" (covers_c16_exists,
 * covers_load_home_c16, covers_save_c16) nao pegam trava; as de cima pegam por arquivo e soltam. */

/* Troca os caracteres que a FAT nao aceita em nome de arquivo. */
static void covers_safe_name(char *s)
{
    for (; *s; s++) {
        if (strchr("\\/:*?\"<>|", *s)) *s = '_';
    }
}

/* Nome do arquivo da capa a partir da chave da tela (games_cover_key): parte ID com serial valido ->
 * serial no formato SLUS-20624; sem serial -> a parte NOME (ou o que houver). 1 se achou um nome. */
static int covers_key_to_id(const char *key, char *id, size_t id_sz)
{
    char part1[96] = "", part2[96] = "";
    if (!key || !id || id_sz < 2) return 0;
    id[0] = '\0';
    const char *pipe = strchr(key, '|');
    if (pipe) {
        size_t n = (size_t)(pipe - key);
        if (n >= sizeof(part1)) n = sizeof(part1) - 1;
        memcpy(part1, key, n);
        part1[n] = '\0';
        snprintf(part2, sizeof(part2), "%s", pipe + 1);
    } else {
        snprintf(part1, sizeof(part1), "%s", key);
    }
    if (part1[0] && covers_is_valid_serial(part1)) {
        covers_serial_to_dash(part1, id, (int)id_sz);
    } else if (part2[0]) {
        snprintf(id, id_sz, "%s", part2);
    } else {
        snprintf(id, id_sz, "%s", part1);
    }
    covers_safe_name(id);
    return id[0] != '\0';
}

/* <casa>/COVER/<id>.c16 (grande, 256x368) ou <id>_s.c16 (pequena, 184x264). */
static void covers_c16_path(const char *id, int small, char *out, size_t out_sz)
{
    snprintf(out, out_sz, "%s/COVER/%s%s.c16", covers_home(), id, small ? "_s" : "");
}

/* 1 fopen: a capa existe se <id>_s.c16 (gravado por ultimo) tem "C16\0" e o tamanho certo, como o
 * has_cover do NULD (ref_nuld/launcher.c:1137-1145). Nao pega trava. */
static int covers_c16_exists(const char *id, int is_square)
{
    char path[384];
    covers_c16_path(id, 1, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    setvbuf(f, NULL, _IONBF, 0);
    unsigned hdr[4] = {0};
    int ok = (fread(hdr, 16, 1, f) == 1 && memcmp(hdr, "C16\0", 4) == 0 &&
              hdr[1] == (unsigned)COVER_SW &&
              hdr[2] == (unsigned)COVER_TALL(is_square, COVER_SW, COVER_SH));
    fclose(f);
    return ok;
}

/* Le <casa>/COVER/<id>[_s].c16 para a memoria (1 fopen). Nao pega trava. */
static void *covers_load_home_c16(const char *id, int is_big, int is_square, int *out_w, int *out_h)
{
    unsigned tw = is_big ? COVER_W : COVER_SW;
    unsigned th = (unsigned)COVER_TALL(is_square, (int)tw, is_big ? COVER_H : COVER_SH);
    char path[384];
    covers_c16_path(id, !is_big, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    setvbuf(f, NULL, _IONBF, 0);
    unsigned hdr[4] = {0};
    void *pix = NULL;
    if (fread(hdr, 16, 1, f) == 1 && memcmp(hdr, "C16\0", 4) == 0 && hdr[1] == tw && hdr[2] == th) {
        size_t sz = (size_t)tw * (size_t)th * 2;
        pix = memalign(64, sz);
        if (pix && fread(pix, sz, 1, f) != 1) {
            free(pix);
            pix = NULL;
        }
    }
    fclose(f);
    if (!pix) return NULL;
    SyncDCache(pix, (u8 *)pix + (size_t)tw * (size_t)th * 2);
    if (out_w) *out_w = (int)tw;
    if (out_h) *out_h = (int)th;
    return pix;
}

/* Decodifica a imagem (sem trava) e grava o par em <casa>/COVER (com a trava do SIO2 se a casa estiver
 * nele). 1 = gravou; 0 = falha ao gravar ou sem memoria; -1 = imagem nao decodificada. */
static int covers_save_image_as_c16(const char *id, const void *img, size_t len, int is_square)
{
    int lh = COVER_TALL(is_square, COVER_W, COVER_H);
    int sh = COVER_TALL(is_square, COVER_SW, COVER_SH);
    unsigned short *big = (unsigned short *)memalign(64, (size_t)COVER_W * (size_t)lh * 2);
    unsigned short *small = (unsigned short *)memalign(64, (size_t)COVER_SW * (size_t)sh * 2);
    int r = 0;
    if (big && small) {
        if (!cover_from_image((const unsigned char *)img, (int)len, big, small, is_square)) {
            r = -1;
        } else {
            const char *home = covers_home();
            int bus = sio2_path_uses_bus(home);
            if (bus) sio2_lock();
            r = covers_save_c16(home, id, big, small, is_square) ? 1 : 0;
            if (bus) sio2_unlock();
        }
    }
    free(big);
    free(small);
    return r;
}

/* Le uma imagem PNG/JPG inteira (com a trava do SIO2 do dispositivo dela) e grava o par .c16 do jogo.
 * 1 = convertida; 0 = nao existe ou nao deu. A imagem original fica como esta. */
static int covers_import_image(const char *path, const char *id, int is_square)
{
    if (s_covers_stop) return 0;
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    unsigned char *img = NULL;
    long sz = 0;
    FILE *f = fopen(path, "rb");
    int opened = (f != NULL);
    if (f) {
        setvbuf(f, NULL, _IONBF, 0);
        fseek(f, 0, SEEK_END);
        sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz > 16 && sz <= (6 << 20)) img = (unsigned char *)malloc((size_t)sz); /* limite de covers_load_c16_dim */
        if (img && fread(img, 1, (size_t)sz, f) != (size_t)sz) {
            free(img);
            img = NULL;
        }
        fclose(f);
    }
    if (bus) sio2_unlock();
    if (!opened) return 0;
    if (!img) {
        log_warn("covers_mgr: imagem %s nao lida (%ld bytes)", path, sz);
        return 0;
    }
    int r = covers_save_image_as_c16(id, img, (size_t)sz, is_square);
    free(img);
    if (r > 0)
        log_info("covers_mgr: %s convertida uma vez para %s/COVER (veio de %s)", id, covers_home(), path);
    else
        log_warn("covers_mgr: imagem %s nao convertida (%s)", path, r < 0 ? "formato nao lido" : "falha ao gravar");
    return r > 0;
}

/* Sem .c16: converte uma vez a imagem que o usuario ja tem (como o art_import do NULD,
 * ref_nuld/launcher.c:1189-1192). No maximo 8 aberturas por jogo, cada lugar como .png e .jpg:
 *   <casa>/COVER/<id>                      imagem com o nome do HUB (ex.: SLUS-20230.png)
 *   <casa>/ART/<SERIAL_OPL>_COV            pasta ART do OPL no dispositivo do HUB
 *   <disp. do jogo>/ART/<SERIAL_OPL>_COV   ART do OPL no dispositivo do jogo, se for outra pasta
 *   <casa>/covers/<id>                     pasta antiga em minusculas
 * Sem serial: so <casa>/COVER/<id> e <casa>/ART/<id>_COV. */
static int covers_import_local(const GameItem *g, const char *id, int is_square)
{
    const char *home = covers_home();
    char opl[32] = "";
    int serial = (g && covers_is_valid_serial(g->game_id));
    if (serial) covers_serial_to_opl(g->game_id, opl, sizeof(opl));

    char dirs[4][288], bases[4][112];
    int n = 0;
    snprintf(dirs[n], sizeof(dirs[n]), "%s/COVER", home);
    snprintf(bases[n], sizeof(bases[n]), "%s", id);
    n++;
    snprintf(dirs[n], sizeof(dirs[n]), "%s/ART", home);
    snprintf(bases[n], sizeof(bases[n]), "%s_COV", serial ? opl : id);
    n++;
    if (serial) {
        const char *colon = strchr(g->path, ':');
        size_t dlen = colon ? (size_t)(colon - g->path) + 1 : 0;
        if (dlen > 0 && dlen < 16 && (strncmp(g->path, "mass", 4) == 0 || strncmp(g->path, "mmce", 4) == 0)) {
            snprintf(dirs[n], sizeof(dirs[n]), "%.*s/ART", (int)dlen, g->path);
            if (strcasecmp(dirs[n], dirs[1]) != 0) {
                snprintf(bases[n], sizeof(bases[n]), "%s_COV", opl);
                n++;
            }
        }
        snprintf(dirs[n], sizeof(dirs[n]), "%s/covers", home);
        snprintf(bases[n], sizeof(bases[n]), "%s", id);
        n++;
    }

    static const char *const exts[2] = { "png", "jpg" };
    for (int d = 0; d < n && !s_covers_stop; d++) {
        for (int e = 0; e < 2 && !s_covers_stop; e++) {
            char path[416];
            int pn = snprintf(path, sizeof(path), "%s/%s.%s", dirs[d], bases[d], exts[e]);
            if (pn <= 0 || pn >= (int)sizeof(path)) continue; /* caminho cortado: nao abre */
            if (covers_import_image(path, id, is_square)) return 1;
        }
    }
    return 0;
}

/* Capa gravada: so o card desse jogo volta para a fila. Antes, s_covers_rev++ fazia todo card visivel
 * reler o seu arquivo a cada capa gravada. */
static void covers_refresh_slots(const char *id)
{
    if (s_cover_lock >= 0) WaitSema(s_cover_lock);
    for (int i = 0; i < COVERS_CACHE_SLOTS; i++) {
        CoverCacheSlot *s = &s_cover_cache[i];
        char sid[96];
        if (s->state == COVER_SLOT_EMPTY || s->is_emu) continue;
        if (!covers_key_to_id(s->game_id, sid, sizeof(sid)) || strcasecmp(sid, id) != 0) continue;
        if (s->pix) {
            covers_free(s->pix);
            s->pix = NULL;
        }
        s->state = COVER_SLOT_EMPTY;
        s->rev = 0;
    }
    if (s_cover_lock >= 0) SignalSema(s_cover_lock);
    if (s_cover_sema >= 0) SignalSema(s_cover_sema);
}

/* Jogos PS2 (modelo NULD): a capa existe se <casa>/COVER/<id>_s.c16 existe com o tamanho certo.
 * 1 arquivo. Pega a trava do SIO2 sozinha: nao chamar com ela presa. */
int covers_has_cover(const char *key, int is_square)
{
    char id[96];
    if (!covers_key_to_id(key, id, sizeof(id))) return 0;
    int bus = sio2_path_uses_bus(covers_home());
    if (bus) sio2_lock();
    int has = covers_c16_exists(id, is_square);
    if (bus) sio2_unlock();
    return has;
}

/* ─── Busca Manual (Acionada no Menu de Opções do Triângulo) ───────────────── */
int covers_manual_search(const char *game_id, int platform, char *out_msg, size_t msg_sz)
{
    if (!game_id || !game_id[0]) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }

    char dash[32], opl[32];
    covers_serial_to_dash(game_id, dash, sizeof(dash));
    covers_serial_to_opl(game_id, opl, sizeof(opl));

    /* 1. Remove do cache de falhas */
    covers_failure_cache_remove("PS2", dash);
    covers_failure_cache_remove("PS2", opl);
    covers_failure_cache_remove("PS2", game_id);

    /* Invalida slots de cache existentes para forçar recarga imediata */
    if (s_cover_lock >= 0) WaitSema(s_cover_lock);
    for (int i = 0; i < COVERS_CACHE_SLOTS; i++) {
        if (strcmp(s_cover_cache[i].game_id, game_id) == 0 ||
            strcmp(s_cover_cache[i].game_id, dash) == 0 ||
            strcmp(s_cover_cache[i].game_id, opl) == 0) {
            if (s_cover_cache[i].pix) {
                covers_free(s_cover_cache[i].pix);
                s_cover_cache[i].pix = NULL;
            }
            s_cover_cache[i].state = COVER_SLOT_EMPTY;
            s_cover_cache[i].rev = 0;
        }
    }
    if (s_cover_lock >= 0) SignalSema(s_cover_lock);

    /* 2. Checa se o PNG já está na pasta COVER (busca antiga: este menu e o de PS1 do modo emulador) */
    if (covers_has_cover_search(game_id)) {
        s_covers_rev++;
        if (s_cover_sema >= 0) SignalSema(s_cover_sema);
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.found"));
        return 1;
    }

    /* 3. Tenta download online UMA vez */
    if (!net_manager_is_connected()) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.net_error"));
        return 0;
    }

    if (!covers_is_valid_serial(game_id)) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }

    int max_buf = 1 << 20;
    char *net_buf = malloc(max_buf);
    if (!net_buf) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }

    char req_path[160];
    snprintf(req_path, sizeof(req_path), "/xlenore/ps2-covers/main/covers/default/%s.jpg", dash);

    int body_off = 0, body_len = 0;
    int status = https_get("raw.githubusercontent.com", req_path, net_buf, max_buf, &body_off, &body_len);

    if (status == 200 && body_len > 1024) {
        int is_sq = (platform == PLATFORM_PS1 || platform == PLATFORM_APPS) ? 1 : 0;
        covers_save_downloaded_as_c16(get_active_root(), dash, (unsigned char *)net_buf + body_off, body_len, is_sq);
        free(net_buf);
        s_covers_rev++;
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.found"));
        return 1;
    }

    free(net_buf);

    if (status == 404) {
        covers_failure_cache_add("PS2", dash, "404_NOT_FOUND");
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
    } else {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.net_error"));
    }
    return 0;
}

/* Busca manual do menu do jogo PS2 (modelo NULD): 1) ja tem o .c16 em <casa>/COVER; 2) converte a
 * imagem local; 3) baixa do xlenore (.jpg, depois .png) e grava so o .c16. Roda na tarefa principal,
 * como a busca antiga. */
int covers_manual_search_game(const GameItem *g, char *out_msg, size_t msg_sz)
{
    const char *msg = "cover.not_found";
    char key[GAMES_COVER_KEY_LEN], id[96];
    int found = 0;

    if (!g) goto out;
    games_cover_key(g, key, sizeof(key));
    if (!covers_key_to_id(key, id, sizeof(id))) goto out;
    int sq = (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS);

    covers_failure_cache_remove("PS2", id);
    if (strcasecmp(g->game_id, id) != 0) covers_failure_cache_remove("PS2", g->game_id);

    if (covers_has_cover(key, sq) || covers_import_local(g, id, sq)) {
        covers_refresh_slots(id);
        msg = "cover.found";
        found = 1;
        goto out;
    }
    if (!covers_is_valid_serial(g->game_id)) goto out; /* sem serial nao ha o que baixar */
    if (!net_manager_is_connected()) {
        msg = "cover.net_error";
        goto out;
    }

    int max_buf = 1 << 20;
    char *net_buf = malloc(max_buf);
    if (!net_buf) goto out;
    char req_path[160];
    int body_off = 0, body_len = 0;
    snprintf(req_path, sizeof(req_path), "/xlenore/ps2-covers/main/covers/default/%s.jpg", id);
    int status = https_get("raw.githubusercontent.com", req_path, net_buf, max_buf, &body_off, &body_len);
    if (status == 404) {
        snprintf(req_path, sizeof(req_path), "/xlenore/ps2-covers/main/covers/default/%s.png", id);
        status = https_get("raw.githubusercontent.com", req_path, net_buf, max_buf, &body_off, &body_len);
    }
    int r = 0;
    if (status == 200 && body_len > 1024)
        r = covers_save_image_as_c16(id, net_buf + body_off, (size_t)body_len, sq);
    free(net_buf);

    if (r > 0) {
        covers_refresh_slots(id);
        log_info("covers_mgr: busca manual: capa de %s gravada em %s/COVER", id, covers_home());
        msg = "cover.found";
        found = 1;
    } else if (status == 200) {
        if (r < 0) covers_failure_cache_add("PS2", id, "DECODE_FAIL");
        log_warn("covers_mgr: busca manual: %s baixada mas %s", id, r < 0 ? "nao decodificada" : "nao gravada");
    } else if (status == 404) {
        covers_failure_cache_add("PS2", id, "404_NOT_FOUND");
    } else {
        msg = "cover.net_error";
    }

out:
    if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n(msg));
    return found;
}

static void *try_load_cached_c16(const char *serial, int is_big, int is_square, int *out_w, int *out_h)
{
    unsigned tw = is_big ? COVER_W : COVER_SW;
    unsigned th = (unsigned)COVER_TALL(is_square, (int)tw, is_big ? COVER_H : COVER_SH);
    const char *sfx = is_big ? "" : "_s";

    /* Separa chave composta "ID|STEM" exatamente como covers_find_file */
    char part1[96] = "", part2[96] = "";
    const char *pipe = strchr(serial, '|');
    if (pipe) {
        size_t p1_len = (size_t)(pipe - serial);
        if (p1_len >= sizeof(part1)) p1_len = sizeof(part1) - 1;
        memcpy(part1, serial, p1_len);
        part1[p1_len] = '\0';
        snprintf(part2, sizeof(part2), "%s", pipe + 1);
    } else {
        snprintf(part1, sizeof(part1), "%s", serial);
    }

    char dash[32] = "", opl[32] = "";
    if (part1[0]) {
        covers_serial_to_dash(part1, dash, sizeof(dash));
        covers_serial_to_opl(part1, opl, sizeof(opl));
    }

    const char *active = get_active_root();
    int is_mmce_boot = (strncmp(g_boot_path, "mmce", 4) == 0);
    const char *roots[4] = {
        (active && active[0]) ? active : "mass:",
        is_mmce_boot ? NULL : "mass0:",
        NULL,
        NULL
    };
    if (roots[1] && strcmp(roots[0], roots[1]) == 0) roots[1] = NULL;
    const char *ids[4]   = { dash, opl, part1, part2 };

    for (int r = 0; roots[r]; r++) {
        for (int k = 0; k < 4; k++) {
            if (!ids[k][0]) continue;
            char path[256];
            snprintf(path, sizeof(path), "%s/COVER/%s%s.c16", roots[r], ids[k], sfx);
            FILE *f = fopen(path, "rb");
            if (!f) continue;
            setvbuf(f, NULL, _IONBF, 0);
            unsigned hdr[4] = {0};
            void *pix = NULL;
            if (fread(hdr, 16, 1, f) == 1 && memcmp(hdr, "C16\0", 4) == 0 && hdr[1] == tw && hdr[2] == th) {
                size_t sz = (size_t)tw * (size_t)th * 2;
                pix = memalign(64, sz);
                if (pix && fread(pix, sz, 1, f) != 1) {
                    free(pix);
                    pix = NULL;
                }
            }
            fclose(f);
            if (pix) {
                SyncDCache(pix, (u8 *)pix + (size_t)tw * (size_t)th * 2);
                if (out_w) *out_w = (int)tw;
                if (out_h) *out_h = (int)th;
                log_info("covers_mgr: .c16 carregado direto do cache [%ux%u]: %s", tw, th, path);
                return pix;
            }
        }
    }
    return NULL;
}

void *covers_load_c16_dim(const char *serial, int is_big, int is_square, int *out_w, int *out_h)
{
    if (!serial || !serial[0]) return NULL;

    void *fast_c16 = try_load_cached_c16(serial, is_big, is_square, out_w, out_h);
    if (fast_c16) return fast_c16;

    char found_path[512] = "";
    FILE *f = covers_find_file(serial, found_path, sizeof(found_path));
    if (!f) return NULL;
    if (s_covers_stop) { /* partida de jogo: nao le a imagem inteira */
        fclose(f);
        return NULL;
    }

    setvbuf(f, NULL, _IONBF, 0);
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (fsz <= 16 || fsz > (6 << 20)) {
        log_warn("covers_mgr: Arquivo %s tamanho fora do limite (%ld bytes)", found_path, fsz);
        fclose(f);
        return NULL;
    }

    unsigned char *img_buf = malloc(fsz);
    if (!img_buf) {
        log_warn("covers_mgr: Memoria insuficiente para ler %s (%ld bytes)", found_path, fsz);
        fclose(f);
        return NULL;
    }

    if (fread(img_buf, 1, fsz, f) != (size_t)fsz) {
        log_warn("covers_mgr: Falha de leitura em %s", found_path);
        free(img_buf);
        fclose(f);
        return NULL;
    }
    fclose(f);

    int tw = is_big ? COVER_W : COVER_SW;
    int th = COVER_TALL(is_square, tw, is_big ? COVER_H : COVER_SH);
    unsigned short *pix = memalign(64, tw * th * 2);
    if (!pix) {
        log_warn("covers_mgr: Memoria insuficiente para alocar textura (%d bytes)", tw * th * 2);
        free(img_buf);
        return NULL;
    }

    int ok = 0;
    if (is_big) {
        ok = cover_from_image(img_buf, fsz, pix, NULL, is_square);
    } else {
        ok = cover_from_image(img_buf, fsz, NULL, pix, is_square);
    }
    free(img_buf);

    if (!ok) {
        log_warn("covers_mgr: Falha ao decodificar imagem %s", found_path);
        free(pix);
        return NULL;
    }

    SyncDCache(pix, (u8 *)pix + tw * th * 2);
    log_info("covers_mgr: Capa carregada com sucesso [%dx%d, %ld bytes disco]: %s",
             tw, th, fsz, found_path);

    if (out_w) *out_w = tw;
    if (out_h) *out_h = th;
    return pix;
}

void *covers_load_c16(const char *serial, int is_big, int is_square)
{
    return covers_load_c16_dim(serial, is_big, is_square, NULL, NULL);
}

void covers_free(void *pix)
{
    if (pix) {
        free(pix);
    }
}

void covers_frame_tick(void)
{
    s_cover_frame_counter++;
}

/* Thread trabalhadora assíncrona para leitura de capas sem travar o renderizador */
/* Ponto de parada do carregador: so e chamado onde nao ha trava presa (nem s_cover_lock, nem
 * SIO2, nem acesso a arquivo em andamento). Dai em diante a thread pode ser apagada. */
static void cover_loader_park(void)
{
    s_loader_parked = 1;
    for (;;) SleepThread();
}

static void *emu_load_c16(const char *key, int is_big, int *out_w, int *out_h); /* capas de emulador em .c16 */

static void cover_loader_thread(void *arg)
{
    (void)arg;
    for (;;) {
        if (s_covers_stop) cover_loader_park();
        WaitSema(s_cover_sema);

        for (;;) {
            if (s_covers_stop) cover_loader_park(); /* entre uma capa e outra */
            int found_idx = -1;
            char serial[128];
            int is_big = 0, is_square = 0, is_emu = 0;

            if (s_cover_lock >= 0) WaitSema(s_cover_lock);
            for (int i = 0; i < COVERS_CACHE_SLOTS; i++) {
                CoverCacheSlot *slot = &s_cover_cache[i];
                if (slot->state == COVER_SLOT_QUEUED) {
                    /* Se o card já saiu da tela há mais de 180 frames (3 segundos), cancela */
                    if (slot->last_frame < s_cover_frame_counter - 180) {
                        slot->state = COVER_SLOT_EMPTY;
                        continue;
                    }
                    found_idx = i;
                    slot->state = COVER_SLOT_LOADING;
                    strncpy(serial, slot->game_id, sizeof(serial) - 1);
                    serial[sizeof(serial) - 1] = '\0';
                    is_big = slot->is_big;
                    is_square = slot->is_square;
                    is_emu = slot->is_emu;
                    break;
                }
            }
            if (s_cover_lock >= 0) SignalSema(s_cover_lock);

            if (found_idx < 0) {
                break; /* Fila vazia */
            }

            /* Le do disco (executado fora do lock). Capas no MMCE/MX4SIO: uma tarefa por vez no SIO2
             * (mesma trava da varredura de jogos) */
            int w = 0, h = 0;
            static int s_logged_loads = 0;
            int log_this = (s_logged_loads < 3); /* so as primeiras, para achar travamento sem encher o log */
            if (log_this) { s_logged_loads++; log_info("Jogos: capa %s inicio", serial); }
            void *pix = NULL;
            if (is_emu) {
                /* Modo emulador: o .c16 da pasta COVER do console (1 fopen); sem ele, a busca antiga da imagem
                 * (ate a tarefa de capas converter) */
                int bus = sio2_path_uses_bus(get_active_root());
                if (bus) sio2_lock();
                pix = emu_load_c16(serial, is_big, &w, &h);
                if (!pix) pix = covers_load_c16_dim(serial, is_big, is_square, &w, &h);
                if (bus) sio2_unlock();
            } else {
                /* Jogos PS2: so <casa>/COVER/<id>[_s].c16, 1 arquivo (modelo NULD). Sem ele, capa generica;
                 * imagens sao convertidas pela tarefa de capas, nunca aqui. */
                char id[96];
                if (covers_key_to_id(serial, id, sizeof(id))) {
                    int bus = sio2_path_uses_bus(covers_home());
                    if (bus) sio2_lock();
                    pix = covers_load_home_c16(id, is_big, is_square, &w, &h);
                    if (bus) sio2_unlock();
                }
            }
            if (log_this) log_info("Jogos: capa %s fim (%s)", serial, pix ? "ok" : "sem capa");

            if (s_cover_lock >= 0) WaitSema(s_cover_lock);
            CoverCacheSlot *slot = &s_cover_cache[found_idx];
            if (strcmp(slot->game_id, serial) == 0) {
                if (pix) {
                    slot->pix   = pix;
                    slot->w     = w;
                    slot->h     = h;
                    slot->state = COVER_SLOT_READY;
                } else {
                    slot->pix   = NULL;
                    slot->state = COVER_SLOT_FAILED; /* Cache negativo de falha */
                }
            } else {
                /* Slot reciclado para outro jogo enquanto lia disco */
                if (pix) free(pix);
            }
            if (s_cover_lock >= 0) SignalSema(s_cover_lock);
        }
    }
}

static void cover_loader_start(void)
{
    ee_thread_t th = {
        .func             = cover_loader_thread,
        .stack            = s_cover_loader_stack,
        .stack_size       = sizeof(s_cover_loader_stack),
        .gp_reg           = &_gp,
        .initial_priority = 0x48 /* Prioridade moderada, abaixo do renderizador (0x30) */
    };

    s_cover_loader_tid = CreateThread(&th);
    if (s_cover_loader_tid >= 0) {
        StartThread(s_cover_loader_tid, NULL);
        log_info("covers_mgr: thread assincrona de carregamento de capas criada (tid=%d)", s_cover_loader_tid);
    } else {
        log_warn("covers_mgr: falha ao criar thread de capas");
    }
}

void covers_mgr_init(void)
{
    static int s_initialized = 0;
    if (s_initialized) return;
    s_initialized = 1;

    covers_failure_cache_load();
    covers_failure_cache_clear_type("POPS");
    covers_failure_cache_clear_type("PS1");
    covers_failure_cache_clear_type("EMU");
    /* A contagem de .c16 (so um numero no log) e a migracao de PNGs de emulador sairam daqui: rodavam
     * na tarefa principal ao iniciar o HUB, lendo a pasta COVER inteira. A migracao agora roda uma vez
     * por boot na tarefa de capas (covers_dl_thread). */

    ee_sema_t sema = { .init_count = 0, .max_count = 1 };
    s_cover_sema = CreateSema(&sema);

    ee_sema_t lock = { .init_count = 1, .max_count = 1 };
    s_cover_lock = CreateSema(&lock);

    cover_loader_start();

    /* Conferencia e conversao das capas dos jogos PS2 (pasta COVER, modelo NULD): agendada para os 60 s
     * de boot, mesmo com o download desligado (so a rede depende da opcao). */
    covers_start_downloader();
}

void *covers_get_texture(const char *serial, int is_big, int is_square, int *out_w, int *out_h)
{
    if (!serial || !serial[0]) return NULL;
    if (g_games_diag) return NULL; /* modo diagnostico (L1): nao le capas */

    covers_mgr_init();

    int cur_rev = covers_get_revision();

    if (s_cover_lock >= 0) WaitSema(s_cover_lock);

    /* 1. Procura no cache de texturas pelo serial do jogo (independente de tamanho) */
    for (int i = 0; i < COVERS_CACHE_SLOTS; i++) {
        CoverCacheSlot *slot = &s_cover_cache[i];
        if (slot->state != COVER_SLOT_EMPTY &&
            strcmp(slot->game_id, serial) == 0) {

            /* Se houve nova gravação/download no disco e o slot falhou ou tem versão antiga, invalida */
            if (slot->rev != cur_rev) {
                if (slot->pix) {
                    covers_free(slot->pix);
                    slot->pix = NULL;
                }
                slot->state = COVER_SLOT_QUEUED;
                slot->rev = cur_rev;
                slot->last_frame = s_cover_frame_counter;
                if (s_cover_lock >= 0) SignalSema(s_cover_lock);
                if (s_cover_sema >= 0) SignalSema(s_cover_sema);
                return NULL;
            }

            slot->last_frame = s_cover_frame_counter;

            if (slot->state == COVER_SLOT_READY && slot->pix) {
                /* Se pedido como big mas o slot tem apenas miniatura, enfileira carga em alta resolucao */
                if (is_big && !slot->is_big) {
                    slot->is_big = 1;
                    slot->state = COVER_SLOT_QUEUED;
                    if (s_cover_lock >= 0) SignalSema(s_cover_lock);
                    if (s_cover_sema >= 0) SignalSema(s_cover_sema);
                    /* Retorna a miniatura temporariamente para a capa nao ficar preta */
                    if (out_w) *out_w = slot->w;
                    if (out_h) *out_h = slot->h;
                    return slot->pix;
                }
                if (out_w) *out_w = slot->w;
                if (out_h) *out_h = slot->h;
                void *pix = slot->pix;
                if (s_cover_lock >= 0) SignalSema(s_cover_lock);
                return pix;
            }

            /* Se FAILED (cache negativo), QUEUED ou LOADING, retorna NULL imediatamente (0 ms) */
            if (s_cover_lock >= 0) SignalSema(s_cover_lock);
            return NULL;
        }
    }

    /* 2. Não encontrado no cache: aloca slot vazio ou substitui o LRU mais antigo */
    int lru_idx = -1;
    int min_frame = 0x7FFFFFFF;

    /* Primeiro tenta achar um slot vazio */
    for (int i = 0; i < COVERS_CACHE_SLOTS; i++) {
        if (s_cover_cache[i].state == COVER_SLOT_EMPTY) {
            lru_idx = i;
            break;
        }
    }

    /* Se todos ocupados, procura o mais antigo que não esteja sendo carregado no momento */
    if (lru_idx < 0) {
        for (int i = 0; i < COVERS_CACHE_SLOTS; i++) {
            if (s_cover_cache[i].state != COVER_SLOT_LOADING &&
                s_cover_cache[i].last_frame < min_frame) {
                min_frame = s_cover_cache[i].last_frame;
                lru_idx = i;
            }
        }
    }

    if (lru_idx >= 0) {
        CoverCacheSlot *target = &s_cover_cache[lru_idx];
        if (target->pix) {
            covers_free(target->pix);
            target->pix = NULL;
        }
        strncpy(target->game_id, serial, sizeof(target->game_id) - 1);
        target->game_id[sizeof(target->game_id) - 1] = '\0';
        target->is_big = is_big;
        target->is_square = is_square;
        target->is_emu = games_is_emulator_mode();
        target->pix = NULL;
        target->w = 0;
        target->h = 0;
        target->rev = cur_rev;
        target->last_frame = s_cover_frame_counter;
        target->state = COVER_SLOT_QUEUED;

        if (s_cover_lock >= 0) SignalSema(s_cover_lock);
        if (s_cover_sema >= 0) SignalSema(s_cover_sema);
        return NULL;
    }

    if (s_cover_lock >= 0) SignalSema(s_cover_lock);
    return NULL;
}

/* ─── Downloader em background via GitHub (xlenore / RetroArch) ─────────────── */

static char s_dl_stack[65536] __attribute__((aligned(16)));
static volatile int s_dl_tid = -1; /* a propria thread zera ao sair: covers_shutdown espera isso */
static volatile int s_dl_running = 0;
static volatile int s_dl_rescan_needed = 0;

static float s_covers_uptime = 0.0f;
static volatile int s_covers_dl_scheduled = 0;

void covers_tick(float dt)
{
    if (s_covers_uptime < 3600.0f) {
        s_covers_uptime += dt;
    }

    if (s_covers_uptime >= 60.0f && s_covers_dl_scheduled) {
        s_covers_dl_scheduled = 0;
        log_info("covers_dl: 60 segundos de boot atingidos; iniciando a tarefa de capas (conferencia e conversao; download so se ligado)...");
        covers_start_downloader();
    }
}

static int parse_boxart_url(const char *url, char *host, size_t host_sz, int *port, int *is_https, char *base_path, size_t path_sz)
{
    if (!url || !url[0]) return 0;

    /* Remove espaços e quebras no início */
    while (*url == ' ' || *url == '\t' || *url == '\r' || *url == '\n') url++;

    char clean[384];
    strncpy(clean, url, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';

    /* Remove espaços, quebras e barras no fim */
    size_t ulen = strlen(clean);
    while (ulen > 0 && (clean[ulen - 1] == ' ' || clean[ulen - 1] == '\t' ||
                        clean[ulen - 1] == '\r' || clean[ulen - 1] == '\n' ||
                        clean[ulen - 1] == '/')) {
        clean[--ulen] = '\0';
    }
    if (ulen == 0) return 0;

    const char *p = clean;
    *is_https = 0;
    *port = 80;

    if (strncmp(p, "https://", 8) == 0) {
        *is_https = 1;
        *port = 443;
        p += 8;
    } else if (strncmp(p, "http://", 7) == 0) {
        *is_https = 0;
        *port = 80;
        p += 7;
    }

    const char *slash = strchr(p, '/');
    size_t host_len = slash ? (size_t)(slash - p) : strlen(p);

    char host_tmp[128];
    if (host_len >= sizeof(host_tmp)) host_len = sizeof(host_tmp) - 1;
    strncpy(host_tmp, p, host_len);
    host_tmp[host_len] = '\0';

    char *colon = strchr(host_tmp, ':');
    if (colon) {
        *colon = '\0';
        *port = atoi(colon + 1);
    }

    if (strcasecmp(host_tmp, "github.com") == 0) {
        snprintf(host, host_sz, "raw.githubusercontent.com");
        *is_https = 1;
        *port = 443;
    } else {
        snprintf(host, host_sz, "%s", host_tmp);
    }

    if (slash) {
        if (strcasecmp(host_tmp, "github.com") == 0) {
            const char *tree_pos = strstr(slash, "/tree/");
            if (tree_pos) {
                size_t prefix_len = (size_t)(tree_pos - slash);
                const char *after_tree = tree_pos + 5;
                snprintf(base_path, path_sz, "%.*s%s", (int)prefix_len, slash, after_tree);
            } else {
                /* Se não tiver /tree/, mas for formato /owner/repo, adiciona /main para o raw.githubusercontent.com */
                const char *second_slash = strchr(slash + 1, '/');
                if (second_slash) {
                    const char *third_slash = strchr(second_slash + 1, '/');
                    if (!third_slash) {
                        /* Formato: /owner/repo -> adiciona /main */
                        snprintf(base_path, path_sz, "%s/main", slash);
                    } else {
                        strncpy(base_path, slash, path_sz - 1);
                        base_path[path_sz - 1] = '\0';
                    }
                } else {
                    snprintf(base_path, path_sz, "%s/main", slash);
                }
            }
        } else {
            strncpy(base_path, slash, path_sz - 1);
            base_path[path_sz - 1] = '\0';
        }
    } else {
        base_path[0] = '\0';
    }

    size_t blen = strlen(base_path);
    if (blen > 0 && base_path[blen - 1] == '/') {
        base_path[blen - 1] = '\0';
    }

    return 1;
}

static void url_encode_filename(const char *in, char *out, size_t out_sz)
{
    if (!in || !out || out_sz == 0) return;
    size_t oi = 0;
    for (size_t i = 0; in[i] != '\0' && oi < out_sz - 1; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == ' ') {
            if (oi + 3 >= out_sz) break;
            out[oi++] = '%';
            out[oi++] = '2';
            out[oi++] = '0';
        } else if (c == '&') {
            out[oi++] = '_';
        } else if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '(' || c == ')' || c == '!' || c == '\'' || c == ',') {
            out[oi++] = c;
        } else {
            if (oi + 3 >= out_sz) break;
            snprintf(out + oi, out_sz - oi, "%%%02X", c);
            oi += 3;
        }
    }
    out[oi] = '\0';
}

static int get_emu_boxart_candidates(const char *clean_title, const char *stem, char candidates[][192])
{
    int count = 0;
    if (!clean_title || !clean_title[0]) return 0;

    /* 1. Nome exato do arquivo (stem) sem extensão: tenta .png e .jpg */
    if (stem && stem[0]) {
        snprintf(candidates[count++], 192, "%s.png", stem);
        snprintf(candidates[count++], 192, "%s.jpg", stem);
    }

    /* 2. Nome limpo direto: tenta .png e .jpg */
    if (!stem || strcmp(stem, clean_title) != 0) {
        if (count < 20) snprintf(candidates[count++], 192, "%s.png", clean_title);
        if (count < 20) snprintf(candidates[count++], 192, "%s.jpg", clean_title);
    }

    /* 3. Variação com underscores <-> espaços se o stem tiver underscores */
    if (stem && strchr(stem, '_') && count < 18) {
        char spc_name[160];
        strncpy(spc_name, stem, sizeof(spc_name) - 1);
        spc_name[sizeof(spc_name) - 1] = '\0';
        for (int i = 0; spc_name[i]; i++) {
            if (spc_name[i] == '_') spc_name[i] = ' ';
        }
        snprintf(candidates[count++], 192, "%s.png", spc_name);
        snprintf(candidates[count++], 192, "%s.jpg", spc_name);
    }

    /* 4. Se o stem tem prefixo de serial PS1 (ex: SLUS_004.33.Fighting Force) */
    if (stem && covers_is_valid_serial(stem)) {
        const char *dot = strchr(stem, '.');
        if (dot && dot[1] != '\0') {
            const char *after = dot + 1;
            while (*after == '.' || *after == '_' || *after == ' ' || *after == '-') after++;
            if (*after && count < 18) {
                snprintf(candidates[count++], 192, "%s.png", after);
                snprintf(candidates[count++], 192, "%s.jpg", after);
            }
        }
    }

    /* 5. Nome padrão No-Intro USA (.png e .jpg) */
    if (count < 18) {
        snprintf(candidates[count++], 192, "%s (USA).png", clean_title);
        snprintf(candidates[count++], 192, "%s (USA).jpg", clean_title);
    }

    /* 6. Outras regiões comuns */
    if (count < 18) snprintf(candidates[count++], 192, "%s (USA, Europe).png", clean_title);
    if (count < 18) snprintf(candidates[count++], 192, "%s (Europe).png", clean_title);
    if (count < 18) snprintf(candidates[count++], 192, "%s (Japan).png", clean_title);

    /* 7. Artigo 'The' no início transposto (ex: "The Legend of Zelda" -> "Legend of Zelda, The (USA).png") */
    if (strncasecmp(clean_title, "The ", 4) == 0 && strlen(clean_title) > 4 && count < 17) {
        const char *after_the = clean_title + 4;
        const char *dash = strstr(after_the, " - ");
        if (dash) {
            size_t main_len = (size_t)(dash - after_the);
            snprintf(candidates[count++], 192, "%.*s, The%s (USA).png", (int)main_len, after_the, dash);
            snprintf(candidates[count++], 192, "%.*s, The%s (USA).jpg", (int)main_len, after_the, dash);
        } else {
            snprintf(candidates[count++], 192, "%s, The (USA).png", after_the);
            snprintf(candidates[count++], 192, "%s, The.png", after_the);
        }
    }

    return count;
}

/* Cache de falhas em memória (por sessão) para emuladores, evitando escrita em disco */
#define MAX_EMU_SESSION_FAILURES 128
typedef struct {
    char console[16];
    char stem[96];
} EmuSessionFailure;
static EmuSessionFailure s_emu_session_failures[MAX_EMU_SESSION_FAILURES];
static int s_emu_session_failure_count = 0;

static int contains_ignore_case(const char *haystack, const char *needle)
{
    if (!haystack || !needle || !needle[0]) return 0;
    size_t nlen = strlen(needle);
    for (const char *h = haystack; *h; h++) {
        if (strncasecmp(h, needle, nlen) == 0) return 1;
    }
    return 0;
}

static int emu_session_failed_has(const char *console, const char *stem)
{
    if (!console || !stem) return 0;
    for (int i = 0; i < s_emu_session_failure_count; i++) {
        if (strcasecmp(s_emu_session_failures[i].console, console) == 0 &&
            strcasecmp(s_emu_session_failures[i].stem, stem) == 0) {
            return 1;
        }
    }
    return 0;
}

static void emu_session_failed_add(const char *console, const char *stem)
{
    if (!console || !stem || emu_session_failed_has(console, stem)) return;
    if (s_emu_session_failure_count < MAX_EMU_SESSION_FAILURES) {
        snprintf(s_emu_session_failures[s_emu_session_failure_count].console,
                 sizeof(s_emu_session_failures[0].console), "%s", console);
        snprintf(s_emu_session_failures[s_emu_session_failure_count].stem,
                 sizeof(s_emu_session_failures[0].stem), "%s", stem);
        s_emu_session_failure_count++;
    }
}

void covers_emu_session_clear(const char *console_id)
{
    if (!console_id || !console_id[0]) {
        s_emu_session_failure_count = 0;
        return;
    }
    for (int i = 0; i < s_emu_session_failure_count; i++) {
        if (strcasecmp(s_emu_session_failures[i].console, console_id) == 0) {
            for (int j = i; j < s_emu_session_failure_count - 1; j++) {
                s_emu_session_failures[j] = s_emu_session_failures[j + 1];
            }
            s_emu_session_failure_count--;
            i--;
        }
    }
}

typedef struct {
    int total_roms;
    int missing_covers;
    int converted;
} EmuCountCtx;

/* ─── Capas de emulador em .c16 (1.0.91) ─────────────────────────────────────
 * Como nos jogos de PS2: a capa fica pronta para a GS em <pasta COVER do console>/<nome da ROM>.c16 (grande) e
 * _s.c16 (pequena, gravada por ultimo = marca de capa pronta). A tela le 1 arquivo, sem decodificar PNG/JPG.
 * Tamanhos: POPS quadrado (256x256 / 184x184); SNES deitado (256x178 / 184x128: a GS do HUB desenha no maximo
 * 256 de largura, gfx.c SLOT_W); os outros em pe como o PS2 (256x368 / 184x264).
 * A pasta COVER e lida uma vez por conferencia (nomes guardados na memoria): ate a 1.0.90 cada ROM passava por
 * covers_find_file duas vezes e, com 64 ROMs de SNES, a conferencia passou de 2 minutos no PCSX2 sem terminar. */
static int emu_is_pops_id(const char *id)
{
    return id && (strcasecmp(id, "POPS") == 0 || strcasecmp(id, "PS1") == 0);
}

static void emu_c16_dims(const char *console_id, int small, unsigned *w, unsigned *h)
{
    unsigned cw = small ? COVER_SW : COVER_W;
    unsigned ch = small ? COVER_SH : COVER_H;
    if (emu_is_pops_id(console_id)) ch = cw;
    else if (console_id && strcasecmp(console_id, "SNES") == 0) ch = cw * cw / ch;
    *w = cw;
    *h = ch;
}

/* nome da capa = nome do arquivo da ROM sem extensao e sem espacos nas pontas (como games_cover_key) */
static void emu_cover_name(const char *in, char *out, size_t n)
{
    while (*in == ' ' || *in == '\t') in++;
    snprintf(out, n, "%s", in);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
    size_t l = strlen(out);
    while (l > 0 && (out[l - 1] == ' ' || out[l - 1] == '\t')) out[--l] = '\0';
}

#define EMU_HAVE_MAX 4096
static unsigned s_emu_c16[EMU_HAVE_MAX];   /* <nome>_s.c16 da pasta */
static int      s_emu_c16_n = 0;
static unsigned s_emu_img[EMU_HAVE_MAX];   /* <nome>.png/.jpg/.jpeg da pasta */
static int      s_emu_img_n = 0;
static char     s_emu_have_dir[256] = "";
static int      s_emu_have_ok = 0;

static unsigned emu_name_hash(const char *s, size_t n)
{
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n && s[i]; i++) {
        h ^= (unsigned char)tolower((unsigned char)s[i]);
        h *= 16777619u;
    }
    return h;
}

static void emu_have_load(const char *dir)
{
    s_emu_c16_n = 0;
    s_emu_img_n = 0;
    s_emu_have_ok = 1;
    snprintf(s_emu_have_dir, sizeof(s_emu_have_dir), "%s", dir ? dir : "");
    if (!dir || !dir[0]) return;
    int bus = sio2_path_uses_bus(dir);
    if (bus) sio2_lock();
    DIR *dp = opendir(dir);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            const char *dot = strrchr(de->d_name, '.');
            if (!dot || dot == de->d_name) continue;
            size_t base = (size_t)(dot - de->d_name);
            if (strcasecmp(dot, ".c16") == 0) {
                if (base > 2 && strncasecmp(dot - 2, "_s", 2) == 0 && s_emu_c16_n < EMU_HAVE_MAX)
                    s_emu_c16[s_emu_c16_n++] = emu_name_hash(de->d_name, base - 2);
            } else if (!strcasecmp(dot, ".png") || !strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg")) {
                if (s_emu_img_n < EMU_HAVE_MAX) s_emu_img[s_emu_img_n++] = emu_name_hash(de->d_name, base);
            }
        }
        closedir(dp);
    }
    if (bus) sio2_unlock();
    log_info("covers_dl: pasta %s: %d capa(s) .c16, %d imagem(ns) png/jpg", dir, s_emu_c16_n, s_emu_img_n);
}

static int emu_hash_in(const unsigned *set, int n, const char *name)
{
    if (!name || !name[0]) return 0;
    unsigned h = emu_name_hash(name, strlen(name));
    for (int i = 0; i < n; i++)
        if (set[i] == h) return 1;
    return 0;
}

static void emu_have_ensure(const EmuConsole *c)
{
    const char *dir = c ? c->cover_dir : "";
    if (!s_emu_have_ok || strcmp(s_emu_have_dir, dir) != 0) emu_have_load(dir);
}

static int emu_c16_has(const EmuConsole *c, const char *name)
{
    emu_have_ensure(c);
    return emu_hash_in(s_emu_c16, s_emu_c16_n, name);
}

/* Decodifica a imagem e grava o par .c16 na pasta COVER do console.
 * 1 = gravou; 0 = falha ao gravar ou sem memoria; -1 = imagem nao decodificada. */
static int emu_save_image_as_c16(const EmuConsole *c, const char *name, const void *img, size_t len)
{
    if (!c || !c->cover_dir[0] || !name || !name[0] || !img || len == 0) return 0;
    unsigned bw, bh, sw, sh;
    emu_c16_dims(c->id, 0, &bw, &bh);
    emu_c16_dims(c->id, 1, &sw, &sh);
    unsigned short *big = (unsigned short *)memalign(64, (size_t)bw * bh * 2);
    unsigned short *small = (unsigned short *)memalign(64, (size_t)sw * sh * 2);
    int r = 0;
    if (big && small) {
        if (!cover_from_image_wh((const unsigned char *)img, (int)len, big, (int)bw, (int)bh, small, (int)sw, (int)sh)) {
            r = -1;
        } else {
            char path[512];
            int bus = sio2_path_uses_bus(c->cover_dir);
            if (bus) sio2_lock();
            ensure_dir_exists(c->cover_dir);
            snprintf(path, sizeof(path), "%s/%s.c16", c->cover_dir, name);
            if (write_single_c16(path, big, bw, bh)) {
                snprintf(path, sizeof(path), "%s/%s_s.c16", c->cover_dir, name);
                r = write_single_c16(path, small, sw, sh);
            }
            if (bus) sio2_unlock();
            if (r) {
                if (s_emu_c16_n < EMU_HAVE_MAX) s_emu_c16[s_emu_c16_n++] = emu_name_hash(name, strlen(name));
                log_info("covers_mgr: capa .c16 de %s salva: %s/%s[.c16 / _s.c16] (%ux%u)", c->id, c->cover_dir, name, bw, bh);
            } else {
                log_warn("covers_mgr: falha ao gravar a capa .c16 %s em %s", name, c->cover_dir);
            }
        }
    }
    free(big);
    free(small);
    return r;
}

/* Le a imagem inteira (com a trava do SIO2 do dispositivo). NULL = nao abriu ou fora do limite. */
static unsigned char *emu_read_image(const char *path, long *out_sz)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    unsigned char *img = NULL;
    long sz = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        setvbuf(f, NULL, _IONBF, 0);
        fseek(f, 0, SEEK_END);
        sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz > 16 && sz <= (6 << 20)) img = (unsigned char *)malloc((size_t)sz);
        if (img && fread(img, 1, (size_t)sz, f) != (size_t)sz) {
            free(img);
            img = NULL;
        }
        fclose(f);
    }
    if (bus) sio2_unlock();
    *out_sz = sz;
    return img;
}

/* Sem .c16: converte uma vez a imagem que ja existe (a original fica como esta).
 * 1 = convertida; -1 = ha imagem mas nao virou .c16 (marcada para nao repetir nesta sessao); 0 = nao ha imagem. */
static int emu_convert_local(const EmuConsole *c, const char *slug, const char *name)
{
    char path[512] = "";
    if (emu_is_pops_id(c->id)) {
        /* POPS: as capas tambem ficam em POPS/ART, nas pastas das ROMs etc. (busca antiga) */
        FILE *f = covers_find_file(name, path, sizeof(path));
        if (!f && slug && slug[0]) f = covers_find_file(slug, path, sizeof(path));
        if (!f) return 0;
        fclose(f);
    } else {
        emu_have_ensure(c);
        const char *pick = emu_hash_in(s_emu_img, s_emu_img_n, name) ? name :
                           (emu_hash_in(s_emu_img, s_emu_img_n, slug) ? slug : NULL);
        if (!pick) return 0;
        static const char *exts[] = { "png", "jpg", "jpeg", "PNG", "JPG", "JPEG", NULL };
        for (int e = 0; exts[e] && !path[0]; e++) {
            char t[512];
            snprintf(t, sizeof(t), "%s/%s.%s", c->cover_dir, pick, exts[e]);
            FILE *f = fopen(t, "rb");
            if (f) {
                fclose(f);
                snprintf(path, sizeof(path), "%s", t);
            }
        }
        if (!path[0]) return 0;
    }
    long sz = 0;
    unsigned char *img = emu_read_image(path, &sz);
    int r = img ? emu_save_image_as_c16(c, name, img, (size_t)sz) : -1;
    free(img);
    if (r > 0) {
        log_info("covers_mgr: %s convertida uma vez para .c16 (veio de %s)", name, path);
        return 1;
    }
    log_warn("covers_mgr: imagem %s nao convertida (%s)", path, r < 0 ? "formato nao lido" : "falha ao gravar");
    emu_session_failed_add(c->id, name);
    return -1;
}

/* Tela: le <pasta COVER do console>/<nome>[_s].c16 (1 fopen). Chave "CONSOLE_slug|nome" ou so o nome. */
static void *emu_load_c16(const char *key, int is_big, int *out_w, int *out_h)
{
    const char *cid = games_get_emulator_console();
    const EmuConsole *c = (cid && cid[0]) ? emu_find_console(cid) : NULL;
    if (!c || !c->cover_dir[0] || !key) return NULL;
    const char *pipe = strchr(key, '|');
    /* a chave ja vem sem extensao (games_cover_key): um ponto aqui e do nome, ex.: "(v1.1)" */
    char name[160];
    const char *src = pipe ? pipe + 1 : key;
    while (*src == ' ' || *src == '\t') src++;
    snprintf(name, sizeof(name), "%s", src);
    size_t l = strlen(name);
    while (l > 0 && (name[l - 1] == ' ' || name[l - 1] == '\t')) name[--l] = '\0';
    if (!name[0]) return NULL;

    unsigned tw, th;
    emu_c16_dims(c->id, !is_big, &tw, &th);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s%s.c16", c->cover_dir, name, is_big ? "" : "_s");
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    setvbuf(f, NULL, _IONBF, 0);
    unsigned hdr[4] = {0};
    void *pix = NULL;
    if (fread(hdr, 16, 1, f) == 1 && memcmp(hdr, "C16\0", 4) == 0 && hdr[1] == tw && hdr[2] == th) {
        size_t sz = (size_t)tw * th * 2;
        pix = memalign(64, sz);
        if (pix && fread(pix, sz, 1, f) != 1) {
            free(pix);
            pix = NULL;
        }
    }
    fclose(f);
    if (!pix) return NULL;
    SyncDCache(pix, (u8 *)pix + (size_t)tw * th * 2);
    if (out_w) *out_w = (int)tw;
    if (out_h) *out_h = (int)th;
    return pix;
}

static const char *emu_slug_of(const char *game_id)
{
    const char *slug = game_id;
    if (strncasecmp(slug, "SNES_", 5) == 0) slug += 5;
    else if (strncasecmp(slug, "MEGADRIVE_", 10) == 0) slug += 10;
    else if (strncasecmp(slug, "GENESIS_", 8) == 0) slug += 8;
    else if (strncasecmp(slug, "MD_", 3) == 0) slug += 3;
    else if (strncasecmp(slug, "WONDERSWAN_", 11) == 0) slug += 11;
    else if (strncasecmp(slug, "POPS_", 5) == 0) slug += 5;
    else if (strncasecmp(slug, "PS1_", 4) == 0) slug += 4;
    else if (strchr(slug, '_')) slug = strchr(slug, '_') + 1;
    return slug;
}

/* Conferencia: tem .c16 -> pronto; tem imagem -> converte agora; senao -> fica para o download */
static void emu_count_missing_cb(const EmuConsole *c, const char *rom_filename, const char *game_id, const char *clean_title, void *userdata)
{
    (void)clean_title;
    if (!s_dl_running || !c) return; /* partida de jogo: para de verificar */
    EmuCountCtx *cnt = (EmuCountCtx *)userdata;
    cnt->total_roms++;

    char name[160];
    emu_cover_name(rom_filename, name, sizeof(name));
    const char *slug = emu_slug_of(game_id ? game_id : "");

    if (emu_c16_has(c, name)) return;
    if (emu_session_failed_has(c->id, name)) return;
    int cv = emu_convert_local(c, slug, name);
    if (cv > 0) {
        cnt->converted++;
        return;
    }
    if (cv < 0) return; /* imagem existe mas nao virou .c16: nao baixa por cima */
    cnt->missing_covers++;
}

typedef struct {
    int has_net;
    char *net_buf;
    int max_buf;
    const LauncherConfig *cfg;
} EmuDlContext;

static void process_emu_rom_cover_cb(const EmuConsole *c, const char *rom_filename, const char *game_id, const char *clean_title, void *userdata)
{
    EmuDlContext *ctx = (EmuDlContext *)userdata;
    if (!s_dl_running) return;
    if (!c || !rom_filename || !game_id || !game_id[0]) return;

    char stem[160];
    strncpy(stem, rom_filename, sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';
    char name[160]; /* nome do .c16: o mesmo que a tela procura */
    emu_cover_name(rom_filename, name, sizeof(name));

    /* 1. Já tem o .c16 (ou a conferência acabou de converter a imagem local)? */
    if (emu_c16_has(c, name)) {
        return;
    }

    /* 2. Já falhou nesta sessão? */
    if (emu_session_failed_has(c->id, name)) {
        return;
    }

    int success = 0;

    /* 3. Se há rede conectada, tenta baixar do repositório configurado */
    if (ctx->has_net && net_manager_is_connected() && ctx->net_buf) {
        const char *repo_url = NULL;
        if (strcasecmp(c->id, "MEGADRIVE") == 0 || strcasecmp(c->id, "GENESIS") == 0 ||
            strcasecmp(c->id, "MD") == 0 || strcasecmp(c->id, "SEGA") == 0) {
            repo_url = ctx->cfg ? ctx->cfg->megadrive_boxart_url : NULL;
            if (!repo_url || !repo_url[0]) {
                repo_url = "https://github.com/herichmarcelo/Sega_-_Mega_Drive_-_Genesis/tree/master/Named_Boxarts";
            }
        } else if (strncasecmp(c->id, "WONDERSWAN", 10) == 0 || strcasecmp(c->id, "WS") == 0 ||
                   strcasecmp(c->id, "WSC") == 0) {
            repo_url = ctx->cfg ? ctx->cfg->wonderswan_boxart_url : NULL;
            if (!repo_url || !repo_url[0]) {
                repo_url = "https://github.com/herichmarcelo/Project_Covers/tree/main/Covers/WonderSwan";
            }
        } else if (strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0) {
            repo_url = ctx->cfg ? ctx->cfg->ps1_boxart_url : NULL;
            if (!repo_url || !repo_url[0]) {
                repo_url = "https://github.com/herichmarcelo/psx-Cover";
            }
        } else {
            repo_url = ctx->cfg ? ctx->cfg->snes_boxart_url : NULL;
            if (!repo_url || !repo_url[0]) {
                repo_url = "https://github.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/tree/master/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts";
            }
        }

        char host[128], base_path[256];
        int port = 443, is_https = 1;
        if (parse_boxart_url(repo_url, host, sizeof(host), &port, &is_https, base_path, sizeof(base_path))) {
            char candidates[24][192];
            int cand_count = get_emu_boxart_candidates(clean_title, stem, candidates);

            log_info("covers_dl: [%s] Buscando capa online para '%s'...", c->id, clean_title);

            for (int k = 0; k < cand_count && s_dl_running && !success; k++) {
                char enc_cand[256];
                url_encode_filename(candidates[k], enc_cand, sizeof(enc_cand));

                char req_path[512];
                if (base_path[0]) {
                    snprintf(req_path, sizeof(req_path), "%s/%s", base_path, enc_cand);
                } else {
                    snprintf(req_path, sizeof(req_path), "/%s", enc_cand);
                }

                int body_off = 0, body_len = 0;
                int status = http_request(host, port, is_https, req_path, ctx->net_buf, ctx->max_buf, &body_off, &body_len);
                log_info("covers_dl: [%s] Tentando %s -> HTTP %d (%d bytes)", c->id, req_path, status, body_len);

                if (status == 404 && strstr(req_path, "/main/")) {
                    char req_master[512];
                    char *m = strstr(req_path, "/main/");
                    if (m) {
                        size_t pre = (size_t)(m - req_path);
                        snprintf(req_master, sizeof(req_master), "%.*s/master/%s", (int)pre, req_path, m + 6);
                        status = http_request(host, port, is_https, req_master, ctx->net_buf, ctx->max_buf, &body_off, &body_len);
                        log_info("covers_dl: [%s] Tentando (master) %s -> HTTP %d (%d bytes)", c->id, req_master, status, body_len);
                    }
                }

                if (status == 200 && body_len > 1024) {
                    /* baixou: grava ja em .c16; so se a imagem nao for lida fica o PNG (a tela ainda le) */
                    if (emu_save_image_as_c16(c, name, (unsigned char *)ctx->net_buf + body_off, body_len) <= 0)
                        covers_save_emu_png(c->cover_dir, name, (unsigned char *)ctx->net_buf + body_off, body_len);
                    s_dl_got++;
                    s_covers_rev++;
                    success = 1;
                    log_info("covers_dl: [%s] Capa baixada com sucesso: %s (%d bytes)",
                             c->id, stem, body_len);

                    /* Invalida slots de textura correspondentes para atualizar a tela na hora */
                    if (s_cover_lock >= 0) WaitSema(s_cover_lock);
                    for (int s = 0; s < COVERS_CACHE_SLOTS; s++) {
                        if (strcasecmp(s_cover_cache[s].game_id, stem) == 0 ||
                            contains_ignore_case(s_cover_cache[s].game_id, stem)) {
                            if (s_cover_cache[s].pix) {
                                covers_free(s_cover_cache[s].pix);
                                s_cover_cache[s].pix = NULL;
                            }
                            s_cover_cache[s].state = COVER_SLOT_EMPTY;
                            s_cover_cache[s].rev = 0;
                        }
                    }
                    if (s_cover_lock >= 0) SignalSema(s_cover_lock);
                    if (s_cover_sema >= 0) SignalSema(s_cover_sema);
                    break;
                }
            }

            if (!success && cand_count > 0 && ctx->has_net && net_manager_is_connected()) {
                emu_session_failed_add(c->id, name);
            }
        }
    }

    if (!success) {
        log_warn("covers_dl: [%s] Nenhuma capa encontrada para '%s'", c->id, clean_title);
    }

    s_dl_done++;
    usleep(50000);
}

int covers_manual_search_emu(const char *console_id, const char *rom_filename, const char *clean_title, char *out_msg, size_t msg_sz)
{
    if (!console_id || !console_id[0] || !rom_filename || !rom_filename[0]) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }

    const EmuConsole *c = emu_find_console(console_id);
    if (!c) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }

    char stem[160];
    strncpy(stem, rom_filename, sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';

    /* Remove de qualquer cache de falhas */
    covers_failure_cache_remove(c->id, stem);
    covers_emu_session_clear(c->id);

    /* Invalida slots de cache de textura para forçar recarga */
    if (s_cover_lock >= 0) WaitSema(s_cover_lock);
    for (int i = 0; i < COVERS_CACHE_SLOTS; i++) {
        if (strcasecmp(s_cover_cache[i].game_id, stem) == 0 ||
            contains_ignore_case(s_cover_cache[i].game_id, stem)) {
            if (s_cover_cache[i].pix) {
                covers_free(s_cover_cache[i].pix);
                s_cover_cache[i].pix = NULL;
            }
            s_cover_cache[i].state = COVER_SLOT_EMPTY;
            s_cover_cache[i].rev = 0;
        }
    }
    if (s_cover_lock >= 0) SignalSema(s_cover_lock);

    /* 1. Checa se já existe localmente (.c16 ou imagem que a tarefa de capas ainda vai converter) */
    char mname[160];
    emu_cover_name(rom_filename, mname, sizeof(mname));
    s_emu_have_ok = 0;
    if (emu_c16_has(c, mname) || covers_has_emu_cover(c->cover_dir, NULL, stem)) {
        s_covers_rev++;
        if (s_cover_sema >= 0) SignalSema(s_cover_sema);
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.found"));
        return 1;
    }

    /* 2. Tenta download online */
    if (!net_manager_is_connected()) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.net_error"));
        return 0;
    }

    const LauncherConfig *cfg = ini_get();
    const char *repo_url = NULL;
    if (strcasecmp(c->id, "MEGADRIVE") == 0 || strcasecmp(c->id, "GENESIS") == 0 ||
        strcasecmp(c->id, "MD") == 0 || strcasecmp(c->id, "SEGA") == 0) {
        repo_url = cfg ? cfg->megadrive_boxart_url : NULL;
        if (!repo_url || !repo_url[0]) {
            repo_url = "https://github.com/herichmarcelo/Sega_-_Mega_Drive_-_Genesis/tree/master/Named_Boxarts";
        }
    } else if (strncasecmp(c->id, "WONDERSWAN", 10) == 0 || strcasecmp(c->id, "WS") == 0 ||
               strcasecmp(c->id, "WSC") == 0) {
        repo_url = cfg ? cfg->wonderswan_boxart_url : NULL;
        if (!repo_url || !repo_url[0]) {
            repo_url = "https://github.com/herichmarcelo/Project_Covers/tree/main/Covers/WonderSwan";
        }
    } else if (strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0) {
        repo_url = cfg ? cfg->ps1_boxart_url : NULL;
        if (!repo_url || !repo_url[0]) {
            repo_url = "https://github.com/herichmarcelo/psx-Cover";
        }
    } else {
        repo_url = cfg ? cfg->snes_boxart_url : NULL;
        if (!repo_url || !repo_url[0]) {
            repo_url = "https://github.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/tree/master/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts";
        }
    }

    char host[128], base_path[256];
    int port = 443, is_https = 1;
    if (!parse_boxart_url(repo_url, host, sizeof(host), &port, &is_https, base_path, sizeof(base_path))) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }

    int max_buf = 1 << 20;
    char *net_buf = malloc(max_buf);
    if (!net_buf) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }

    char candidates[24][192];
    int cand_count = get_emu_boxart_candidates(clean_title ? clean_title : stem, stem, candidates);
    int success = 0;

    for (int k = 0; k < cand_count && !success; k++) {
        char enc_cand[256];
        url_encode_filename(candidates[k], enc_cand, sizeof(enc_cand));

        char req_path[512];
        if (base_path[0]) {
            snprintf(req_path, sizeof(req_path), "%s/%s", base_path, enc_cand);
        } else {
            snprintf(req_path, sizeof(req_path), "/%s", enc_cand);
        }

        int body_off = 0, body_len = 0;
        int status = http_request(host, port, is_https, req_path, net_buf, max_buf, &body_off, &body_len);
        log_info("covers_dl (manual): [%s] Tentando %s -> HTTP %d (%d bytes)", c->id, req_path, status, body_len);

        if (status == 404 && strstr(req_path, "/main/")) {
            char req_master[512];
            char *m = strstr(req_path, "/main/");
            if (m) {
                size_t pre = (size_t)(m - req_path);
                snprintf(req_master, sizeof(req_master), "%.*s/master/%s", (int)pre, req_path, m + 6);
                status = http_request(host, port, is_https, req_master, net_buf, max_buf, &body_off, &body_len);
                log_info("covers_dl (manual): [%s] Tentando (master) %s -> HTTP %d (%d bytes)", c->id, req_master, status, body_len);
            }
        }

        if (status == 200 && body_len > 1024) {
            if (emu_save_image_as_c16(c, mname, (unsigned char *)net_buf + body_off, body_len) <= 0)
                covers_save_emu_png(c->cover_dir, mname, (unsigned char *)net_buf + body_off, body_len);
            s_covers_rev++;
            if (s_cover_sema >= 0) SignalSema(s_cover_sema);
            success = 1;
            log_info("covers_dl (manual): [%s] Capa baixada com sucesso: %s (%d bytes)", c->id, stem, body_len);
            break;
        }
    }

    free(net_buf);

    if (success) {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.found"));
        return 1;
    } else {
        if (out_msg && msg_sz > 0) snprintf(out_msg, msg_sz, "%s", i18n("cover.not_found"));
        return 0;
    }
}

/* Jogos sem imagem local nesta sessao: a conversao e tentada uma vez por boot, como o art_import do NULD
 * (que roda uma vez). A tarefa de capas roda de novo a cada entrada em Meus Jogos; sem isto, cada entrada
 * repetiria as ate 8 aberturas de cada jogo sem capa. A busca manual (menu do jogo) tenta de novo.
 * So a tarefa de capas usa esta lista. Cheia, so deixa de lembrar (tenta de novo, como antes). */
#define COVERS_NOIMG_MAX 512
static unsigned s_noimg[COVERS_NOIMG_MAX];
static int s_noimg_n = 0;
static int s_emu_pngs_migrated = 0;

static unsigned covers_id_hash(const char *s)
{
    unsigned h = 2166136261u; /* FNV-1a, sem diferenca de maiusculas (FAT) */
    while (*s) {
        h ^= (unsigned char)tolower((unsigned char)*s++);
        h *= 16777619u;
    }
    return h;
}

static int covers_noimg_has(const char *id)
{
    unsigned h = covers_id_hash(id);
    for (int i = 0; i < s_noimg_n; i++)
        if (s_noimg[i] == h) return 1;
    return 0;
}

static void covers_noimg_add(const char *id)
{
    if (s_noimg_n < COVERS_NOIMG_MAX) s_noimg[s_noimg_n++] = covers_id_hash(id);
}

/* Le um arquivo do compartilhamento SMB inteiro para buf (ate max bytes). Devolve o tamanho ou 0.
 * Nao toca no disco local: smb_manager_download_file abre o destino local antes de procurar no
 * servidor (smb_manager.c:400 contra :423), entao cada nome inexistente criava e apagava um arquivo
 * em <casa>/COVER e gravava um erro no log. */
static int covers_smb_read(const char *rel, char *buf, int max)
{
    SmbStreamFile *sf = smb_manager_stream_open(rel);
    if (!sf) return 0;
    uint64_t sz = smb_manager_stream_size(sf);
    int got = 0;
    if (sz > 1024 && sz <= (uint64_t)max) {
        while (got < (int)sz && s_dl_running) {
            int r = smb_manager_stream_read(sf, buf + got, (size_t)((int)sz - got));
            if (r <= 0) break;
            got += r;
        }
        if (got != (int)sz) got = 0;
    }
    smb_manager_stream_close(sf);
    return got;
}

/* Capa no compartilhamento SMB (ex.: pasta ART do OPL), com os mesmos nomes de antes: le para a memoria
 * e grava so o par .c16 em <casa>/COVER. 1 = convertida. */
static int covers_import_from_smb(const char *game_id, const char *id, int is_square, char *buf, int max)
{
    char c_opl[32];
    covers_serial_to_opl(game_id, c_opl, sizeof(c_opl));
    const char *smb_serials[] = { id, c_opl, NULL };
    const char *smb_dirs[] = { "ART", "covers", "COVER", NULL };
    const char *smb_exts[] = { "jpg", "png", "JPG", "PNG", NULL };

    for (int s = 0; smb_serials[s] && s_dl_running; s++) {
        for (int d = 0; smb_dirs[d] && s_dl_running; d++) {
            for (int e = 0; smb_exts[e] && s_dl_running; e++) {
                for (int cov = 1; cov >= 0; cov--) { /* 1: com _COV (padrao do OPL); 0: sem */
                    char smb_test[320];
                    snprintf(smb_test, sizeof(smb_test), "%s/%s%s.%s", smb_dirs[d], smb_serials[s],
                             cov ? "_COV" : "", smb_exts[e]);
                    int n = covers_smb_read(smb_test, buf, max);
                    if (n <= 0) continue;
                    int r = covers_save_image_as_c16(id, buf, (size_t)n, is_square);
                    if (r > 0) {
                        log_info("covers_dl: Capa importada do compartilhamento SMB: %s", smb_test);
                        return 1;
                    }
                    log_warn("covers_dl: %s do SMB nao convertida (%s)", smb_test,
                             r < 0 ? "formato nao lido" : "falha ao gravar");
                }
            }
        }
    }
    return 0;
}

static void covers_dl_thread(void *arg)
{
    (void)arg;
    log_info("covers_dl: thread iniciada, conferindo capas locais...");

    do {
        s_dl_rescan_needed = 0;
        s_dl_done = 0;
        s_dl_got = 0;
        s_dl_total = 0;

        int is_emu = games_is_emulator_mode();
        const char *emu_console = is_emu ? games_get_emulator_console() : NULL;

        if (is_emu && emu_console && emu_console[0]) {
            /* Modo Emulador: conta capas de ROMs faltantes para o console ativo (so com o download ligado;
             * a conferencia/conversao da pasta COVER e so dos jogos PS2) */
            const LauncherConfig *ecfg = ini_get();
            EmuCountCtx cnt = {0, 0, 0};
            s_emu_have_ok = 0; /* le a pasta COVER de novo a cada conferencia */
            emu_for_each_rom_console(emu_console, emu_count_missing_cb, &cnt);
            if (!s_dl_running) break; /* partida de jogo */
            if (cnt.converted > 0) {
                log_info("covers_dl: [%s] %d imagem(ns) local(is) convertida(s) para .c16", emu_console, cnt.converted);
                s_covers_rev++; /* os cards leem de novo, agora o .c16 */
            }
            if (!ecfg || !ecfg->cover_download) {
                if (cnt.missing_covers > 0)
                    log_info("covers_dl: download de capas desligado; %d ROM(s) de %s ficam com a capa generica.",
                             cnt.missing_covers, emu_console);
                s_dl_state = 0;
                continue;
            }
            s_dl_total = cnt.missing_covers;

            if (s_dl_total == 0) {
                log_info("covers_dl: todas as capas de ROMs de %s estao presentes ou em cache de falhas (%d ROMs).",
                         emu_console, cnt.total_roms);
                s_dl_state = 0;
                continue;
            }

            log_info("covers_dl: [%s] %d capa(s) faltante(s) de %d ROM(s). Verificando conexao...",
                     emu_console, s_dl_total, cnt.total_roms);
        } else {
            /* Jogos PS2 (modelo NULD, 1.0.85): cada jogo tem um lugar so, <casa>/COVER/<id>.c16 e _s.c16.
             * 1) confere com 1 fopen; 2) sem capa, converte uma vez a imagem local; 3) o resto vai para o
             * download, so com a opcao ligada. Cada acesso a arquivo usa a trava do SIO2 do dispositivo. */
            const char *home = covers_home();
            int bus = sio2_path_uses_bus(home);
            int total_games = games_get_count(PLATFORM_ALL);
            int games_missing = 0, checked = 0, present = 0, imported = 0;

            if (!s_emu_pngs_migrated) {
                /* Uma vez por boot, aqui e nao mais na tarefa principal ao iniciar o HUB */
                s_emu_pngs_migrated = 1;
                watchdog_step_dl("migrando PNGs de emulador");
                /* a migracao le get_active_root() e, fora do boot pelo MMCE, mass0: (covers_migrate_emu_pngs) */
                int bus_mig = bus || sio2_path_uses_bus(get_active_root()) || sio2_path_uses_bus("mass0:");
                if (bus_mig) sio2_lock();
                covers_migrate_emu_pngs();
                if (bus_mig) sio2_unlock();
            }

            clock_t t_check = clock();
            for (int i = 0; i < total_games && s_dl_running; i++) {
                const GameItem *g = games_get_at(PLATFORM_ALL, i);
                char key[GAMES_COVER_KEY_LEN], id[96];
                if (!g) continue;
                games_cover_key(g, key, sizeof(key)); /* a mesma chave da tela */
                if (!covers_key_to_id(key, id, sizeof(id))) continue;
                int sq = (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS);
                checked++;
                watchdog_step_dl("conferindo capa em COVER (1 arquivo)");
                if (bus) sio2_lock();
                int has = covers_c16_exists(id, sq);
                if (bus) sio2_unlock();
                if (has) {
                    present++;
                    continue;
                }
                if (!covers_noimg_has(id)) {
                    watchdog_step_dl("convertendo imagem local para .c16");
                    if (covers_import_local(g, id, sq)) {
                        imported++;
                        covers_refresh_slots(id);
                        continue;
                    }
                    if (!s_covers_stop) covers_noimg_add(id);
                }
                if (!covers_is_valid_serial(g->game_id)) continue; /* sem serial nao ha o que baixar */
                watchdog_step_dl("verificando cache de falhas");
                if (covers_failure_cache_has("PS2", id)) continue;
                games_missing++;
            }
            watchdog_step_dl("conferencia concluida");
            log_info("covers_dl: conferencia em %s/COVER: %d jogos em %d ms (%d com capa, %d convertidas de imagem, %d para baixar)",
                     home, checked, covers_ms_since(t_check), present, imported, games_missing);
            if (!s_dl_running) break; /* partida de jogo */

            s_dl_total = games_missing;

            const LauncherConfig *dcfg = ini_get();
            if (!dcfg || !dcfg->cover_download) {
                if (games_missing > 0)
                    log_info("covers_dl: download de capas desligado; %d jogo(s) ficam com a capa generica.", games_missing);
                s_dl_state = 0;
                continue;
            }

            if (s_dl_total == 0) {
                log_info("covers_dl: todas as capas de jogos estao presentes ou em cache de falhas (%d jogos).", total_games);
                s_dl_state = 0;
                continue;
            }

            log_info("covers_dl: %d capa(s) faltante(s) identificada(s). Verificando conexao de rede...", s_dl_total);
        }

        /* Se não houver rede, aguarda brevemente se estiver conectando (até 12 segundos) */
        int has_net = net_manager_is_connected();
        if (!has_net) {
            s_dl_state = 1; /* 1 = Conectando / Aguardando rede */
            for (int wait_i = 0; wait_i < 24 && s_dl_running && !s_dl_rescan_needed; wait_i++) {
                if (net_manager_is_connected()) {
                    has_net = 1;
                    break;
                }
                usleep(500000);
            }
            if (!has_net) has_net = net_manager_is_connected(); /* conectou durante a ultima espera */
        }

        if (!s_dl_running) break; /* partida de jogo */

        if (s_dl_rescan_needed) {
            continue;
        }

        if (!has_net) {
            log_info("covers_dl: rede ainda nao conectada (%d capas aguardando conexao).", s_dl_total);
            s_dl_state = 0;
            break;
        }

        s_dl_state = 2; /* 2 = Baixando */
        log_info("covers_dl: Rede conectada! Iniciando download de %d capa(s)...", s_dl_total);

        int max_buf = 1 << 20; /* 1 MB buffer para imagem baixada */
        char *net_buf = malloc(max_buf);
        if (!net_buf) {
            log_warn("covers_dl: falha ao alocar buffer de rede");
            s_dl_state = 0;
            break;
        }

        if (is_emu && emu_console && emu_console[0]) {
            /* Executa download de capas para o console de emulador ativo */
            EmuDlContext dl_ctx = {
                .has_net = 1,
                .net_buf = net_buf,
                .max_buf = max_buf,
                .cfg     = ini_get()
            };
            emu_for_each_rom_console(emu_console, process_emu_rom_cover_cb, &dl_ctx);
        } else {
            /* Processa jogos PlayStation / Apps: grava so o par .c16 em <casa>/COVER */
            int total_games = games_get_count(PLATFORM_ALL);
            const char *cover_host = "raw.githubusercontent.com";
            int bus_home = sio2_path_uses_bus(covers_home());

            for (int i = 0; i < total_games && s_dl_running && !s_dl_rescan_needed; i++) {
                const GameItem *g = games_get_at(PLATFORM_ALL, i);
                if (!g || !g->game_id[0]) continue;
                if (!covers_is_valid_serial(g->game_id)) continue;

                int is_ps1 = (g->platform == PLATFORM_PS1);
                int sq = (is_ps1 || g->platform == PLATFORM_APPS);
                char dash[32];
                covers_serial_to_dash(g->game_id, dash, sizeof(dash)); /* = nome da capa (covers_key_to_id) */

                /* 1 arquivo: a capa pode ter chegado pela conversao ou pela busca manual desde a conferencia */
                watchdog_step_dl("conferindo capa antes de baixar (1 arquivo)");
                if (bus_home) sio2_lock();
                int has_now = covers_c16_exists(dash, sq);
                if (bus_home) sio2_unlock();
                if (has_now) continue;
                if (covers_failure_cache_has("PS2", dash)) continue;

                if (net_manager_is_connected()) {
                    int downloaded = 0;

                    if (is_ps1) {
                        /* Tenta repositório de PS1 configurado */
                        const char *ps1_url = ini_get() ? ini_get()->ps1_boxart_url : NULL;
                        if (!ps1_url || !ps1_url[0]) ps1_url = "https://github.com/herichmarcelo/psx-Cover";

                        char host[128], base_path[256];
                        int port = 443, is_https = 1;
                        if (parse_boxart_url(ps1_url, host, sizeof(host), &port, &is_https, base_path, sizeof(base_path))) {
                            char stem[128];
                            strncpy(stem, g->filename, sizeof(stem) - 1);
                            stem[sizeof(stem) - 1] = '\0';
                            char *dot = strrchr(stem, '.');
                            if (dot) *dot = '\0';

                            char candidates[24][192];
                            int cand_count = get_emu_boxart_candidates(g->title[0] ? g->title : stem, stem, candidates);
                            for (int k = 0; k < cand_count && s_dl_running && !downloaded; k++) {
                                char enc_cand[256];
                                url_encode_filename(candidates[k], enc_cand, sizeof(enc_cand));
                                char req_path[512];
                                if (base_path[0]) snprintf(req_path, sizeof(req_path), "%s/%s", base_path, enc_cand);
                                else snprintf(req_path, sizeof(req_path), "/%s", enc_cand);

                                int body_off = 0, body_len = 0;
                                int status = http_request(host, port, is_https, req_path, net_buf, max_buf, &body_off, &body_len);
                                if (status == 404 && strstr(req_path, "/main/")) {
                                    char req_master[512];
                                    char *m = strstr(req_path, "/main/");
                                    if (m) {
                                        size_t pre = (size_t)(m - req_path);
                                        snprintf(req_master, sizeof(req_master), "%.*s/master/%s", (int)pre, req_path, m + 6);
                                        status = http_request(host, port, is_https, req_master, net_buf, max_buf, &body_off, &body_len);
                                    }
                                }
                                if (status == 200 && body_len > 1024) {
                                    covers_save_emu_png("POPS", stem, (unsigned char *)net_buf + body_off, body_len);
                                    s_dl_got++;
                                    s_covers_rev++;
                                    downloaded = 1;
                                    log_info("covers_dl: [PS1] Capa baixada com sucesso: %s (%d bytes)", stem, body_len);
                                    break;
                                }
                            }
                        }
                    }

                    if (!downloaded && covers_is_valid_serial(g->game_id) && smb_manager_is_connected()) {
                        /* Capa existente no compartilhamento SMB (ex.: pasta ART do OPL): le para a memoria e
                         * grava so o par .c16 (antes baixava a imagem crua para COVER, relida a cada exibicao) */
                        watchdog_step_dl("procurando capa no SMB");
                        if (covers_import_from_smb(g->game_id, dash, sq, net_buf, max_buf)) {
                            s_dl_got++;
                            downloaded = 1;
                        }
                    }

                    if (!downloaded && covers_is_valid_serial(g->game_id)) {
                        char req_path[160];
                        snprintf(req_path, sizeof(req_path), "/xlenore/ps2-covers/main/covers/default/%s.jpg", dash);

                        log_info("covers_dl: Baixando capa para '%s' (%s)...", g->title, dash);
                        int body_off = 0, body_len = 0;
                        int status = https_get(cover_host, req_path, net_buf, max_buf, &body_off, &body_len);

                        if (status == 404) {
                            /* Fallback para extensao .png no repositorio do xlenore */
                            snprintf(req_path, sizeof(req_path), "/xlenore/ps2-covers/main/covers/default/%s.png", dash);
                            status = https_get(cover_host, req_path, net_buf, max_buf, &body_off, &body_len);
                        }

                        if (status == 200 && body_len > 1024) {
                            int r = covers_save_image_as_c16(dash, net_buf + body_off, (size_t)body_len, sq);
                            if (r > 0) {
                                s_dl_got++;
                                downloaded = 1;
                                log_info("covers_dl: Capa salva em .c16 para %s (%s, %d bytes)", g->title, dash, body_len);
                            } else if (r < 0) {
                                /* imagem que nao decodifica: nao baixar de novo a cada boot */
                                covers_failure_cache_add("PS2", dash, "DECODE_FAIL");
                                log_warn("covers_dl: %s baixada (%d bytes) mas nao decodificada; registrada no cache de falhas",
                                         dash, body_len);
                            } else {
                                log_warn("covers_dl: falha ao gravar a capa de %s em %s/COVER", dash, covers_home());
                            }
                        } else if (status == 404) {
                            covers_failure_cache_add("PS2", dash, "404_NOT_FOUND");
                            log_info("covers_dl: %s nao encontrada (404), adicionada ao cache de falhas", dash);
                        } else {
                            log_warn("covers_dl: Falha de rede para %s (HTTP %d)", dash, status);
                        }
                    }

                    if (downloaded) {
                        /* So o card deste jogo rele o arquivo (antes eram todos os cards visiveis) */
                        covers_refresh_slots(dash);
                    }
                }

                s_dl_done++;
                usleep(100000);
            }
        }

        if (net_buf) free(net_buf);
        s_dl_state = 3; /* 3 = Concluido */
        log_info("covers_dl: processo de download concluido (%d novas de %d).", s_dl_got, s_dl_total);

    } while (s_dl_rescan_needed && s_dl_running);

    s_dl_running = 0;
    s_dl_tid = -1;
    ExitDeleteThread();
}

void covers_start_downloader(void)
{
    /* 1.0.85: roda tambem com o download desligado (conferencia e conversao da pasta COVER); dentro da
     * tarefa, so a parte de rede depende de cover_download. Modo diagnostico (L1): sem capas. */
    if (g_games_diag) return;

    if (s_covers_uptime < 60.0f) {
        if (!s_covers_dl_scheduled)
            log_info("covers_dl: HUB ligado ha %.1fs (< 60s); conferencia de capas agendada para os 60s.", s_covers_uptime);
        s_covers_dl_scheduled = 1;
        return;
    }

    if (s_dl_running) {
        s_dl_rescan_needed = 1;
        return;
    }
    if (s_dl_tid >= 0) { /* a anterior ainda esta saindo e usa a mesma pilha: covers_tick tenta de novo */
        s_covers_dl_scheduled = 1;
        return;
    }

    s_dl_running = 1;
    s_dl_rescan_needed = 0;
    ee_thread_t th = {
        .func             = covers_dl_thread,
        .stack            = s_dl_stack,
        .stack_size       = sizeof(s_dl_stack),
        .gp_reg           = &_gp,
        /* abaixo do carregador da tela (0x48): no EE prioridades iguais nao se revezam, e a conversao
         * (decodificar JPEG/PNG) nao pode segurar a capa que a tela pediu; acima do SaveIcon (0x50) */
        .initial_priority = 0x4C
    };

    s_dl_tid = CreateThread(&th);
    if (s_dl_tid >= 0) {
        StartThread(s_dl_tid, NULL);
        log_info("covers_dl: thread de download iniciada (tid=%d)", s_dl_tid);
    } else {
        s_dl_running = 0;
        log_warn("covers_dl: falha ao criar thread de download (codigo %d)", s_dl_tid);
    }
}

void covers_network_ready(void)
{
    /* Baixando = estado 2 com o total ja contado (s_dl_total volta a 0 no comeco de cada conferencia) */
    int downloading = (s_dl_state == 2 && s_dl_total > 0);
    if (s_dl_running && !downloading) return;
    covers_start_downloader();
}

#define COVERS_STOP_MAX_MS 10000

static int covers_ms_since(clock_t t0)
{
    return (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC);
}

void covers_shutdown(void)
{
    /* Partida (launch_stop_tasks). As tarefas param sozinhas num ponto sem trava e so entao sao
     * apagadas. Antes eram derrubadas com TerminateThread no meio de um acesso a arquivo: as travas
     * do SIO2 e do fileXio ficavam presas e o HUB travava (foto do vigia, 1.0.83). A principal
     * dorme enquanto espera: com prioridade 1, sem ceder, as tarefas nunca chegariam ao ponto. */
    s_covers_dl_scheduled = 0;
    s_covers_stop = 1;
    s_dl_running = 0;
    if (s_cover_sema >= 0) SignalSema(s_cover_sema); /* acorda o carregador se estiver sem trabalho */

    /* Download de capas: a propria thread sai pelo fim normal e zera s_dl_tid */
    if (s_dl_tid >= 0) {
        clock_t t0 = clock();
        while (s_dl_tid >= 0 && covers_ms_since(t0) < COVERS_STOP_MAX_MS) usleep(10000);
        if (s_dl_tid < 0) {
            log_info("Partida: download de capas parou sozinho em %d ms", covers_ms_since(t0));
        } else {
            log_warn("Partida: download de capas nao parou em %d ms (tid=%d); segue sem ser derrubado",
                     covers_ms_since(t0), s_dl_tid);
        }
    }

    /* Carregador de capas: para em cover_loader_park() e entao e apagado */
    if (s_cover_loader_tid >= 0) {
        clock_t t0 = clock();
        while (!s_loader_parked && covers_ms_since(t0) < COVERS_STOP_MAX_MS) usleep(10000);
        int tid = s_cover_loader_tid;
        if (s_loader_parked) {
            TerminateThread(tid); /* parado em SleepThread, sem trava nenhuma */
            DeleteThread(tid);
            s_cover_loader_tid = -1;
            log_info("Partida: tarefa de capas parada com seguranca em %d ms (tid=%d)", covers_ms_since(t0), tid);
        } else {
            log_warn("Partida: tarefa de capas nao parou em %d ms (tid=%d); segue sem ser derrubada",
                     covers_ms_since(t0), tid);
        }
    }
}

void covers_resume(void)
{
    if (!s_covers_stop) return;
    s_covers_stop = 0;
    if (s_loader_parked && s_cover_loader_tid >= 0) { /* parou depois do limite de espera */
        TerminateThread(s_cover_loader_tid);
        DeleteThread(s_cover_loader_tid);
        s_cover_loader_tid = -1;
    }
    s_loader_parked = 0;
    if (s_cover_loader_tid < 0) cover_loader_start();
    s_covers_rev++; /* a leitura interrompida ficou marcada como "sem capa": os cards leem de novo */
    covers_start_downloader();
}

/* ─── HUB Link (celular) ───────────────────────────────────────────────────── */
const char *covers_home_root(void)
{
    return covers_home();
}

int covers_game_file_id(const GameItem *g, char *out_id, size_t id_sz)
{
    char key[GAMES_COVER_KEY_LEN];
    if (!g || !out_id || id_sz < 2) return 0;
    games_cover_key(g, key, sizeof(key));
    return covers_key_to_id(key, out_id, id_sz);
}

void covers_file_path(const char *id, int small, char *out, size_t out_sz)
{
    covers_c16_path(id, small, out, out_sz);
}

void covers_reload_id(const char *id)
{
    if (id && id[0]) covers_refresh_slots(id);
}
