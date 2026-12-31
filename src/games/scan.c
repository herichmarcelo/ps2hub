#include "games/scan.h"
#include "games/iso9660.h"
#include "games/iso_cache.h"
#include "games/covers_mgr.h"
#include "fs/hdd_manager.h"
#include "irx/irx_modules.h"
#include "net/smb_manager.h"
#include "util/log.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#define NEWLIB_PORT_AWARE
#include <io_common.h>
#include <fileXio_rpc.h>

extern char g_boot_path[256];

static GameItem s_games[MAX_GAMES];
static int s_total_games = 0;
/* Jogos achados por dispositivo (GameDevice), para a tela de entrada do boot (ui/intro.c), que le de outra thread */
static volatile int s_dev_count[DEV_MMCE + 1];

static const char *s_ignored_dirs[] = {
    "ART", "CFG", "CHT", "LNG", "THM", "VMC",
    "XEBPLUS", "MemoryCards", "nhddl", "SYS-CONF", "SYS-LOAD",
    NULL
};

static int should_ignore_dir(const char *name)
{
    int i;
    if (!name || name[0] == '\0')
        return 1;
    if (name[0] == '.' || name[0] == '$')
        return 1;

    for (i = 0; s_ignored_dirs[i]; i++) {
        if (strcasecmp(name, s_ignored_dirs[i]) == 0)
            return 1;
    }
    return 0;
}

static void clean_title(const char *filename, char *out_title, int max_len)
{
    int i;
    strncpy(out_title, filename, max_len - 1);
    out_title[max_len - 1] = '\0';

    /* Remove extensão .iso, .vcd etc. */
    char *dot = strrchr(out_title, '.');
    if (dot)
        *dot = '\0';

    /* Substitui underscores por espaços */
    for (i = 0; out_title[i]; i++) {
        if (out_title[i] == '_')
            out_title[i] = ' ';
    }
}

static void make_path(char *dst, int max_len, const char *dir, const char *file)
{
    int len = strlen(dir);
    if (len > 0 && (dir[len - 1] == '/' || dir[len - 1] == ':')) {
        snprintf(dst, max_len, "%.240s%.240s", dir, file);
    } else {
        snprintf(dst, max_len, "%.240s/%.240s", dir, file);
    }
}

/* O mesmo arquivo pode ser achado por dois caminhos (mass: e mass0:, DVD e ./DVD): entra uma vez so. O cartao
 * do MX4SIO e outra midia: um jogo que tambem esta no pendrive ou no MMCE aparece nos dois. */
static int already_listed(const char *filename, GameDevice dev)
{
    for (int k = 0; k < s_total_games; k++) {
        if (dev == DEV_MX4SIO && s_games[k].device != DEV_MX4SIO)
            continue;
        if (strcmp(s_games[k].filename, filename) == 0)
            return 1;
    }
    return 0;
}

static int s_quiet = 0; /* codigo veio do arquivo: sem linha no log (cada linha abre e fecha o arquivo no pendrive) */

static void add_game(const char *title, const char *game_id, const char *path,
                     const char *filename, GamePlatform plat, GameFormat fmt,
                     GameRunner runner, GameDevice dev, u32 size_mb)
{
    if (s_total_games >= MAX_GAMES)
        return;

    if (already_listed(filename, dev))
        return;

    GameItem *g = &s_games[s_total_games++];
    strncpy(g->title, title, sizeof(g->title) - 1);
    g->title[sizeof(g->title) - 1] = '\0';

    strncpy(g->game_id, game_id, sizeof(g->game_id) - 1);
    g->game_id[sizeof(g->game_id) - 1] = '\0';

    strncpy(g->path, path, sizeof(g->path) - 1);
    g->path[sizeof(g->path) - 1] = '\0';

    strncpy(g->filename, filename, sizeof(g->filename) - 1);
    g->filename[sizeof(g->filename) - 1] = '\0';

    g->platform = plat;
    g->format = fmt;
    g->runner = runner;
    g->device = dev;
    g->size_mb = size_mb;

    if (!s_quiet)
        log_info("Jogo detectado [%d]: '%s' (ID: %s, %u MB, Dev=%d)",
                 s_total_games, g->title, g->game_id, g->size_mb, (int)dev);
    if ((unsigned)dev <= DEV_MMCE) s_dev_count[dev]++; /* depois do item pronto */
}

int games_scan_dev_count(GameDevice dev)
{
    return (unsigned)dev <= DEV_MMCE ? s_dev_count[dev] : 0;
}

/* Dispositivos do SIO2 (MMCE, MX4SIO): cada acesso individual pega a trava do barramento,
 * para que as threads de icones/capas nao usem o SIO2 ao mesmo tempo (travava o console).
 * A trava nunca fica presa durante a recursao. */
#define SIO2_CALL(bus, expr) do { if (bus) sio2_lock(); expr; if (bus) sio2_unlock(); } while (0)

/* 1 se a pasta existe */
static int scan_directory(const char *base_path, int depth, GameDevice dev)
{
    DIR *d;
    struct dirent *ent;
    int bus = sio2_path_uses_bus(base_path);

    if (depth > 4 || s_total_games >= MAX_GAMES)
        return 0;

    SIO2_CALL(bus, d = opendir(base_path));
    if (!d)
        return 0;

    log_info("Varrendo pasta: %s", base_path);

    for (;;) {
        SIO2_CALL(bus, ent = readdir(d));
        if (!ent)
            break;
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        char full_path[GAME_PATH_LEN];
        make_path(full_path, sizeof(full_path), base_path, ent->d_name);

        /* Apenas jogos de PS2 (.iso, .zso) são exibidos no menu Meus Jogos */
        const char *dot = strrchr(ent->d_name, '.');
        int is_iso = (dot && (strcasecmp(dot, ".iso") == 0 || strcasecmp(dot, ".zso") == 0));

        if (is_iso) {
            if (!already_listed(ent->d_name, dev)) {
                char title[GAME_TITLE_LEN];
                char id[GAME_ID_LEN] = {0};
                clean_title(ent->d_name, title, sizeof(title));

                struct stat iso_st;
                int st_ret;
                SIO2_CALL(bus, st_ret = stat(full_path, &iso_st));
                u64 iso_size = (st_ret == 0 && iso_st.st_size > 0) ? (u64)iso_st.st_size : 0;
                u32 iso_time = iso_size ? (u32)iso_st.st_mtime : 0;

                /* 1. Codigo ja lido em outro boot; senao, extrai do SYSTEM.CNF via 64-bit ISO9660 */
                int id_ret = 0;
                s_quiet = iso_cache_get(ent->d_name, iso_size, iso_time, id, sizeof(id));
                if (!s_quiet) {
                    SIO2_CALL(bus, id_ret = iso9660_extract_id(full_path, id, sizeof(id)));
                    iso_cache_put(ent->d_name, iso_size, iso_time, id_ret == 0 ? id : "");
                }
                if (id_ret != 0 || id[0] == '\0') {
                    /* 2. Fallback: extrai do nome do arquivo (OPL naming) */
                    if (!iso9660_name_serial(ent->d_name, id, sizeof(id))) {
                        id[0] = '\0';
                    }
                }

                unsigned int mb = 0;
                if (iso_size) {
                    mb = (unsigned int)(iso_size / (1024ULL * 1024ULL));
                } else {
                    s64 sz64 = 0;
                    if (bus) sio2_lock();
                    int fd_sz = fileXioOpen(full_path, FIO_O_RDONLY, 0666); /* O_RDONLY do C e 0 (filer_ops.c) */
                    if (fd_sz >= 0) {
                        sz64 = fileXioLseek64(fd_sz, 0, SEEK_END);
                        fileXioClose(fd_sz);
                    }
                    if (bus) sio2_unlock();
                    if (sz64 > 0) mb = (unsigned int)((u64)sz64 / (1024ULL * 1024ULL));
                }
                if (mb == 0) mb = 1;

                add_game(title, id, full_path, ent->d_name,
                         PLATFORM_PS2, FORMAT_ISO, RUNNER_NEUTRINO, dev, mb);
                s_quiet = 0;
            }
            continue;
        }

        /* Determina se é subdiretório para varredura recursiva */
        int is_dir = 0;
        if (ent->d_type == DT_DIR) {
            is_dir = 1;
        } else if (ent->d_type == DT_UNKNOWN || ent->d_type == 0) {
            struct stat st;
            int sd_ret;
            SIO2_CALL(bus, sd_ret = stat(full_path, &st));
            if (sd_ret == 0) {
                if (S_ISDIR(st.st_mode))
                    is_dir = 1;
            } else if (!dot) {
                is_dir = 1;
            }
        }

        if (is_dir && !should_ignore_dir(ent->d_name)) {
            scan_directory(full_path, depth + 1, dev);
        }
    }

    SIO2_CALL(bus, closedir(d));
    return 1;
}

void games_scan_init(void)
{
    s_total_games = 0;
    games_scan_quick();
}

int games_scan_quick(void)
{
    s_total_games = 0;
    for (int d = 0; d <= DEV_MMCE; d++) s_dev_count[d] = 0;
    log_info("Iniciando varredura rapida de boot (USB, MX4SIO, HostFS)...");

    /* O driver do MX4SIO entra depois do boot (games/mx4sio_auto.c); aqui so ve se o cartao ja apareceu */
    mx4sio_poll();

    int boot_dvd = 0; /* DVD da pasta do HUB ja lida: "DVD" e "./DVD" sao a mesma */

    /* 1. Se g_boot_path estiver definido, escaneia relativo ao executável */
    if (g_boot_path[0] != '\0') {
        char base[256];
        strncpy(base, g_boot_path, sizeof(base) - 1);
        base[sizeof(base) - 1] = '\0';
        char *s = strrchr(base, '/');
        if (!s) s = strrchr(base, '\\');
        if (s) {
            *s = '\0';
        } else {
            char *colon = strchr(base, ':');
            if (colon) *(colon + 1) = '\0';
        }

        GameDevice dev = DEV_HOST;
        if (strncmp(base, "mass:", 5) == 0) {
            dev = mx4sio_is_mass_unit(0) ? DEV_MX4SIO : DEV_USB;
        } else if (strncmp(base, "mass", 4) == 0 && base[4] >= '0' && base[4] <= '3' && base[5] == ':') {
            int unit = base[4] - '0';
            dev = mx4sio_is_mass_unit(unit) ? DEV_MX4SIO : DEV_USB;
        } else if (strncmp(base, "mc0:", 4) == 0 || strncmp(base, "mc1:", 4) == 0) {
            dev = DEV_OTHER;
        } else if (strncmp(base, "hdd0:", 5) == 0) {
            dev = DEV_HDD;
        } else if (strncmp(base, "mmce", 4) == 0) {
            dev = DEV_MMCE; /* antes caia em DEV_HOST: jogos do MMCE eram tratados como host: (PCSX2) */
        }

        char path_buf[300];
        snprintf(path_buf, sizeof(path_buf), "%s/DVD", base);
        boot_dvd = scan_directory(path_buf, 0, dev);

        snprintf(path_buf, sizeof(path_buf), "%s/CD", base);
        scan_directory(path_buf, 0, dev);
    }

    /* 2. Unidades BDM (USB e MX4SIO em mass0..mass3 + alias mass:) */
    int mass0 = 0;
    for (int unit = 0; unit < 4; unit++) {
        GameDevice dev = mx4sio_is_mass_unit(unit) ? DEV_MX4SIO : DEV_USB;
        char dir_buf[24];
        int any = 0;
        /* A mesma pasta com e sem a barra: a segunda forma so se a primeira nao abriu */
        for (int cd = 0; cd < 2; cd++) {
            const char *name = cd ? "CD" : "DVD";
            snprintf(dir_buf, sizeof(dir_buf), "mass%d:%s", unit, name);
            int ok = scan_directory(dir_buf, 0, dev);
            if (!ok) {
                snprintf(dir_buf, sizeof(dir_buf), "mass%d:/%s", unit, name);
                ok = scan_directory(dir_buf, 0, dev);
            }
            any |= ok;
        }
        if (unit == 0) mass0 = any;
    }
    if (!mass0) { /* mass: e o mesmo que mass0: */
        GameDevice dev0 = mx4sio_is_mass_unit(0) ? DEV_MX4SIO : DEV_USB;
        scan_directory("mass:DVD",  0, dev0);
        scan_directory("mass:/DVD", 0, dev0);
        scan_directory("mass:CD",   0, dev0);
        scan_directory("mass:/CD",  0, dev0);
    }

    /* 3. Pastas rápidas de HostFS / PCSX2 (somente CD e DVD para jogos PS2) */
    static const struct {
        const char *path;
        GameDevice  dev;
    } s_quick_targets[] = {
        /* PCSX2 HostFS e caminhos locais */
#ifdef DEBUG_BUILD
        { "debug/DVD",           DEV_HOST },
        { "./debug/DVD",         DEV_HOST },
        { "host:debug/DVD",      DEV_HOST },
        { "host:/debug/DVD",     DEV_HOST },
        { "debug/CD",            DEV_HOST },
        { "./debug/CD",          DEV_HOST },
#endif
        { "DVD",                 DEV_HOST },
        { "./DVD",               DEV_HOST },
        { "host:DVD",            DEV_HOST },
        { "host:/DVD",           DEV_HOST },
        { "host:DVD/",           DEV_HOST },
        { "CD",                  DEV_HOST },
        { "./CD",                DEV_HOST },
        { "host:CD",             DEV_HOST },
        { "host:/CD",            DEV_HOST },

        { NULL, DEV_OTHER }
    };

    for (int i = 0; s_quick_targets[i].path; i++) {
        if (boot_dvd && !strchr(s_quick_targets[i].path, ':')) continue;
        scan_directory(s_quick_targets[i].path, 0, s_quick_targets[i].dev);
    }
    iso_cache_flush();

    log_info("Varredura rapida concluida: %d jogo(s) encontrado(s)", s_total_games);
    return s_total_games;
}

int games_scan_hdd_only(void)
{
    if (hdd_manager_get_state() != HDD_STATE_READY) {
        log_info("Varredura HDD ignorada: HDD nao esta READY (estado=%s)", hdd_manager_get_state_str());
        return 0;
    }

    int prev_count = s_total_games;
    log_info("Iniciando varredura exclusiva do HDD interno...");

    /* 1. Pastas do OPL montadas em partições PFS (somente CD e DVD para jogos PS2) */
    static const char *s_hdd_dirs[] = {
        "pfs1:/DVD",
        "pfs1:/CD",
        "pfs1:DVD",
        "pfs1:CD",
        "pfs0:/DVD",
        "pfs0:/CD",
        NULL
    };

    for (int i = 0; s_hdd_dirs[i]; i++) {
        scan_directory(s_hdd_dirs[i], 0, DEV_HDD);
    }

    /* 2. Partições HDL (WinHIIP / HDL Dump) */
    if (hdd_manager_is_present() && hdd_manager_is_formatted()) {
        HddPartition hdd_parts[MAX_HDD_PARTITIONS];
        int nparts = hdd_manager_get_partitions(hdd_parts, MAX_HDD_PARTITIONS);
        for (int p = 0; p < nparts; p++) {
            if (strncmp(hdd_parts[p].name, "PP.HDL.", 7) == 0) {
                const char *game_name = hdd_parts[p].name + 7;
                char title[GAME_TITLE_LEN];
                clean_title(game_name, title, sizeof(title));
                char fake_id[GAME_ID_LEN];
                snprintf(fake_id, sizeof(fake_id), "HDL_%04d", s_total_games + 1);
                add_game(title, fake_id, hdd_parts[p].full_path, hdd_parts[p].name,
                         PLATFORM_PS2, FORMAT_ISO, RUNNER_NEUTRINO, DEV_HDD, hdd_parts[p].size_mb);
            }
        }
    }

    iso_cache_flush();
    int added = s_total_games - prev_count;
    log_info("Varredura HDD concluida: %d novo(s) jogo(s) adicionado(s) (total=%d)", added, s_total_games);
    return added;
}

int games_scan_mx4sio_only(void)
{
    int unit = mx4sio_get_unit();
    if (unit < 0) {
        log_info("Varredura MX4SIO ignorada: nenhum cartao SD encontrado");
        return 0;
    }

    int prev_count = s_total_games;
    log_info("Iniciando varredura do cartao do MX4SIO (mass%d:)...", unit);
    static const char *const s_dirs[] = { "DVD", "CD", NULL };
    for (int i = 0; s_dirs[i]; i++) {
        char dir[24];
        snprintf(dir, sizeof(dir), "mass%d:/%s", unit, s_dirs[i]);
        scan_directory(dir, 0, DEV_MX4SIO);
    }

    iso_cache_flush();
    int added = s_total_games - prev_count;
    log_info("Varredura MX4SIO concluida: %d novo(s) jogo(s) adicionado(s) (total=%d)", added, s_total_games);
    return added;
}

typedef struct {
    const char *folder;
} SmbScanParam;

static void smb_scan_cb(const char *name, uint64_t size_bytes, int is_dir, void *user_data)
{
    SmbScanParam *p = (SmbScanParam *)user_data;
    if (is_dir || !name || s_total_games >= MAX_GAMES)
        return;

    const char *dot = strrchr(name, '.');
    if (!dot) return;

    int is_iso = (strcasecmp(dot, ".iso") == 0 || strcasecmp(dot, ".zso") == 0);
    if (!is_iso)
        return;

    for (int k = 0; k < s_total_games; k++) {
        if (strcmp(s_games[k].filename, name) == 0) {
            if (s_games[k].game_id[0] == '\0') {
                char smb_rel[320];
                snprintf(smb_rel, sizeof(smb_rel), "%s/%s", p->folder, name);
                if (smb_manager_extract_iso_id(smb_rel, s_games[k].game_id, sizeof(s_games[k].game_id))) {
                    log_info("SMB: Atualizado serial pendente de '%s' para %s", name, s_games[k].game_id);
                    covers_start_downloader();
                }
            }
            return;
        }
    }

    char title[GAME_TITLE_LEN];
    clean_title(name, title, sizeof(title));

    char id[GAME_ID_LEN] = {0};
    if (!iso9660_name_serial(name, id, sizeof(id))) {
        id[0] = '\0';
    }

    if (id[0] == '\0') {
        char smb_rel[320];
        snprintf(smb_rel, sizeof(smb_rel), "%s/%s", p->folder, name);
        smb_manager_extract_iso_id(smb_rel, id, sizeof(id));
    }

    char full_path[GAME_PATH_LEN];
    snprintf(full_path, sizeof(full_path), "smb:/%s/%s", p->folder, name);

    GamePlatform plat = PLATFORM_PS2;
    GameFormat fmt = FORMAT_ISO;
    GameRunner runner = RUNNER_NEUTRINO;
    u32 size_mb = (u32)(size_bytes / (1024 * 1024));

    add_game(title, id, full_path, name, plat, fmt, runner, DEV_SMB, size_mb);
}

int games_scan_smb_only(void)
{
    if (!smb_manager_is_connected()) {
        log_info("Varredura SMB ignorada: SMB nao esta conectado (estado=%s)", smb_manager_get_status_str());
        return 0;
    }

    int prev_count = s_total_games;
    log_info("Iniciando varredura exclusiva do compartilhamento SMB...");

    static const char *s_folders[] = { "DVD", "CD", NULL };
    for (int i = 0; s_folders[i]; i++) {
        SmbScanParam param;
        param.folder = s_folders[i];
        smb_manager_list_dir(s_folders[i], smb_scan_cb, &param);
    }

    int added = s_total_games - prev_count;
    log_info("Varredura SMB concluida: %d novo(s) jogo(s) adicionado(s) (total=%d)", added, s_total_games);
    if (added > 0) {
        covers_start_downloader();
    }
    return added;
}

int games_scan_all(void)
{
    games_scan_quick();
    if (hdd_manager_get_state() == HDD_STATE_READY) {
        games_scan_hdd_only();
    }
    if (smb_manager_is_connected()) {
        games_scan_smb_only();
    }
    return s_total_games;
}

int games_get_count(GamePlatform filter)
{
    int i, count = 0;
    if (filter == PLATFORM_ALL)
        return s_total_games;

    for (i = 0; i < s_total_games; i++) {
        if (s_games[i].platform == filter)
            count++;
    }
    return count;
}

const GameItem *games_get_at(GamePlatform filter, int index)
{
    int i, current = 0;
    if (index < 0 || index >= s_total_games)
        return NULL;

    if (filter == PLATFORM_ALL)
        return &s_games[index];

    for (i = 0; i < s_total_games; i++) {
        if (s_games[i].platform == filter) {
            if (current == index)
                return &s_games[i];
            current++;
        }
    }
    return NULL;
}
