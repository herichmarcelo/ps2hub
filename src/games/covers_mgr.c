#include "games/covers_mgr.h"
#include "games/scan.h"
#include "games/emu_manager.h"
#include "ui/games.h"
#include "gfx/cover.h"
#include "net/http_client.h"
#include "net/net_manager.h"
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

/* Detecta a raiz de armazenamento ativa (mass: ou mass0:) */
static const char *get_active_root(void) __attribute__((unused));
static const char *get_active_root(void)
{
    static const char *s_active_root = NULL;
    if (s_active_root && strcmp(s_active_root, "host:") != 0) return s_active_root;

    DIR *d = opendir("mass:/");
    if (!d) d = opendir("mass:");
    if (d) {
        closedir(d);
        s_active_root = "mass:";
        return s_active_root;
    }

    d = opendir("mass0:/");
    if (!d) d = opendir("mass0:");
    if (d) {
        closedir(d);
        s_active_root = "mass0:";
        return s_active_root;
    }

    d = opendir("host:/");
    if (d) {
        closedir(d);
        s_active_root = "host:";
        return s_active_root;
    }

    return "mass:";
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
    const char *roots[] = { "mass:", "mass0:", "host:", NULL };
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
    const char *roots[] = { "mass:", "mass0:", NULL };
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

/* ─── Checagem de Capas Existentes (.jpg e .png) ───────────────────────────── */
int covers_has_cover(const char *serial, int is_square)
{
    (void)is_square;
    if (!serial || !serial[0]) return 0;

    const char *roots[] = { "mass:", "mass0:", "host:", NULL };
    const char *exts[] = { "jpg", "png", "jpeg", NULL };

    if (!covers_is_valid_serial(serial)) {
        char emu_folder[32] = "SNES";
        const char *under = strchr(serial, '_');
        const char *cand_name = serial;
        if (under && (size_t)(under - serial) < sizeof(emu_folder)) {
            snprintf(emu_folder, sizeof(emu_folder), "%.*s", (int)(under - serial), serial);
            cand_name = under + 1;
        }

        char with_spaces[96];
        strncpy(with_spaces, cand_name, sizeof(with_spaces) - 1);
        with_spaces[sizeof(with_spaces) - 1] = '\0';
        for (int i = 0; with_spaces[i]; i++) {
            if (with_spaces[i] == '_') with_spaces[i] = ' ';
        }

        char cov_suffix[100];
        snprintf(cov_suffix, sizeof(cov_suffix), "%s_COV", cand_name);

        char cov_spaces[100];
        snprintf(cov_spaces, sizeof(cov_spaces), "%s_COV", with_spaces);

        const char *emu_cands[] = {
            cand_name,
            with_spaces,
            cov_suffix,
            cov_spaces,
            NULL
        };

        for (int r = 0; roots[r]; r++) {
            for (int ec = 0; emu_cands[ec]; ec++) {
                for (int ex = 0; exts[ex]; ex++) {
                    char path[512];
                    snprintf(path, sizeof(path), "%s/EMULADORES/%s/COVER/%s.%s", roots[r], emu_folder, emu_cands[ec], exts[ex]);
                    FILE *f = fopen(path, "rb");
                    if (!f) {
                        snprintf(path, sizeof(path), "%sEMULADORES/%s/COVER/%s.%s", roots[r], emu_folder, emu_cands[ec], exts[ex]);
                        f = fopen(path, "rb");
                    }
                    if (f) {
                        fclose(f);
                        return 1;
                    }
                }
            }
        }
        return 0;
    }

    char dash[32], opl[32];
    covers_serial_to_dash(serial, dash, sizeof(dash));
    covers_serial_to_opl(serial, opl, sizeof(opl));

    char dash_cov[36], opl_cov[36];
    snprintf(dash_cov, sizeof(dash_cov), "%s_COV", dash);
    snprintf(opl_cov, sizeof(opl_cov), "%s_COV", opl);

    const char *names[8];
    int ncnt = 0;
    names[ncnt++] = dash;
    if (strcmp(dash, opl) != 0) names[ncnt++] = opl;
    names[ncnt++] = dash_cov;
    if (strcmp(dash_cov, opl_cov) != 0) names[ncnt++] = opl_cov;
    if (strcmp(serial, dash) != 0 && strcmp(serial, opl) != 0) names[ncnt++] = serial;
    names[ncnt] = NULL;

    const char *dirs[] = { "COVER", "covers", NULL };

    for (int r = 0; roots[r]; r++) {
        for (int d = 0; dirs[d]; d++) {
            for (int n = 0; n < ncnt; n++) {
                for (int ex = 0; exts[ex]; ex++) {
                    char path[512];
                    snprintf(path, sizeof(path), "%s/%s/%s.%s", roots[r], dirs[d], names[n], exts[ex]);
                    FILE *f = fopen(path, "rb");
                    if (!f) {
                        snprintf(path, sizeof(path), "%s%s/%s.%s", roots[r], dirs[d], names[n], exts[ex]);
                        f = fopen(path, "rb");
                    }
                    if (f) {
                        fclose(f);
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}

int covers_has_emu_cover(const char *cover_dir, const char *slug, const char *stem)
{
    char dir_buf[256];
    if (!cover_dir || !cover_dir[0]) {
        snprintf(dir_buf, sizeof(dir_buf), "%s/EMULADORES/POPS/COVER", get_active_root());
        cover_dir = dir_buf;
    }
    const char *names[4];
    int ncnt = 0;
    if (stem && stem[0]) names[ncnt++] = stem;
    if (slug && slug[0] && (!stem || strcmp(slug, stem) != 0)) names[ncnt++] = slug;
    names[ncnt] = NULL;

    const char *exts[] = { "png", "jpg", "jpeg", NULL };

    for (int n = 0; n < ncnt; n++) {
        for (int ex = 0; exts[ex]; ex++) {
            char path[512];
            snprintf(path, sizeof(path), "%s/%s.%s", cover_dir, names[n], exts[ex]);
            FILE *f = fopen(path, "rb");
            if (f) {
                fclose(f);
                return 1;
            }
        }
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

/* Stubs de compatibilidade legado (.c16 e ART/ descontinuados) */
int covers_save_c16(const char *root, const char *serial, const void *big_px, const void *small_px, int is_square)
{
    (void)root; (void)serial; (void)big_px; (void)small_px; (void)is_square;
    return 0;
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
    char           game_id[64];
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
        covers_save_png(get_active_root(), dash, (unsigned char *)net_buf + body_off, body_len);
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

void *covers_load_c16_dim(const char *serial, int is_big, int is_square, int *out_w, int *out_h)
{
    if (!serial || !serial[0]) return NULL;

    char dash[32], opl[32];
    covers_serial_to_dash(serial, dash, sizeof(dash));
    covers_serial_to_opl(serial, opl, sizeof(opl));

    char dash_cov[36], opl_cov[36];
    snprintf(dash_cov, sizeof(dash_cov), "%s_COV", dash);
    snprintf(opl_cov, sizeof(opl_cov), "%s_COV", opl);

    const char *candidates[6];
    int count = 0;
    candidates[count++] = dash;
    if (strcmp(dash, opl) != 0) candidates[count++] = opl;
    candidates[count++] = dash_cov;
    if (strcmp(dash_cov, opl_cov) != 0) candidates[count++] = opl_cov;
    if (strcmp(serial, dash) != 0 && strcmp(serial, opl) != 0) candidates[count++] = serial;

    const char *active_root = get_active_root();
    const char *roots[] = {
        active_root ? active_root : "mass:",
        "mass:",
        "mass0:",
        "host:",
        NULL
    };

    const char *dirs[] = { "COVER", "covers", NULL };
    const char *exts[] = { "png", "jpg", "jpeg", NULL };

    FILE *f = NULL;
    char found_path[512] = "";

    /* 1. Subpasta de emulador (apenas se nao for serial PS2) */
    if (!covers_is_valid_serial(serial)) {
        char emu_folder[32] = "POPS";
        if (games_is_emulator_mode()) {
            const char *cur_c = games_get_emulator_console();
            if (cur_c && cur_c[0]) {
                strncpy(emu_folder, cur_c, sizeof(emu_folder) - 1);
                emu_folder[sizeof(emu_folder) - 1] = '\0';
            }
        }
        const char *under = strchr(serial, '_');
        const char *cand_name = serial;
        if (under && (size_t)(under - serial) < sizeof(emu_folder)) {
            snprintf(emu_folder, sizeof(emu_folder), "%.*s", (int)(under - serial), serial);
            cand_name = under + 1;
        }

        char with_spaces[96];
        strncpy(with_spaces, cand_name, sizeof(with_spaces) - 1);
        with_spaces[sizeof(with_spaces) - 1] = '\0';
        for (int i = 0; with_spaces[i]; i++) {
            if (with_spaces[i] == '_') with_spaces[i] = ' ';
        }

        char cov_suffix[100];
        snprintf(cov_suffix, sizeof(cov_suffix), "%s_COV", cand_name);

        char cov_spaces[100];
        snprintf(cov_spaces, sizeof(cov_spaces), "%s_COV", with_spaces);

        const char *emu_cands[] = {
            serial,
            cand_name,
            with_spaces,
            cov_suffix,
            cov_spaces,
            NULL
        };

        for (int r = 0; roots[r] && !f; r++) {
            for (int ec = 0; emu_cands[ec] && !f; ec++) {
                for (int ex = 0; exts[ex] && !f; ex++) {
                    snprintf(found_path, sizeof(found_path), "%s/EMULADORES/%s/COVER/%s.%s", roots[r], emu_folder, emu_cands[ec], exts[ex]);
                    f = fopen(found_path, "rb");
                    if (!f) {
                        snprintf(found_path, sizeof(found_path), "%sEMULADORES/%s/COVER/%s.%s", roots[r], emu_folder, emu_cands[ec], exts[ex]);
                        f = fopen(found_path, "rb");
                    }
                }
            }
        }
    }

    /* 2. Pasta COVER ou covers do PS2 (e EMULADORES/POPS/COVER para PS1) */
    if (is_square || covers_is_valid_serial(serial)) {
        for (int r = 0; roots[r] && !f; r++) {
            for (int c = 0; c < count && !f; c++) {
                for (int ex = 0; exts[ex] && !f; ex++) {
                    snprintf(found_path, sizeof(found_path), "%s/EMULADORES/POPS/COVER/%s.%s", roots[r], candidates[c], exts[ex]);
                    f = fopen(found_path, "rb");
                    if (!f) {
                        snprintf(found_path, sizeof(found_path), "%sEMULADORES/POPS/COVER/%s.%s", roots[r], candidates[c], exts[ex]);
                        f = fopen(found_path, "rb");
                    }
                }
            }
        }
    }

    for (int r = 0; roots[r] && !f; r++) {
        for (int d = 0; dirs[d] && !f; d++) {
            for (int c = 0; c < count && !f; c++) {
                for (int ex = 0; exts[ex] && !f; ex++) {
                    snprintf(found_path, sizeof(found_path), "%s/%s/%s.%s", roots[r], dirs[d], candidates[c], exts[ex]);
                    f = fopen(found_path, "rb");
                    if (!f) {
                        snprintf(found_path, sizeof(found_path), "%s%s/%s.%s", roots[r], dirs[d], candidates[c], exts[ex]);
                        f = fopen(found_path, "rb");
                    }
                }
            }
        }
    }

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
            char serial[64];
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
                if (!covers_has_cover(g->game_id, sq) && !covers_failure_cache_has("PS2", dash)) {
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

                int sq = (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS);
                char dash[32];
                covers_serial_to_dash(g->game_id, dash, sizeof(dash));

                if (covers_has_cover(g->game_id, sq)) continue;
                if (covers_failure_cache_has("PS2", dash)) continue;

                if (net_manager_is_connected() && covers_is_valid_serial(g->game_id)) {
                    char req_path[160];
                    snprintf(req_path, sizeof(req_path), "/xlenore/ps2-covers/main/covers/default/%s.jpg", dash);

                    log_info("covers_dl: Baixando capa para '%s' (%s)...", g->title, dash);
                    int body_off = 0, body_len = 0;
                    int status = https_get(cover_host, req_path, net_buf, max_buf, &body_off, &body_len);

                    if (status == 200 && body_len > 1024) {
                        const char *save_root = get_active_root();
                        covers_save_png(save_root, dash, (unsigned char *)net_buf + body_off, body_len);
                        s_dl_got++;
                        s_covers_rev++;
                        log_info("covers_dl: Baixada capa default (JPG) com sucesso: %s (%s, %d bytes)", g->title, dash, body_len);
                    } else if (status == 404) {
                        covers_failure_cache_add("PS2", dash, "404_NOT_FOUND");
                        log_info("covers_dl: %s nao encontrada (404), adicionada ao cache de falhas", dash);
                    } else {
                        log_warn("covers_dl: Falha de rede para %s (HTTP %d)", dash, status);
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
