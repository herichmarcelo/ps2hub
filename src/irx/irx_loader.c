#include "irx/irx_modules.h"
#include "util/log.h"

#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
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

int mx4sio_ensure_loaded(void)
{
    if (s_mx4sio_loaded)
        return 0;

    if (is_running_on_pcsx2()) {
        log_info("MX4SIO: PCSX2 detectado - ignorando carga para evitar deadlock de SIO2 SPI");
        return -1;
    }

    iop_mod_lock();
    if (!s_mx4sio_loaded) {
        clock_t t0 = clock();
        int ret = 0;
        int id = SifExecModuleBuffer(mx4sio_bd_irx, size_mx4sio_bd_irx, 0, NULL, &ret);
        clock_t t1 = clock();
        unsigned elapsed_ms = (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC);
        log_info("MX4SIO-BD carregado sob demanda: id=%d ret=%d (%u ms)", id, ret, elapsed_ms);
        s_mx4sio_loaded = 1;
    }
    iop_mod_unlock();

    return 0;
}

void init_ps2_hardware_pre(void)
{
    clock_t t_start = clock();

    /* 1. Inicializa o SIF RPC */
    sceSifInitRpc(0);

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

    /* 6. Módulos ROM da BIOS (SIO2 e Memory Card + PADMAN) */
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL);
    SifLoadModule("rom0:MCSERV", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);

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

    /* 5. Aguarda a enumeração e montagem assíncrona do USB no IOP */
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
}
