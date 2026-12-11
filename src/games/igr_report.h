/*
 * Recado do ee_core.elf (modules/ee_core_igr) para o HUB sobre a ultima volta pelos seis botoes.
 *
 * Fica numa area da memoria do EE que o BOOT.ELF, o loader e o proprio HUB nao usam nem apagam. O HUB le ao abrir,
 * escreve no launcher.log (igr_report_log) e apaga. Assim o log do console diz como o IOP reiniciou e, se o
 * reinicio normal travou, em que rotina ele parou.
 */
#ifndef IGR_REPORT_H
#define IGR_REPORT_H

#include <tamtypes.h>

#define IGR_REPORT_ADDR 0x00081000
#define IGR_REPORT_MAGIC 0x33524749 /* "IGR3": ee_core r3 (HUB 1.0.90) */
#define IGR_REPORT_MODULES 48
#define IGR_REPORT_STACK 48
#define IGR_REPORT_PCS 6

enum {
    IGR_NORMAL = 1,  /* o IOP reiniciou pelo pedido normal */
    IGR_FORCED_IRQ,  /* a forca: desvio na proxima interrupcao do IOP */
    IGR_FORCED_WIPE, /* a forca: memoria do IOP apagada */
    IGR_FORCED_REGS, /* a forca: interrupcoes do IOP religadas pelo EE */
    IGR_FAILED,      /* nada funcionou */
    IGR_NO_ROM       /* nao achou o IOPBOOT na ROM */
};

typedef struct {
    u32 magic;
    u32 how;
    u32 normal_ms; /* espera pelo reinicio normal */
    u32 forced_ms; /* da ordem de reiniciar a forca ate o IOP ficar pronto */
    /* Antes do pedido de reinicio */
    u32 pre_ms;       /* pausa para o IOP terminar o que fazia */
    u32 usb_control;  /* HcControl do USB antes de desligar; bits 6-7 = 2: ligado */
    u32 usb_frame[2]; /* HcFmNumber lido duas vezes, com 3 ms entre elas: se mudou, o USB estava rodando */
    u32 copy_kb;      /* quanto da memoria do IOP foi copiado para achar a rotina parada */
    u32 copy_ms;
    /* Daqui para baixo so quando o reinicio normal nao terminou */
    u32 smflag, msflag, sif0_chcr, sif1_chcr, sif1_qwc;
    u32 sr, cause;             /* da ultima interrupcao do IOP */
    u32 pc[IGR_REPORT_PCS];    /* onde o IOP estava nas ultimas interrupcoes */
    u32 stack_addr;            /* pilha da rotina que encerrava os modulos do jogo; 0 = nao estava nela */
    u32 stack[IGR_REPORT_STACK];
    u32 modules;
    struct {
        char name[12];
        u32 text, size;
    } module[IGR_REPORT_MODULES];
} IgrReport;

#endif
