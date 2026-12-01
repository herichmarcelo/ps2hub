/*
 * boot.c — PS2 HUB Boot Forwarder / Stub para Memory Card (mc0:/BOOT/BOOT.ELF)
 *
 * Binário ultraleve (~100 KB) destinado à partição de inicialização do Memory Card.
 * Permite que o atalho IGR do Neutrino (L1+L2+R1+R2+START+SELECT) e o FMCB/OpenTuna
 * reiniciem o console diretamente no PS2 HUB principal (launcher.elf no USB ou HDD).
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <iopheap.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <debug.h>
#include <dirent.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <ps2_fileXio_driver.h>

#include "loader.h"

/* Módulos BDM e Armazenamento USB incorporados */
extern unsigned char ps2_bdm_irx[];
extern unsigned int  size_ps2_bdm_irx;
extern unsigned char bdmfs_fatfs_irx[];
extern unsigned int  size_bdmfs_fatfs_irx;
extern unsigned char usbd_irx[];
extern unsigned int  size_usbd_irx;
extern unsigned char usbmass_bd_irx[];
extern unsigned int  size_usbmass_bd_irx;

static const char *s_candidates[] = {
    "mass:/launcher.elf",
    "mass0:/launcher.elf",
    "mass1:/launcher.elf",
    "mass:/PS2HUB/launcher.elf",
    "mass0:/PS2HUB/launcher.elf",
    "hdd0:+HUB/launcher.elf",
    "hdd0:+OPL/launcher.elf",
#ifdef DEBUG_BUILD
    "host:debug/launcher.elf",
#endif
    "host:launcher.elf",
    NULL
};

static void init_boot_hardware(void)
{
    /* 1. Inicializa chamadas RPC do SIF e Heap do IOP */
    sceSifInitRpc(0);
    SifInitIopHeap();
    SifLoadFileInit();

    /* 2. Patches SBV para carga de módulos em buffer de memória */
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    /* 3. Módulos básicos da ROM */
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL);
    SifLoadModule("rom0:MCSERV", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);

    /* 4. fileXio driver */
    init_fileXio_driver();

    /* 5. Módulos de disco USB BDM */
    int ret = 0;
    SifExecModuleBuffer(ps2_bdm_irx, size_ps2_bdm_irx, 0, NULL, &ret);
    SifExecModuleBuffer(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, 0, NULL, &ret);
    SifExecModuleBuffer(usbd_irx, size_usbd_irx, 0, NULL, &ret);
    SifExecModuleBuffer(usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL, &ret);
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
    (void)argc;
    (void)argv;

    init_boot_hardware();

    /* Tenta localizar launcher.elf rapidamente por 4 segundos (20 tentativas de 200ms) */
    for (int attempt = 0; attempt < 20; attempt++) {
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

    /* Caso a USB ainda não tenha montado, inicializa texto na tela e continua aguardando */
    init_scr();
    scr_printf("\n\n");
    scr_printf("  ====================================================\n");
    scr_printf("             PS2 HUB - Inicializador de Boot          \n");
    scr_printf("  ====================================================\n\n");
    scr_printf("  Procurando launcher.elf nas unidades USB/HDD...\n");
    scr_printf("  Conecte o dispositivo USB na porta do PlayStation 2.\n\n");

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
