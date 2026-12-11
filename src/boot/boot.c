/*
 * boot.c — PS2 HUB Boot Forwarder / Stub para Memory Card (mc0:/BOOT/BOOT.ELF)
 *
 * Programa pequeno que fica no memory card e abre o PS2 HUB principal (launcher.elf) de onde ele estiver: MMCE,
 * USB, MX4SIO ou memory card. E usado na volta ao HUB durante o jogo (L1+L2+R1+R2+START+SELECT) e pelo
 * FMCB/OpenTuna.
 *
 * O HUB grava ao lado dele o PS2HUB.TXT: a linha 1 diz de onde o HUB foi aberto (ex.: "mmce0:/launcher.elf",
 * "mass:/launcher.elf" ou "mx4sio:/launcher.elf"). Nos primeiros 2 s so esse lugar vale: um pendrive pode ter
 * um launcher.elf de outra versao.
 *
 * O texto aparece desde o comeco: da saida do jogo ate a tela do HUB passam varios segundos sem imagem.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <debug.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>

#include "loader.h"

#define IRX(name)                   \
    extern unsigned char name[];    \
    extern unsigned int size_##name
/* Modulos SIO2/MC/BDM/MX4SIO/MMCE do projeto; iomanX e fileXio vem da libps2_drivers */
IRX(sio2man_irx);
IRX(mcman_irx);
IRX(mcserv_irx);
IRX(iomanX_irx);
IRX(fileXio_irx);
IRX(ps2_bdm_irx);
IRX(bdmfs_fatfs_irx);
IRX(usbd_irx);
IRX(usbmass_bd_irx);
IRX(mx4sio_bd_irx);
IRX(mmceman_irx);

#define LOAD(name) load_irx(name, size_##name)

#define MX4SIO_AFTER_MS 1600 /* sem achar o HUB ate aqui, carrega tambem o driver do cartao SD interno */
#define ANYWHERE_AFTER_MS 2000 /* antes disso so vale o lugar do PS2HUB.TXT */
#define ROUND_MS 7000 /* depois disso mostra os detalhes na tela e recomeca com outra combinacao de drivers */

/* Lugares procurados quando o PS2HUB.TXT nao existe ou nao serve mais. HDD interno nao e procurado: o BOOT.ELF
 * nao carrega dev9/atad/hdd/pfs. */
static const char *s_dirs[] = {"mmce0:/", "mass0:/", "mass1:/", "mass2:/", "mass3:/", "mmce1:/", "mc0:/", "mc1:/", NULL};
static const char *s_names[] = {"launcher.elf", "PS2HUB/launcher.elf", NULL};

static char s_home[256];   /* linha 1 do PS2HUB.TXT */
static int s_mmce_id = -1; /* resposta do carregador: negativo = o driver nao entrou */
static int s_mx4_id = -1;
static int s_mx4_loaded = 0;
static clock_t s_t0;

static int elapsed_ms(clock_t since)
{
    return (int)(((long long)(clock() - since) * 1000) / CLOCKS_PER_SEC);
}

static int load_irx(unsigned char *irx, unsigned int size)
{
    int ret = 0;
    int id = SifExecModuleBuffer(irx, size, 0, NULL, &ret);
    return (id < 0 || ret == 1) ? -1 : id; /* ret 1 = o modulo respondeu que nao fica na memoria */
}

static void load_drivers(int is_host)
{
    sceSifInitRpc(0);
    if (!is_host) {
        while (!SifIopReset("", 0)) {}
        while (!SifIopSync()) {}
        sceSifInitRpc(0);
    }
    SifInitIopHeap();
    SifLoadFileInit();
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    LOAD(usbd_irx); /* primeiro: desliga o controlador de USB que o programa anterior deixou ligado (irx_loader.c) */
    if (!is_host) {
        LOAD(sio2man_irx);
        LOAD(mcman_irx);
        LOAD(mcserv_irx);
    } else {
        SifLoadModule("rom0:SIO2MAN", 0, NULL);
        SifLoadModule("rom0:MCMAN", 0, NULL);
        SifLoadModule("rom0:MCSERV", 0, NULL);
    }
    LOAD(iomanX_irx);
    LOAD(fileXio_irx);
    fileXioInit();
    LOAD(ps2_bdm_irx);
    LOAD(bdmfs_fatfs_irx);
    LOAD(usbmass_bd_irx);
    s_mmce_id = is_host ? -1 : LOAD(mmceman_irx);
    s_mx4_id = -1;
    s_mx4_loaded = 0;
}

static void load_mx4sio(void)
{
    if (s_mx4_loaded)
        return;
    s_mx4_loaded = 1;
    s_mx4_id = LOAD(mx4sio_bd_irx);
}

static int file_opens(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* O driver do MX4SIO fica com o slot 2: com ele na memoria, mc1: e mmce1: nao respondem */
static int slot2_taken(const char *path)
{
    return s_mx4_loaded && (strncmp(path, "mc1", 3) == 0 || strncmp(path, "mmce1", 5) == 0);
}

/* PS2HUB.TXT fica na mesma pasta deste programa */
static void read_home(const char *self)
{
    char path[160];
    const char *slash = self ? strrchr(self, '/') : NULL;
    snprintf(path, sizeof(path), "%.*sPS2HUB.TXT", slash ? (int)(slash - self) + 1 : 10, slash ? self : "mc0:/BOOT/");
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    if (fgets(s_home, sizeof(s_home), f))
        s_home[strcspn(s_home, "\r\n")] = '\0';
    fclose(f);
}

static int home_is(const char *dev)
{
    return strncmp(s_home, dev, strlen(dev)) == 0;
}

static const char *find_home(void)
{
    static char path[300];
    const char *rest = strchr(s_home, ':');
    if (!rest)
        return NULL;
    if (home_is("mass") || home_is("mx4sio")) { /* o numero da unidade muda de um boot para outro */
        for (int unit = 0; unit < 4; unit++) {
            snprintf(path, sizeof(path), "mass%d%s", unit, rest);
            if (file_opens(path))
                return path;
        }
        return NULL;
    }
    return (!slot2_taken(s_home) && file_opens(s_home)) ? s_home : NULL;
}

static const char *find_anywhere(void)
{
    static char path[64];
    for (int d = 0; s_dirs[d]; d++) {
        if (slot2_taken(s_dirs[d]))
            continue;
        for (int n = 0; s_names[n]; n++) {
            snprintf(path, sizeof(path), "%s%s", s_dirs[d], s_names[n]);
            if (file_opens(path))
                return path;
        }
    }
#ifdef DEBUG_BUILD
    if (file_opens("host:debug/launcher.elf"))
        return "host:debug/launcher.elf";
#endif
    return file_opens("host:launcher.elf") ? "host:launcher.elf" : NULL;
}

static void run(const char *path)
{
    char via[64];
    char *args[4];
    snprintf(via, sizeof(via), "BOOT.ELF:%dms", elapsed_ms(s_t0)); /* o HUB anota isto no launcher.log */
    args[0] = (char *)path; /* arquivo que o loader abre */
    args[1] = (char *)path; /* argv[0] do HUB */
    args[2] = via;
    args[3] = NULL;
    run_loader(3, args);
}

/* use_sd: 1 = o slot 2 pode ser um cartao SD ligado como MX4SIO; 0 = pode ser um memory card ou MMCE */
static void search(int use_sd, int is_host, int max_ms)
{
    clock_t t0 = clock();
    if (use_sd && home_is("mx4sio"))
        load_mx4sio();
    while (elapsed_ms(t0) < max_ms) {
        const char *found = find_home();
        if (!found && (!s_home[0] || elapsed_ms(t0) >= ANYWHERE_AFTER_MS))
            found = find_anywhere();
        if (found)
            run(found);
        if (use_sd && !is_host && elapsed_ms(t0) >= MX4SIO_AFTER_MS)
            load_mx4sio();
        usleep(100000);
    }
}

static void show_title(const char *msg)
{
    scr_clear();
    scr_setXY(0, 3);
    scr_printf("  ====================================================\n");
    scr_printf("             PS2 HUB - Inicializador de Boot          \n");
    scr_printf("  ====================================================\n\n");
    scr_printf("  %s\n\n", msg);
}

int main(int argc, char *argv[])
{
    const char *self = (argc > 0) ? argv[0] : NULL;
    int is_host = (self && strncmp(self, "host", 4) == 0);

    s_t0 = clock();
    init_scr();
    show_title("Abrindo o PS2 HUB...");
    load_drivers(is_host);
    read_home(self);

    /* Se o HUB saiu do slot 2 por um cartao MMCE ou memory card, o driver do MX4SIO tiraria o acesso a ele */
    int use_sd = !home_is("mmce1") && !home_is("mc1");
    for (int round = 0;; round++) {
        search(use_sd, is_host, ROUND_MS);
        show_title("Procurando launcher.elf em MMCE, USB, MX4SIO e memory card...");
        scr_printf("  Lugar gravado: %s\n", s_home[0] ? s_home : "(sem PS2HUB.TXT)");
        scr_printf("  Driver MMCE: %d   Driver MX4SIO: %d   Tentativa: %d\n", s_mmce_id, s_mx4_id, round + 2);
        if (!is_host) {
            use_sd = !use_sd;
            load_drivers(0);
        }
    }
    return 0;
}
