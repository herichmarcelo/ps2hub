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

static EmuConsole s_consoles[MAX_EMU_CONSOLES];
static int        s_console_count = 0;

static GameItem   s_rom_list[MAX_EMU_ROMS];
static int        s_rom_count = 0;
/* ROMs contadas por emu_manager_init, para a tela de entrada do boot (ui/intro.c), que le de outra thread */
static volatile int s_boot_roms = 0;
int emu_boot_rom_total(void) { return s_boot_roms; }
static char       s_loaded_console[32] = {0};

/* Raízes de busca para dispositivos de armazenamento */
static const char *s_search_roots[] = {
    "mmce0:/",
    "mass:/",
    "mass0:/",
#ifdef DEBUG_BUILD
    "debug/",
#endif
    "./",
    NULL
};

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
    DIR *d = opendir(dir_path);
    if (!d) return -1;

    struct dirent *de;
    int found = -1;

    while ((de = readdir(d)) != NULL) {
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

    closedir(d);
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
    for (int r = 0; s_search_roots[r] != NULL; r++) {
        char test_dir[320];
        const char *root = s_search_roots[r];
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

static void check_and_add_console(const char *id, const char *name, const char *exts, const char *motor, const char *full_dir)
{
    for (int i = 0; i < s_console_count; i++) {
        if (strcasecmp(s_consoles[i].id, id) == 0)
            return; /* Já registrado */
    }

    if (s_console_count >= MAX_EMU_CONSOLES) return;

    EmuConsole *c = &s_consoles[s_console_count];
    memset(c, 0, sizeof(EmuConsole));

    strncpy(c->id, id, sizeof(c->id) - 1);
    strncpy(c->name, name, sizeof(c->name) - 1);
    strncpy(c->exts, exts, sizeof(c->exts) - 1);
    strncpy(c->motor_spec, motor, sizeof(c->motor_spec) - 1);
    strncpy(c->dir_path, full_dir, sizeof(c->dir_path) - 1);

    /* Define subpastas padronizadas ROMS/ e COVER/ */
    char test_roms[320];
    snprintf(test_roms, sizeof(test_roms), "%s/ROMS", full_dir);
    DIR *d_roms = opendir(test_roms);
    if (d_roms) {
        closedir(d_roms);
        strncpy(c->roms_dir, test_roms, sizeof(c->roms_dir) - 1);
    } else {
        snprintf(test_roms, sizeof(test_roms), "%s/roms", full_dir);
        d_roms = opendir(test_roms);
        if (d_roms) {
            closedir(d_roms);
            strncpy(c->roms_dir, test_roms, sizeof(c->roms_dir) - 1);
        } else {
            snprintf(test_roms, sizeof(test_roms), "%s/ROM", full_dir);
            d_roms = opendir(test_roms);
            if (d_roms) {
                closedir(d_roms);
                strncpy(c->roms_dir, test_roms, sizeof(c->roms_dir) - 1);
            } else {
                strncpy(c->roms_dir, full_dir, sizeof(c->roms_dir) - 1);
            }
        }
    }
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

static int count_roms_quick(const char *dir_path, const char *exts, int depth);

void emu_manager_init(void)
{
    /* Se já varremos e temos consoles em cache, não refaz varredura síncrona a cada frame/transição */
    if (s_console_count > 0) {
        return;
    }

    s_console_count = 0;
    s_rom_count = 0;
    s_boot_roms = 0;
    s_loaded_console[0] = '\0';

    /* 1. Procura pela pasta EMULADORES/ nos dispositivos */
    for (int r = 0; s_search_roots[r] != NULL; r++) {
        char emu_root[320];
        const char *root = s_search_roots[r];
        size_t rlen = strlen(root);

        if (rlen > 0 && root[rlen - 1] == '/') {
            snprintf(emu_root, sizeof(emu_root), "%sEMULADORES", root);
        } else {
            snprintf(emu_root, sizeof(emu_root), "%s/EMULADORES", root);
        }

        DIR *d = opendir(emu_root);
        if (!d) continue;

        log_info("Emu: varrendo consoles em %s", emu_root);
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;

            char sub_path[384];
            snprintf(sub_path, sizeof(sub_path), "%s/%s", emu_root, de->d_name);

            /* Verifica se de->d_name é um diretório */
            DIR *sub_d = opendir(sub_path);
            if (!sub_d) continue;
            closedir(sub_d);

            /* Valores padrão caso não haja sistema.ini */
            char c_name[64] = "";
            char c_exts[128] = "";
            char c_motor[128] = "";
            char c_url[256] = "";

            /* Checa tabela embutida primeiro */
            for (size_t b = 0; b < NUM_BUILTIN_CONSOLES; b++) {
                if (strcasecmp(de->d_name, s_builtin_consoles[b].id) == 0) {
                    strncpy(c_name, s_builtin_consoles[b].name, sizeof(c_name) - 1);
                    strncpy(c_exts, s_builtin_consoles[b].exts, sizeof(c_exts) - 1);
                    strncpy(c_motor, s_builtin_consoles[b].motor_spec, sizeof(c_motor) - 1);
                    break;
                }
            }

            /* Se não está na tabela embutida, usa nome da pasta como base */
            if (!c_name[0]) {
                strncpy(c_name, de->d_name, sizeof(c_name) - 1);
                strncpy(c_exts, "sfc,smc,swc,bin,rom,zip", sizeof(c_exts) - 1);
            }

            /* Verifica override opcional via sistema.ini */
            char ini_file[384];
            snprintf(ini_file, sizeof(ini_file), "%s/sistema.ini", sub_path);
            parse_sistema_ini(ini_file, c_name, sizeof(c_name), c_exts, sizeof(c_exts), c_motor, sizeof(c_motor), c_url, sizeof(c_url));

            int before = s_console_count;
            check_and_add_console(de->d_name, c_name, c_exts, c_motor, sub_path);
            if (s_console_count > before)
                snprintf(s_consoles[before].boxart_url, sizeof(s_consoles[before].boxart_url), "%s", c_url);
        }
        closedir(d);
        /* Se encontrou consoles na raiz do dispositivo USB primário, não precisa repetir nos outros aliases */
        if (s_console_count > 0 && r == 0) {
            break;
        }
    }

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
        const char *scan_dir = (c->roms_dir[0] != '\0') ? c->roms_dir : c->dir_path;
        if (scan_dir[0] != '\0') {
            c->game_count = count_roms_quick(scan_dir, c->exts, 0);
            s_boot_roms += c->game_count;
            if (strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0) {
                static const char *ember_paths[] = {
                    "mass:/SYS-LOAD/ember/games", "mass0:/SYS-LOAD/ember/games",
                    "mass:/EMBER/games", "mass0:/EMBER/games", NULL
                };
                for (int p = 0; ember_paths[p]; p++) {
                    int n_ember = count_roms_quick(ember_paths[p], c->exts, 0);
                    c->game_count += n_ember;
                    s_boot_roms += n_ember;
                }
            }
        } else {
            c->game_count = 0;
        }
        c->is_available = (c->motor_elf[0] != '\0' && c->game_count > 0);
        log_info("Emu: console [%s] '%s' -> %d ROM(s), motor: %s (%s)",
                 c->id, c->name, c->game_count,
                 c->motor_elf[0] ? c->motor_elf : "NENHUM",
                 c->is_available ? "Pronto" : "Indisponivel");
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

/* Contagem rápida de ROMs sem alocações pesadas */
static int count_roms_quick(const char *dir_path, const char *exts, int depth)
{
    if (depth > 1 || !dir_path || !dir_path[0]) return 0;

    DIR *d = opendir(dir_path);
    if (!d) return 0;

    int count = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && count < MAX_EMU_ROMS) {
        if (de->d_name[0] == '.') continue;

        if (is_rom_extension(de->d_name, exts)) {
            if (strncmp(de->d_name, "XX.", 3) == 0 || strcasecmp(de->d_name, "POPSTARTER.ELF") == 0)
                continue;
            count++;
            continue;
        }

        if (depth == 0) {
            const char *dot = strrchr(de->d_name, '.');
            if (!dot) {
                char sub[384];
                size_t dlen = strlen(dir_path);
                if (dlen > 0 && dir_path[dlen - 1] == '/')
                    snprintf(sub, sizeof(sub), "%s%s", dir_path, de->d_name);
                else
                    snprintf(sub, sizeof(sub), "%s/%s", dir_path, de->d_name);

                struct stat st;
                if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode)) {
                    count += count_roms_quick(sub, exts, depth + 1);
                }
            }
        }
    }
    closedir(d);
    return count;
}

static void scan_roms_recursive(const char *dir_path, const EmuConsole *c, int depth)
{
    if (depth > 1 || s_rom_count >= MAX_EMU_ROMS || !dir_path || !dir_path[0]) return;

    DIR *d = opendir(dir_path);
    if (!d) return;

    struct dirent *de;
    while ((de = readdir(d)) != NULL && s_rom_count < MAX_EMU_ROMS) {
        if (de->d_name[0] == '.') continue;

        char full_entry[384];
        size_t dlen = strlen(dir_path);
        if (dlen > 0 && dir_path[dlen - 1] == '/') {
            snprintf(full_entry, sizeof(full_entry), "%s%s", dir_path, de->d_name);
        } else {
            snprintf(full_entry, sizeof(full_entry), "%s/%s", dir_path, de->d_name);
        }

        /* 1. Arquivo de ROM */
        if (is_rom_extension(de->d_name, c->exts)) {
            /* Ignora auxiliares do POPStarter */
            if (strncmp(de->d_name, "XX.", 3) == 0 || strcasecmp(de->d_name, "POPSTARTER.ELF") == 0)
                continue;

            int is_pops = (strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0);
            if (is_pops) {
                /* Para PS1/POPS: exibe apenas .cue e .vcd para nunca duplicar jogos com arquivos de trilha (.bin, etc.) */
                const char *dot = strrchr(de->d_name, '.');
                if (!dot || (strcasecmp(dot, ".cue") != 0 && strcasecmp(dot, ".vcd") != 0)) {
                    continue;
                }
            }

            GameItem *g = &s_rom_list[s_rom_count];
            memset(g, 0, sizeof(GameItem));

            strncpy(g->filename, de->d_name, sizeof(g->filename) - 1);
            strncpy(g->path, full_entry, sizeof(g->path) - 1);
            emu_clean_title(de->d_name, g->title, sizeof(g->title));
            emu_get_cover_id(c->id, de->d_name, g->game_id, sizeof(g->game_id));

            g->platform = is_pops ? PLATFORM_PS1 : PLATFORM_APPS;
            g->format   = is_pops ? FORMAT_VCD : FORMAT_ELF;
            g->runner   = is_pops ? RUNNER_POPSTARTER : RUNNER_ELF;
            g->device   = DEV_USB;
            g->size_mb  = 1;

            s_rom_count++;
            continue;
        }

        /* 2. Subdiretório de 1º nível (nomes de pasta sem extensão) */
        if (depth == 0) {
            const char *dot = strrchr(de->d_name, '.');
            if (!dot) {
                struct stat st;
                if (stat(full_entry, &st) == 0 && S_ISDIR(st.st_mode)) {
                    scan_roms_recursive(full_entry, c, depth + 1);
                }
            }
        }
    }

    closedir(d);
}

static void scan_roms_cb_helper(const char *dir_path, const EmuConsole *c, int depth, EmuRomCallback cb,
                                EmuRomDirCallback dcb, void *userdata)
{
    if (!dir_path || !c || (!cb && !dcb) || depth > 1) return;

    DIR *d = opendir(dir_path);
    if (!d) return;

    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;

        char full_entry[384];
        snprintf(full_entry, sizeof(full_entry), "%s%s", dir_path, de->d_name);

        /* 1. Arquivo direto com extensao correspondente */
        if (is_rom_extension(de->d_name, c->exts)) {
            /* Ignora auxiliares do POPStarter */
            if (strncmp(de->d_name, "XX.", 3) == 0 || strcasecmp(de->d_name, "POPSTARTER.ELF") == 0)
                continue;

            int is_pops = (strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0);
            if (is_pops) {
                /* Para PS1/POPS: exibe apenas .cue e .vcd para nunca duplicar jogos com arquivos de trilha (.bin, etc.) */
                const char *dot = strrchr(de->d_name, '.');
                if (!dot || (strcasecmp(dot, ".cue") != 0 && strcasecmp(dot, ".vcd") != 0)) {
                    continue;
                }
            }

            char title[160];
            char game_id[48];
            emu_clean_title(de->d_name, title, sizeof(title));
            emu_get_cover_id(c->id, de->d_name, game_id, sizeof(game_id));
            if (dcb) dcb(c, dir_path, de->d_name, game_id, title, userdata);
            else cb(c, de->d_name, game_id, title, userdata);
            continue;
        }

        /* 2. Subdiretorio de 1º nivel */
        if (depth == 0) {
            const char *dot = strrchr(de->d_name, '.');
            if (!dot) {
                struct stat st;
                if (stat(full_entry, &st) == 0 && S_ISDIR(st.st_mode)) {
                    char sub_with_slash[384];
                    snprintf(sub_with_slash, sizeof(sub_with_slash), "%s/", full_entry);
                    scan_roms_cb_helper(sub_with_slash, c, depth + 1, cb, dcb, userdata);
                }
            }
        }
    }
    closedir(d);
}

void emu_for_each_rom_console(const char *console_id, EmuRomCallback cb, void *userdata)
{
    if (!cb) return;
    if (s_console_count == 0) {
        emu_manager_init();
    }
    for (int i = 0; i < s_console_count; i++) {
        const EmuConsole *c = &s_consoles[i];
        if (console_id && console_id[0] != '\0' && strcasecmp(c->id, console_id) != 0) {
            continue;
        }
        const char *folder = (c->roms_dir[0] != '\0') ? c->roms_dir : c->dir_path;
        if (!folder || !folder[0]) continue;

        char norm[384];
        size_t len = strlen(folder);
        if (len > 0 && folder[len - 1] != '/') {
            snprintf(norm, sizeof(norm), "%s/", folder);
        } else {
            snprintf(norm, sizeof(norm), "%s", folder);
        }
        scan_roms_cb_helper(norm, c, 0, cb, NULL, userdata);
    }
}

/* Como emu_for_each_rom_console, mas o callback recebe a pasta da ROM (com '/' no fim): pasta + nome = o caminho
 * que a tela do emulador usa (scan_roms_recursive). PS1/POPS tambem varre as pastas do Ember, como
 * emu_load_console_roms. */
void emu_for_each_rom_console_dir(const char *console_id, EmuRomDirCallback cb, void *userdata)
{
    if (!cb) return;
    if (s_console_count == 0) {
        emu_manager_init();
    }
    for (int i = 0; i < s_console_count; i++) {
        const EmuConsole *c = &s_consoles[i];
        if (console_id && console_id[0] != '\0' && strcasecmp(c->id, console_id) != 0) continue;
        const char *folder = (c->roms_dir[0] != '\0') ? c->roms_dir : c->dir_path;
        if (!folder || !folder[0]) continue;
        char norm[384];
        size_t len = strlen(folder);
        snprintf(norm, sizeof(norm), "%s%s", folder, (len > 0 && folder[len - 1] != '/') ? "/" : "");
        scan_roms_cb_helper(norm, c, 0, NULL, cb, userdata);
        if (strcasecmp(c->id, "POPS") == 0 || strcasecmp(c->id, "PS1") == 0) {
            static const char *ember_paths[] = {
                "mass:/SYS-LOAD/ember/games/", "mass0:/SYS-LOAD/ember/games/",
                "mass:/EMBER/games/", "mass0:/EMBER/games/", NULL
            };
            for (int p = 0; ember_paths[p]; p++)
                scan_roms_cb_helper(ember_paths[p], c, 0, NULL, cb, userdata);
        }
    }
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

    const char *scan_folder = (c->roms_dir[0] != '\0') ? c->roms_dir : c->dir_path;
    scan_roms_recursive(scan_folder, c, 0);

    if (strcasecmp(console_id, "POPS") == 0 || strcasecmp(console_id, "PS1") == 0) {
        static const char *ember_paths[] = {
            "mass:/SYS-LOAD/ember/games", "mass0:/SYS-LOAD/ember/games",
            "mass:/EMBER/games", "mass0:/EMBER/games", NULL
        };
        for (int p = 0; ember_paths[p]; p++) {
            DIR *d = opendir(ember_paths[p]);
            if (d) {
                closedir(d);
                scan_roms_recursive(ember_paths[p], c, 0);
            }
        }
    }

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

int emu_launch_game(const char *console_id, const GameItem *game)
{
    if (!console_id || !game) return -1;

    /* Lançamento dedicado de jogos PS1 (POPStarter ou Ember) */
    if (strcasecmp(console_id, "POPS") == 0 || strcasecmp(console_id, "PS1") == 0 ||
        game->platform == PLATFORM_PS1 || game->runner == RUNNER_POPSTARTER || game->runner == RUNNER_EMBER) {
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

    /* 1. Confere se o executável ELF do motor existe */
    FILE *f_elf = fopen(c->motor_elf, "rb");
    if (!f_elf) {
        log_error("Emu: arquivo ELF do motor nao encontrado: %s", c->motor_elf);
        return -1;
    }
    fclose(f_elf);

    /* 2. Confere se o arquivo da ROM existe */
    FILE *f_rom = fopen(game->path, "rb");
    if (!f_rom) {
        log_error("Emu: arquivo de ROM nao encontrado: %s", game->path);
        return -2;
    }
    fclose(f_rom);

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

    /* 4. Normaliza caminhos para o emulador (FatFs do SNESticle requer partição mass0:) */
    char snes_rom_path[512];
    if (strncasecmp(game->path, "mass:/", 6) == 0) {
        snprintf(snes_rom_path, sizeof(snes_rom_path), "mass0:/%s", game->path + 6);
    } else if (strncasecmp(game->path, "mass:", 5) == 0 && (game->path[5] < '0' || game->path[5] > '9')) {
        snprintf(snes_rom_path, sizeof(snes_rom_path), "mass0:%s", game->path + 5);
    } else {
        snprintf(snes_rom_path, sizeof(snes_rom_path), "%s", game->path);
    }

    char snes_motor_elf[256];
    if (strncasecmp(c->motor_elf, "mass:/", 6) == 0) {
        snprintf(snes_motor_elf, sizeof(snes_motor_elf), "mass0:/%s", c->motor_elf + 6);
    } else if (strncasecmp(c->motor_elf, "mass:", 5) == 0 && (c->motor_elf[5] < '0' || c->motor_elf[5] > '9')) {
        snprintf(snes_motor_elf, sizeof(snes_motor_elf), "mass0:%s", c->motor_elf + 5);
    } else {
        snprintf(snes_motor_elf, sizeof(snes_motor_elf), "%s", c->motor_elf);
    }

    /* Prepara o arquivo autoload.txt na pasta do ELF */
    char autoload_path[320];
    strncpy(autoload_path, c->motor_elf, sizeof(autoload_path) - 1);
    char *slash = strrchr(autoload_path, '/');
    if (slash) {
        *(slash + 1) = '\0';
        strncat(autoload_path, "autoload.txt", sizeof(autoload_path) - strlen(autoload_path) - 1);
    } else {
        snprintf(autoload_path, sizeof(autoload_path), "autoload.txt");
    }

    FILE *fa = fopen(autoload_path, "wb");
    if (fa) {
        fprintf(fa, "%s\n", snes_rom_path);
        fclose(fa);
        log_info("Emu: autoload.txt gravado em %s com caminho: %s", autoload_path, snes_rom_path);
    }

    /* Se o motor estava em mass:, também grava em mass0: para garantir */
    if (strncasecmp(autoload_path, "mass:/", 6) == 0) {
        char alt_autoload[320];
        snprintf(alt_autoload, sizeof(alt_autoload), "mass0:/%s", autoload_path + 6);
        FILE *fa2 = fopen(alt_autoload, "wb");
        if (fa2) {
            fprintf(fa2, "%s\n", snes_rom_path);
            fclose(fa2);
        }
    }

    /* Também grava na raiz do pendrive para máxima compatibilidade */
    FILE *fa_root = fopen("mass0:/autoload.txt", "wb");
    if (!fa_root) fa_root = fopen("mass:/autoload.txt", "wb");
    if (fa_root) {
        fprintf(fa_root, "%s\n", snes_rom_path);
        fclose(fa_root);
    }

    /* 5. Encerra subsistemas antes do boot */
    smb_manager_shutdown();
    net_manager_shutdown();
    launch_wait_hdd("PS2 HUB");
    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    /* 6. Monta argv e executa */
    char arg_rom[512];
    if (strncasecmp(console_id, "WONDERSWAN", 10) == 0 || strstr(c->motor_elf, "_libretro") ||
        strstr(c->motor_elf, "_LIBRETRO")) {
        /* Nucleo do RetroArch (*_libretro_ps2.elf) e Oswan: caminho da ROM puro em argv[1] (sem "rom=").
         * RetroArch: frontend/drivers/platform_ps2.c, frontend_ps2_get_env() usa argv[1] como content_path. */
        snprintf(arg_rom, sizeof(arg_rom), "%s", snes_rom_path);
    } else {
        snprintf(arg_rom, sizeof(arg_rom), "rom=%s", snes_rom_path);
    }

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
    argv[0] = snes_motor_elf;
    argv[1] = snes_motor_elf;
    argv[2] = arg_rom;
    argv[3] = NULL;
    int argc = 3;

    log_info("Emu: Executando %s com argv[1]=%s", argv[0], argv[2]);
    run_loader(argc, argv);

    /* Fallback com LoadExecPS2 caso run_loader retorne */
    log_warn("Emu: run_loader retornou. Tentando fallback LoadExecPS2...");
    LoadExecPS2(snes_motor_elf, 2, argv + 1);
    return 0;
}
