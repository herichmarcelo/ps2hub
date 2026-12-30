/*
 * Volta ao PS2 HUB pelos seis botoes, no Neutrino do NULD 1.6 (ee_core). E a mesma ideia de
 * modules/ee_core_igr/exit.c, agora compilada junto com o ee_core em vez de colada no arquivo pronto.
 *
 * O igr.c do NULD termina com LoadExecPS2(IgrExitPath). Com um caminho do memory card isso nao abre: o carregador da
 * BIOS reinicia o IOP sem SIO2MAN nem MCMAN. Aqui o programa e lido com os drivers da propria BIOS e aberto direto.
 *
 * Licenca: AFL-3.0, a mesma do Neutrino.
 */
#include <iopcontrol.h>
#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <tamtypes.h>
#include "iopmgr.h"
#include "hub_exit.h"

/* O HUB procura este texto para saber se o ee_core e deste pacote (src/games/igr.c). O 1 e do ee_core antigo. */
const char ps2hub_igr_marker[] __attribute__((used, retain)) = "PS2HUB-IGR2 r1";

#define USER_MEM_START 0x00100000
#define USER_MEM_END   0x02000000
#define TICKS_MS       294912 /* 294,912 MHz */

/* Controlador USB (OHCI) do IOP, visto pelo EE */
#define OHCI(a)        (*(vu32 *)(0xBF801600 + (a)))
#define HC_CONTROL     0x04
#define HC_COMMAND     0x08
#define HC_INT_DISABLE 0x14

/* O comeco de IgrReport (src/games/igr_report.h do HUB). Os campos que faltam, ate modules, ficam em zero. */
#define REPORT         ((vu32 *)0x80081000)
#define REPORT_WORDS   73
#define REPORT_MAGIC   0x33524749
#define HOW_NORMAL     1
#define HOW_FORCED_IRQ 2

static u32 ticks(void)
{
    u32 t;
    __asm__ volatile("mfc0 %0, $9" : "=r"(t));
    return t;
}

static void pause_ms(int ms)
{
    while (ms-- > 0) {
        u32 start = ticks();
        while (ticks() - start < TICKS_MS)
            ;
    }
}

static u32 s_reset_at;

/* Antes do pedido de reinicio. Um reinicio do IOP nao desliga o USB: ligado, ele continua gravando na memoria do IOP
 * novo, e o HUB nao abria (docs/sources.md, "USB ligado no reinicio do IOP"). */
void hub_before_reset(void)
{
    u32 control, i;

    pause_ms(500); /* o IOP pode estar no meio de uma leitura; as interrupcoes continuam ligadas */
    ee_kmode_enter();
    for (i = 0; i < REPORT_WORDS; i++)
        REPORT[i] = 0;
    control = OHCI(HC_CONTROL);
    if ((control & 0xC0) == 0x80) { /* HCFS = UsbOperational */
        OHCI(HC_INT_DISABLE) = ~0u;
        OHCI(HC_COMMAND)     = 1; /* HCR */
        OHCI(HC_CONTROL)     = 0;
        for (i = 0; (OHCI(HC_COMMAND) & 1) && i < 1000; i++)
            ;
    }
    REPORT[1] = HOW_NORMAL;
    REPORT[4] = 500;
    REPORT[5] = control;
    REPORT[0] = REPORT_MAGIC;
    ee_kmode_exit();
    s_reset_at = ticks();
}

/* O IOP respondeu. forced: foi preciso mais que o pedido normal */
void hub_after_reset(int forced)
{
    ee_kmode_enter();
    REPORT[1]              = forced ? HOW_FORCED_IRQ : HOW_NORMAL;
    REPORT[forced ? 3 : 2] = (ticks() - s_reset_at) / TICKS_MS;
    ee_kmode_exit();
}

static char *s_path;

static void wipe_user_memory(void) /* como faz o LoadExecPS2 */
{
    u32 p;
    for (p = USER_MEM_START; p < USER_MEM_END; p += 64)
        __asm__ volatile("sq $0, 0(%0)\n sq $0, 16(%0)\n sq $0, 32(%0)\n sq $0, 48(%0)" ::"r"(p) : "memory");
}

/* Segundo passo, ja sem nada do jogo no kernel: le o programa do memory card e abre */
__attribute__((used, retain)) void hub_open_program(void)
{
    static char *argv[1];
    t_ExecData exec = {0, 0, 0, 0};
    int i, ret = -1;

    services_start();
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL);
    sbv_patch_disable_prefix_check(); /* consoles novos so abrem .ELF comum do memory card com este ajuste */
    wipe_user_memory();
    FlushCache(0); /* o IOP escreve direto na memoria: nada do jogo pode sobrar no cache */
    for (i = 0; i < 10 && ret < 0; i++) { /* o cartao virtual pode demorar depois do reinicio do IOP */
        if (i)
            pause_ms(200);
        ret = SifLoadElf(s_path, &exec);
    }
    services_exit();
    if (ret >= 0 && exec.epc) {
        argv[0] = s_path;
        FlushCache(0);
        FlushCache(2);
        ExecPS2((void *)exec.epc, (void *)exec.gp, 1, argv);
    }
    LoadExecPS2("rom0:OSDSYS", 0, NULL); /* nao abriu: menu do PS2 */
}

/* Comeco igual ao de qualquer programa do PS2: pede ao kernel a pilha da thread principal (SetupThread). A pilha e a
 * do proprio ee_core (linkfile). */
u8 hub_args[4 + 16 * 4 + 256] __attribute__((aligned(16), used, retain)); /* o kernel copia argc e argv para ca */
extern char hub_start[];
__asm__(".section .text.hub_start, \"axR\", @progbits\n"
        ".set push\n"
        ".set noreorder\n"
        ".globl hub_start\n"
        "hub_start:\n"
        "    move $4, $0\n"
        "    lui  $5, %hi(_stack)\n"
        "    addiu $5, $5, %lo(_stack)\n"
        "    li   $6, 0x1000\n"
        "    lui  $7, %hi(hub_args)\n"
        "    addiu $7, $7, %lo(hub_args)\n"
        "    lui  $8, %hi(hub_start)\n"
        "    addiu $8, $8, %lo(hub_start)\n"
        "    li   $3, 60\n"
        "    syscall\n"
        "    nop\n"
        "    move $29, $2\n"
        "    jal  hub_open_program\n"
        "    nop\n"
        ".set pop\n"
        ".text\n");

/* No lugar de LoadExecPS2(IgrExitPath, 0, NULL). O jogo ainda tem rotinas registradas no kernel: ler um programa por
 * cima da memoria dele agora faria a proxima interrupcao do SIF chamar dados. O ExecPS2 apaga essas rotinas, as
 * threads e os semaforos e recomeca em hub_start, sem mexer na memoria. */
void hub_exit(char *path)
{
    if (path[0] == 'm' && path[1] == 'c') {
        s_path = path;
        ExecPS2(hub_start, NULL, 1, &s_path);
    }
    LoadExecPS2(path, 0, NULL);
}
