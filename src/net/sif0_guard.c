/* Protecao do canal SIF0 (IOP -> EE) com a rede ligada. A ideia e do NULD 1.6 (danielnuld, GPL-3.0, src/net_io.c).
 *
 * O SIF0 traz as respostas do IOP (arquivos, controle, leitor) e tambem os quadros da rede, e cada um tem a sua
 * rotina na mesma interrupcao. O netman do PS2SDK registra a dele na frente, e ela religa o canal sempre que ha um
 * quadro esperando. Isso da errado de dois jeitos:
 *   - a resposta que chegou junto ainda nao foi lida, e o IOP pode gravar outra por cima dela;
 *   - logo depois a rotina das respostas religa o canal de novo, talvez no meio de uma transferencia.
 *
 * Aqui a rotina da rede passa para o fim da fila, e so religa o canal se ele estiver parado e sem outra interrupcao
 * esperando (essa outra chama as duas rotinas de novo). O Makefile liga estas funcoes com --wrap. */
#include "net/sif0_guard.h"

#ifndef SIF0_GUARD_TESTE
#include <kernel.h>
#define SIF0_LIGADO()   (*(volatile u32 *)0x1000C000 & 0x100)             /* D5_CHCR.STR */
#define SIF0_ESPERANDO() (*(volatile u32 *)0x1000E010 & (1 << DMAC_SIF0)) /* D_STAT.CIS5 */
#endif

int _SifCmdIntHandler(int channel);
s32 __real_AddDmacHandler(s32 channel, s32 (*handler)(s32), s32 next);
void __real_isceSifSetDChain(void);

static s32 (*s_rede)(s32);
static volatile int s_na_rede;
static volatile unsigned int s_seguros;

static s32 rede_por_ultimo(s32 channel)
{
    s_na_rede = 1;
    s32 r = s_rede(channel);
    s_na_rede = 0;
    return r;
}

s32 __wrap_AddDmacHandler(s32 channel, s32 (*handler)(s32), s32 next)
{
    if (channel != DMAC_SIF0 || (void *)handler == (void *)_SifCmdIntHandler)
        return __real_AddDmacHandler(channel, handler, next);
    s_rede = handler;
    return __real_AddDmacHandler(channel, rede_por_ultimo, -1); /* -1: depois das outras */
}

void __wrap_isceSifSetDChain(void)
{
    if (s_na_rede && (SIF0_LIGADO() || SIF0_ESPERANDO())) {
        s_seguros++;
        return;
    }
    __real_isceSifSetDChain();
}

unsigned int sif0_guard_count(void)
{
    return s_seguros;
}
