/*
 * emu_manager.c — Gerenciador de Emuladores e Varredura de ROMs do PS2 HUB
 *
 * Descoberta dinâmica de consoles em EMULADORES/ com suporte a sistema.ini,
 * resolução automática de motores ELF em SYS-LOAD/, limpeza de títulos,
 * mapeamento de capas PAL SNES e lançamento transparente (argv / autoload.txt).
 */

#include "games/emu_manager.h"
#include "games/popstarter.h"
#include "games/ember.h"
#include "games/config.h"
#include "games/launch.h"
#include "loader.h"
#include "util/log.h"
#include "util/ini.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "sound/sound.h"
#include "input/pad.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "fs/hdd_manager.h"
#include "irx/irx_modules.h"
#include "games/scan.h"
#include "util/watchdog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <kernel.h>
#include <loadfile.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>

static EmuConsole s_consoles[MAX_EMU_CONSOLES];
static int        s_console_count = 0;

static GameItem   s_rom_list[MAX_EMU_ROMS];
static int        s_rom_count = 0;
/* ROMs contadas por emu_manager_init, para a tela de entrada do boot (ui/intro.c), que le de outra thread */
static volatile int s_boot_roms = 0;
int emu_boot_rom_total(void) { return s_boot_roms; }
static char       s_loaded_console[32] = {0};

/* Pastas de ROMs de cada console: a mesma EMULADORES/<ID> pode existir em varias unidades. A primeira e
 * s_consoles[i].roms_dir. */
#define EMU_MAX_LOCS 12
static char s_locs[MAX_EMU_CONSOLES][EMU_MAX_LOCS][128];
static int  s_loc_count[MAX_EMU_CONSOLES];

static volatile int s_dirty = 0; /* uma unidade apareceu depois da ultima varredura */

/* Unidades que respondem agora, na ordem de preferencia. "mass:" e "mass0:" sao a mesma: so uma entra. */
#define EMU_MAX_ROOTS 12
typedef char EmuRoot[16];

#define SIO2_CALL(bus, expr) do { if (bus) sio2_lock(); expr; if (bus) sio2_unlock(); } while (0)

static int dir_exists(const char *path)
{
    int bus = sio2_path_uses_bus(path);
    DIR *d;
    SIO2_CALL(bus, d = opendir(path));
    if (!d) return 0;
    SIO2_CALL(bus, closedir(d));
    return 1;
}

static int emu_roots(EmuRoot *out)
{
    int n = 0;
    strcpy(out[n++], "mmce0:/");
    if (mmce_is_loaded() && mmce1_allowed()) strcpy(out[n++], "mmce1:/");
    strcpy(out[n++], dir_exists("mass:/") ? "mass:/" : "mass0:/");
    for (int u = 1; u <= 3; u++) snprintf(out[n++], sizeof(EmuRoot), "mass%d:/", u);
    if (hdd_manager_get_state() == HDD_STATE_READY) {
        strcpy(out[n++], "pfs1:/"); /* hdd0:+OPL */
        strcpy(out[n++], "pfs0:/"); /* hdd0:__common */
    }
#ifdef DEBUG_BUILD
    strcpy(out[n++], "debug/");
#endif
    return n;
}

static GameDevice path_device(const char *path)
{
    if (strncmp(path, "smb:", 4) == 0) return DEV_SMB;
    if (strncmp(path, "pfs", 3) == 0) return DEV_HDD;
    if (strncmp(path, "mmce", 4) == 0) return DEV_MMCE;
    if (strncmp(path, "mc0:", 4) == 0 || strncmp(path, "mc1:", 4) == 0) return DEV_OTHER;
    if (strncmp(path, "mass", 4) == 0) return sio2_path_uses_bus(path) ? DEV_MX4SIO : DEV_USB;
    return DEV_HOST;
}

/* ─── Listagem de pasta, local ou da rede ─────────────────────────────────── */

typedef struct { char name[159]; char is_dir; } DirEnt;
typedef struct { DirEnt *v; int n, cap; } DirList;

static void dl_add(const char *name, uint64_t size, int is_dir, void *ud)
{
    (void)size;
    DirList *l = (DirList *)ud;
    if (name[0] == '.' || strlen(name) >= sizeof(l->v[0].name)) return;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 32;
        DirEnt *v = (DirEnt *)realloc(l->v, cap * sizeof(DirEnt));
        if (!v) return;
        l->v = v;
        l->cap = cap;
    }
    strcpy(l->v[l->n].name, name);
    l->v[l->n++].is_dir = (char)is_dir;
}

/* dir sem '/' no fim. Quem chama libera l->v. */
static void dl_read(const char *dir, DirList *l)
{
    memset(l, 0, sizeof(*l));
    if (strncmp(dir, "smb:", 4) == 0) {
        if (smb_manager_is_connected()) smb_manager_list_dir(dir, dl_add, l);
        return;
    }
    int bus = sio2_path_uses_bus(dir);
    DIR *d;
    SIO2_CALL(bus, d = opendir(dir));
    if (!d) return;
    for (;;) {
        struct dirent *de;
        SIO2_CALL(bus, de = readdir(d));
        if (!de) break;
        int is_dir = de->d_type == DT_DIR;
        if (de->d_type == DT_UNKNOWN && !strrchr(de->d_name, '.')) {
            char sub[400];
            struct stat st;
            int r;
            snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name);
            SIO2_CALL(bus, r = stat(sub, &st));
            is_dir = r == 0 && S_ISDIR(st.st_mode);
        }
        dl_add(de->d_name, 0, is_dir, l);
    }
    SIO2_CALL(bus, closedir(d));
}

/* Tabela embutida padrão de consoles */
static const EmuConsole s_builtin_consoles[] = {
    {
        .id = "SNES",
        .name = "Super Nintendo",
        .exts = "sfc,smc,swc,fig,zip,gz",
        .motor_spec = "SYS-LOAD/snesticle/*.elf",
        .motor_elf = "",
        .dir_path = "",
        .roms_dir = "",
        .cover_dir = "",
        .game_count = 0,
        .is_available = 0
    },
    {
        .id = "MEGADRIVE",
        .name = "Sega Mega Drive / Genesis",
        .exts = "bin,gen,md,smd,zip,gz",
        .motor_spec = "SYS-LOAD/pgen/*.elf",
        .motor_elf = "",
        .dir_path = "",
        .roms_dir = "",
        .cover_dir = "",
        .game_count = 0,
        .is_available = 0
    },
    {
        .id = "WONDERSWAN",
        .name = "Bandai WonderSwan / Color",
        .exts = "ws,wsc,pc2,zip",
        .motor_spec = "SYS-LOAD/wonderswan/*.elf",
        .motor_elf = "",
        .dir_path = "",
        .roms_dir = "",
        .cover_dir = "",
        .game_count = 0,
        .is_available = 0
    },
    {
        .id = "POPS",
        .name = "PlayStation (POPS)",
        .exts = "cue,vcd",
        .motor_spec = "SYS-LOAD/pops/POPSTARTER.ELF",
        .motor_elf = "",
        .dir_path = "",
        .roms_dir = "",
        .cover_dir = "",
        .game_count = 0,
        .is_available = 0
    },
    {
        .id = "PS1",
        .name = "PlayStation 1",
        .exts = "cue,vcd",
        .motor_spec = "SYS-LOAD/pops/POPSTARTER.ELF",
        .motor_elf = "",
        .dir_path = "",
        .roms_dir = "",
        .cover_dir = "",
        .game_count = 0,
        .is_available = 0
    }
};
#define NUM_BUILTIN_CONSOLES (sizeof(s_builtin_consoles) / sizeof(s_builtin_consoles[0]))

/* ─── Utilitários de Título e Capa ────────────────────────────────────────── */

void emu_clean_title(const char *filename, char *out_title, size_t max_len)
{
    if (!filename || !out_title || max_len == 0) return;

    char temp[256];
    strncpy(temp, filename, sizeof(temp) - 1);
    temp[sizeof(temp) - 1] = '\0';

    /* Remove extensão final (ex: .smc, .sfc) */
    char *dot = strrchr(temp, '.');
    if (dot && dot != temp) {
        *dot = '\0';
    }

    /* Remove tags (...) e [...] */
    char cleaned[256];
    size_t ci = 0;
    int in_paren = 0;
    int in_bracket = 0;

    for (size_t i = 0; temp[i] != '\0' && ci < sizeof(cleaned) - 1; i++) {
        char c = temp[i];
        if (c == '(') { in_paren++; continue; }
        if (c == ')') { if (in_paren > 0) in_paren--; continue; }
        if (c == '[') { in_bracket++; continue; }
        if (c == ']') { if (in_bracket > 0) in_bracket--; continue; }

        if (!in_paren && !in_bracket) {
            cleaned[ci++] = c;
        }
    }
    cleaned[ci] = '\0';

    /* Normaliza espaços repetidos e aparas nas bordas */
    size_t start = 0;
    while (cleaned[start] == ' ' || cleaned[start] == '\t' || cleaned[start] == '_' || cleaned[start] == '-')
        start++;

    size_t end = strlen(cleaned);
    while (end > start && (cleaned[end - 1] == ' ' || cleaned[end - 1] == '\t' || cleaned[end - 1] == '_' || cleaned[end - 1] == '-'))
        end--;

    size_t oi = 0;
    int last_space = 0;
    for (size_t i = start; i < end && oi < max_len - 1; i++) {
        char c = cleaned[i];
        if (c == '_' || c == '\t') c = ' ';
        if (c == ' ') {
            if (!last_space) {
                out_title[oi++] = ' ';
                last_space = 1;
            }
        } else {
            out_title[oi++] = c;
            last_space = 0;
        }
    }
    out_title[oi] = '\0';

    if (oi == 0) {
        snprintf(out_title, max_len, "%s", filename);
    }
}

void emu_get_cover_id(const char *console_id, const char *filename, char *out_id, size_t max_len)
{
    if (!console_id || !filename || !out_id || max_len == 0) return;

    char clean[160];
    emu_clean_title(filename, clean, sizeof(clean));

    /* Converte para slug minúsculo sem acentos / caracteres especiais */
    char slug[160];
    size_t si = 0;
    for (size_t i = 0; clean[i] != '\0' && si < sizeof(slug) - 1; i++) {
        unsigned char c = (unsigned char)clean[i];
        if (isalnum(c)) {
            slug[si++] = (char)tolower(c);
        } else if (c == ' ' || c == '-' || c == '_') {
            if (si > 0 && slug[si - 1] != '_') {
                slug[si++] = '_';
            }
        }
        /* Ignora outros caracteres especiais */
    }
    if (si > 0 && slug[si - 1] == '_') si--;
    slug[si] = '\0';

    /* Limita o tamanho do slug para caber no id */
    if (strlen(slug) > 24) {
        slug[24] = '\0';
    }

    snprintf(out_id, max_len, "%s_%s", console_id, slug);
}

/* ─── Resolução de Motor ELF ──────────────────────────────────────────────── */

static int contains_str_ci(const char *haystack, const char *needle)
{
    if (!haystack || !needle) return 0;
    size_t hlen = strlen(haystack);
    size_t nlen = strlen(needle);
    if (nlen > hlen) return 0;
    for (size_t i = 0; i <= hlen - nlen; i++) {
        if (strncasecmp(haystack + i, needle, nlen) == 0) return 1;
    }
    return 0;
}

static int find_motor_in_dir(const char *dir_path, char *out_elf, size_t max_len)
{
    int bus = sio2_path_uses_bus(dir_path);
    DIR *d;
    SIO2_CALL(bus, d = opendir(dir_path));
    if (!d) return -1;

    struct dirent *de;
    int found = -1;

    for (;;) {
        SIO2_CALL(bus, de = readdir(d));
        if (!de) break;
        if (de->d_name[0] == '.') continue;
        /* POPS.ELF é o núcleo interno do emulador; nunca é o executável lançador */
        if (strcasecmp(de->d_name, "pops.elf") == 0) continue;

        size_t n = strlen(de->d_name);
        if (n >= 4 && strcasecmp(de->d_name + n - 4, ".elf") == 0) {
            /* Garante barra no final do diretório */
            size_t dlen = strlen(dir_path);
            if (dlen > 0 && dir_path[dlen - 1] == '/') {
                snprintf(out_elf, max_len, "%s%s", dir_path, de->d_name);
            } else {
                snprintf(out_elf, max_len, "%s/%s", dir_path, de->d_name);
            }
            found = 0;
            /* Se encontrou popstarter, prioridade máxima */
            if (contains_str_ci(de->d_name, "popstarter")) {
                break;
            }
        }
    }

    SIO2_CALL(bus, closedir(d));
    return found;
}

static int resolve_motor_elf(const char *motor_spec, char *out_elf, size_t max_len)
{
    if (!motor_spec || !motor_spec[0]) return -1;

    /* Extrai a pasta base do motor (remove *.elf se houver) */
    char dir_part[256];
    strncpy(dir_part, motor_spec, sizeof(dir_part) - 1);
    dir_part[sizeof(dir_part) - 1] = '\0';

    char *wildcard = strstr(dir_part, "*.elf");
    if (!wildcard) wildcard = strstr(dir_part, "*.ELF");
    if (wildcard) {
        *wildcard = '\0';
    }

    /* Se o motor_spec já tem prefixo de dispositivo (ex: mass0:/SYS-LOAD/...) */
    if (strchr(dir_part, ':')) {
        if (find_motor_in_dir(dir_part, out_elf, max_len) == 0)
            return 0;
    }

    /* Testa cada raiz de busca conhecida */
    EmuRoot roots[EMU_MAX_ROOTS];
    int nroots = emu_roots(roots);
    strcpy(roots[nroots++], "./");
    for (int r = 0; r < nroots; r++) {
        char test_dir[320];
        const char *root = roots[r];
        size_t rlen = strlen(root);

        if (rlen > 0 && root[rlen - 1] == '/') {
            snprintf(test_dir, sizeof(test_dir), "%s%s", root, dir_part);
        } else {
            snprintf(test_dir, sizeof(test_dir), "%s/%s", root, dir_part);
        }

        if (find_motor_in_dir(test_dir, out_elf, max_len) == 0) {
            log_info("Emu: motor localizado: %s", out_elf);
            return 0;
        }
    }

    return -1;
}

/* ─── Checagem de Extensão de ROM ─────────────────────────────────────────── */

static int is_rom_extension(const char *filename, const char *exts_list)
{
    if (!filename || !exts_list) return 0;

    const char *dot = strrchr(filename, '.');
    if (!dot || dot == filename) return 0;
    const char *ext = dot + 1;

    char exts_buf[160];
    strncpy(exts_buf, exts_list, sizeof(exts_buf) - 1);
    exts_buf[sizeof(exts_buf) - 1] = '\0';

    char *tok = strtok(exts_buf, " ,;|");
    while (tok) {
        while (*tok == ' ' || *tok == '.') tok++;
        if (strcasecmp(ext, tok) == 0) return 1;
        tok = strtok(NULL, " ,;|");
    }
    return 0;
}

/* ─── Descoberta de Consoles ──────────────────────────────────────────────── */

/* Executavel escolhido com SELECT na Central (launcher.ini emu_motor_<ID>), se ainda existir */
static int emu_motor_from_ini(const char *id, char *out, size_t n)
{
    const char *p = ini_emu_motor(id);
    if (!p || !p[0]) return 0;
    FILE *f = fopen(p, "rb");
    if (!f) {
        log_warn("Emu: motor escolhido para %s nao existe mais: %s", id, p);
        return 0;
    }
    fclose(f);
    snprintf(out, n, "%s", p);
    return 1;
}

static void add_location(int i, const char *dir)
{
    if (s_loc_count[i] >= EMU_MAX_LOCS || strlen(dir) >= sizeof(s_locs[i][0])) return;
    for (int k = 0; k < s_loc_count[i]; k++)
        if (strcasecmp(s_locs[i][k], dir) == 0) return;
    strcpy(s_locs[i][s_loc_count[i]++], dir);
}

/* Subpasta das ROMs (ROMS ou ROM, em qualquer caixa); sem ela, a propria pasta do console */
static void find_roms_dir(const char *full_dir, char *out, size_t n)
{
    DirList l;
    int rom = -1, roms = -1;
    dl_read(full_dir, &l);
    for (int i = 0; i < l.n; i++) {
        if (strcasecmp(l.v[i].name, "ROMS") == 0) roms = i;
        else if (strcasecmp(l.v[i].name, "ROM") == 0) rom = i;
    }
    if (roms < 0) roms = rom;
    if (roms >= 0) snprintf(out, n, "%s/%s", full_dir, l.v[roms].name);
    else snprintf(out, n, "%s", full_dir);
    free(l.v);
}

static void check_and_add_console(const char *id, const char *name, const char *exts, const char *motor, const char *full_dir)
{
    char roms[256];
    find_roms_dir(full_dir, roms, sizeof(roms));
    for (int i = 0; i < s_console_count; i++) {
        if (strcasecmp(s_consoles[i].id, id) == 0) {
            add_location(i, roms); /* o mesmo console em outra unidade */
            return;
        }
    }

    if (s_console_count >= MAX_EMU_CONSOLES) return;

    EmuConsole *c = &s_consoles[s_console_count];
    memset(c, 0, sizeof(EmuConsole));

    strncpy(c->id, id, sizeof(c->id) - 1);
    strncpy(c->name, name, sizeof(c->name) - 1);
    strncpy(c->exts, exts, sizeof(c->exts) - 1);
    strncpy(c->motor_spec, motor, sizeof(c->motor_spec) - 1);
    strncpy(c->dir_path, full_dir, sizeof(c->dir_path) - 1);
    strncpy(c->roms_dir, roms, sizeof(c->roms_dir) - 1);
    s_loc_count[s_console_count] = 0;
    add_location(s_console_count, roms);

    /* O HUB nao grava na rede: console que so existe la guarda as capas no pendrive */
    if (path_device(full_dir) == DEV_SMB)
        snprintf(c->cover_dir, sizeof(c->cover_dir), "mass:/EMULADORES/%s/COVER", id);
    else
        snprintf(c->cover_dir, sizeof(c->cover_dir), "%s/COVER", full_dir);

    /* Tenta resolver o motor ELF */
    if (strcasecmp(id, "POPS") == 0 || strcasecmp(id, "PS1") == 0) {
        PopsValidation pv;
        popstarter_validate(NULL, &pv);
        if (pv.popstarter_elf_ok) {
            strncpy(c->motor_elf, pv.popstarter_elf_path, sizeof(c->motor_elf) - 1);
            c->is_available = 1;
        } else {
            c->is_available = 0;
            log_warn("Emu: POPSTARTER.ELF nao encontrado para %s", id);
        }
    } else if (emu_motor_from_ini(id, c->motor_elf, sizeof(c->motor_elf))) {
        c->is_available = 1;
        log_info("Emu: motor de %s escolhido a mao: %s", id, c->motor_elf);
    } else if (resolve_motor_elf(c->motor_spec, c->motor_elf, sizeof(c->motor_elf)) == 0) {
        c->is_available = 1;
    } else {
        c->is_available = 0;
        log_warn("Emu: motor nao encontrado para console %s (%s)", id, motor);
    }

    s_console_count++;
}

static void parse_sistema_ini(const char *ini_path, char *out_name, size_t n_len, char *out_exts, size_t e_len, char *out_motor, size_t m_len, char *out_url, size_t u_len)
{
    FILE *f = fopen(ini_path, "r");
    if (!f) return;

    char line[320];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;

        *eq = '\0';
        char *k = line;
        char *v = eq + 1;

        while (*k == ' ' || *k == '\t') k++;
        size_t kl = strlen(k);
        while (kl > 0 && (k[kl - 1] == ' ' || k[kl - 1] == '\t')) k[--kl] = '\0';

        while (*v == ' ' || *v == '\t') v++;
        size_t vl = strlen(v);
        while (vl > 0 && (v[vl - 1] == '\r' || v[vl - 1] == '\n' || v[vl - 1] == ' ' || v[vl - 1] == '\t')) v[--vl] = '\0';

        if (strcasecmp(k, "nome") == 0 || strcasecmp(k, "name") == 0) {
            strncpy(out_name, v, n_len - 1);
            out_name[n_len - 1] = '\0';
        } else if (strcasecmp(k, "extensoes") == 0 || strcasecmp(k, "extensions") == 0) {
            strncpy(out_exts, v, e_len - 1);
            out_exts[e_len - 1] = '\0';
        } else if (strcasecmp(k, "motor") == 0 || strcasecmp(k, "core") == 0) {
            strncpy(out_motor, v, m_len - 1);
            out_motor[m_len - 1] = '\0';
        } else if (strcasecmp(k, "capas") == 0 || strcasecmp(k, "covers") == 0) {
            snprintf(out_url, u_len, "%s", v);
        }
    }
    fclose(f);
}

/* Chama fn para cada ROM de dir (com '/' no fim) e das subpastas de primeiro nivel. fn devolve 0 para parar. */
typedef int (*RomFn)(const EmuConsole *c, const char *dir, const char *file, void *ud);

static int walk_dir(const EmuConsole *c, const char *dir, int depth, RomFn fn, void *ud)
{
    char base[256], with_slash[260];
    snprintf(base, sizeof(base), "%s", dir);
    size_t len = strlen(base);
    if (len > 0 && base[len - 1] == '/' && (len < 2 || base[len - 2] != ':')) base[len - 1] = '\0';
    snprintf(with_slash, sizeof(with_slash), "%s%s", base, base[0] && base[strlen(base) - 1] == '/' ? "" : "/");

    int is_pops = strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0;
    int go = 1;
    DirList l;
    dl_read(base, &l);
    for (int i = 0; i < l.n && go; i++) {
        const char *name = l.v[i].name;
        const char *dot = strrchr(name, '.');
        if (is_rom_extension(name, c->exts)) {
            /* Ignora auxiliares do POPStarter; do PS1 so .cue e .vcd, para nao repetir o jogo com as trilhas (.bin) */
            if (strncmp(name, "XX.", 3) == 0 || strcasecmp(name, "POPSTARTER.ELF") == 0) continue;
            if (is_pops && (!dot || (strcasecmp(dot, ".cue") != 0 && strcasecmp(dot, ".vcd") != 0))) continue;
            go = fn(c, with_slash, name, ud);
        } else if (depth == 0 && !dot && l.v[i].is_dir) {
            char sub[420];
            snprintf(sub, sizeof(sub), "%s%s", with_slash, name);
            if (strlen(sub) < sizeof(base)) go = walk_dir(c, sub, depth + 1, fn, ud);
        }
    }
    free(l.v);
    return go;
}

/* Todas as pastas do console */
static void walk_console(int idx, RomFn fn, void *ud)
{
    for (int k = 0; k < s_loc_count[idx]; k++)
        if (!walk_dir(&s_consoles[idx], s_locs[idx][k], 0, fn, ud)) return;
}

static int count_fn(const EmuConsole *c, const char *dir, const char *file, void *ud)
{
    (void)c; (void)dir; (void)file;
    return ++*(int *)ud < MAX_EMU_ROMS;
}

/* Registra os consoles de <root>EMULADORES */
static void scan_root(const char *root)
{
    char emu_root[320];
    snprintf(emu_root, sizeof(emu_root), "%sEMULADORES", root);
    DirList l;
    dl_read(emu_root, &l);
    if (l.n) log_info("Emu: varrendo consoles em %s", emu_root);
    for (int i = 0; i < l.n; i++) {
        if (!l.v[i].is_dir) continue;
        const char *id = l.v[i].name;
        char sub_path[480];
        snprintf(sub_path, sizeof(sub_path), "%s/%s", emu_root, id);

        /* Valores padrao: tabela embutida ou, sem ela, o nome da pasta */
        char c_name[64] = "", c_exts[128] = "", c_motor[128] = "", c_url[256] = "";
        for (size_t b = 0; b < NUM_BUILTIN_CONSOLES; b++) {
            if (strcasecmp(id, s_builtin_consoles[b].id) == 0) {
                snprintf(c_name, sizeof(c_name), "%s", s_builtin_consoles[b].name);
                snprintf(c_exts, sizeof(c_exts), "%s", s_builtin_consoles[b].exts);
                snprintf(c_motor, sizeof(c_motor), "%s", s_builtin_consoles[b].motor_spec);
                break;
            }
        }
        if (!c_name[0]) {
            snprintf(c_name, sizeof(c_name), "%.63s", id);
            snprintf(c_exts, sizeof(c_exts), "%s", "sfc,smc,swc,bin,rom,zip");
        }

        if (path_device(root) != DEV_SMB) { /* sistema.ini opcional */
            char ini_file[512];
            int bus = sio2_path_uses_bus(sub_path);
            snprintf(ini_file, sizeof(ini_file), "%s/sistema.ini", sub_path);
            SIO2_CALL(bus, parse_sistema_ini(ini_file, c_name, sizeof(c_name), c_exts, sizeof(c_exts), c_motor,
                                             sizeof(c_motor), c_url, sizeof(c_url)));
        }

        int before = s_console_count;
        check_and_add_console(id, c_name, c_exts, c_motor, sub_path);
        if (s_console_count > before)
            snprintf(s_consoles[before].boxart_url, sizeof(s_consoles[before].boxart_url), "%s", c_url);
        watchdog_main_tick(); /* cartao ou rede lentos */
    }
    free(l.v);
}

void emu_manager_init(void)
{
    /* Se já varremos e temos consoles em cache, não refaz varredura síncrona a cada frame/transição */
    if (s_console_count > 0) {
        return;
    }

    s_dirty = 0;
    s_rom_count = 0;
    s_boot_roms = 0;
    s_loaded_console[0] = '\0';

    /* 1. EMULADORES/ de todas as unidades: MMCE, pendrive, MX4SIO, HD e rede */
    EmuRoot roots[EMU_MAX_ROOTS];
    int nroots = emu_roots(roots);
    for (int r = 0; r < nroots; r++) scan_root(roots[r]);
    if (smb_manager_is_connected()) scan_root("smb:/");
    if (s_console_count == 0) scan_root("./");

    /* Se não encontrou consoles em disco mas temos embutidos, registra os embutidos */
    if (s_console_count == 0) {
        for (size_t b = 0; b < NUM_BUILTIN_CONSOLES; b++) {
            check_and_add_console(s_builtin_consoles[b].id,
                                  s_builtin_consoles[b].name,
                                  s_builtin_consoles[b].exts,
                                  s_builtin_consoles[b].motor_spec,
                                  "mass0:/EMULADORES/SNES");
        }
    }

    /* Valida contagem de ROMs e disponibilidade de cada console UMA ÚNICA VEZ */
    for (int i = 0; i < s_console_count; i++) {
        EmuConsole *c = &s_consoles[i];
        if (strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0) {
            for (int r = 0; r < nroots; r++) { /* pastas de jogos do proprio Ember */
                static const char *const ember_dirs[] = { "SYS-LOAD/ember/games", "EMBER/games" };
                for (int e = 0; e < 2; e++) {
                    char dir[64];
                    snprintf(dir, sizeof(dir), "%s%s", roots[r], ember_dirs[e]);
                    if (dir_exists(dir)) add_location(i, dir);
                }
            }
        }
        c->game_count = 0;
        walk_console(i, count_fn, &c->game_count);
        s_boot_roms += c->game_count;
        c->is_available = (c->motor_elf[0] != '\0' && c->game_count > 0);
        log_info("Emu: console [%s] '%s' -> %d ROM(s) em %d pasta(s), motor: %s (%s)",
                 c->id, c->name, c->game_count, s_loc_count[i],
                 c->motor_elf[0] ? c->motor_elf : "NENHUM",
                 c->is_available ? "Pronto" : "Indisponivel");
        watchdog_main_tick();
    }

    log_info("Emu: total de %d consoles registrados", s_console_count);
}

void emu_manager_rescan(void)
{
    s_console_count = 0;
    s_rom_count = 0;
    s_loaded_console[0] = '\0';
    emu_manager_init();
}

void emu_manager_storage_changed(void)
{
    s_dirty = 1;
}

int emu_manager_refresh(void)
{
    if (!s_dirty) return 0;
    log_info("Emu: uma unidade ficou pronta depois da varredura; lendo de novo");
    emu_manager_rescan();
    return 1;
}

int emu_get_console_count(void)
{
    return s_console_count;
}

const EmuConsole *emu_get_console(int index)
{
    if (index >= 0 && index < s_console_count)
        return &s_consoles[index];
    return NULL;
}

const EmuConsole *emu_find_console(const char *id)
{
    if (!id) return NULL;
    for (int i = 0; i < s_console_count; i++) {
        if (strcasecmp(s_consoles[i].id, id) == 0)
            return &s_consoles[i];
    }
    return NULL;
}

const char *emu_get_console_name(const char *id)
{
    const EmuConsole *c = emu_find_console(id);
    return c ? c->name : "Super Nintendo";
}

void emu_scan_console(const char *console_id)
{
    if (!console_id) return;
    s_loaded_console[0] = '\0';
    emu_load_console_roms(console_id);
}

/* ─── Varredura e Carregamento de ROMs do Console ─────────────────────────── */

static int compare_rom_items(const void *a, const void *b)
{
    const GameItem *ga = (const GameItem *)a;
    const GameItem *gb = (const GameItem *)b;
    return strcasecmp(ga->title, gb->title);
}

static int list_fn(const EmuConsole *c, const char *dir, const char *file, void *ud)
{
    (void)ud;
    int is_pops = strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0;
    GameItem *g = &s_rom_list[s_rom_count];
    memset(g, 0, sizeof(GameItem));
    snprintf(g->filename, sizeof(g->filename), "%s", file);
    snprintf(g->path, sizeof(g->path), "%s%s", dir, file);
    emu_clean_title(file, g->title, sizeof(g->title));
    emu_get_cover_id(c->id, file, g->game_id, sizeof(g->game_id));
    g->platform = is_pops ? PLATFORM_PS1 : PLATFORM_APPS;
    g->format   = is_pops ? FORMAT_VCD : FORMAT_ELF;
    g->runner   = is_pops ? RUNNER_POPSTARTER : RUNNER_ELF;
    g->device   = path_device(g->path);
    g->size_mb  = 1;
    return ++s_rom_count < MAX_EMU_ROMS;
}

typedef struct { EmuRomCallback cb; EmuRomDirCallback dcb; void *ud; } EachCtx;

static int each_fn(const EmuConsole *c, const char *dir, const char *file, void *ud)
{
    EachCtx *x = (EachCtx *)ud;
    char title[160], game_id[48];
    emu_clean_title(file, title, sizeof(title));
    emu_get_cover_id(c->id, file, game_id, sizeof(game_id));
    if (x->dcb) x->dcb(c, dir, file, game_id, title, x->ud);
    else x->cb(c, file, game_id, title, x->ud);
    return 1;
}

static void each_console(const char *console_id, EachCtx *x)
{
    if (s_console_count == 0) emu_manager_init();
    for (int i = 0; i < s_console_count; i++)
        if (!console_id || !console_id[0] || strcasecmp(s_consoles[i].id, console_id) == 0) walk_console(i, each_fn, x);
}

void emu_for_each_rom_console(const char *console_id, EmuRomCallback cb, void *userdata)
{
    EachCtx x = { cb, NULL, userdata };
    if (cb) each_console(console_id, &x);
}

/* O callback recebe a pasta da ROM (com '/' no fim): pasta + nome = o caminho que a tela do emulador usa.
 * A trava do SIO2 e pega aqui dentro: nao chamar com ela presa. */
void emu_for_each_rom_console_dir(const char *console_id, EmuRomDirCallback cb, void *userdata)
{
    EachCtx x = { NULL, cb, userdata };
    if (cb) each_console(console_id, &x);
}

void emu_for_each_rom(EmuRomCallback cb, void *userdata)
{
    emu_for_each_rom_console(NULL, cb, userdata);
}

/* Retorna a quantidade de ROMs instantaneamente da memória (sem I/O de disco) */
int emu_get_game_count(const char *console_id)
{
    if (!console_id) return 0;
    const EmuConsole *c = emu_find_console(console_id);
    return c ? c->game_count : 0;
}

/* Carrega as ROMs do console selecionado para a lista compartilhada de exibição */
void emu_load_console_roms(const char *console_id)
{
    if (!console_id) return;
    if (s_loaded_console[0] && strcasecmp(s_loaded_console, console_id) == 0) {
        return; /* Já carregado em s_rom_list */
    }

    const EmuConsole *c = emu_find_console(console_id);
    if (!c || !c->dir_path[0]) {
        s_rom_count = 0;
        s_loaded_console[0] = '\0';
        return;
    }

    s_rom_count = 0;
    strncpy(s_loaded_console, console_id, sizeof(s_loaded_console) - 1);
    s_loaded_console[sizeof(s_loaded_console) - 1] = '\0';

    walk_console((int)(c - s_consoles), list_fn, NULL);

    /* Ordena alfabeticamente por título */
    if (s_rom_count > 1) {
        qsort(s_rom_list, s_rom_count, sizeof(GameItem), compare_rom_items);
    }

    /* Atualiza a contagem no console */
    EmuConsole *mutable_c = (EmuConsole *)c;
    mutable_c->game_count = s_rom_count;

    log_info("Emu: %d ROMs carregadas na lista para o console %s", s_rom_count, console_id);
}

const GameItem *emu_get_game_at(const char *console_id, int index)
{
    if (!console_id || index < 0) return NULL;

    if (!s_loaded_console[0] || strcasecmp(s_loaded_console, console_id) != 0) {
        emu_load_console_roms(console_id);
    }

    if (index < s_rom_count) {
        return &s_rom_list[index];
    }
    return NULL;
}

/* ─── Checagem de Stub de Memory Card ─────────────────────────────────────── */

int emu_check_boot_stub(void)
{
    FILE *f = fopen("mc0:/BOOT/BOOT.ELF", "rb");
    if (!f) f = fopen("mc0:/BOOT/boot.elf", "rb");
    if (!f) f = fopen("mc1:/BOOT/BOOT.ELF", "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    return 0;
}

/* ─── Lançamento de ROM ───────────────────────────────────────────────────── */

/* Nucleo do RetroArch (*_libretro_ps2.elf): recebe o caminho do jogo puro em argv[1] e abre direto nele. Ele reinicia o
 * IOP e carrega so memory card, USB, MX4SIO, CD e HD (frontend/drivers/platform_ps2.c, init_drivers): MMCE e rede nao
 * existem para ele. No Mega Drive, qualquer executavel que nao seja o PGEN e tratado como nucleo. */
static int is_libretro(const EmuConsole *c)
{
    const char *base = strrchr(c->motor_elf, '/');
    base = base ? base + 1 : c->motor_elf;
    if (contains_str_ci(base, "libretro") || contains_str_ci(base, "retroarch")) return 1;
    if (strcasecmp(c->id, "WONDERSWAN") == 0) return 1;
    return contains_str_ci(c->motor_spec, "SYS-LOAD/pgen") && !contains_str_ci(base, "pgen");
}

static int motor_can_read(int libretro, GameDevice dev)
{
    switch (dev) {
    case DEV_SMB:  return 0;
    case DEV_HDD:  return libretro;
    case DEV_MMCE: return !libretro;
    default:       return 1;
    }
}

/* Caminho no formato que o programa aberto entende: mass: vira mass0:. No HD, argv[0] leva a particao, para o nucleo
 * montar (hdd0:__common:pfs:/...), e o jogo usa o ponto montado (pfs:/...) */
static void motor_path(const char *path, int is_argv0, char *out, size_t n)
{
    if (strncasecmp(path, "mass:", 5) == 0) {
        snprintf(out, n, "mass0:%s%s", path[5] == '/' ? "" : "/", path + 5);
    } else if (strncmp(path, "pfs", 3) == 0 && path[3] >= '0' && path[3] <= '3' && path[4] == ':') {
        char mp[6];
        snprintf(mp, sizeof(mp), "%.5s", path);
        if (is_argv0) snprintf(out, n, "%s:pfs:%s", hdd_manager_mounted_at(mp), path + 5);
        else snprintf(out, n, "pfs:%s", path + 5);
    } else {
        snprintf(out, n, "%s", path);
    }
}

static const char *s_copy_title;
static void copy_progress(size_t done, size_t total)
{
    static int last = -1;
    int pct = total ? (int)((u64)done * 100 / total) : 0;
    if (pct / 10 == last && done) return;
    last = pct / 10;
    char msg[48];
    snprintf(msg, sizeof(msg), "COPIANDO O JOGO... %d%%", pct);
    launch_show(s_copy_title, msg);
}

static int copy_local(const char *from, const char *to)
{
    int bf = sio2_path_uses_bus(from), bt = sio2_path_uses_bus(to), ok = 0;
    FILE *in, *out = NULL;
    char *buf = (char *)malloc(64 * 1024);
    struct stat st;
    size_t total = 0, done = 0;
    if (!buf) return -1;
    SIO2_CALL(bf, if (stat(from, &st) == 0) total = (size_t)st.st_size; in = fopen(from, "rb"));
    if (in) SIO2_CALL(bt, out = fopen(to, "wb"));
    if (out) {
        for (;;) {
            size_t n, w;
            int err;
            SIO2_CALL(bf, n = fread(buf, 1, 64 * 1024, in); err = ferror(in));
            if (err) break;
            if (n == 0) { ok = done > 0 && (total == 0 || done == total); break; }
            SIO2_CALL(bt, w = fwrite(buf, 1, n, out));
            if (w != n) break;
            done += n;
            copy_progress(done, total);
            watchdog_main_tick();
        }
        int r;
        SIO2_CALL(bt, r = fclose(out)); /* disco cheio tambem aparece aqui */
        if (r != 0) ok = 0;
    }
    if (in) SIO2_CALL(bf, fclose(in));
    free(buf);
    if (out && !ok) SIO2_CALL(bt, remove(to));
    return ok ? 0 : -1;
}

#define EMU_TMP_DIR "SYS-LOAD/hub_tmp"

/* Copia o jogo para uma unidade que o emulador le. A pasta hub_tmp e so do HUB e guarda um jogo por vez. */
static int stage_rom(const GameItem *g, int libretro, char *out, size_t n)
{
    EmuRoot roots[EMU_MAX_ROOTS];
    int nroots = emu_roots(roots);
    s_copy_title = g->title;
    for (int r = 0; r < nroots; r++) {
        GameDevice dev = path_device(roots[r]);
        if (dev == DEV_MMCE || dev == DEV_HOST || !motor_can_read(libretro, dev) || !dir_exists(roots[r])) continue;
        char dir[64];
        int bus = sio2_path_uses_bus(roots[r]);
        snprintf(dir, sizeof(dir), "%sSYS-LOAD", roots[r]);
        SIO2_CALL(bus, mkdir(dir, 0777));
        snprintf(dir, sizeof(dir), "%s" EMU_TMP_DIR, roots[r]);
        SIO2_CALL(bus, mkdir(dir, 0777));
        DirList l;
        dl_read(dir, &l);
        for (int i = 0; i < l.n; i++) {
            char old[256];
            if (l.v[i].is_dir) continue;
            snprintf(old, sizeof(old), "%s/%s", dir, l.v[i].name);
            SIO2_CALL(bus, remove(old));
        }
        free(l.v);
        snprintf(out, n, "%s/%s", dir, g->filename);
        copy_progress(0, 0);
        int ret = g->device == DEV_SMB ? smb_manager_download_file(g->path, out, copy_progress) : copy_local(g->path, out);
        log_info("Emu: copia de %s para %s: %d", g->path, out, ret);
        if (ret == 0) return 0;
    }
    return -1;
}

/* argv[0] do programa: dele saem a pasta de configuracao e a unidade que o nucleo espera ficar pronta. Se o executavel
 * esta onde o proprio emulador nao le (MMCE), ou o jogo esta no HD e ele nao, vale a unidade do jogo. */
static void motor_home(const char *elf, const char *rom, int libretro, char *out, size_t n)
{
    GameDevice de = path_device(elf), dr = path_device(rom);
    char home[320];
    snprintf(home, sizeof(home), "%s", elf);
    if (!motor_can_read(libretro, de) || (dr == DEV_HDD && strncmp(elf, rom, 5) != 0)) {
        const char *base = strrchr(elf, '/');
        const char *colon = strchr(rom, ':');
        base = base ? base + 1 : elf;
        const char *par = base > elf ? base - 1 : elf; /* pasta do executavel, so o ultimo nome */
        while (par > elf && par[-1] != '/' && par[-1] != ':') par--;
        int plen = base > elf ? (int)(base - 1 - par) : 0;
        if (colon) {
            char dir[256];
            int rl = (int)(colon - rom) + 1, bus = sio2_path_uses_bus(rom);
            snprintf(dir, sizeof(dir), "%.*s/SYS-LOAD", rl, rom);
            SIO2_CALL(bus, mkdir(dir, 0777));
            snprintf(dir, sizeof(dir), "%.*s/SYS-LOAD/%.*s", rl, rom, plen, par);
            SIO2_CALL(bus, mkdir(dir, 0777));
            snprintf(home, sizeof(home), "%s/%s", dir, base);
        }
    }
    motor_path(home, 1, out, n);
}

static int file_opens(const char *path)
{
    int bus = sio2_path_uses_bus(path);
    FILE *f;
    SIO2_CALL(bus, f = fopen(path, "rb"); if (f) fclose(f));
    return f != NULL;
}

int emu_launch_game(const char *console_id, const GameItem *game)
{
    if (!console_id || !game) return -1;

    /* Lançamento dedicado de jogos PS1 (POPStarter ou Ember) */
    if (strcasecmp(console_id, "POPS") == 0 || strcasecmp(console_id, "PS1") == 0 ||
        game->platform == PLATFORM_PS1 || game->runner == RUNNER_POPSTARTER || game->runner == RUNNER_EMBER) {
        if (game->device == DEV_SMB || game->device == DEV_HDD) {
            popstarter_show_error_modal("JOGO DE PS1 NESTA UNIDADE", "Por enquanto o PS1 abre so do pendrive ou de cartao.");
            return -1;
        }
        GameConfig cfg;
        game_config_load(game->game_id[0] ? game->game_id : game->filename, &cfg);
        const char *dot = strrchr(game->filename, '.');
        int is_cue = (dot && (strcasecmp(dot, ".cue") == 0 || strcasecmp(dot, ".bin") == 0));
        if (cfg.runner == 1 || is_cue) {
            log_info("Emu: Lancando jogo de PS1 via Ember: %s", game->title);
            return ember_launch(game);
        } else {
            log_info("Emu: Lancando jogo de PS1 via POPStarter: %s", game->title);
            return popstarter_launch(game);
        }
    }

    const EmuConsole *c = emu_find_console(console_id);
    if (!c || !c->motor_elf[0]) {
        log_error("Emu: impossivel iniciar, motor ELF nao resolvido para %s", console_id);
        return -1;
    }

    /* 1. Confere se o executavel e a ROM existem */
    if (!file_opens(c->motor_elf)) {
        log_error("Emu: arquivo ELF do motor nao encontrado: %s", c->motor_elf);
        return -1;
    }
    if (game->device != DEV_SMB && !file_opens(game->path)) {
        log_error("Emu: arquivo de ROM nao encontrado: %s", game->path);
        return -2;
    }
    int libretro = is_libretro(c);

    /* 3. Feedback visual imediato de boot antes de gravações em disco */
    char launch_str[128];
    snprintf(launch_str, sizeof(launch_str), "INICIANDO %s...", c->name);
    launch_show(game->title, launch_str);

    launch_stop_tasks(console_id);

    /* 4. Grava último console e último jogo em launcher.ini */
    LauncherConfig *cfg = ini_get();
    if (cfg) {
        strncpy(cfg->last_emu_console, console_id, sizeof(cfg->last_emu_console) - 1);
        strncpy(cfg->last_emu_game, game->filename, sizeof(cfg->last_emu_game) - 1);
        ini_save(cfg);
        log_info("Emu: salvo no ini console='%s', jogo='%s'", cfg->last_emu_console, cfg->last_emu_game);
    }

    /* 5. O jogo precisa estar numa unidade que o emulador le depois de aberto */
    char rom_src[512];
    snprintf(rom_src, sizeof(rom_src), "%s", game->path);
    if (!motor_can_read(libretro, game->device) && stage_rom(game, libretro, rom_src, sizeof(rom_src)) != 0) {
        popstarter_show_error_modal("O JOGO NAO PODE SER ABERTO DAQUI",
                                    "Este emulador nao le esta unidade. Ligue um pendrive com espaco livre.");
        launch_resume_tasks();
        return -3;
    }

    char rom_path[512], motor_arg0[400];
    motor_path(rom_src, 0, rom_path, sizeof(rom_path));
    motor_home(c->motor_elf, rom_src, libretro, motor_arg0, sizeof(motor_arg0));

    /* autoload.txt (SNESticle e PGEN), na pasta do ELF e na raiz do pendrive. O nucleo do RetroArch usa so argv[1]. */
    if (!libretro) {
        char autoload[3][320];
        snprintf(autoload[0], sizeof(autoload[0]), "%s", c->motor_elf);
        char *slash = strrchr(autoload[0], '/');
        snprintf(slash ? slash + 1 : autoload[0], 16, "autoload.txt");
        strcpy(autoload[1], "mass0:/autoload.txt");
        for (int i = 0; i < 2; i++) {
            int bus = sio2_path_uses_bus(autoload[i]);
            FILE *fa;
            SIO2_CALL(bus, fa = fopen(autoload[i], "wb"); if (fa) { fprintf(fa, "%s\n", rom_path); fclose(fa); });
        }
    }

    /* 6. Encerra subsistemas antes do boot */
    smb_manager_shutdown();
    net_manager_shutdown();
    launch_wait_hdd("PS2 HUB");
    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    if (hdd_manager_get_state() == HDD_STATE_READY) { /* o emulador reinicia o IOP: o que falta gravar no HD vai agora */
        if (hdd_manager_mounted_at("pfs0:")[0]) fileXioSync("pfs0:", 0);
        if (hdd_manager_mounted_at("pfs1:")[0]) fileXioSync("pfs1:", 0);
    }

    /* 7. Monta argv e executa: caminho puro para o nucleo do RetroArch, "rom=" para os outros */
    char arg_rom[520], load_elf[256];
    snprintf(arg_rom, sizeof(arg_rom), "%s%s", libretro ? "" : "rom=", rom_path);
    if (strncasecmp(c->motor_elf, "mass:", 5) == 0) motor_path(c->motor_elf, 0, load_elf, sizeof(load_elf));
    else snprintf(load_elf, sizeof(load_elf), "%s", c->motor_elf);

    /* 
     * Convenção do 2nd-stage loader (loader.c):
     * loader.c carrega argv[0] com SifLoadElf e repassa ExecPS2(..., argc - 1, argv + 1).
     * Logo:
     * argv[0] = caminho do ELF para o loader
     * argv[1] = argv[0] do programa filho (caminho do ELF)
     * argv[2] = argv[1] do programa filho ("rom=mass0:/...")
     * argc = 3
     * Dessa forma o SNESticle recebe argc=2: argv[0]=ELF, argv[1]=rom=...
     */
    char *argv[4];
    argv[0] = load_elf;
    argv[1] = motor_arg0;
    argv[2] = arg_rom;
    argv[3] = NULL;
    int argc = 3;

    log_info("Emu: Executando %s com argv[0]=%s argv[1]=%s", argv[0], argv[1], argv[2]);
    run_loader(argc, argv);

    /* Fallback com LoadExecPS2 caso run_loader retorne */
    log_warn("Emu: run_loader retornou. Tentando fallback LoadExecPS2...");
    LoadExecPS2(load_elf, 2, argv + 1);
    return 0;
}
