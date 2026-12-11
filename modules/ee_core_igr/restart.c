/*
 * Volta ao HUB pelos seis botoes: o reinicio do IOP, a etapa que ficava na tela verde.
 *
 * O pedido normal (SifIopReset) depende do jogo. Antes de reiniciar, o IOP chama a rotina de encerramento de cada
 * modulo que o jogo carregou, sem limite de tempo: se uma delas fica esperando, o IOP nunca reinicia. O codigo
 * original esperava para sempre nesse ponto, com a tela verde. Aqui:
 *
 * 1. antes do pedido (ps2hub_before_reset): a tela de texto (screen.c), uma pausa para o IOP terminar o que fazia e o
 *    USB desligado;
 * 2. o pedido normal tem ate NORMAL_MS para terminar;
 * 3. depois disso o EE reinicia o IOP a forca: copia iop_stub para a memoria do IOP e desvia as interrupcoes dele
 *    para la. O iop_stub faz o que o MODLOAD da Sony faz no fim do reinicio, sem chamar os modulos do jogo;
 * 4. o que aconteceu fica anotado para o launcher.log (src/games/igr_report.h) e aparece na tela, passo a passo.
 *
 * O EE alcanca a memoria do IOP pelo endereco fisico 0x1C000000. O kernel da BIOS usa esse caminho (SCPH-39001:
 * 0x80007508, 0x8000e4f8, 0x8000fd00) e o Linux do PS2 tambem (IOP_RAM_BASE).
 */
#include "hub.h"

#define PRE_MS 500     /* antes do pedido: o jogo ja parou, mas o IOP pode estar no meio de uma leitura */
#define NORMAL_MS 4000 /* sem sinal do IOP novo ate aqui: a forca. O driver de jogo do MMCE espera ate 2 s */
#define BOOT_MS 6000   /* o IOP novo ja comecou: tempo para ele ficar pronto */
#define COPY_MS 3000   /* limite da copia da memoria do IOP para o relatorio: a velocidade no console nao foi medida */

#define D5_CHCR REG(0x1000C000) /* canal SIF0: IOP -> EE */
#define D5_QWC REG(0x1000C020)
#define D6_CHCR REG(0x1000C400) /* canal SIF1: EE -> IOP */
#define D6_QWC REG(0x1000C420)
#define D6_TADR REG(0x1000C430)
#define D_STAT REG(0x1000E010)
#define D_ENABLER REG(0x1000F520)
#define D_ENABLEW REG(0x1000F590)
#define MSFLG REG(0x1000F220)
#define SMFLG REG(0x1000F230)
#define CHCR_START 0x100
#define CHCR_SIF0 0x184 /* o mesmo valor do kernel em SifSetDChain */

#define SIFINIT 0x10000 /* SMFLG: o SIFMAN do IOP iniciou */
#define CMDINIT 0x20000
#define BOOTEND 0x40000 /* SMFLG: o IOP terminou de iniciar */

/* Memoria e registradores do IOP vistos pelo EE. So em modo kernel. */
#define IOP(a) REG(0xBC000000 + (a))
#define IOP_REG(a) REG(0xBF800000 + (a))
#define IOP_SIZE 0x200000
#define COPY(a) REG(0xA1A00000 + (a)) /* copia da memoria do IOP, por cima da memoria do jogo ja encerrado */

/* Controlador USB (OHCI) do IOP. O EE o alcanca direto: o NetBSD do PS2 o usa assim, em MIPS_PHYS_TO_KSEG1(0x1f801600)
 * (sys/arch/playstation2/dev/ohci_sbus.c). */
#define OHCI(a) REG(0xBF801600 + (a))
#define HC_CONTROL 0x04
#define HC_COMMAND 0x08
#define HC_INT_DISABLE 0x14
#define HC_FM_NUMBER 0x3C

/* O iop_stub mora nos ultimos 256 bytes da memoria do IOP, que o SYSMEM nao entrega a ninguem */
#define STUB 0x1FFF00
#define STUB_ALIVE 0x1FFFF4 /* o IOP chegou ao iop_stub */
#define STUB_GO 0x1FFFF8    /* o EE terminou: pode reiniciar */
#define STUB_BOOT 0x1FFFFC  /* endereco do IOPBOOT */
#define STUB_VECTOR (0xA0000000 | STUB)

extern const u32 iop_stub[], iop_stub_end[];

static int s_sif0_off;

static void pause_ms(u32 ms)
{
    u32 t = ticks();
    while (ticks() - t < ms * TICKS_MS)
        ;
}

/* No lugar de SifStopDma, no comeco do SifIopReset (core.S): so a volta pelos seis botoes passa aqui, antes do pedido
 * de reinicio. Roda na thread da volta, em modo usuario e com as interrupcoes ligadas. */
void ps2hub_before_reset(void)
{
    static int done;
    IgrReport *r = (IgrReport *)IGR_REPORT_ADDR;
    u32 i, t;

    if (done) /* com a fila do SIF cheia o NULD chama o SifIopReset de novo */
        return;
    done = 1;
    FlushCache(0); /* dados do jogo que ainda estao no cache cairiam por cima da tela e da copia da memoria do IOP */
    ints_off();
    ee_kmode_enter();
    for (i = 0; i < sizeof(*r) / 4; i++)
        ((u32 *)r)[i] = 0;
    r->magic = IGR_REPORT_MAGIC;
    r->how = IGR_NORMAL;
    scr_open();

    /* O jogo parou, mas o IOP pode estar no meio de uma leitura (MMCE, pendrive). As interrupcoes ficam ligadas para
     * o SIF continuar andando. */
    scr_step("ESPERA O IOP TERMINAR O QUE FAZIA");
    t = ticks();
    while (ticks() - t < PRE_MS * TICKS_MS) {
        ee_kmode_exit();
        ints_on();
        pause_ms(20);
        ints_off();
        ee_kmode_enter();
        scr_tick();
    }
    r->pre_ms = (ticks() - t) / TICKS_MS;

    /* Um reinicio do IOP nao desliga o USB. Ligado, ele continua lendo e escrevendo na memoria do IOP novo (YAOPL
     * e72c9f48; RiptOPL, cdvdman_usb_host_stop). O HUB deixa o USB ligado, e um jogo do MMCE nao tem driver de USB
     * que o desligue. Aqui ele para do jeito que o RiptOPL faz. */
    scr_step("DESLIGA O USB");
    r->usb_control = OHCI(HC_CONTROL);
    r->usb_frame[0] = OHCI(HC_FM_NUMBER);
    pause_ms(3);
    r->usb_frame[1] = OHCI(HC_FM_NUMBER);
    if ((r->usb_control & 0xC0) == 0x80) { /* HCFS = UsbOperational */
        OHCI(HC_INT_DISABLE) = ~0u;
        OHCI(HC_COMMAND) = 1; /* HCR */
        OHCI(HC_CONTROL) = 0;
        for (i = 0; (OHCI(HC_COMMAND) & 1) && i < 1000; i++)
            ;
        scr_set("ESTAVA LIGADO", r->usb_control, 8);
    } else
        scr_set("ESTAVA PARADO", r->usb_control, 8);

    scr_step("PEDE O REINICIO DO IOP");
    ee_kmode_exit();
    ints_on();
}

/* Espera um aviso do IOP. Com as interrupcoes do EE desligadas, o canal SIF0 e cuidado aqui: ele para a cada pacote
 * com aviso, e os modulos do jogo que esperam o fim de uma transferencia so continuam se alguem o religar. Quando o
 * IOP novo inicia o SIFMAN o canal e desligado, como o SifIopReset do SDK faz (la, cedo demais). */
static int wait_flag(u32 flag, u32 ms)
{
    u32 t = ticks();
    do {
        u32 f = SMFLG;
        if (f & SIFINIT) {
            if (!s_sif0_off) {
                D5_CHCR = 0;
                D5_QWC = 0;
                s_sif0_off = 1;
            }
        } else if (!(D5_CHCR & CHCR_START)) {
            D_STAT = 1 << 5; /* aviso atendido, como faz o kernel antes de chamar as rotinas */
            D5_QWC = 0;
            D5_CHCR = CHCR_SIF0;
        }
        if (f & flag)
            return 1;
        scr_tick();
    } while (ticks() - t < ms * TICKS_MS);
    return 0;
}

/* Um byte da memoria do IOP, lido por palavra */
static char iop_byte(u32 a)
{
    return (char)(IOP(a & ~3u) >> ((a & 3) * 8));
}

/* Estado do IOP parado, para o launcher.log: leituras rapidas, antes de mexer em qualquer coisa */
static void read_state(IgrReport *r)
{
    u32 a, i, k;

    scr_step("LE O ESTADO DO IOP");
    r->smflag = SMFLG;
    r->msflag = MSFLG;
    r->sif0_chcr = D5_CHCR;
    r->sif1_chcr = D6_CHCR;
    r->sif1_qwc = D6_QWC;
    r->sr = IOP(0x408); /* o EXCEPMAN guarda aqui o estado a cada interrupcao */
    r->cause = IOP(0x40C);
    for (i = 0; i < IGR_REPORT_PCS; i++) {
        r->pc[i] = IOP(0x404);
        pause_ms(3);
    }
    /* Lista de modulos: comeca em 0x800 */
    for (a = 0x800, i = 0; a && a < IOP_SIZE - 48 && !(a & 3) && i < IGR_REPORT_MODULES; a = IOP(a), i++) {
        u32 name = IOP(a + 4);
        for (k = 0; k < sizeof(r->module[i].name); k++)
            r->module[i].name[k] = name < IOP_SIZE - 16 ? iop_byte(name + k) : 0;
        r->module[i].text = IOP(a + 24);
        r->module[i].size = IOP(a + 28);
    }
    r->modules = i;
    scr_set("MODULOS", r->modules, -1);
}

/* Copia a memoria do IOP e acha nela a rotina de encerramento que nao terminou. Com o IOP preso no iop_stub, ou antes
 * de apagar a memoria dele. */
static void find_stuck_routine(IgrReport *r)
{
    u32 a, k, end, back = 0, t = ticks();

    scr_step("ANOTA ONDE O IOP PAROU");
    scr_set("KB COPIADOS", 0, -1);
    for (end = 0; end < IOP_SIZE && ticks() - t < COPY_MS * TICKS_MS; end += 0x4000) {
        for (a = end; a < end + 0x4000; a += 4)
            COPY(a) = IOP(a);
        scr_count((end + 0x4000) / 1024);
    }
    r->copy_kb = end / 1024;
    r->copy_ms = (ticks() - t) / TICKS_MS;

    /* O MODLOAD chama as rotinas de encerramento com "lw v0,8(s0); nop; jalr v0; move a0,zero". O endereco de volta
     * dessa chamada, guardado numa pilha, mostra qual rotina nao terminou. */
    for (a = 0x800; a + 16 <= end && !back; a += 4)
        if (COPY(a) == 0x8E020008 && COPY(a + 4) == 0 && COPY(a + 8) == 0x0040F809 && COPY(a + 12) == 0x00002021)
            back = a + 16;
    for (a = IGR_REPORT_STACK * 4; back && a + 32 <= end; a += 4)
        if (COPY(a) == back) {
            r->stack_addr = a - (IGR_REPORT_STACK - 8) * 4;
            for (k = 0; k < IGR_REPORT_STACK; k++)
                r->stack[k] = COPY(r->stack_addr + k * 4);
            break;
        }
    scr_set(r->stack_addr ? "ROTINA ACHADA. KB" : "ROTINA NAO ACHADA. KB", r->copy_kb, -1);
}

/* Endereco do IOPBOOT, o programa da ROM que inicia o IOP */
static u32 find_iopboot(void)
{
    const u32 rom = 0xBFC00000;
    u32 p, off = 0;
    for (p = rom; p < rom + 0x40000; p += 16)
        if (REG(p) == 0x45534552 && REG(p + 4) == 0x54 && ((REG(p + 12) + 15) & ~15) == p - rom) /* RESET */
            break;
    if (p >= rom + 0x40000)
        return 0;
    for (; REG(p) & 0xFF; p += 16) {
        if (REG(p) == 0x42504F49 && REG(p + 4) == 0x00544F4F) /* IOPBOOT */
            return rom + off;
        off += (REG(p + 12) + 15) & ~15;
    }
    return 0;
}

/* Pacotes que o IOP antigo nao chegou a receber tem endereco de destino na memoria dele: nao podem entrar no IOP
 * novo. Pula para depois do fim da fila que o kernel montou (SifSetDma, SCPH-39001: 0x800067a0). */
static void drop_packets(void)
{
    u32 en = D_ENABLER, tag = D6_TADR & 0x1FFFFFFF, i;
    if (!(D6_CHCR & CHCR_START))
        return;
    D_ENABLEW = en | 0x10000; /* os canais param enquanto este muda */
    if (!D6_QWC || ((D6_CHCR >> 28) & 7)) /* o pacote em curso nao e o ultimo */
        for (i = 0; i < 40; i++) {
            u32 id = (REG(0xA0000000 | tag) >> 28) & 7;
            if (id == 2) { /* volta ao comeco da fila */
                tag = REG(0xA0000004 | tag) & 0x1FFFFFFF;
                continue;
            }
            tag += 16;
            if (id == 0) /* ultimo */
                break;
        }
    D6_CHCR = 0;
    D6_QWC = 0;
    D6_TADR = tag;
    D_ENABLEW = en;
}

static int wait_alive(u32 ms)
{
    u32 t = ticks();
    while (!IOP(STUB_ALIVE)) {
        if (ticks() - t >= ms * TICKS_MS) {
            scr_set("SEM RESPOSTA", 0, 0);
            return 0;
        }
        scr_tick();
    }
    scr_set("O IOP OBEDECEU", 0, 0);
    return 1;
}

static u32 catch_iop(u32 boot, IgrReport *r)
{
    static const u32 jump[4] = {0x3C1AA020, 0x275AFF00, 0x03400008, 0}; /* lui k0 / addiu k0 / jr k0 / nop: iop_stub */
    u32 a, i, table = 0x440;

    IOP(STUB_ALIVE) = 0;
    IOP(STUB_GO) = 0;
    IOP(STUB_BOOT) = boot;
    for (i = 0; iop_stub + i < iop_stub_end; i++)
        IOP(STUB + i * 4) = iop_stub[i];

    /* O vetor de excecoes busca o destino numa tabela, com "lw k0,tabela(k0)". Trocar a tabela e trocar dados: nao
     * depende do cache de instrucoes do IOP. */
    for (a = 0x80; a < 0x100; a += 4)
        if ((IOP(a) >> 16) == 0x8F5A) {
            table = IOP(a) & 0x7FC;
            break;
        }
    scr_step("A FORCA 1: DESVIA A INTERRUPCAO");
    for (i = 0; i < 16; i++)
        IOP(table + i * 4) = STUB_VECTOR;
    if (wait_alive(200)) {
        find_stuck_routine(r); /* o IOP esta preso no iop_stub: a memoria dele nao muda mais */
        return IGR_FORCED_IRQ;
    }

    /* Nenhuma interrupcao chegou ao IOP: ele esta parado numa rotina com as interrupcoes desligadas. Com a memoria
     * em zero (zero tambem e a instrucao nop) a rotina perde os dados e o endereco de volta, e cai num dos desvios. */
    find_stuck_routine(r); /* antes de apagar */
    scr_step("A FORCA 2: APAGA A MEMORIA DO IOP");
    for (a = 0; a < STUB && !((a & 0xFFC) == 0 && IOP(STUB_ALIVE)); a += 4) {
        u32 v = 0, w = a & 0xFFFF;
        if (w >= 0x80 && w < 0x90)
            v = jump[(w - 0x80) / 4];
        else if (a >= table && a < table + 64)
            v = STUB_VECTOR;
        IOP(a) = v;
        if ((a & 0xFFFC) == 0)
            scr_tick();
    }
    if (wait_alive(300))
        return IGR_FORCED_WIPE;

    /* Interrupcoes desligadas no controlador do IOP */
    scr_step("A FORCA 3: RELIGA AS INTERRUPCOES");
    IOP_REG(0x1074) |= 1; /* VBLANK */
    IOP_REG(0x1078) = 1;
    return wait_alive(300) ? IGR_FORCED_REGS : IGR_FAILED;
}

/* No lugar de SifIopSync, depois do pedido de reinicio (core.S). So volta com o IOP pronto. */
int ps2hub_iop_sync(void)
{
    IgrReport *r = (IgrReport *)IGR_REPORT_ADDR;
    u32 t, boot;

    ints_off(); /* as rotinas do jogo continuam registradas no kernel; aqui nenhuma pode rodar */
    ee_kmode_enter();
    scr_show(); /* o NULD pintou a tela de verde por cima do texto */
    scr_set("ENVIADO", 0, 0);
    scr_step("ESPERA O IOP ENCERRAR O JOGO");
    t = ticks();
    if (wait_flag(SIFINIT | BOOTEND, NORMAL_MS)) {
        scr_set("ENCERROU", 0, 0);
        scr_step("ESPERA O IOP NOVO FICAR PRONTO");
        wait_flag(BOOTEND, NORMAL_MS);
    }
    r->normal_ms = (ticks() - t) / TICKS_MS;
    if (!(SMFLG & BOOTEND)) {
        scr_set("O IOP NAO RESPONDEU", 0, 0);
        read_state(r);
        boot = find_iopboot();
        r->how = boot ? catch_iop(boot, r) : IGR_NO_ROM;
        t = ticks();
        if (r->how < IGR_FAILED) {
            drop_packets();
            SMFLG = SIFINIT | CMDINIT | BOOTEND; /* apaga os avisos do IOP antigo */
            s_sif0_off = 0;
            IOP(STUB_GO) = 1;
            scr_step("ESPERA O IOP NOVO FICAR PRONTO");
            if (!wait_flag(BOOTEND, BOOT_MS))
                r->how = IGR_FAILED;
        }
        r->forced_ms = (ticks() - t) / TICKS_MS;
        if (r->how >= IGR_FAILED)
            ps2hub_failure_screen(r);
    }
    scr_set("PRONTO", 0, 0);
    ee_kmode_exit();
    D_STAT = 1 << 5; /* aviso do canal SIF0 ja atendido aqui; sem isto as rotinas do jogo rodariam agora */
    ints_on();
    return 1;
}

/* Roda no IOP, a partir da memoria sem cache. So instrucoes do R3000 (o valor de um lw so vale uma instrucao depois).
 * Faz o mesmo que o MODLOAD (IOPRP300, 0x2cec) depois de encerrar os modulos, mais o que o DMACMAN, o INTRMAN e o
 * SIFMAN fazem no encerramento deles: desliga interrupcoes e canais de DMA. */
__asm__(".section .rodata\n"
        ".balign 4\n"
        ".globl iop_stub\n"
        ".globl iop_stub_end\n"
        ".set push\n"
        ".set noreorder\n"
        ".set noat\n"
        ".set nomacro\n"
        "iop_stub:\n"
        "    mtc0  $0, $12\n"          /* sem interrupcoes */
        "    lui   $8, 0xa020\n"       /* fim da memoria do IOP */
        "    addiu $9, $0, 1\n"
        "    sw    $9, -12($8)\n"      /* STUB_ALIVE */
        "1:  lw    $9, -8($8)\n"       /* STUB_GO */
        "    nop\n"
        "    beq   $9, $0, 1b\n"
        "    nop\n"
        "    lw    $25, -4($8)\n"      /* STUB_BOOT */
        "    lui   $8, 0xbf80\n"
        "    sw    $0, 0x1074($8)\n"   /* I_MASK */
        "    sw    $0, 0x10f4($8)\n"   /* DICR */
        "    sw    $0, 0x1574($8)\n"   /* DICR2 */
        "    sw    $0, 0x1578($8)\n"   /* DMACEN */
        "    sw    $0, 0x1604($8)\n"   /* USB: HcControl = desligado */
        "    addiu $9, $8, 0x1088\n"   /* canais de DMA 0 a 6 */
        "    addiu $10, $0, 7\n"
        "2:  sw    $0, 0($9)\n"
        "    addiu $10, $10, -1\n"
        "    bne   $10, $0, 2b\n"
        "    addiu $9, $9, 0x10\n"
        "    addiu $9, $8, 0x1508\n"   /* canais de DMA 7 a 12 */
        "    addiu $10, $0, 6\n"
        "3:  sw    $0, 0($9)\n"
        "    addiu $10, $10, -1\n"
        "    bne   $10, $0, 3b\n"
        "    addiu $9, $9, 0x10\n"
        "    lw    $11, 0x1450($8)\n"
        "    lui   $9, 0xbfc0\n"
        "    andi  $11, $11, 8\n"      /* modo PS1? */
        "    beq   $11, $0, 4f\n"
        "    addiu $9, $9, 0x200c\n"   /* tabelas da ROM: modo PS2 em +12 e +20 */
        "    addiu $9, $9, -4\n"       /* modo PS1 em +8 e +16 */
        "4:  lw    $4, 0($9)\n"
        "    lw    $12, 8($9)\n"
        "5:  lw    $3, 0($4)\n"        /* pares endereco, valor */
        "    lw    $2, 4($4)\n"
        "    beq   $3, $0, 6f\n"
        "    addiu $4, $4, 8\n"
        "    beq   $0, $0, 5b\n"
        "    sw    $2, 0($3)\n"
        "6:  lui   $9, 0xfffe\n"
        "    sw    $12, 0x130($9)\n"   /* controle do cache */
        "    lw    $0, 0x130($9)\n"
        "    nop\n"
        "    addiu $4, $0, 2\n"        /* IOPBOOT(2 MB, modo 1, sem comando) */
        "    addiu $5, $0, 1\n"
        "    addu  $6, $0, $0\n"
        "    jr    $25\n"
        "    addu  $7, $0, $0\n"
        "iop_stub_end:\n"
        "    .word 0\n"
        ".set pop\n"
        ".text\n");
