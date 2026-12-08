#define NEWLIB_PORT_AWARE
#include "irx/irx_modules.h"
#include "util/log.h"

#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <ps2_fileXio_driver.h>
#include <ps2_dev9_driver.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <fileXio_rpc.h>
#include <usbhdfsd-common.h>

extern char g_boot_path[256];

static int is_running_on_pcsx2(void)
{
    if (strncmp(g_boot_path, "host:", 5) == 0 || strncmp(g_boot_path, "host0:", 6) == 0)
        return 1;

    DIR *d = opendir("host:/");
    if (!d) d = opendir("host:");
    if (d) {
        closedir(d);
        return 1;
    }
    int fd = open("host:launcher.elf", O_RDONLY);
    if (fd >= 0) {
        close(fd);
        return 1;
    }
    return 0;
}

/* Semáforo global único para sincronização de cargas de IRX no IOP */
static int s_iop_mod_sema = -1;
static int s_dev9_loaded = 0;
static int s_mx4sio_loaded = 0;
static int s_mmce_loaded = 0;
static int s_mx4sio_tried = 0; /* driver recusou ficar residente: nao tenta de novo */
static unsigned int s_mx4sio_mask = 0;

void iop_mod_lock(void)
{
    if (s_iop_mod_sema >= 0) {
        WaitSema(s_iop_mod_sema);
    }
}

void iop_mod_unlock(void)
{
    if (s_iop_mod_sema >= 0) {
        SignalSema(s_iop_mod_sema);
    }
}

int dev9_ensure_loaded(void)
{
    if (s_dev9_loaded)
        return 0;

    iop_mod_lock();
    if (!s_dev9_loaded) {
        clock_t t0 = clock();
        log_info("DEV9: Carregando driver via init_dev9_driver()...");
        enum DEV9_INIT_STATUS st = init_dev9_driver();
        clock_t t1 = clock();
        unsigned elapsed_ms = (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC);

        if (st == DEV9_INIT_STATUS_OK) {
            s_dev9_loaded = 1;
            log_info("DEV9: Inicializado com sucesso em %u ms (status=%d)", elapsed_ms, (int)st);
        } else {
            log_warn("DEV9: Falha ao carregar em %u ms (status=%d)", elapsed_ms, (int)st);
        }
    }
    iop_mod_unlock();

    return s_dev9_loaded ? 0 : -1;
}

/* Le o nome do driver BDM de uma unidade massN: ja montada ("usb", "sdc" = MX4SIO, "ata"...).
 * So e chamado depois de opendir ter funcionado: com o volume montado, o ioctl2 e seguro (OPL). */
static int mass_unit_driver(int unit, char *name, int len)
{
    char path[16];
    name[0] = 0;
    snprintf(path, sizeof(path), "mass%d:/", unit);
    int fd = fileXioDopen(path);
    if (fd < 0)
        return -1;
    int r = fileXioIoctl2(fd, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, name, len - 1);
    fileXioDclose(fd);
    name[len - 1] = 0;
    return (r >= 0 && name[0]) ? 0 : -1;
}

/* Unidades massN: com driver MX4SIO; *named recebe as unidades cujo driver foi identificado */
static unsigned int probe_mx4sio_by_driver(unsigned int mounted, unsigned int *named)
{
    unsigned int mask = 0;
    *named = 0;
    for (int i = 0; i < 4; i++) {
        char drv[16];
        if (!(mounted & (1u << i)) || mass_unit_driver(i, drv, sizeof(drv)) < 0)
            continue;
        *named |= (1u << i);
        if (strcmp(drv, "sdc") == 0 || strcmp(drv, "mx4sio") == 0)
            mask |= (1u << i);
    }
    return mask;
}

static unsigned int probe_mass_mask(void)
{
    unsigned int mask = 0;
    for (int i = 0; i < 4; i++) {
        char path[16];
        snprintf(path, sizeof(path), "mass%d:/", i);
        DIR *d = opendir(path);
        if (!d) {
            snprintf(path, sizeof(path), "mass%d:", i);
            d = opendir(path);
        }
        if (d) {
            closedir(d);
            mask |= (1u << i);
        }
    }
    return mask;
}

int mx4sio_is_mass_unit(int unit)
{
    if (unit < 0 || unit > 3)
        return 0;
    return (s_mx4sio_mask & (1u << unit)) ? 1 : 0;
}

int mx4sio_get_unit(void)
{
    for (int i = 0; i < 4; i++) {
        if (s_mx4sio_mask & (1u << i))
            return i;
    }
    return -1;
}

int mmce_is_loaded(void)
{
    return s_mmce_loaded;
}

int mmce_ensure_loaded(void)
{
    if (s_mmce_loaded)
        return 0;

    if (is_running_on_pcsx2()) {
        log_info("MMCE: PCSX2 detectado - ignorando carga de mmceman");
        return -1;
    }

    if (s_mx4sio_loaded) {
        log_warn("MMCE: Conflito SIO2 - mx4sio_bd ja esta ativo neste boot");
        return -1;
    }

    int loaded_now = 0;
    iop_mod_lock();
    if (!s_mmce_loaded && !s_mx4sio_loaded) {
        clock_t t0 = clock();
        int ret = 0;
        int id = SifExecModuleBuffer(mmceman_irx, size_mmceman_irx, 0, NULL, &ret);
        clock_t t1 = clock();
        unsigned elapsed_ms = (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC);
        log_info("MMCEMAN carregado: id=%d ret=%d (%u ms)", id, ret, elapsed_ms);
        if (id >= 0 && ret != 1) {
            s_mmce_loaded = 1;
            loaded_now = 1;
        }
    }
    iop_mod_unlock();

    if (loaded_now) {
        for (int retry = 0; retry < 6; retry++) {
            DIR *d = opendir("mmce0:/");
            if (!d) d = opendir("mmce1:/");
            if (d) {
                closedir(d);
                log_info("MMCE: Montado na tentativa %d (%d ms)", retry + 1, (retry + 1) * 100);
                break;
            }
            usleep(100000);
        }
    }

    return s_mmce_loaded ? 0 : -1;
}

int mx4sio_ensure_loaded(void)
{
    if (s_mx4sio_loaded)
        return 0;
    if (s_mx4sio_tried)
        return -1;

    if (is_running_on_pcsx2()) {
        log_info("MX4SIO: PCSX2 detectado - ignorando carga para evitar deadlock de SIO2 SPI");
        return -1;
    }

    if (s_mmce_loaded) {
        log_warn("MX4SIO: Conflito SIO2 - mmceman ja esta ativo neste boot");
        return -1;
    }

    unsigned int before = probe_mass_mask();
    int loaded_now = 0;

    iop_mod_lock();
    if (!s_mx4sio_loaded) {
        clock_t t0 = clock();
        int ret = 0;
        int id = SifExecModuleBuffer(mx4sio_bd_irx, size_mx4sio_bd_irx, 0, NULL, &ret);
        clock_t t1 = clock();
        unsigned elapsed_ms = (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC);
        log_info("MX4SIO-BD carregado: id=%d ret=%d (%u ms)", id, ret, elapsed_ms);
        if (id >= 0 && ret != 1) { /* ret 1 = NO_RESIDENT_END: o modulo se descarregou */
            s_mx4sio_loaded = 1;
            loaded_now = 1;
        } else {
            s_mx4sio_tried = 1;
            log_warn("MX4SIO: driver nao ficou residente (id=%d ret=%d)", id, ret);
        }
    }
    iop_mod_unlock();

    if (loaded_now) {
        /* Aguarda montagem assíncrona do cartão SD no bdmfs_fatfs (máx. 800 ms) */
        for (int retry = 0; retry < 8; retry++) {
            unsigned int after = probe_mass_mask();
            unsigned int named = 0;
            unsigned int sdc = probe_mx4sio_by_driver(after, &named);
            /* Preferencia: nome do driver ("sdc"). So sem nome usa "unidade nova", que confundiria
             * um pendrive USB montado com atraso durante esta espera com o MX4SIO. */
            unsigned int new_units = named ? sdc : (after & ~before);
            if (new_units) {
                s_mx4sio_mask |= new_units;
                log_info("MX4SIO: Montado na tentativa %d (%d ms) - unit=mass%d:",
                         retry + 1, (retry + 1) * 100, mx4sio_get_unit());
                break;
            }
            usleep(100000); /* 100ms */
        }
        if (s_mx4sio_mask == 0) {
            log_info("MX4SIO: Driver ativo, nenhum cartao SD detectado no Slot 2");
        }
    }

    return s_mx4sio_loaded ? 0 : -1;
}

void init_ps2_hardware_pre(void)
{
    clock_t t_start = clock();

    /* 1. Inicializa o SIF RPC */
    sceSifInitRpc(0);

    /* Em hardware real (fora de host:/PCSX2), reseta o IOP para limpar IRXs antigos do loader
     * (ex.: rom0:SIO2MAN do wLaunchELF/Fortuna) e permitir carregar freesio2 (sio2man_irx) para MX4SIO. */
    int did_iop_reset = 0;
    if (strncmp(g_boot_path, "host", 4) != 0) {
        while (!SifIopReset("", 0)) {}
        while (!SifIopSync()) {}
        sceSifInitRpc(0);
        did_iop_reset = 1;
    }

    /* 2. Inicializa o Heap do IOP (alocação de buffers para SifExecModuleBuffer) */
    SifInitIopHeap();

    /* 3. Inicializa o RPC de carregamento de módulos */
    SifLoadFileInit();

    /* 4. Patches SBV para permitir carregar módulos IRX da memória (LMB) */
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    /* 5. Cria semáforo único do EE para serializar chamadas de carga no IOP */
    if (s_iop_mod_sema < 0) {
        ee_sema_t sema;
        memset(&sema, 0, sizeof(sema));
        sema.init_count = 1;
        sema.max_count = 1;
        s_iop_mod_sema = CreateSema(&sema);
        log_info("IOP: Semaforo de modulos criado (id=%d)", s_iop_mod_sema);
    }

    /* 6. Módulos SIO2, Memory Card e PADMAN */
    if (did_iop_reset) {
        /* Depois do reset nada da ROM esta carregado: se o sio2man embutido falhar, usa os modulos
         * X* da BIOS (mesmo protocolo da libpad usada aqui), senao ficariamos sem controle e sem MC. */
        int ret = 0;
        int id = SifExecModuleBuffer(sio2man_irx, size_sio2man_irx, 0, NULL, &ret);
        if (id < 0 || ret == 1) {
            printf("IOP: sio2man embutido falhou (id=%d ret=%d) - usando rom0:X*\n", id, ret);
            SifLoadModule("rom0:XSIO2MAN", 0, NULL);
            SifLoadModule("rom0:XMCMAN", 0, NULL);
            SifLoadModule("rom0:XMCSERV", 0, NULL);
            SifLoadModule("rom0:XPADMAN", 0, NULL);
        } else {
            id = SifExecModuleBuffer(mcman_irx, size_mcman_irx, 0, NULL, &ret);
            if (id < 0 || ret == 1) printf("IOP: mcman falhou (id=%d ret=%d)\n", id, ret);
            id = SifExecModuleBuffer(mcserv_irx, size_mcserv_irx, 0, NULL, &ret);
            if (id < 0 || ret == 1) printf("IOP: mcserv falhou (id=%d ret=%d)\n", id, ret);
            id = SifExecModuleBuffer(padman_irx, size_padman_irx, 0, NULL, &ret);
            if (id < 0 || ret == 1) printf("IOP: padman falhou (id=%d ret=%d)\n", id, ret);
        }
    } else {
        SifLoadModule("rom0:SIO2MAN", 0, NULL);
        SifLoadModule("rom0:MCMAN", 0, NULL);
        SifLoadModule("rom0:MCSERV", 0, NULL);
        SifLoadModule("rom0:PADMAN", 0, NULL);
    }

    /* 7. Inicializa o fileXio / iomanX de forma limpa no boot */
    clock_t fx0 = clock();
    enum FILEXIO_INIT_STATUS fx_st = init_fileXio_driver();
    clock_t fx1 = clock();
    log_info("fileXio: init_fileXio_driver status=%d (%u ms)",
             (int)fx_st, (unsigned)((fx1 - fx0) * 1000 / CLOCKS_PER_SEC));

    clock_t t_end = clock();
    log_info("BOOT: init_ps2_hardware_pre concluido em %u ms",
             (unsigned)((t_end - t_start) * 1000 / CLOCKS_PER_SEC));
}

void init_ps2_hardware_bdm(void)
{
    log_info("Inicializando subsistema BDM e armazenamento USB...");

    iop_mod_lock();

    clock_t t_total0 = clock();
    int ret = 0;
    int id;
    clock_t t0, t1;

    /* 1. BDM Core */
    t0 = clock();
    id = SifExecModuleBuffer(ps2_bdm_irx, size_ps2_bdm_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("BDM Core carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 2. FatFS */
    t0 = clock();
    id = SifExecModuleBuffer(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("BDM FatFS carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 3. USBD Stack e Mass Driver */
    t0 = clock();
    id = SifExecModuleBuffer(usbd_irx, size_usbd_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("USBD carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    t0 = clock();
    id = SifExecModuleBuffer(usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("USBMASS-BD carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 3b. DS34USB Menu Pad Driver */
    t0 = clock();
    id = SifExecModuleBuffer(ds34usb_irx, size_ds34usb_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("DS34USB carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 4. MX4SIO Driver: desacoplado do boot inicial!
     * Carregado sob demanda via mx4sio_ensure_loaded() quando o usuário acessar
     * o dispositivo MX4SIO (mass1:) no Gerenciador de Arquivos.
     */

    clock_t t_total1 = clock();
    log_info("BDM: Modulos de armazenamento USB carregados em %u ms",
             (unsigned)((t_total1 - t_total0) * 1000 / CLOCKS_PER_SEC));

    /* Libera o semáforo de módulos antes de aguardar a enumeração de disco */
    iop_mod_unlock();

    /* 4. Aguarda a enumeração e montagem assíncrona do USB no IOP */
    for (int retry = 0; retry < 20; retry++) {
        DIR *d = opendir("mass0:/");
        if (!d) d = opendir("mass:/");
        if (d) {
            closedir(d);
            log_info("BDM: Dispositivo USB detectado e montado com sucesso na tentativa %d (%d ms)",
                     retry + 1, (retry + 1) * 100);
            break;
        }
        usleep(100000); /* 100ms */
    }
    /* 5. Se o launcher iniciou a partir de mmce0:/mmce1:, carrega mmceman antes do launcher.ini */
    if (strncmp(g_boot_path, "mmce", 4) == 0) {
        mmce_ensure_loaded();
    }
    /* MX4SIO é carregado após o vídeo iniciar (em games_scan_quick / filer) */
}
