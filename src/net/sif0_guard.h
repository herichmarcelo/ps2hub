#ifndef SIF0_GUARD_H
#define SIF0_GUARD_H

/* Quantas vezes, desde que o HUB abriu, um quadro da rede chegou junto com outra resposta do IOP e a protecao
 * segurou o religamento do canal. Ver sif0_guard.c. */
unsigned int sif0_guard_count(void);

#endif
