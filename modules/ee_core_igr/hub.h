/*
 * Pecas comuns de restart.c e screen.c.
 */
#ifndef PS2HUB_IGR_HUB_H
#define PS2HUB_IGR_HUB_H

#include <tamtypes.h>
#include <kernel.h>

#include "../../src/games/igr_report.h"

#define REG(a) (*(volatile u32 *)(a))
#define REG64(a) (*(volatile u64 *)(a))
#define TICKS_MS 294912u /* o contador do EE anda a 294,912 MHz e da a volta em 14,5 s */

static inline u32 ticks(void)
{
    u32 t;
    __asm__ volatile("mfc0 %0, $9" : "=r"(t));
    return t;
}

static inline void ints_off(void)
{
    u32 s;
    do
        __asm__ volatile(".p2align 3\n di\n sync.p\n mfc0 %0, $12" : "=r"(s));
    while (s & 0x10000);
}

static inline void ints_on(void)
{
    __asm__ volatile("ei\n sync.p");
}

/* screen.c. Todas em modo kernel, com as interrupcoes desligadas. */
void scr_open(void);                              /* 480i ou 576i, tela preta com o titulo */
void scr_show(void);                              /* mostra o texto de novo (o NULD pinta a tela de verde por cima) */
void scr_step(const char *name);                  /* passo novo, numa linha nova, com o tempo dele em zero */
void scr_set(const char *res, u32 v, int digits); /* resultado do passo; digits > 0: v em hexa, < 0: decimal, 0: sem v */
void scr_count(u32 v);                            /* troca so o numero do resultado (progresso) */
void scr_tick(void);                              /* faz o tempo do passo andar na tela, 10 vezes por segundo */
void ps2hub_failure_screen(const IgrReport *r);   /* nada funcionou: numeros do relatorio e desliga o PS2. Nao volta */

#endif
