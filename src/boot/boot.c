/*
 * boot.c — PS2 HUB Boot Forwarder / Stub para Memory Card (mc0:/BOOT/BOOT.ELF)
 *
 * Binário ultraleve (~100 KB) destinado à partição de inicialização do Memory Card.
 * Permite que o atalho IGR do Neutrino (L1+L2+R1+R2+START+SELECT) e o FMCB/OpenTuna
 * reiniciem o console diretamente no PS2 HUB principal (launcher.elf no USB, MX4SIO, MMCE ou Memory Card).
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <debug.h>
#include <dirent.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <ps2_fileXio_driver.h>

#include "loader.h"

/* Módulos SIO2/MC/BDM/MX4SIO/MMCE incorporados */
extern unsigned char sio2man_irx[];
extern unsigned int  size_sio2man_irx;
extern unsigned char mcman_irx[];
extern unsigned int  size_mcman_irx;
extern unsigned char mcserv_irx[];
extern unsigned int  size_mcserv_irx;
extern unsigned char ps2_bdm_irx[];
extern unsigned int  size_ps2_bdm_irx;
extern unsigned char bdmfs_fatfs_irx[];
extern unsigned int  size_bdmfs_fatfs_irx;
extern unsigned char usbd_irx[];
extern unsigned int  size_usbd_irx;
extern unsigned char usbmass_bd_irx[];
extern unsigned int  size_usbmass_bd_irx;
extern unsigned char mx4sio_bd_irx[];
extern unsigned int  size_mx4sio_bd_irx;
extern unsigned char mmceman_irx[];
extern unsigned int  size_mmceman_irx;

static const char *s_candidates[] = {
    "mass:/launcher.elf",
    "mass0:/launcher.elf",
    "mass1:/launcher.elf",
    "mass2:/launcher.elf",
    "mass:/PS2HUB/launcher.elf",
    "mass0:/PS2HUB/launcher.elf",
    "mass1:/PS2HUB/launcher.elf",
    "mass2:/PS2HUB/launcher.elf",
    "mmce0:/launcher.elf",
    "mmce0:/PS2HUB/launcher.elf",
    "mmce1:/launcher.elf",
    "mmce1:/PS2HUB/launcher.elf",
    "mc0:/PS2HUB/launcher.elf",
    "mc1:/PS2HUB/launcher.elf",
    /* HDD interno nao e procurado: o BOOT.ELF nao carrega dev9/atad/hdd/pfs e "hdd0:+PART/arq"
     * nao e um caminho valido (seria preciso montar a particao em pfs0:). */
#ifdef DEBUG_BUILD
    "host:debug/launcher.elf",
#endif
    "host:launcher.elf",
    NULL
};

static void init_boot_hardware(int use_mmce, int is_host)
{
    int ret = 0;

    /* 1. Inicializa chamadas RPC do SIF e reseta IOP em hardware real */
    sceSifInitRpc(0);
    if (!is_host) {
        while (!SifIopReset("", 0)) {}
        while (!SifIopSync()) {}
        sceSifInitRpc(0);
    }

    SifInitIopHeap();
    SifLoadFileInit();

    /* 2. Patches SBV para carga de módulos em buffer de memória */
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    /* 3. Módulos SIO2 (freesio2 em hardware real) + MC */
    if (!is_host) {
        SifExecModuleBuffer(sio2man_irx, size_sio2man_irx, 0, NULL, &ret);
        SifExecModuleBuffer(mcman_irx, size_mcman_irx, 0, NULL, &ret);
        SifExecModuleBuffer(mcserv_irx, size_mcserv_irx, 0, NULL, &ret);
    } else {
        SifLoadModule("rom0:SIO2MAN", 0, NULL);
        SifLoadModule("rom0:MCMAN", 0, NULL);
        SifLoadModule("rom0:MCSERV", 0, NULL);
    }

    /* 4. fileXio driver */
    init_fileXio_driver();

    /* 5. Módulos de disco USB BDM + MX4SIO ou MMCE */
    SifExecModuleBuffer(ps2_bdm_irx, size_ps2_bdm_irx, 0, NULL, &ret);
    SifExecModuleBuffer(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, 0, NULL, &ret);
    SifExecModuleBuffer(usbd_irx, size_usbd_irx, 0, NULL, &ret);
    SifExecModuleBuffer(usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL, &ret);
    if (!is_host) {
        if (use_mmce) {
            SifExecModuleBuffer(mmceman_irx, size_mmceman_irx, 0, NULL, &ret);
        } else {
            SifExecModuleBuffer(mx4sio_bd_irx, size_mx4sio_bd_irx, 0, NULL, &ret);
        }
    }
}

static const char *find_launcher(void)
{
    for (int i = 0; s_candidates[i]; i++) {
        FILE *f = fopen(s_candidates[i], "rb");
        if (f) {
            fclose(f);
            return s_candidates[i];
        }
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    int is_host = (argc > 0 && argv[0] && strncmp(argv[0], "host", 4) == 0);
    int boot_mmce = (argc > 0 && argv[0] && strncmp(argv[0], "mmce", 4) == 0);

    init_boot_hardware(boot_mmce, is_host);

    /* Fase 1: busca rápida (USB + HDD + MC + MX4SIO ou MMCE) por até 2.4s */
    for (int attempt = 0; attempt < 12; attempt++) {
        const char *found = find_launcher();
        if (found) {
            char *launch_argv[3];
            launch_argv[0] = (char *)found;
            launch_argv[1] = (char *)found;
            launch_argv[2] = NULL;
            run_loader(2, launch_argv);
        }
        usleep(200000); /* 200 ms */
    }

    /* Fase 2: alterna o driver SIO2 (se tentou MX4SIO, agora tenta MMCE; e vice-versa) */
    if (!is_host) {
        init_boot_hardware(!boot_mmce, 0);
        for (int attempt = 0; attempt < 8; attempt++) {
            const char *found = find_launcher();
            if (found) {
                char *launch_argv[3];
                launch_argv[0] = (char *)found;
                launch_argv[1] = (char *)found;
                launch_argv[2] = NULL;
                run_loader(2, launch_argv);
            }
            usleep(200000);
        }
    }

    /* Caso não encontrado ainda, inicializa texto na tela e continua aguardando */
    init_scr();
    scr_printf("\n\n");
    scr_printf("  ====================================================\n");
    scr_printf("             PS2 HUB - Inicializador de Boot          \n");
    scr_printf("  ====================================================\n\n");
    scr_printf("  Procurando launcher.elf em USB, MX4SIO, MMCE e Memory Card...\n");
    scr_printf("  Conecte o USB, MX4SIO ou MMCE no PlayStation 2.\n\n");

    for (;;) {
        const char *found = find_launcher();
        if (found) {
            scr_printf("  [OK] PS2 HUB encontrado em: %s\n", found);
            scr_printf("  Iniciando interface principal...\n");
            char *launch_argv[3];
            launch_argv[0] = (char *)found;
            launch_argv[1] = (char *)found;
            launch_argv[2] = NULL;
            run_loader(2, launch_argv);
        }
        sleep(1);
    }

    return 0;
}
