/*
 * Volta ao PS2 HUB pelo combo de botoes durante o jogo (ee_core.elf do Neutrino, fork do NULD).
 *
 * O fonte do fork (ref_nuld/third_party/neutrino-igr/igr.c) termina com LoadExecPS2(IgrExitPath). Com um caminho
 * do memory card isso nao abre: o carregador da BIOS reinicia o IOP sem SIO2MAN nem MCMAN. Aqui o programa e lido
 * do memory card com os drivers da propria BIOS e iniciado sem passar pelo menu da Sony.
 *
 * Este codigo fica na area livre do ee_core (link.ld). Os nomes das funcoes do ee_core estao em link.ld; core.S
 * troca as chamadas. Cor da tela no caminho original: azul, magenta, verde, amarelo, branco. Desde a r3, entre o
 * magenta e o amarelo aparece a tela de texto de restart.c, com cada passo e o tempo dele. Depois do branco a tela
 * apaga ate o BOOT.ELF mostrar o texto dele.
 */
#include <tamtypes.h>
#include <kernel.h>
#include <iopcontrol.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifdma.h>
#include <sifrpc.h>

void services_start(void); /* SifInitRpc + SifInitIopHeap + SifLoadFileInit */
void services_exit(void);
int ee_core_load_module(const char *path, int arg_len, const char *args, int *result, int function, int dont_wait);

/* O HUB procura o texto PS2HUB-IGR para saber se este arquivo e do pacote dele (src/games/igr.c). O HUB 1.0.87
 * e o 1.0.88 procuram PS2HUB-IGR1: por isso o numero nao muda. O rN e a revisao: r3 = HUB 1.0.90, r4 = HUB 1.0.91,
 * r5 = HUB 2.1.5. */
const char ps2hub_igr_marker[] __attribute__((used)) = "PS2HUB-IGR1 r5";

#define USER_MEM_START 0x00100000
#define USER_MEM_END 0x02000000

static char *s_path;

size_t strlen(const char *s) /* usada pela libpatches; o ee_core nao tem */
{
    const char *p = s;
    while (*p)
        p++;
    return (size_t)(p - s);
}

static void wipe_user_memory(void) /* como faz o LoadExecPS2 */
{
    u32 p;
    for (p = USER_MEM_START; p < USER_MEM_END; p += 64)
        __asm__ volatile("sq $0, 0(%0)\n sq $0, 16(%0)\n sq $0, 32(%0)\n sq $0, 48(%0)" ::"r"(p) : "memory");
}

static void pause_ms(int ms)
{
    while (ms-- > 0) {
        u32 start, now;
        __asm__ volatile("mfc0 %0, $9" : "=r"(start));
        do
            __asm__ volatile("mfc0 %0, $9" : "=r"(now));
        while (now - start < 294912); /* 294,912 MHz */
    }
}

/* Segundo passo, ja sem nada do jogo no kernel: le o programa do memory card e abre */
void ps2hub_open_program(void)
{
    static char *argv[1];
    t_ExecData exec = {0, 0, 0, 0};
    int i, ret = -1;

    services_start();
    ee_core_load_module("rom0:SIO2MAN", 0, NULL, NULL, 0, 0);
    ee_core_load_module("rom0:MCMAN", 0, NULL, NULL, 0, 0);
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
    for (;;)
        ;
}

/* Comeco igual ao de qualquer programa do PS2: pede ao kernel a pilha da thread principal (SetupThread). A pilha
 * e a do proprio ee_core, em 0x94000. */
u8 ps2hub_args[4 + 16 * 4 + 256] __attribute__((aligned(16), used)); /* o kernel copia argc e argv para ca */
extern char ps2hub_start[];
__asm__(".text\n"
        ".set push\n"
        ".set noreorder\n"
        ".globl ps2hub_start\n"
        "ps2hub_start:\n"
        "    move $4, $0\n"
        "    li   $5, 0x94000\n"
        "    li   $6, 0x1000\n"
        "    la   $7, ps2hub_args\n"
        "    la   $8, ps2hub_start\n"
        "    li   $3, 60\n"
        "    syscall\n"
        "    nop\n"
        "    move $29, $2\n"
        "    jal  ps2hub_open_program\n"
        "    nop\n"
        ".set pop\n");

/* No lugar de LoadExecPS2(IgrExitPath, 0, NULL). O jogo ainda tem rotinas registradas no kernel: ler um programa por
 * cima da memoria dele agora faria a proxima interrupcao do SIF chamar dados. O ExecPS2 apaga essas rotinas, as
 * threads e os semaforos e recomeca em ps2hub_start, sem mexer na memoria. */
void ps2hub_exit(char *path)
{
    if (path[0] == 'm' && path[1] == 'c') {
        s_path = path;
        ExecPS2(ps2hub_start, NULL, 1, &s_path);
    }
    LoadExecPS2(path, 0, NULL);
    for (;;)
        ;
}
