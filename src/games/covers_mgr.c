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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <kernel.h>
#include <malloc.h>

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
        candidates[n_cand++] = "mmce1:";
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
        int is_ser = covers_is_valid_serial(clean);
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
    for (int d = 0; d < dir_count && !f; d++) {
        DIR *chk = opendir(dir_sub[d]);
        if (!chk) {
            dir_sub[d][0] = '\0';
            continue;
        }
        closedir(chk);
        for (int c = 0; c < cand_count && !f; c++) {
            for (int ex = 0; exts[ex] && !f; ex++) {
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
    for (int d = 0; d < dir_count && !f; d++) {
        if (!dir_sub[d][0]) continue;
        DIR *dp = opendir(dir_sub[d]);
        if (!dp) continue;

        struct dirent *de;
        while ((de = readdir(dp)) != NULL && !f) {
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

int covers_has_cover(const char *serial, int is_square)
{
    (void)is_square;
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
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    setvbuf(f, NULL, _IONBF, 0);
    size_t px_bytes = (size_t)w * (size_t)h * 2;
    int ok = (fwrite(hdr, 16, 1, f) == 1) && (fwrite(px, px_bytes, 1, f) == 1);
    if (fclose(f) != 0) ok = 0;
    if (!ok) remove(path);
    return ok;
}

int covers_save_c16(const char *root, const char *serial, const void *big_px, const void *small_px, int is_square)
{
    if (!root || !serial || !serial[0]) return 0;

    char dir[256], path[512];
    snprintf(dir, sizeof(dir), "%s/COVER", root);
    ensure_dir_exists(dir);

    char dash[32];
    covers_serial_to_dash(serial, dash, sizeof(dash));

    int ok = 0;
    if (big_px) {
        unsigned bw = COVER_W;
        unsigned bh = COVER_TALL(is_square, COVER_W, COVER_H);
        snprintf(path, sizeof(path), "%s/%s.c16", dir, dash);
        if (write_single_c16(path, big_px, bw, bh)) {
            ok = 1;
        }
    }
    if (small_px) {
        unsigned sw = COVER_SW;
        unsigned sh = COVER_TALL(is_square, COVER_SW, COVER_SH);
        snprintf(path, sizeof(path), "%s/%s_s.c16", dir, dash);
        if (write_single_c16(path, small_px, sw, sh)) {
            ok = 1;
        }
    }
    if (ok) {
        s_covers_rev++;
        log_info("covers_mgr: Capa .c16 salva em %s/%s[.c16 / _s.c16]", dir, dash);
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
static int            s_cover_sema       = -1;
static int            s_cover_lock       = -1;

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

    /* 2. Checa se o PNG já está na pasta COVER */
    int sq = (platform == PLATFORM_PS1 || platform == PLATFORM_APPS);
    if (covers_has_cover(game_id, sq)) {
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
static void cover_loader_thread(void *arg)
{
    (void)arg;
    for (;;) {
        WaitSema(s_cover_sema);

        for (;;) {
            int found_idx = -1;
            char serial[128];
            int is_big = 0, is_square = 0;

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
                    break;
                }
            }
            if (s_cover_lock >= 0) SignalSema(s_cover_lock);

            if (found_idx < 0) {
                break; /* Fila vazia */
            }

            /* Carrega do disco ou importa de ART/ (executado fora do lock) */
            int w = 0, h = 0;
            void *pix = covers_load_c16_dim(serial, is_big, is_square, &w, &h);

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

void covers_mgr_init(void)
{
    static int s_initialized = 0;
    if (s_initialized) return;
    s_initialized = 1;

    covers_failure_cache_load();
    covers_failure_cache_clear_type("POPS");
    covers_failure_cache_clear_type("PS1");
    covers_failure_cache_clear_type("EMU");
    covers_count_legacy_c16();
    covers_migrate_emu_pngs();

    ee_sema_t sema = { .init_count = 0, .max_count = 1 };
    s_cover_sema = CreateSema(&sema);

    ee_sema_t lock = { .init_count = 1, .max_count = 1 };
    s_cover_lock = CreateSema(&lock);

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

void *covers_get_texture(const char *serial, int is_big, int is_square, int *out_w, int *out_h)
{
    if (!serial || !serial[0]) return NULL;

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
static int  s_dl_tid = -1;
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
        log_info("covers_dl: 60 segundos de boot atingidos! Disparando downloader de capas...");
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
} EmuCountCtx;

static void emu_count_missing_cb(const EmuConsole *c, const char *rom_filename, const char *game_id, const char *clean_title, void *userdata)
{
    (void)clean_title;
    EmuCountCtx *cnt = (EmuCountCtx *)userdata;
    cnt->total_roms++;

    char stem[160];
    strncpy(stem, rom_filename, sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';

    const char *slug = game_id;
    if (strncasecmp(slug, "SNES_", 5) == 0) slug += 5;
    else if (strncasecmp(slug, "MEGADRIVE_", 10) == 0) slug += 10;
    else if (strncasecmp(slug, "GENESIS_", 8) == 0) slug += 8;
    else if (strncasecmp(slug, "MD_", 3) == 0) slug += 3;
    else if (strncasecmp(slug, "POPS_", 5) == 0) slug += 5;
    else if (strncasecmp(slug, "PS1_", 4) == 0) slug += 4;
    else if (strchr(slug, '_')) slug = strchr(slug, '_') + 1;

    if (!covers_has_emu_cover(c ? c->cover_dir : NULL, slug, stem) &&
        !emu_session_failed_has(c ? c->id : "EMU", stem)) {
        cnt->missing_covers++;
    }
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

    const char *slug = game_id;
    if (strncasecmp(slug, "SNES_", 5) == 0) slug += 5;
    else if (strncasecmp(slug, "MEGADRIVE_", 10) == 0) slug += 10;
    else if (strncasecmp(slug, "GENESIS_", 8) == 0) slug += 8;
    else if (strncasecmp(slug, "MD_", 3) == 0) slug += 3;
    else if (strncasecmp(slug, "POPS_", 5) == 0) slug += 5;
    else if (strncasecmp(slug, "PS1_", 4) == 0) slug += 4;
    else if (strchr(slug, '_')) slug = strchr(slug, '_') + 1;

    /* 1. Já possui PNG na pasta COVER do console? */
    if (covers_has_emu_cover(c->cover_dir, slug, stem)) {
        return;
    }

    /* 2. Já falhou nesta sessão? */
    if (emu_session_failed_has(c->id, stem)) {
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
                    covers_save_emu_png(c->cover_dir, stem, (unsigned char *)ctx->net_buf + body_off, body_len);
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
                emu_session_failed_add(c->id, stem);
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

    /* 1. Checa se já existe localmente */
    if (covers_has_emu_cover(c->cover_dir, NULL, stem)) {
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
            covers_save_emu_png(c->cover_dir, stem, (unsigned char *)net_buf + body_off, body_len);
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

static void covers_dl_thread(void *arg)
{
    (void)arg;
    log_info("covers_dl: thread iniciada, verificando capas locais...");

    do {
        s_dl_rescan_needed = 0;
        s_dl_done = 0;
        s_dl_got = 0;
        s_dl_total = 0;

        int is_emu = games_is_emulator_mode();
        const char *emu_console = is_emu ? games_get_emulator_console() : NULL;

        if (is_emu && emu_console && emu_console[0]) {
            /* Modo Emulador: conta capas de ROMs faltantes para o console ativo */
            EmuCountCtx cnt = {0, 0};
            emu_for_each_rom_console(emu_console, emu_count_missing_cb, &cnt);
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
            /* Modo PS2 (Meus Jogos): conta capas de jogos PS2 faltantes */
            int total_games = games_get_count(PLATFORM_ALL);
            int games_missing = 0;

            for (int i = 0; i < total_games; i++) {
                const GameItem *g = games_get_at(PLATFORM_ALL, i);
                if (!g || !g->game_id[0]) continue;
                if (!covers_is_valid_serial(g->game_id)) continue;
                int sq = (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS);
                char dash[32];
                covers_serial_to_dash(g->game_id, dash, sizeof(dash));
                char key[192];
                snprintf(key, sizeof(key), "%s|%s", g->game_id, g->filename);
                if (!covers_has_cover(key, sq) && !covers_failure_cache_has("PS2", dash)) {
                    games_missing++;
                }
            }

            s_dl_total = games_missing;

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
        }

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
            /* Processa jogos PlayStation / Apps */
            int total_games = games_get_count(PLATFORM_ALL);
            const char *cover_host = "raw.githubusercontent.com";

            for (int i = 0; i < total_games && s_dl_running && !s_dl_rescan_needed; i++) {
                const GameItem *g = games_get_at(PLATFORM_ALL, i);
                if (!g || !g->game_id[0]) continue;
                if (!covers_is_valid_serial(g->game_id)) continue;

                int is_ps1 = (g->platform == PLATFORM_PS1);
                int sq = (is_ps1 || g->platform == PLATFORM_APPS);
                char dash[32];
                covers_serial_to_dash(g->game_id, dash, sizeof(dash));
                char key[192];
                snprintf(key, sizeof(key), "%s|%s", g->game_id, g->filename);

                if (covers_has_cover(key, sq)) continue;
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
                        /* Tenta importar capa existente do compartilhamento de rede SMB (ex: pasta ART do OPL) */
                        char c_opl[32];
                        covers_serial_to_opl(g->game_id, c_opl, sizeof(c_opl));
                        const char *smb_serials[] = { dash, c_opl, NULL };
                        const char *smb_dirs[] = { "ART", "covers", "COVER", NULL };
                        const char *smb_exts[] = { "jpg", "png", "JPG", "PNG", NULL };

                        const char *save_root = get_active_root();
                        char local_dir[256];
                        snprintf(local_dir, sizeof(local_dir), "%s/COVER", save_root ? save_root : "mass:");
                        ensure_dir_exists(local_dir);

                        for (int sidx = 0; smb_serials[sidx] && !downloaded; sidx++) {
                            const char *ser = smb_serials[sidx];
                            for (int didx = 0; smb_dirs[didx] && !downloaded; didx++) {
                                for (int eidx = 0; smb_exts[eidx] && !downloaded; eidx++) {
                                    char smb_test[320];
                                    char local_dst[512];
                                    /* 1. Com sufixo _COV (padrão OPL) */
                                    snprintf(smb_test, sizeof(smb_test), "%s/%s_COV.%s", smb_dirs[didx], ser, smb_exts[eidx]);
                                    snprintf(local_dst, sizeof(local_dst), "%s/%s.%s", local_dir, dash, smb_exts[eidx]);
                                    if (smb_manager_download_file(smb_test, local_dst, NULL) == 0) {
                                        s_dl_got++;
                                        s_covers_rev++;
                                        downloaded = 1;
                                        log_info("covers_dl: Capa importada com sucesso do compartilhamento SMB: %s", smb_test);
                                        break;
                                    }
                                    /* 2. Sem sufixo _COV */
                                    snprintf(smb_test, sizeof(smb_test), "%s/%s.%s", smb_dirs[didx], ser, smb_exts[eidx]);
                                    if (smb_manager_download_file(smb_test, local_dst, NULL) == 0) {
                                        s_dl_got++;
                                        s_covers_rev++;
                                        downloaded = 1;
                                        log_info("covers_dl: Capa importada com sucesso do compartilhamento SMB: %s", smb_test);
                                        break;
                                    }
                                }
                            }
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
                            const char *save_root = get_active_root();
                            int is_sq = (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS) ? 1 : 0;
                            covers_save_downloaded_as_c16(save_root, dash, (unsigned char *)net_buf + body_off, body_len, is_sq);
                            s_dl_got++;
                            s_covers_rev++;
                            downloaded = 1;
                            log_info("covers_dl: Capa salva em .c16 para %s (%s, %d bytes)", g->title, dash, body_len);
                        } else if (status == 404) {
                            covers_failure_cache_add("PS2", dash, "404_NOT_FOUND");
                            log_info("covers_dl: %s nao encontrada (404), adicionada ao cache de falhas", dash);
                        } else {
                            log_warn("covers_dl: Falha de rede para %s (HTTP %d)", dash, status);
                        }
                    }

                    if (downloaded) {
                        /* Invalida slots de textura correspondentes para atualizar a tela na hora */
                        if (s_cover_lock >= 0) WaitSema(s_cover_lock);
                        for (int s = 0; s < COVERS_CACHE_SLOTS; s++) {
                            if (strstr(s_cover_cache[s].game_id, dash) != NULL ||
                                strstr(s_cover_cache[s].game_id, g->game_id) != NULL ||
                                (g->title[0] && strstr(s_cover_cache[s].game_id, g->title) != NULL)) {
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
    const LauncherConfig *cfg = ini_get();
    if (!cfg || !cfg->cover_download) {
        return;
    }

    if (s_covers_uptime < 60.0f) {
        s_covers_dl_scheduled = 1;
        log_info("covers_dl: HUB inicializado ha %.1fs (< 60s). Download automatico de capas agendado para os 60s.", s_covers_uptime);
        return;
    }

    if (s_dl_running) {
        s_dl_rescan_needed = 1;
        return;
    }

    s_dl_running = 1;
    s_dl_rescan_needed = 0;
    ee_thread_t th = {
        .func             = covers_dl_thread,
        .stack            = s_dl_stack,
        .stack_size       = sizeof(s_dl_stack),
        .gp_reg           = &_gp,
        .initial_priority = 0x48 /* Prioridade moderada, abaixo da UI (0x30) */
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

void covers_shutdown(void)
{
    s_covers_dl_scheduled = 0;
    if (s_dl_tid >= 0) {
        TerminateThread(s_dl_tid);
        DeleteThread(s_dl_tid);
        s_dl_tid = -1;
        s_dl_running = 0;
    }
    if (s_cover_loader_tid >= 0) {
        TerminateThread(s_cover_loader_tid);
        DeleteThread(s_cover_loader_tid);
        s_cover_loader_tid = -1;
    }
}
