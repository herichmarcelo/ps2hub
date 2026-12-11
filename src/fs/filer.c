#include "fs/filer.h"
#include "util/log.h"
#include "util/watchdog.h"
#include "fs/filer_ops.h"
#include "fs/hdd_manager.h"
#include "games/launch.h"
#include "irx/irx_modules.h"
#include "net/smb_manager.h"
#include "net/net_manager.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "ui/ui_text.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "util/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <kernel.h>
#include <libpad.h>
#include <sifrpc.h>
#include <sbv_patches.h>
#include <elf-loader.h>

#define FILER_DEVICE_COUNT 8 /* indice 7 = MMCE (SD2PSX / MemCard PRO 2), no fim para manter os outros indices */

static const char *s_device_roots[FILER_DEVICE_COUNT] = {
    "mc0:/",
    "mc1:/",
    "mass0:/",
    "mass1:/",
    "smb:/",
    "hdd0:/",
    "devs:/",
    "mmce0:/"
};

static const char *s_device_names[FILER_DEVICE_COUNT] = {
    "mc0:",
    "mc1:",
    "USB",
    "MX4SIO",
    "SMB",
    "hdd0:",
    "DEVS",
    "MMCE"
};

void filer_format_size(u64 bytes, char *out_buf, int max_len)
{
    if (bytes >= (u64)1024 * 1024 * 1024) {
        float gb = (float)bytes / (1024.0f * 1024.0f * 1024.0f);
        snprintf(out_buf, max_len, "%.1f GB", gb);
    } else if (bytes >= (u64)1024 * 1024) {
        float mb = (float)bytes / (1024.0f * 1024.0f);
        if (mb >= 10.0f)
            snprintf(out_buf, max_len, "%.0f MB", mb);
        else
            snprintf(out_buf, max_len, "%.2f MB", mb);
    } else if (bytes >= 1024) {
        float kb = (float)bytes / 1024.0f;
        snprintf(out_buf, max_len, "%.0f KB", kb);
    } else {
        snprintf(out_buf, max_len, "%u B", (unsigned int)bytes);
    }
}

static FileType detect_type(const char *name, int is_dir)
{
    if (is_dir)
        return FT_DIR;

    const char *dot = strrchr(name, '.');
    if (!dot)
        return FT_OTHER;

    if (strcasecmp(dot, ".elf") == 0)
        return FT_ELF;
    if (strcasecmp(dot, ".iso") == 0 || strcasecmp(dot, ".zso") == 0 || strcasecmp(dot, ".cso") == 0)
        return FT_ISO;
    if (strcasecmp(dot, ".cnf") == 0 || strcasecmp(dot, ".cfg") == 0 || strcasecmp(dot, ".ini") == 0)
        return FT_CFG;
    if (strcasecmp(dot, ".txt") == 0 || strcasecmp(dot, ".log") == 0 || strcasecmp(dot, ".me") == 0)
        return FT_TXT;
    if (strcasecmp(dot, ".psu") == 0)
        return FT_PSU;
    if (strcasecmp(dot, ".vmc") == 0)
        return FT_VMC;
    if (strcasecmp(dot, ".bin") == 0 || strcasecmp(dot, ".raw") == 0) {
        if (strncasecmp(name, "vmc", 3) == 0 || strstr(name, "vmc") != NULL || strstr(name, "VMC") != NULL)
            return FT_VMC;
    }

    return FT_OTHER;
}

static void add_item(FilePane *pane, const char *name, FileType type, u64 size)
{
    if (pane->count >= MAX_PANE_ITEMS)
        return;

    char base[PATH_MAX_LEN];
    strncpy(base, pane->current_path, sizeof(base) - 1);
    base[sizeof(base) - 1] = '\0';

    FileEntry *e = &pane->items[pane->count++];
    snprintf(e->name, sizeof(e->name), "%s", name);

    int blen = strlen(base);
    if (blen > 0 && (base[blen - 1] == '/' || base[blen - 1] == ':')) {
        snprintf(e->full_path, sizeof(e->full_path), "%.180s%.70s", base, name);
    } else {
        snprintf(e->full_path, sizeof(e->full_path), "%.180s/%.70s", base, name);
    }

    e->type = type;
    e->size_bytes = size;
    e->is_marked = 0;
}

const char *filer_get_pane_mountpoint(const FilePane *pane)
{
    return (pane && pane->pane_id == 1) ? "pfs3:" : "pfs2:";
}

int filer_translate_path(const char *in_path, char *out_path, int max_len, const char *prefer_mountpoint)
{
    if (!in_path || !out_path || max_len <= 0)
        return -1;

    /* Dispositivos não-HDD permanecem com o caminho original */
    if (strncmp(in_path, "hdd0:", 5) != 0) {
        strncpy(out_path, in_path, max_len - 1);
        out_path[max_len - 1] = '\0';
        return 0;
    }

    const char *p = in_path + 5;
    while (*p == '/') p++;

    /* Raiz da tabela de partições */
    if (*p == '\0') {
        strncpy(out_path, "hdd0:", max_len - 1);
        out_path[max_len - 1] = '\0';
        return 0;
    }

    /* Extrai nome da partição APA (ex: +HUB ou __common) */
    char part_name[64];
    const char *slash = strchr(p, '/');
    if (slash) {
        int plen = slash - p;
        if (plen >= (int)sizeof(part_name)) plen = sizeof(part_name) - 1;
        strncpy(part_name, p, plen);
        part_name[plen] = '\0';
    } else {
        strncpy(part_name, p, sizeof(part_name) - 1);
        part_name[sizeof(part_name) - 1] = '\0';
    }

    char party[80];
    snprintf(party, sizeof(party), "hdd0:%s", part_name);

    const char *mp = prefer_mountpoint ? prefer_mountpoint : "pfs2:";
    if (hdd_manager_mount(mp, party) != 0) {
        log_warn("Filer: falha ao montar particao '%s' em %s", party, mp);
        return -1;
    }

    /* Subcaminho dentro da partição montada */
    const char *sub = slash ? (slash + 1) : "";
    while (*sub == '/') sub++;

    if (*sub == '\0') {
        /* Raiz do PFS: no PS2SDK/ps2fs, a raiz DEVE ser acessada sem barra final (ex: "pfs2:") */
        snprintf(out_path, max_len, "%s", mp);
    } else {
        /* Subdiretório ou arquivo dentro da partição (ex: "pfs2:/APPS") */
        snprintf(out_path, max_len, "%s/%s", mp, sub);
        int olen = strlen(out_path);
        if (olen > 1 && out_path[olen - 1] == '/')
            out_path[olen - 1] = '\0';
    }

    return 0;
}

static DIR *safe_opendir(const char *path)
{
    if (!path || path[0] == '\0')
        return NULL;

    DIR *d = opendir(path);
    if (d)
        return d;

    char tmp[PATH_MAX_LEN];
    strncpy(tmp, path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    int len = strlen(tmp);

    /* Tentativa 1: Remove barra final se houver (essencial para pfsX: e alguns drivers FAT/Host) */
    if (len > 1 && tmp[len - 1] == '/') {
        tmp[len - 1] = '\0';
        d = opendir(tmp);
        if (d) return d;
    }

    /* Tentativa 2: Adiciona barra final se não houver */
    if (len > 0 && tmp[len - 1] != '/' && tmp[len - 1] != ':') {
        char tmp_slash[PATH_MAX_LEN];
        snprintf(tmp_slash, sizeof(tmp_slash), "%s/", tmp);
        d = opendir(tmp_slash);
        if (d) return d;
    }

    /* Fallbacks específicos para USB mass (suporta mass: e mass0:) */
    if (strncmp(path, "mass", 4) == 0) {
        if (strcmp(path, "mass:/") == 0 || strcmp(path, "mass:") == 0 ||
            strcmp(path, "mass0:/") == 0 || strcmp(path, "mass0:") == 0) {
            for (int r = 0; r < 4; r++) {
                d = opendir("mass0:/");
                if (!d) d = opendir("mass0:");
                if (!d) d = opendir("mass:/");
                if (!d) d = opendir("mass:");
                if (d) return d;
                /* Breve pausa caso o driver BDM esteja finalizando a montagem */
                for (int w = 0; w < 0x80000; w++) {
                    asm volatile("nop\nnop\nnop\nnop");
                }
            }
        } else if (strncmp(path, "mass:", 5) == 0 || strncmp(path, "mass0:", 6) == 0) {
            const char *colon = strchr(path, ':');
            if (colon) {
                const char *sub = colon + 1;
                while (*sub == '/') sub++;
                char alt0[PATH_MAX_LEN];
                char alt1[PATH_MAX_LEN];
                snprintf(alt0, sizeof(alt0), "mass0:/%s", sub);
                d = opendir(alt0);
                if (d) return d;
                snprintf(alt1, sizeof(alt1), "mass:/%s", sub);
                d = opendir(alt1);
                if (d) return d;

                int l0 = strlen(alt0);
                if (l0 > 1 && alt0[l0 - 1] == '/') {
                    alt0[l0 - 1] = '\0';
                    d = opendir(alt0);
                    if (d) return d;
                }
                int l1 = strlen(alt1);
                if (l1 > 1 && alt1[l1 - 1] == '/') {
                    alt1[l1 - 1] = '\0';
                    d = opendir(alt1);
                    if (d) return d;
                }
            }
        }
    }

    /* Fallbacks específicos para HostFS (PCSX2 e toolchain) */
    if (strncmp(path, "host:", 5) == 0) {
        if (strcmp(path, "host:/") == 0 || strcmp(path, "host:") == 0) {
            d = opendir("host:");
            if (!d) d = opendir("./");
            if (!d) d = opendir(".");
            if (d) return d;
        } else {
            const char *sub = path + 5;
            while (*sub == '/') sub++;
            char alt_rel[PATH_MAX_LEN];
            snprintf(alt_rel, sizeof(alt_rel), "%s", sub);
            int alen = strlen(alt_rel);
            if (alen > 0 && alt_rel[alen - 1] == '/') alt_rel[alen - 1] = '\0';

            d = opendir(alt_rel);
            if (!d) {
                char alt2[PATH_MAX_LEN];
                snprintf(alt2, sizeof(alt2), "./%s", alt_rel);
                d = opendir(alt2);
            }
            if (!d) {
                char alt3[PATH_MAX_LEN];
                snprintf(alt3, sizeof(alt3), "host:%s", alt_rel);
                d = opendir(alt3);
            }
            if (d) return d;
        }
    }

    return NULL;
}

static int safe_stat(const char *path, struct stat *st)
{
    if (!path || !st)
        return -1;

    if (stat(path, st) == 0)
        return 0;

    char tmp[PATH_MAX_LEN];
    strncpy(tmp, path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    int len = strlen(tmp);

    /* Se termina com barra, tenta sem barra */
    if (len > 1 && tmp[len - 1] == '/') {
        tmp[len - 1] = '\0';
        if (stat(tmp, st) == 0)
            return 0;
    }

    /* Fallback USB mass: testa com mass0: se falhar com mass: */
    if (strncmp(path, "mass:", 5) == 0) {
        const char *sub = path + 5;
        while (*sub == '/') sub++;
        char alt_m0[PATH_MAX_LEN];
        snprintf(alt_m0, sizeof(alt_m0), "mass0:/%.240s", sub);
        if (stat(alt_m0, st) == 0)
            return 0;
        int mlen = strlen(alt_m0);
        if (mlen > 1 && alt_m0[mlen - 1] == '/') {
            alt_m0[mlen - 1] = '\0';
            if (stat(alt_m0, st) == 0)
                return 0;
        }
    }

    /* Fallback HostFS */
    if (strncmp(path, "host:", 5) == 0) {
        const char *sub = path + 5;
        while (*sub == '/') sub++;
        if (stat(sub, st) == 0)
            return 0;
        char alt_rel[PATH_MAX_LEN];
        snprintf(alt_rel, sizeof(alt_rel), "./%s", sub);
        if (stat(alt_rel, st) == 0)
            return 0;
    }

    return -1;
}

void filer_init_pane(FilePane *pane, int dev_idx)
{
    if (!pane)
        return;

    if (dev_idx < 0 || dev_idx >= FILER_DEVICE_COUNT)
        dev_idx = 0;

    if (dev_idx != 5) {
        /* Desmonta apenas o ponto de montagem deste painel se estiver saindo do HDD */
        hdd_manager_umount(filer_get_pane_mountpoint(pane));
    } else {
        /* Se entrou no dispositivo HDD (hdd0:) e ainda está IDLE, dispara carga sob demanda */
        if (hdd_manager_get_state() == HDD_STATE_IDLE) {
            hdd_manager_request_load();
        }
    }

    /* MX4SIO: quem carrega o driver e a tela (filemanager.c, mx4sio_pane_tick), depois que o usuario para
     * nesta aba: so passar por ela com L2/R2 nao toma o slot 2. */
    if (dev_idx == 7)
        mmce_ensure_loaded();

    pane->device_idx = dev_idx;
    strncpy(pane->device_name, s_device_names[dev_idx], sizeof(pane->device_name) - 1);
    if (dev_idx == 3) {
        /* Sem cartao, um caminho que nao existe: antes caia em mass1:, que pode ser outro pendrive */
        int mx_unit = mx4sio_get_unit();
        if (mx_unit >= 0)
            snprintf(pane->current_path, sizeof(pane->current_path), "mass%d:/", mx_unit);
        else
            snprintf(pane->current_path, sizeof(pane->current_path), "%s", FILER_MX4SIO_WAIT);
    } else if (dev_idx == 2 && mx4sio_is_mass_unit(0)) {
        int usb_unit = -1;
        for (int u = 1; u < 4; u++) {
            if (!mx4sio_is_mass_unit(u)) {
                char p[16];
                snprintf(p, sizeof(p), "mass%d:/", u);
                DIR *du = opendir(p);
                if (du) { closedir(du); usb_unit = u; break; }
            }
        }
        snprintf(pane->current_path, sizeof(pane->current_path), "mass%d:/", usb_unit >= 0 ? usb_unit : 0);
    } else if (dev_idx == 7) {
        /* mmce0: (slot 1) ou, se nao houver, mmce1: (slot 2, quando o MX4SIO nao esta la) */
        DIR *dm = opendir("mmce0:/");
        if (dm) closedir(dm);
        snprintf(pane->current_path, sizeof(pane->current_path), "%s",
                 (dm || !mmce1_allowed()) ? "mmce0:/" : "mmce1:/");
    } else {
        strncpy(pane->current_path, s_device_roots[dev_idx], sizeof(pane->current_path) - 1);
    }
    pane->selected = 0;
    pane->scroll = 0;
    pane->count = 0;
    pane->free_bytes = 0;

    filer_refresh_pane(pane);
}

void filer_switch_device(FilePane *pane, int dev_idx)
{
    if (!pane || dev_idx < 0 || dev_idx >= FILER_DEVICE_COUNT)
        return;

    filer_init_pane(pane, dev_idx);
}

static void smb_filer_callback(const char *name, uint64_t size_bytes, int is_dir, void *user_data)
{
    FilePane *pane = (FilePane *)user_data;
    if (!pane || pane->count >= MAX_PANE_ITEMS)
        return;

    char display_name[NAME_MAX_LEN];
    if (is_dir) {
        snprintf(display_name, sizeof(display_name), "%.60s/", name);
    } else {
        snprintf(display_name, sizeof(display_name), "%.63s", name);
    }
    add_item(pane, display_name, detect_type(name, is_dir), (u64)size_bytes);
}

static int compare_file_entries(const void *p1, const void *p2)
{
    const FileEntry *a = (const FileEntry *)p1;
    const FileEntry *b = (const FileEntry *)p2;

    /* 1. Atalho virtual de rede SMB sempre no topo */
    if (strcmp(a->name, "[SMB_Share]/") == 0) return -1;
    if (strcmp(b->name, "[SMB_Share]/") == 0) return 1;

    /* 2. Diretórios sempre aparecem antes dos arquivos */
    int a_dir = (a->type == FT_DIR) ? 1 : 0;
    int b_dir = (b->type == FT_DIR) ? 1 : 0;
    if (a_dir != b_dir)
        return b_dir - a_dir;

    /* Se ambos forem diretórios:
     * coloca partições/pastas de sistema (iniciadas por '__') antes das partições de usuário ('+') */
    int a_sys = (strncmp(a->name, "__", 2) == 0) ? 1 : 0;
    int b_sys = (strncmp(b->name, "__", 2) == 0) ? 1 : 0;
    if (a_sys != b_sys)
        return b_sys - a_sys;

    /* 3. Ordem alfabética sem diferenciar maiúsculas/minúsculas */
    return strcasecmp(a->name, b->name);
}

void filer_sort_pane(FilePane *pane)
{
    if (!pane || pane->count <= 1)
        return;

    qsort(pane->items, pane->count, sizeof(FileEntry), compare_file_entries);
}

static int filer_refresh_pane_impl(FilePane *pane);

int filer_refresh_pane(FilePane *pane)
{
    if (!pane)
        return -1;
    log_info("Filer: listar '%s' inicio", pane->current_path);
    watchdog_step_main("Filer: listando pasta");
    int r = filer_refresh_pane_impl(pane);
    log_info("Filer: listar '%s' fim (%d itens, ret=%d)", pane->current_path, pane->count, r);
    return r;
}

static int filer_refresh_pane_impl(FilePane *pane)
{

    pane->count = 0;
    pane->selected = 0;
    pane->scroll = 0;
    pane->free_bytes = 0;

    /* Caso especial DEVS (estilo wLaunchELF/LaunchStation): lista dinâmica de dispositivos montados */
    if (strcmp(pane->current_path, "devs:/") == 0 || strcmp(pane->current_path, "devs:") == 0) {
        mx4sio_poll(); /* o cartao pode ter aparecido agora */
        add_item(pane, "mc0:/", FT_DIR, 0);
        if (!mx4sio_is_loaded()) /* com o MX4SIO o slot 2 nao responde como Memory Card */
            add_item(pane, "mc1:/", FT_DIR, 0);
        for (int u = 0; u < 4; u++) {
            char mp_test[16];
            snprintf(mp_test, sizeof(mp_test), "mass%d:/", u);
            DIR *dm = opendir(mp_test);
            if (!dm) {
                snprintf(mp_test, sizeof(mp_test), "mass%d:", u);
                dm = opendir(mp_test);
            }
            if (dm) {
                closedir(dm);
                if (mx4sio_is_mass_unit(u)) {
                    add_item(pane, "MX4SIO:/", FT_DIR, 0);
                } else {
                    char m_entry[16];
                    snprintf(m_entry, sizeof(m_entry), "mass%d:/", u);
                    add_item(pane, m_entry, FT_DIR, 0);
                }
            }
        }
        for (int u = 0; u < (mmce1_allowed() ? 2 : 1); u++) {
            char mm_test[16];
            snprintf(mm_test, sizeof(mm_test), "mmce%d:/", u);
            DIR *dmm = opendir(mm_test);
            if (!dmm) {
                snprintf(mm_test, sizeof(mm_test), "mmce%d:", u);
                dmm = opendir(mm_test);
            }
            if (dmm) {
                closedir(dmm);
                char mm_entry[16];
                snprintf(mm_entry, sizeof(mm_entry), "mmce%d:/", u);
                add_item(pane, mm_entry, FT_DIR, 0);
            }
        }
        if (smb_manager_is_connected()) {
            add_item(pane, "smb:/", FT_DIR, 0);
        }
        add_item(pane, "hdd0:/", FT_DIR, 0);
        DIR *dh = opendir("host:/");
        if (!dh) dh = opendir("host:");
        if (dh) {
            closedir(dh);
            add_item(pane, "host:/", FT_DIR, 0);
        }
        return 0;
    }

    /* Sem cartao no MX4SIO, ou mc1: com o slot 2 tomado pelo MX4SIO: nada para listar */
    if (strcmp(pane->current_path, FILER_MX4SIO_WAIT) == 0)
        return 0;
    if (strncmp(pane->current_path, "mc1:", 4) == 0 && mx4sio_is_loaded())
        return 0;

    /* Caso especial SMB: Se estiver navegando em smb:/ ou subpasta de rede */
    if (strncmp(pane->current_path, "smb:", 4) == 0 || strncmp(pane->current_path, "smb0:", 5) == 0) {
        if (!smb_manager_is_connected()) {
            log_info("Filer: SMB nao esta conectado (estado=%s)", smb_manager_get_status_str());
            return 0;
        }
        const char *colon = strchr(pane->current_path, ':');
        const char *sub = colon ? colon + 1 : "";
        while (*sub == '/') sub++;
        smb_manager_list_dir(sub, smb_filer_callback, pane);
        filer_sort_pane(pane);
        return 0;
    }

    /* Caso especial HDD: Se estiver na raiz do hdd0: (ex: "hdd0:/" ou "hdd0:"), lista as partições APA */
    if (strcmp(pane->current_path, "hdd0:/") == 0 || strcmp(pane->current_path, "hdd0:") == 0) {
        HddState h_st = hdd_manager_get_state();
        if (h_st != HDD_STATE_READY) {
            log_info("Filer: hdd0: aguardando estado READY (atual=%s)", hdd_manager_get_state_str());
            return 0;
        }

        /* Desmonta o ponto deste painel, pois estamos navegando na raiz da tabela de partições */
        hdd_manager_umount(filer_get_pane_mountpoint(pane));

        HddPartition parts[MAX_HDD_PARTITIONS];
        int nparts = hdd_manager_get_partitions(parts, MAX_HDD_PARTITIONS);
        if (nparts > 0) {
            for (int p = 0; p < nparts && pane->count < MAX_PANE_ITEMS; p++) {
                /* No Filer, não lista jogos HDL raw (são ISOs brutas para o menu de jogos, não pastas de arquivos) */
                if (parts[p].type == PART_TYPE_HDL)
                    continue;

                char display_name[NAME_MAX_LEN];
                snprintf(display_name, sizeof(display_name), "%.60s/", parts[p].name);
                add_item(pane, display_name, FT_DIR, (u64)parts[p].size_mb * 1024 * 1024);
            }
            u32 total_mb = 0, free_mb = 0;
            hdd_manager_get_capacity(&total_mb, &free_mb);
            pane->free_bytes = (u64)free_mb * 1024 * 1024;
            filer_sort_pane(pane);
            return 0;
        } else {
            log_info("Filer: hdd0: sem particoes ou nao formatado");
            return 0;
        }
    }

    /* Traduz caminho caso esteja navegando dentro de uma partição (ex: hdd0:/+HUB/ -> pfs2:) */
    char open_path[PATH_MAX_LEN];
    const char *mp = filer_get_pane_mountpoint(pane);
    if (filer_translate_path(pane->current_path, open_path, sizeof(open_path), mp) != 0) {
        log_warn("Filer: falha ao traduzir caminho '%s'", pane->current_path);
        return -1;
    }

    DIR *d = safe_opendir(open_path);
    if (!d) {
        if (pane->device_idx == 4 && smb_manager_is_connected()) {
            add_item(pane, "[SMB_Share]/", FT_DIR, 0);
            return 0;
        }
        log_info("Filer: dispositivo/pasta '%s' (real: '%s') inacessivel", pane->current_path, open_path);
        return -1;
    }

    /* Em host:/, se o SMB estiver conectado, disponibiliza atalho para a rede */
    if (pane->device_idx == 4 && (strcmp(pane->current_path, "host:/") == 0 || strcmp(pane->current_path, "host:") == 0)) {
        if (smb_manager_is_connected()) {
            add_item(pane, "[SMB_Share]/", FT_DIR, 0);
        }
    }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && pane->count < MAX_PANE_ITEMS) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        /* Constrói caminho real para checar stat */
        char item_real[PATH_MAX_LEN];
        int rlen = strlen(open_path);
        if (rlen > 0 && (open_path[rlen - 1] == '/' || open_path[rlen - 1] == ':')) {
            snprintf(item_real, sizeof(item_real), "%.180s%.70s", open_path, ent->d_name);
        } else {
            snprintf(item_real, sizeof(item_real), "%.180s/%.70s", open_path, ent->d_name);
        }

        struct stat st;
        u64 size = 0;
        int is_dir = 0;

        if (safe_stat(item_real, &st) == 0) {
            size = (u64)st.st_size;
            if (S_ISDIR(st.st_mode))
                is_dir = 1;
        } else {
            if (ent->d_type == DT_DIR) {
                is_dir = 1;
            } else if ((ent->d_type == DT_UNKNOWN || ent->d_type == 0) && !strchr(ent->d_name, '.')) {
                is_dir = 1;
            }
        }

        char display_name[NAME_MAX_LEN];
        if (is_dir) {
            snprintf(display_name, sizeof(display_name), "%.60s/", ent->d_name);
        } else {
            snprintf(display_name, sizeof(display_name), "%.63s", ent->d_name);
        }

        add_item(pane, display_name, detect_type(ent->d_name, is_dir), size);
    }

    closedir(d);
    filer_sort_pane(pane);
    return 0;
}

int filer_enter_selected(FilePane *pane)
{
    if (!pane || pane->count == 0)
        return -1;

    FileEntry *item = &pane->items[pane->selected];
    if (item->type == FT_DIR) {
        /* Na lista raiz de dispositivos (devs:/), entra direto no dispositivo selecionado */
        if (strcmp(pane->current_path, "devs:/") == 0 || strcmp(pane->current_path, "devs:") == 0) {
            if (strcmp(item->name, "MX4SIO:/") == 0) {
                int mx_unit = mx4sio_get_unit();
                snprintf(pane->current_path, sizeof(pane->current_path), "mass%d:/", mx_unit >= 0 ? mx_unit : 1);
                return filer_refresh_pane(pane);
            }
            if (strncmp(item->name, "hdd0:", 5) == 0 && hdd_manager_get_state() == HDD_STATE_IDLE) {
                hdd_manager_request_load();
            }
            strncpy(pane->current_path, item->name, sizeof(pane->current_path) - 1);
            pane->current_path[sizeof(pane->current_path) - 1] = '\0';
            return filer_refresh_pane(pane);
        }

        /* Atalho virtual para navegar no compartilhamento SMB */
        if (strcmp(item->name, "[SMB_Share]/") == 0) {
            strncpy(pane->current_path, "smb:/", sizeof(pane->current_path) - 1);
            pane->current_path[sizeof(pane->current_path) - 1] = '\0';
            return filer_refresh_pane(pane);
        }
        /* Se estiver em hdd0: e não estiver READY, bloqueia */
        if (strncmp(pane->current_path, "hdd0:", 5) == 0 && hdd_manager_get_state() != HDD_STATE_READY) {
            log_warn("Filer: Impossivel abrir pasta - HDD nao esta em estado READY");
            return -1;
        }

        char clean_name[NAME_MAX_LEN];
        strncpy(clean_name, item->name, sizeof(clean_name) - 1);
        clean_name[sizeof(clean_name) - 1] = '\0';
        int clen = strlen(clean_name);
        while (clen > 0 && clean_name[clen - 1] == '/') {
            clean_name[--clen] = '\0';
        }

        char new_path[PATH_MAX_LEN];
        int plen = strlen(pane->current_path);
        if (plen > 0 && (pane->current_path[plen - 1] == '/' || pane->current_path[plen - 1] == ':')) {
            snprintf(new_path, sizeof(new_path), "%.180s%.60s/", pane->current_path, clean_name);
        } else {
            snprintf(new_path, sizeof(new_path), "%.180s/%.60s/", pane->current_path, clean_name);
        }

        strncpy(pane->current_path, new_path, sizeof(pane->current_path) - 1);
        pane->current_path[sizeof(pane->current_path) - 1] = '\0';
        return filer_refresh_pane(pane);
    } else if (item->type == FT_ELF) {
        char exec_path[PATH_MAX_LEN];
        filer_translate_path(item->full_path, exec_path, sizeof(exec_path), filer_get_pane_mountpoint(pane));
        return filer_launch_elf(exec_path);
    }

    return 0;
}

int filer_go_up(FilePane *pane)
{
    if (!pane)
        return -1;

    int len = strlen(pane->current_path);
    if (len <= 0)
        return -1;

    /* Não sobe além da raiz do dispositivo (ex: mc0:/, mass:/, smb:/, hdd0:/) */
    char *colon = strchr(pane->current_path, ':');
    if (!colon)
        return -1;

    /* Se já estiver na raiz do dispositivo (ex: "mc0:/", "mc0:"), não sobe mais — exceto na aba DEVS */
    if (strcmp(colon, ":/") == 0 || strcmp(colon, ":") == 0) {
        if (pane->device_idx == 6 && strncmp(pane->current_path, "devs:", 5) != 0) {
            hdd_manager_umount(filer_get_pane_mountpoint(pane));
            strncpy(pane->current_path, "devs:/", sizeof(pane->current_path) - 1);
            pane->current_path[sizeof(pane->current_path) - 1] = '\0';
            return filer_refresh_pane(pane);
        }
        return 0;
    }

    /* Remove a barra final temporariamente */
    if (pane->current_path[len - 1] == '/')
        pane->current_path[len - 1] = '\0';

    char *last_slash = strrchr(pane->current_path, '/');
    if (last_slash && last_slash > colon + 1) {
        /* Havia subpastas: mantém a barra após o diretório pai (ex: "mass:/APPS/EMU" -> "mass:/APPS/") */
        *(last_slash + 1) = '\0';
    } else {
        /* Voltou para a raiz do dispositivo (ex: "mass:/APPS" -> "mass:/") */
        *(colon + 1) = '/';
        *(colon + 2) = '\0';
    }

    /* Se voltou para a raiz hdd0:/, desmonta a partição montada deste painel */
    if (strcmp(pane->current_path, "hdd0:/") == 0 || strcmp(pane->current_path, "hdd0:") == 0) {
        hdd_manager_umount(filer_get_pane_mountpoint(pane));
    }

    return filer_refresh_pane(pane);
}

void filer_toggle_mark(FilePane *pane)
{
    if (!pane || pane->count == 0)
        return;

    FileEntry *e = &pane->items[pane->selected];
    e->is_marked = !e->is_marked;
}

void filer_toggle_mark_all(FilePane *pane)
{
    if (!pane || pane->count == 0)
        return;

    int any_marked = 0;
    for (int i = 0; i < pane->count; i++) {
        if (pane->items[i].is_marked) {
            any_marked = 1;
            break;
        }
    }

    int new_state = !any_marked;
    for (int i = 0; i < pane->count; i++) {
        pane->items[i].is_marked = new_state;
    }
}

int filer_count_marked(const FilePane *pane)
{
    if (!pane)
        return 0;

    int count = 0;
    for (int i = 0; i < pane->count; i++) {
        if (pane->items[i].is_marked)
            count++;
    }
    return count;
}

int filer_create_folder(FilePane *pane, const char *folder_name)
{
    if (!pane || !folder_name || folder_name[0] == '\0')
        return -1;

    char new_path[PATH_MAX_LEN];
    int plen = strlen(pane->current_path);
    if (plen > 0 && (pane->current_path[plen - 1] == '/' || pane->current_path[plen - 1] == ':')) {
        snprintf(new_path, sizeof(new_path), "%.180s%.70s", pane->current_path, folder_name);
    } else {
        snprintf(new_path, sizeof(new_path), "%.180s/%.70s", pane->current_path, folder_name);
    }

    int ret = filer_op_mkdir(new_path);
    if (ret == 0) {
        filer_refresh_pane(pane);
    }
    return ret;
}

int filer_rename_selected(FilePane *pane, const char *new_name)
{
    if (!pane || pane->count == 0 || !new_name || new_name[0] == '\0')
        return -1;

    if (pane->selected < 0 || pane->selected >= pane->count)
        return -1;

    FileEntry *e = &pane->items[pane->selected];
    char old_path[PATH_MAX_LEN];
    strncpy(old_path, e->full_path, sizeof(old_path) - 1);
    old_path[sizeof(old_path) - 1] = '\0';
    int olen = strlen(old_path);
    if (olen > 0 && old_path[olen - 1] == '/') old_path[olen - 1] = '\0';

    char new_path[PATH_MAX_LEN];
    int plen = strlen(pane->current_path);
    if (plen > 0 && (pane->current_path[plen - 1] == '/' || pane->current_path[plen - 1] == ':')) {
        snprintf(new_path, sizeof(new_path), "%.180s%.70s", pane->current_path, new_name);
    } else {
        snprintf(new_path, sizeof(new_path), "%.180s/%.70s", pane->current_path, new_name);
    }

    int ret = filer_op_rename(old_path, new_path);
    if (ret == 0) {
        filer_refresh_pane(pane);
    }
    return ret;
}

int filer_copy(FilePane *src, FilePane *dst, FilerProgressCallback cb, int *why)
{
    if (!src || !dst)
        return -1;

    int marked_count = filer_count_marked(src);
    int failed = 0;
    int dst_len = strlen(dst->current_path);
    char dst_base[PATH_MAX_LEN];
    strncpy(dst_base, dst->current_path, sizeof(dst_base) - 1);
    dst_base[sizeof(dst_base) - 1] = '\0';

    log_info("Filer: copiando itens (marcados: %d)", marked_count);

    if (marked_count > 0) {
        for (int i = 0; i < src->count; i++) {
            if (src->items[i].is_marked) {
                char clean_name[NAME_MAX_LEN];
                strncpy(clean_name, src->items[i].name, sizeof(clean_name) - 1);
                clean_name[sizeof(clean_name) - 1] = '\0';
                int nlen = strlen(clean_name);
                if (nlen > 0 && clean_name[nlen - 1] == '/') clean_name[nlen - 1] = '\0';

                char target_path[PATH_MAX_LEN];
                if (dst_len > 0 && (dst_base[dst_len - 1] == '/' || dst_base[dst_len - 1] == ':')) {
                    snprintf(target_path, sizeof(target_path), "%.180s%.70s", dst_base, clean_name);
                } else {
                    snprintf(target_path, sizeof(target_path), "%.180s/%.70s", dst_base, clean_name);
                }

                int ret = filer_op_copy(src->items[i].full_path, target_path, cb);
                if (ret < 0) { failed++; *why = ret; }
                src->items[i].is_marked = 0;
            }
        }
    } else if (src->count > 0 && src->selected >= 0 && src->selected < src->count) {
        FileEntry *e = &src->items[src->selected];
        char clean_name[NAME_MAX_LEN];
        strncpy(clean_name, e->name, sizeof(clean_name) - 1);
        clean_name[sizeof(clean_name) - 1] = '\0';
        int nlen = strlen(clean_name);
        if (nlen > 0 && clean_name[nlen - 1] == '/') clean_name[nlen - 1] = '\0';

        char target_path[PATH_MAX_LEN];
        if (dst_len > 0 && (dst_base[dst_len - 1] == '/' || dst_base[dst_len - 1] == ':')) {
            snprintf(target_path, sizeof(target_path), "%.180s%.70s", dst_base, clean_name);
        } else {
            snprintf(target_path, sizeof(target_path), "%.180s/%.70s", dst_base, clean_name);
        }

        int ret = filer_op_copy(e->full_path, target_path, cb);
        if (ret < 0) { failed++; *why = ret; }
    }

    filer_refresh_pane(src);
    filer_refresh_pane(dst);
    return failed;
}

int filer_move(FilePane *src, FilePane *dst, FilerProgressCallback cb, int *why)
{
    if (!src || !dst)
        return -1;

    int marked_count = filer_count_marked(src);
    int failed = 0;
    int dst_len = strlen(dst->current_path);
    char dst_base[PATH_MAX_LEN];
    strncpy(dst_base, dst->current_path, sizeof(dst_base) - 1);
    dst_base[sizeof(dst_base) - 1] = '\0';

    log_info("Filer: movendo itens (marcados: %d)", marked_count);

    if (marked_count > 0) {
        for (int i = 0; i < src->count; i++) {
            if (src->items[i].is_marked) {
                char clean_name[NAME_MAX_LEN];
                strncpy(clean_name, src->items[i].name, sizeof(clean_name) - 1);
                clean_name[sizeof(clean_name) - 1] = '\0';
                int nlen = strlen(clean_name);
                if (nlen > 0 && clean_name[nlen - 1] == '/') clean_name[nlen - 1] = '\0';

                char target_path[PATH_MAX_LEN];
                if (dst_len > 0 && (dst_base[dst_len - 1] == '/' || dst_base[dst_len - 1] == ':')) {
                    snprintf(target_path, sizeof(target_path), "%.180s%.70s", dst_base, clean_name);
                } else {
                    snprintf(target_path, sizeof(target_path), "%.180s/%.70s", dst_base, clean_name);
                }

                int ret = filer_op_move(src->items[i].full_path, target_path, cb);
                if (ret < 0) { failed++; *why = ret; }
                src->items[i].is_marked = 0;
            }
        }
    } else if (src->count > 0 && src->selected >= 0 && src->selected < src->count) {
        FileEntry *e = &src->items[src->selected];
        char clean_name[NAME_MAX_LEN];
        strncpy(clean_name, e->name, sizeof(clean_name) - 1);
        clean_name[sizeof(clean_name) - 1] = '\0';
        int nlen = strlen(clean_name);
        if (nlen > 0 && clean_name[nlen - 1] == '/') clean_name[nlen - 1] = '\0';

        char target_path[PATH_MAX_LEN];
        if (dst_len > 0 && (dst_base[dst_len - 1] == '/' || dst_base[dst_len - 1] == ':')) {
            snprintf(target_path, sizeof(target_path), "%.180s%.70s", dst_base, clean_name);
        } else {
            snprintf(target_path, sizeof(target_path), "%.180s/%.70s", dst_base, clean_name);
        }

        int ret = filer_op_move(e->full_path, target_path, cb);
        if (ret < 0) { failed++; *why = ret; }
    }

    filer_refresh_pane(src);
    filer_refresh_pane(dst);
    return failed;
}

int filer_delete(FilePane *pane)
{
    if (!pane)
        return -1;

    int marked_count = filer_count_marked(pane);
    log_info("Filer: excluindo itens (marcados: %d)", marked_count);

    if (marked_count > 0) {
        for (int i = 0; i < pane->count; i++) {
            if (pane->items[i].is_marked) {
                filer_op_delete(pane->items[i].full_path);
                pane->items[i].is_marked = 0;
            }
        }
    } else if (pane->count > 0 && pane->selected >= 0 && pane->selected < pane->count) {
        filer_op_delete(pane->items[pane->selected].full_path);
    }

    filer_refresh_pane(pane);
    return 0;
}

static char s_cur_dl_name[64] = {0};
static size_t s_last_dl_draw = 0;

static void smb_elf_draw_progress(const char *name, size_t done, size_t total)
{
    int gw = gfx_w(), gh = gfx_h();
    gfx_begin();
    gfx_rect(0, 0, gw, gh, BG);

    ui_head_center(gh / 2 - 80, "CARREGANDO DA REDE...", TEXT);

    char msg[128];
    if (total > 0) {
        int pct = (int)((done * 100) / total);
        snprintf(msg, sizeof(msg), "Baixando %s: %u KB / %u KB (%d%%)",
                 name, (unsigned int)(done / 1024), (unsigned int)(total / 1024), pct);
    } else {
        snprintf(msg, sizeof(msg), "Baixando %s: %u KB...",
                 name, (unsigned int)(done / 1024));
    }
    ui_center(&gfx_font_mono, 20, gh / 2 - 20, gw - 40, msg, ACID);

    int bar_w = 460;
    int bar_h = 10;
    int bar_x = (gw - bar_w) / 2;
    int bar_y = gh / 2 + 15;
    gfx_rect(bar_x, bar_y, bar_w, bar_h, 0x22262B);
    if (total > 0 && done > 0) {
        int fill = (int)((done * bar_w) / total);
        if (fill > bar_w) fill = bar_w;
        gfx_rect(bar_x, bar_y, fill, bar_h, ACID);
    }

    gfx_end();
    gfx_flip();
}

static void smb_elf_progress_cb(size_t done, size_t total)
{
    if (done - s_last_dl_draw >= 65536 || done == total) {
        s_last_dl_draw = done;
        smb_elf_draw_progress(s_cur_dl_name, done, total);
    }
}

static int get_safe_local_cache_path(char *out_path, int max_len, const char *filename)
{
    /* 1. Tenta USB mass:/SYS-LOAD/ ou mass0:/SYS-LOAD/ */
    DIR *d = opendir("mass:/");
    const char *mass_pfx = "mass:";
    if (!d) {
        d = opendir("mass0:/");
        if (d) mass_pfx = "mass0:";
    }
    if (d) {
        closedir(d);
        char dir[128];
        snprintf(dir, sizeof(dir), "%s/SYS-LOAD", mass_pfx);
        mkdir(dir, 0777);
        snprintf(out_path, max_len, "%s/%s", dir, filename);
        return 0;
    }

    /* 2. Tenta HD interno se estiver pronto (pfs1:APPS/ ou pfs0:APPS/) */
    if (hdd_manager_is_present() && hdd_manager_get_state() == HDD_STATE_READY) {
        mkdir("pfs1:APPS", 0777);
        snprintf(out_path, max_len, "pfs1:APPS/%s", filename);
        return 0;
    }

    /* 3. Tenta Memory Card mc0:/BOOT/ */
    d = opendir("mc0:/");
    if (d) {
        closedir(d);
        mkdir("mc0:/BOOT", 0777);
        snprintf(out_path, max_len, "mc0:/BOOT/%s", filename);
        return 0;
    }

    /* Fallback generico */
    snprintf(out_path, max_len, "mass:/SYS-LOAD/%s", filename);
    return 0;
}

int filer_launch_elf(const char *path)
{
    if (!path || path[0] == '\0')
        return -1;

    char valid_path[PATH_MAX_LEN];

    /* Caso especial SMB: O IOP nao possui driver de dispositivo smb: registrado no fileXio.
     * Baixa o executavel da rede para uma midia local antes de disparar o loader. */
    if (strncmp(path, "smb:", 4) == 0 || strncmp(path, "smb0:", 5) == 0) {
        if (!smb_manager_is_connected()) {
            log_error("Filer: SMB desconectado. Impossivel carregar '%s'", path);
            return -1;
        }

        const char *fname = strrchr(path, '/');
        fname = fname ? fname + 1 : "boot.elf";
        snprintf(s_cur_dl_name, sizeof(s_cur_dl_name), "%s", fname);
        s_last_dl_draw = 0;

        char local_cache[PATH_MAX_LEN];
        get_safe_local_cache_path(local_cache, sizeof(local_cache), fname);
        log_info("Filer: Cacheando ELF do SMB '%s' em '%s'...", path, local_cache);

        smb_elf_draw_progress(s_cur_dl_name, 0, 0);

        int dl_err = smb_manager_download_file(path, local_cache, smb_elf_progress_cb);
        if (dl_err != 0) {
            log_error("Filer: Falha ao baixar ELF do SMB (ret=%d)", dl_err);
            return -2;
        }

        strncpy(valid_path, local_cache, sizeof(valid_path) - 1);
        valid_path[sizeof(valid_path) - 1] = '\0';
    } else {
        strncpy(valid_path, path, sizeof(valid_path) - 1);
        valid_path[sizeof(valid_path) - 1] = '\0';
    }

    log_info("Filer: preparando execucao do ELF '%s'", valid_path);

    /* Fallback de compatibilidade caso o dispositivo esteja montado como mass0: ou mass: */
    FILE *f = fopen(valid_path, "rb");
    if (!f && strncmp(valid_path, "mass:/", 6) == 0) {
        char alt_path[PATH_MAX_LEN + 16];
        snprintf(alt_path, sizeof(alt_path), "mass0:/%.240s", valid_path + 6);
        f = fopen(alt_path, "rb");
        if (f) {
            strncpy(valid_path, alt_path, sizeof(valid_path) - 1);
            valid_path[sizeof(valid_path) - 1] = '\0';
        }
    } else if (!f && strncmp(valid_path, "mass0:/", 7) == 0) {
        char alt_path[PATH_MAX_LEN + 16];
        snprintf(alt_path, sizeof(alt_path), "mass:/%.240s", valid_path + 7);
        f = fopen(alt_path, "rb");
        if (f) {
            strncpy(valid_path, alt_path, sizeof(valid_path) - 1);
            valid_path[sizeof(valid_path) - 1] = '\0';
        }
    }

    if (f) {
        fclose(f);
        log_info("Filer: ELF confirmado em '%s'", valid_path);
    } else {
        log_warn("Filer: tentando abrir '%s' diretamente com o carregador", valid_path);
    }

    /* 1. Para as tarefas de fundo e so depois desliga SMB, rede, HDD e perifericos */
    const char *elf_name = strrchr(valid_path, '/');
    launch_show(elf_name ? elf_name + 1 : valid_path, "INICIANDO PROGRAMA...");
    launch_stop_tasks("ELF");
    smb_manager_shutdown();
    net_manager_shutdown();
    if (hdd_manager_is_present() && hdd_manager_get_state() != HDD_STATE_IDLE) {
        if (hdd_manager_wait_idle(20000) == 0) {
            hdd_manager_shutdown();
        }
    }
    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    /* 2. Aplica patches SBV para garantir que carregar o ELF não seja barrado */
    sbv_patch_disable_prefix_check();

    char *argv[1];
    argv[0] = valid_path;

    /* 3. Executa o ELF utilizando libelf-loader2 (padrão oficial wLaunchELF) */
    watchdog_stop(); /* o vigia nao age durante a troca de programa */
    int ret = LoadELFFromFile(valid_path, 1, argv);

    /* Se LoadELFFromFile retornar, houve falha catastrófica */
    log_error("Filer: falha ao carregar ELF '%s' (ret=%d)", valid_path, ret);

    /* Restaura controles e gráficos caso retorne */
    gfx_init();
    pad_init();
    launch_show_note(elf_name ? elf_name + 1 : valid_path, "ESTE PROGRAMA NAO ABRIU",
                     "Pode estar danificado ou nao ser um programa do PS2");
    usleep(2500000);
    launch_resume_tasks();

    return ret;
}
