#define NEWLIB_PORT_AWARE

#include "fs/hdd_manager.h"
#include "irx/irx_modules.h"
#include "util/log.h"
#include "util/ini.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <tamtypes.h>
#include <stdbool.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <ps2_fileXio_driver.h>
#include <ps2_dev9_driver.h>
#include <ps2_hdd_driver.h>
#include <libhdd.h>
#include <fileXio_rpc.h>
#include <hdd-ioctl.h>
#include <fcntl.h>
#include <io_common.h>

#ifndef FIO_MT_RDWR
#define FIO_MT_RDWR 0x00
#endif
#ifndef FIO_MT_RDONLY
#define FIO_MT_RDONLY 0x01
#endif

extern void *_gp;

/* Módulos embutidos na libps2_drivers.a */
extern u8 ps2atad_irx[];
extern int size_ps2atad_irx;
extern u8 ps2hdd_irx[];
extern int size_ps2hdd_irx;
extern u8 ps2fs_irx[];
extern int size_ps2fs_irx;

/* Símbolos globais de controle da libps2_drivers.a */
extern int __ps2atad_id;
extern int __ps2atad_ret;
extern int __ps2hdd_id;
extern int __ps2hdd_ret;
extern int __ps2fs_id;
extern int __ps2fs_ret;

/* Argumentos dos drivers IOP com terminação nula explícita */
static const char hdd_args[] = "-o\0" "4\0" "-n\0" "20";
static const char fs_args[]  = "-m\0" "4\0" "-o\0" "10\0" "-n\0" "40";

static volatile HddState s_state = HDD_STATE_IDLE;
static int s_hdd_present = 0;
static int s_hdd_formatted = 0;

/* Rastreamento dos 4 pontos de montagem suportados pelo ps2fs (-m 4) */
static int  s_pfs_mounted[4] = {0, 0, 0, 0};
static char s_pfs_target[4][64] = {{0}, {0}, {0}, {0}};

static char s_hdd_stack[16384] __attribute__((aligned(16)));
static int  s_thread_id = -1;

static int get_pfs_index(const char *mountpoint)
{
    if (!mountpoint)
        return -1;
    if (strncmp(mountpoint, "pfs", 3) != 0)
        return -1;
    int idx = mountpoint[3] - '0';
    if (idx >= 0 && idx < 4)
        return idx;
    return -1;
}

/*
 * Função de montagem interna:
 * 1. Usa diretamente fileXioMount(mp, dev, FIO_MT_RDWR), sem depender de ps2_hdd_driver.c.
 * 2. Se o ponto de montagem já estiver ocupado, desmonta o alvo anterior primeiro.
 */
static int mount_internal(const char *mountpoint, const char *partition_path)
{
    if (!mountpoint || !partition_path)
        return -1;

    int idx = get_pfs_index(mountpoint);
    if (idx < 0) {
        log_warn("HDD: Ponto de montagem invalido '%s'", mountpoint);
        return -1;
    }

    char clean_part[64];
    strncpy(clean_part, partition_path, sizeof(clean_part) - 1);
    clean_part[sizeof(clean_part) - 1] = '\0';
    int clen = strlen(clean_part);
    if (clen > 0 && clean_part[clen - 1] == '/')
        clean_part[clen - 1] = '\0';

    /* Se o mesmo alvo já estiver montado neste ponto, sucesso imediato */
    if (s_pfs_mounted[idx] && strcmp(s_pfs_target[idx], clean_part) == 0)
        return 0;

    /* Desmonta partição anterior se este ponto específico estiver ocupado */
    if (s_pfs_mounted[idx]) {
        hdd_manager_umount(mountpoint);
    }

    iop_mod_lock();
    int ret = fileXioMount(mountpoint, clean_part, FIO_MT_RDWR);
    iop_mod_unlock();

    if (ret >= 0) {
        s_pfs_mounted[idx] = 1;
        snprintf(s_pfs_target[idx], sizeof(s_pfs_target[idx]), "%s", clean_part);
        log_info("HDD: montado '%s' em '%s' (ret=%d)", clean_part, mountpoint, ret);
        return 0;
    }

    s_pfs_mounted[idx] = 0;
    s_pfs_target[idx][0] = '\0';
    log_warn("HDD: falha ao montar '%s' em '%s' (ret=%d)", clean_part, mountpoint, ret);
    return -1;
}

static void hdd_worker_thread(void *arg)
{
    (void)arg;
    log_info("HDD: [Worker] Thread de carga assincrona iniciada");
    clock_t t_start = clock();

    /* 1. Garante inicialização do hardware de expansão DEV9 */
    if (dev9_ensure_loaded() != 0) {
        log_warn("HDD: DEV9 indisponivel - Abortando carga do HDD");
        s_state = HDD_STATE_ERROR;
        return;
    }

    /* 2. Carrega driver de baixo nível ps2atad.irx */
    iop_mod_lock();
    if (__ps2atad_id < 0) {
        clock_t ta0 = clock();
        __ps2atad_id = SifExecModuleBuffer(ps2atad_irx, size_ps2atad_irx, 0, NULL, &__ps2atad_ret);
        clock_t ta1 = clock();
        log_info("HDD: ps2atad carregado: id=%d ret=%d (%u ms)",
                 __ps2atad_id, __ps2atad_ret, (unsigned)(((u64)(ta1 - ta0)) * 1000 / CLOCKS_PER_SEC));
        if (__ps2atad_id <= 0 || __ps2atad_ret == 1) {
            iop_mod_unlock();
            log_error("HDD: Falha critica ao carregar ps2atad.irx");
            s_state = HDD_STATE_ERROR;
            return;
        }
    }
    iop_mod_unlock();

    /* 3. Carrega driver de particionamento APA ps2hdd.irx com argumentos (-o 4 -n 20) */
    iop_mod_lock();
    if (__ps2hdd_id < 0) {
        clock_t th0 = clock();
        __ps2hdd_id = SifExecModuleBuffer(ps2hdd_irx, size_ps2hdd_irx, sizeof(hdd_args), hdd_args, &__ps2hdd_ret);
        clock_t th1 = clock();
        log_info("HDD: ps2hdd carregado: id=%d ret=%d (%u ms, args_len=%d)",
                 __ps2hdd_id, __ps2hdd_ret, (unsigned)(((u64)(th1 - th0)) * 1000 / CLOCKS_PER_SEC),
                 (int)sizeof(hdd_args));
        if (__ps2hdd_id <= 0 || __ps2hdd_ret == 1) {
            iop_mod_unlock();
            log_error("HDD: Falha critica ao carregar ps2hdd.irx");
            s_state = HDD_STATE_ERROR;
            return;
        }
    }
    iop_mod_unlock();

    /* 4. Polling do dispositivo hdd0: (8 tentativas x 250ms) */
    int poll_ok = 0;
    for (int retry = 0; retry < 8; retry++) {
        iop_mod_lock();
        int fd = fileXioDopen("hdd0:");
        if (fd >= 0) {
            fileXioDclose(fd);
            iop_mod_unlock();
            poll_ok = 1;
            log_info("HDD: Polling fileXioDopen(\"hdd0:\") bem-sucedido na tentativa %d", retry + 1);
            break;
        }
        iop_mod_unlock();
        usleep(250000); /* 250ms */
    }
    if (!poll_ok) {
        log_warn("HDD: Timeout aguardando hdd0: responder ao dopen");
        s_state = HDD_STATE_ERROR;
        return;
    }

    /* 5. Checagem de presença física do disco e formatação APA via devctl HDIOC_STATUS */
    iop_mod_lock();
    clock_t tp0 = clock();
    int present = hddCheckPresent();
    clock_t tp1 = clock();
    log_info("HDD: hddCheckPresent retornou %d em %u ms",
             present, (unsigned)(((u64)(tp1 - tp0)) * 1000 / CLOCKS_PER_SEC));

    if (present != 0) {
        log_info("HDD: Nenhum disco ATA detectado (hddCheckPresent=%d -> NO_DISK)", present);
        s_hdd_present = 0;
        s_hdd_formatted = 0;
        s_state = HDD_STATE_NO_DISK;
        iop_mod_unlock();
        /* O console sem HD chegou ate a mensagem (doc itens_correcao_1.0.90.md, item 5): esta linha diz que a
         * tarefa terminou e soltou o IOP */
        log_info("HDD: [Worker] fim sem disco; IOP liberado");
        return;
    }
    s_hdd_present = 1;

    clock_t tf0 = clock();
    int formatted = hddCheckFormatted();
    clock_t tf1 = clock();
    log_info("HDD: hddCheckFormatted retornou %d em %u ms",
             formatted, (unsigned)(((u64)(tf1 - tf0)) * 1000 / CLOCKS_PER_SEC));

    if (formatted != 0) {
        log_warn("HDD: Disco ATA detectado mas NAO formatado no padrao APA (hddCheckFormatted=%d)", formatted);
        s_hdd_formatted = 0;
        s_state = HDD_STATE_UNFORMATTED;
        iop_mod_unlock();
        return;
    }
    iop_mod_unlock();

    /* 6. Validação do Setor 0 (LBA 0) via HDIOC_READSECTOR (<hdd-ioctl.h>) com polling */
    u8 sec0_buf[512] __attribute__((aligned(64)));
    memset(sec0_buf, 0, sizeof(sec0_buf));
    hddAtaTransfer_t ata_req;
    memset(&ata_req, 0, sizeof(ata_req));
    ata_req.lba = 0;
    ata_req.size = 1;

    int rsec = -1;
    for (int retry = 0; retry < 4; retry++) {
        iop_mod_lock();
        rsec = fileXioDevctl("hdd0:", HDIOC_READSECTOR, &ata_req, sizeof(hddAtaTransfer_t), sec0_buf, sizeof(sec0_buf));
        iop_mod_unlock();
        if (rsec == 0)
            break;
        usleep(100000); /* 100ms */
    }

    if (rsec == 0) {
        if (memcmp(sec0_buf + 4, "APA\0", 4) == 0) {
            log_info("HDD: Assinatura APA confirmada no setor 0 (LBA 0)");
            s_hdd_formatted = 1;
        } else {
            log_warn("HDD: Setor 0 lido mas magic APA incorreto (0x%02X%02X%02X%02X) - NAO CONFIRMADO",
                     sec0_buf[4], sec0_buf[5], sec0_buf[6], sec0_buf[7]);
            s_hdd_formatted = 0;
            s_state = HDD_STATE_UNFORMATTED;
            return;
        }
    } else {
        log_warn("HDD: Falha no ioctl HDIOC_READSECTOR (ret=%d) - NAO CONFIRMADO", rsec);
        s_hdd_formatted = 0;
        s_state = HDD_STATE_UNFORMATTED;
        return;
    }

    /* 7. Carrega driver de sistema de arquivos ps2fs.irx (-m 4 -o 10 -n 40) */
    iop_mod_lock();
    if (__ps2fs_id < 0) {
        clock_t tfs0 = clock();
        __ps2fs_id = SifExecModuleBuffer(ps2fs_irx, size_ps2fs_irx, sizeof(fs_args), fs_args, &__ps2fs_ret);
        clock_t tfs1 = clock();
        log_info("HDD: ps2fs carregado: id=%d ret=%d (%u ms, args_len=%d)",
                 __ps2fs_id, __ps2fs_ret, (unsigned)(((u64)(tfs1 - tfs0)) * 1000 / CLOCKS_PER_SEC),
                 (int)sizeof(fs_args));
        if (__ps2fs_id <= 0 || __ps2fs_ret == 1) {
            iop_mod_unlock();
            log_error("HDD: Falha critica ao carregar ps2fs.irx");
            s_state = HDD_STATE_ERROR;
            return;
        }
    }
    iop_mod_unlock();

    /* 8. Auto-monta partições comuns (+OPL em pfs1:, __common em pfs0:) */
    mount_internal("pfs1:", "hdd0:+OPL");
    mount_internal("pfs0:", "hdd0:__common");

    clock_t t_end = clock();
    log_info("HDD: Carga concluida com sucesso em %u ms. Estado: READY",
             (unsigned)(((u64)(t_end - t_start)) * 1000 / CLOCKS_PER_SEC));

    s_state = HDD_STATE_READY;
}

void hdd_manager_init(void)
{
    s_state = HDD_STATE_IDLE;
    s_hdd_present = 0;
    s_hdd_formatted = 0;
    for (int i = 0; i < 4; i++) {
        s_pfs_mounted[i] = 0;
        s_pfs_target[i][0] = '\0';
    }
    s_thread_id = -1;
    log_info("HDD: gerenciador inicializado em modo IDLE (Lazy Load)");
}

void hdd_manager_request_load(void)
{
    LauncherConfig *cfg = ini_get();
    if (cfg && cfg->hdd_mode == HDD_MODE_OFF) {
        log_info("HDD: Carga sob demanda do usuario - ativando modo MANUAL");
        cfg->hdd_mode = HDD_MODE_MANUAL;
        cfg->hdd_enabled = 1;
    }

    /* Se estava em NO_DISK ou ERROR, reseta para IDLE para permitir retry via [X] */
    if (s_state == HDD_STATE_NO_DISK || s_state == HDD_STATE_ERROR) {
        log_info("HDD: Resetando estado de %d para IDLE para nova tentativa", (int)s_state);
        s_state = HDD_STATE_IDLE;
    }

    if (s_state != HDD_STATE_IDLE)
        return;

    s_state = HDD_STATE_LOADING;

    if (s_thread_id >= 0) {
        DeleteThread(s_thread_id);
        s_thread_id = -1;
    }

    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = hdd_worker_thread;
    th.stack = s_hdd_stack;
    th.stack_size = sizeof(s_hdd_stack);
    th.gp_reg = &_gp;
    th.initial_priority = 0x4A; /* Prioridade cooperativa */

    s_thread_id = CreateThread(&th);
    if (s_thread_id >= 0) {
        StartThread(s_thread_id, NULL);
        log_info("HDD: Thread de carga criada (tid=%d)", s_thread_id);
    } else {
        log_error("HDD: Falha ao criar thread assincrona de HDD");
        s_state = HDD_STATE_ERROR;
    }
}

HddState hdd_manager_get_state(void)
{
    return s_state;
}

const char *hdd_manager_get_state_str(void)
{
    switch (s_state) {
    case HDD_STATE_IDLE:        return "Inativo (Aguardando demanda)";
    case HDD_STATE_LOADING:     return "Inicializando Drivers e Disco ATA...";
    case HDD_STATE_READY:       return "Pronto e Operacional";
    case HDD_STATE_NO_DISK:     return "Nenhum disco ATA conectado";
    case HDD_STATE_UNFORMATTED: return "Disco detectado mas nao formatado (APA)";
    case HDD_STATE_ERROR:       return "Falha de comunicacao com o disco ou DEV9";
    default:                    return "Desconhecido";
    }
}

int hdd_manager_wait_idle(int timeout_ms)
{
    if (timeout_ms <= 0 || timeout_ms > 20000) {
        timeout_ms = 20000;
    }

    int elapsed = 0;
    while (s_state == HDD_STATE_LOADING && elapsed < timeout_ms) {
        usleep(50000); /* 50ms */
        elapsed += 50;
    }

    return (s_state == HDD_STATE_LOADING) ? -1 : 0;
}

int hdd_manager_is_present(void)
{
    return s_hdd_present;
}

int hdd_manager_is_formatted(void)
{
    return s_hdd_formatted;
}

void hdd_manager_get_capacity(u32 *total_mb, u32 *free_mb)
{
    if (total_mb) *total_mb = 0;
    if (free_mb)  *free_mb = 0;

    if (s_state != HDD_STATE_READY)
        return;

    t_hddInfo info;
    memset(&info, 0, sizeof(info));
    hddGetInfo(&info);

    if (total_mb) *total_mb = info.hddSize;
    if (free_mb)  *free_mb = info.hddFree;
}

int hdd_manager_get_partitions(HddPartition *out_list, int max_entries)
{
    if (s_state != HDD_STATE_READY || !out_list || max_entries <= 0)
        return 0;

    iox_dirent_t dirEnt;
    int hddFd;

    iop_mod_lock();
    hddFd = fileXioDopen("hdd0:");
    if (hddFd < 0) {
        iop_mod_unlock();
        log_warn("HDD: erro ao abrir hdd0: para listar particoes (ret=%d)", hddFd);
        return 0;
    }

    int count = 0;
    while (fileXioDread(hddFd, &dirEnt) > 0) {
        /* Ignora fatias vazias */
        if (dirEnt.stat.mode == 0x0000)
            continue;

        /* Ignora MBR físico do APA (não é uma partição com arquivos) */
        if (strcmp(dirEnt.name, "__mbr") == 0)
            continue;

        u32 part_size_mb = (u32)(dirEnt.stat.size / 2048);

        /* Se já vimos essa partição, acumula o tamanho da fatia (sub-partição) */
        int found_idx = -1;
        for (int i = 0; i < count; i++) {
            if (strcmp(out_list[i].name, dirEnt.name) == 0) {
                found_idx = i;
                break;
            }
        }

        if (found_idx >= 0) {
            out_list[found_idx].size_mb += part_size_mb;
            continue;
        }

        if (count >= max_entries) {
            log_warn("HDD: limite de particoes alcancado no filer (%d)", max_entries);
            break;
        }

        HddPartition *p = &out_list[count];
        memset(p, 0, sizeof(*p));
        snprintf(p->name, sizeof(p->name), "%.*s", (int)sizeof(p->name) - 1, dirEnt.name);
        snprintf(p->full_path, sizeof(p->full_path), "hdd0:%.34s", dirEnt.name);
        p->size_mb = part_size_mb;
        p->free_mb = 0;
        p->used_mb = 0;
        p->formatted = 1;

        if (dirEnt.stat.mode == 0x0001 || strcmp(p->name, "__net") == 0 ||
            strcmp(p->name, "__system") == 0 || strcmp(p->name, "__sysconf") == 0) {
            p->type = PART_TYPE_SYSTEM;
            p->is_protected = 1;
        } else if (dirEnt.stat.mode == 0x1337 || strncmp(p->name, "PP.", 3) == 0) {
            p->type = PART_TYPE_HDL;
            p->is_protected = 0;
        } else {
            p->type = PART_TYPE_PFS;
            p->is_protected = (strcmp(p->name, "__common") == 0);
        }

        count++;
    }

    fileXioDclose(hddFd);
    iop_mod_unlock();

    /* Ordena as partições: partições de sistema primeiro (__), depois partições de usuário (+), alfabeticamente */
    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            int i_sys = (strncmp(out_list[i].name, "__", 2) == 0) ? 1 : 0;
            int j_sys = (strncmp(out_list[j].name, "__", 2) == 0) ? 1 : 0;
            int swap = 0;
            if (i_sys != j_sys) {
                if (j_sys > i_sys) swap = 1; /* Sistema primeiro */
            } else {
                if (strcasecmp(out_list[i].name, out_list[j].name) > 0) swap = 1;
            }
            if (swap) {
                HddPartition tmp = out_list[i];
                out_list[i] = out_list[j];
                out_list[j] = tmp;
            }
        }
    }

    log_info("HDD: %d particoes unicas e organizadas identificadas", count);
    return count;
}

int hdd_manager_scan_full(HddPartition *out_list, int max_entries, HddGlobalInfo *out_info)
{
    if (out_info) {
        memset(out_info, 0, sizeof(*out_info));
        out_info->connected = s_hdd_present;
        out_info->formatted = s_hdd_formatted;
    }

    if (s_state != HDD_STATE_READY || !out_list || max_entries <= 0)
        return 0;

    iop_mod_lock();
    u32 total_sectors = (u32)fileXioDevctl("hdd0:", HDIOC_TOTALSECTOR, NULL, 0, NULL, 0);
    u32 hdd_total_mb = total_sectors / 2048;

    int hddFd = fileXioDopen("hdd0:");
    if (hddFd < 0) {
        iop_mod_unlock();
        log_warn("HDD: erro ao abrir hdd0: para scan_full (ret=%d)", hddFd);
        return 0;
    }

    iox_dirent_t dirEnt;
    int count = 0;
    u32 total_used_mb = 0;

    while (fileXioDread(hddFd, &dirEnt) > 0) {
        /* Ignora fatias vazias */
        if (dirEnt.stat.mode == 0x0000)
            continue;

        u32 part_size_mb = (u32)(dirEnt.stat.size / 2048);
        total_used_mb += part_size_mb;

        /* Verifica se já vimos esse nome de partição antes (sub-partição / fatia extra) */
        int found_idx = -1;
        for (int i = 0; i < count; i++) {
            if (strcmp(out_list[i].name, dirEnt.name) == 0) {
                found_idx = i;
                break;
            }
        }

        if (found_idx >= 0) {
            out_list[found_idx].size_mb += part_size_mb;
            continue;
        }

        if (count >= max_entries) {
            log_warn("HDD: limite de particoes alcancado (%d)", max_entries);
            break;
        }

        HddPartition *p = &out_list[count];
        memset(p, 0, sizeof(*p));
        snprintf(p->name, sizeof(p->name), "%.*s", (int)sizeof(p->name) - 1, dirEnt.name);
        snprintf(p->full_path, sizeof(p->full_path), "hdd0:%.34s", dirEnt.name);
        p->size_mb = part_size_mb;
        p->free_mb = 0;
        p->used_mb = 0;

        /* Identificação do tipo */
        if (dirEnt.stat.mode == 0x0001 || strcmp(p->name, "__mbr") == 0 ||
            strcmp(p->name, "__net") == 0 || strcmp(p->name, "__system") == 0 ||
            strcmp(p->name, "__sysconf") == 0) {
            p->type = PART_TYPE_SYSTEM;
            p->is_protected = 1;
            p->formatted = 0;
        } else if (dirEnt.stat.mode == 0x1337 || strncmp(p->name, "PP.", 3) == 0) {
            p->type = PART_TYPE_HDL;
            p->is_protected = 0;
            p->formatted = 0;
        } else if (dirEnt.stat.mode == 0x0100 || p->name[0] == '+' || p->name[0] == '_') {
            p->type = PART_TYPE_PFS;
            p->formatted = 1;
            /* Protege __common de exclusão acidental */
            if (strcmp(p->name, "__common") == 0) {
                p->is_protected = 1;
            } else {
                p->is_protected = 0;
            }
        } else {
            p->type = PART_TYPE_OTHER;
            p->is_protected = 0;
            p->formatted = 0;
        }

        count++;
    }

    fileXioDclose(hddFd);

    /* Mede espaço livre para partições PFS montando temporariamente em pfs3: */
    for (int i = 0; i < count; i++) {
        if (out_list[i].type == PART_TYPE_PFS) {
            fileXioUmount("pfs3:");
            if (fileXioMount("pfs3:", out_list[i].full_path, FIO_MT_RDONLY) >= 0) {
                u32 zoneFree = (u32)fileXioDevctl("pfs3:", PDIOC_ZONEFREE, NULL, 0, NULL, 0);
                u32 zoneSize = (u32)fileXioDevctl("pfs3:", PDIOC_ZONESZ, NULL, 0, NULL, 0);
                if (zoneSize > 0) {
                    u64 free_bytes = (u64)zoneFree * (u64)zoneSize;
                    out_list[i].free_mb = (u32)(free_bytes / (1024 * 1024));
                    if (out_list[i].size_mb >= out_list[i].free_mb)
                        out_list[i].used_mb = out_list[i].size_mb - out_list[i].free_mb;
                    else
                        out_list[i].used_mb = 0;
                }
                fileXioUmount("pfs3:");
            }
        }
    }

    iop_mod_unlock();

    u32 free_space_mb = (hdd_total_mb > total_used_mb) ? (hdd_total_mb - total_used_mb) : 0;
    if (out_info) {
        out_info->connected = s_hdd_present;
        out_info->formatted = s_hdd_formatted;
        out_info->total_mb = hdd_total_mb;
        out_info->used_mb = total_used_mb;
        out_info->free_mb = free_space_mb;
        out_info->free_pct = (hdd_total_mb > 0) ? (int)((free_space_mb * 100) / hdd_total_mb) : 0;
        out_info->part_count = count;
    }

    log_info("HDD: scan_full: %d particoes, Total=%u MB, Usado=%u MB, Livre=%u MB (%d%%)",
             count, hdd_total_mb, total_used_mb, free_space_mb,
             (hdd_total_mb > 0) ? (int)((free_space_mb * 100) / hdd_total_mb) : 0);

    return count;
}

int hdd_manager_create_partition(const char *name, u32 size_mb)
{
    if (s_state != HDD_STATE_READY || !name || name[0] == '\0')
        return -1;

    char clean_name[PARTITION_NAME_LEN];
    /* Garante prefixo '+' se não começar com '+' ou '_' */
    if (name[0] != '+' && name[0] != '_') {
        snprintf(clean_name, sizeof(clean_name), "+%s", name);
    } else {
        strncpy(clean_name, name, sizeof(clean_name) - 1);
        clean_name[sizeof(clean_name) - 1] = '\0';
    }

    if (size_mb < 128) size_mb = 128;
    if (size_mb > 131072) size_mb = 131072; /* 128 GB */

    log_info("HDD: Criando particao '%s' com %u MB...", clean_name, size_mb);
    iop_mod_lock();
    int ret = hddMakeFilesystem(size_mb, clean_name, O_RDWR | O_CREAT);
    iop_mod_unlock();

    log_info("HDD: hddMakeFilesystem retornou %d", ret);
    return ret;
}

int hdd_manager_remove_partition(const char *name)
{
    if (s_state != HDD_STATE_READY || !name || name[0] == '\0')
        return -1;

    /* Proteção estrita contra remoção de partições de sistema */
    if (strcmp(name, "__mbr") == 0 || strcmp(name, "__net") == 0 ||
        strcmp(name, "__system") == 0 || strcmp(name, "__sysconf") == 0 ||
        strcmp(name, "__common") == 0) {
        log_warn("HDD: Tentativa bloqueada de remover particao de sistema '%s'", name);
        return -2;
    }

    char target[64];
    if (strncmp(name, "hdd0:", 5) == 0) {
        strncpy(target, name, sizeof(target) - 1);
    } else {
        snprintf(target, sizeof(target), "hdd0:%s", name);
    }
    target[sizeof(target) - 1] = '\0';

    log_info("HDD: Removendo particao '%s'...", target);
    iop_mod_lock();
    /* Desmonta caso esteja montada */
    for (int i = 0; i < 4; i++) {
        if (s_pfs_mounted[i] && strcmp(s_pfs_target[i], target) == 0) {
            char mp[8];
            snprintf(mp, sizeof(mp), "pfs%d:", i);
            fileXioUmount(mp);
            s_pfs_mounted[i] = 0;
            s_pfs_target[i][0] = '\0';
        }
    }
    int ret = fileXioRemove(target);
    iop_mod_unlock();

    log_info("HDD: fileXioRemove retornou %d", ret);
    return ret;
}

int hdd_manager_rename_partition(const char *old_name, const char *new_name)
{
    if (s_state != HDD_STATE_READY || !old_name || !new_name || !old_name[0] || !new_name[0])
        return -1;

    if (strcmp(old_name, "__mbr") == 0 || strcmp(old_name, "__net") == 0 ||
        strcmp(old_name, "__system") == 0 || strcmp(old_name, "__sysconf") == 0 ||
        strcmp(old_name, "__common") == 0) {
        log_warn("HDD: Tentativa bloqueada de renomear particao de sistema '%s'", old_name);
        return -2;
    }

    char in_path[64], out_path[64];
    if (strncmp(old_name, "hdd0:", 5) == 0)
        snprintf(in_path, sizeof(in_path), "%s", old_name);
    else
        snprintf(in_path, sizeof(in_path), "hdd0:%s", old_name);

    char clean_new[PARTITION_NAME_LEN];
    if (new_name[0] != '+' && new_name[0] != '_' && old_name[0] == '+') {
        snprintf(clean_new, sizeof(clean_new), "+%s", new_name);
    } else {
        strncpy(clean_new, new_name, sizeof(clean_new) - 1);
        clean_new[sizeof(clean_new) - 1] = '\0';
    }

    snprintf(out_path, sizeof(out_path), "hdd0:%s", clean_new);

    log_info("HDD: Renomeando '%s' para '%s'...", in_path, out_path);
    iop_mod_lock();
    int ret = fileXioRename(in_path, out_path);
    iop_mod_unlock();

    log_info("HDD: fileXioRename retornou %d", ret);
    return ret;
}

int hdd_manager_expand_partition(const char *name, u32 extra_mb)
{
    if (s_state != HDD_STATE_READY || !name || extra_mb == 0)
        return -1;

    char target[64];
    if (strncmp(name, "hdd0:", 5) == 0)
        snprintf(target, sizeof(target), "%s", name);
    else
        snprintf(target, sizeof(target), "hdd0:%s", name);

    t_hddFilesystem hddFs[MAX_HDD_PARTITIONS];
    memset(hddFs, 0, sizeof(hddFs));

    iop_mod_lock();
    int count = hddGetFilesystemList(hddFs, MAX_HDD_PARTITIONS);
    int ret = -1;
    for (int i = 0; i < count; i++) {
        if (strcmp(hddFs[i].filename, target) == 0) {
            ret = hddExpandFilesystem(&hddFs[i], extra_mb);
            break;
        }
    }
    iop_mod_unlock();

    log_info("HDD: hddExpandFilesystem de %u MB para '%s' retornou %d", extra_mb, target, ret);
    return ret;
}

int hdd_manager_format_disk(void)
{
    log_info("HDD: Iniciando formatacao completa APA do disco...");
    iop_mod_lock();
    for (int i = 0; i < 4; i++) {
        if (s_pfs_mounted[i]) {
            char mp[8];
            snprintf(mp, sizeof(mp), "pfs%d:", i);
            fileXioUmount(mp);
            s_pfs_mounted[i] = 0;
            s_pfs_target[i][0] = '\0';
        }
    }
    int ret = hddFormat();
    iop_mod_unlock();

    log_info("HDD: hddFormat retornou %d", ret);
    if (ret == 0) {
        s_hdd_formatted = 1;
        s_state = HDD_STATE_READY;
        /* Remonta partições básicas */
        mount_internal("pfs1:", "hdd0:+OPL");
        mount_internal("pfs0:", "hdd0:__common");
    }
    return ret;
}

int hdd_manager_mount(const char *mountpoint, const char *partition_path)
{
    /* Montagem pública somente se o subsistema estiver pronto */
    if (s_state != HDD_STATE_READY) {
        log_warn("HDD: Tentativa de montar '%s' com HDD em estado %d (%s)",
                 partition_path, (int)s_state, hdd_manager_get_state_str());
        return -1;
    }

    return mount_internal(mountpoint, partition_path);
}

const char *hdd_manager_mounted_at(const char *mountpoint)
{
    int idx = get_pfs_index(mountpoint);
    return (idx >= 0 && s_pfs_mounted[idx]) ? s_pfs_target[idx] : "";
}

int hdd_manager_umount(const char *mountpoint)
{
    if (!mountpoint)
        return -1;

    int idx = get_pfs_index(mountpoint);

    iop_mod_lock();
    int ret = fileXioUmount(mountpoint);
    iop_mod_unlock();

    if (idx >= 0) {
        s_pfs_mounted[idx] = 0;
        s_pfs_target[idx][0] = '\0';
    }

    log_info("HDD: desmontado '%s' (ret=%d)", mountpoint, ret);
    return ret;
}

void hdd_manager_shutdown(void)
{
    log_info("HDD: Solicitando shutdown do subsistema...");

    if (hdd_manager_wait_idle(20000) != 0) {
        log_warn("HDD: Timeout aguardando thread de carga. Abortando deinit_hdd_driver por seguranca.");
        return;
    }

    if (s_state == HDD_STATE_READY) {
        if (s_pfs_mounted[3]) hdd_manager_umount("pfs3:");
        if (s_pfs_mounted[2]) hdd_manager_umount("pfs2:");
        if (s_pfs_mounted[1]) hdd_manager_umount("pfs1:");
        if (s_pfs_mounted[0]) hdd_manager_umount("pfs0:");

        iop_mod_lock();
        deinit_hdd_driver(false);
        iop_mod_unlock();
        log_info("HDD: deinit_hdd_driver executado com sucesso");
    }

    s_state = HDD_STATE_IDLE;
    s_hdd_present = 0;
    s_hdd_formatted = 0;
    log_info("HDD: subsistema desligado com seguranca");
}
