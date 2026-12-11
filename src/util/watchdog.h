#ifndef PS2L_WATCHDOG_H
#define PS2L_WATCHDOG_H

/* Vigia de diagnostico. Uma thread de prioridade maxima acorda a cada 1 s. Se a thread
 * principal parar de avancar, ela monta um retrato (passos, dono do log e do SIO2, estado
 * de cada thread e a operacao de arquivo de cada uma) e manda gravar em vigia.txt. Se essa
 * gravacao tambem travar (acesso a arquivos do IOP parado), mostra o retrato na tela, que
 * nao depende do IOP. So registra: nao corrige nada. */

void watchdog_start(void);

/* Antes de passar o controle para outro programa (jogo, ELF): o vigia para de agir. */
void watchdog_stop(void);
/* O programa nao abriu e o HUB continua: o vigia volta a agir. */
void watchdog_resume(void);

/* Chamado uma vez por quadro pela thread principal. O vigia so conta depois do primeiro. */
void watchdog_main_tick(void);

/* Marca o passo atual (use so strings constantes: o ponteiro e guardado). */
void watchdog_step_main(const char *step);
void watchdog_step_dl(const char *step);

/* Dono do barramento SIO2 (chamado por sio2_lock/sio2_unlock). */
void watchdog_sio2_taken(void);
void watchdog_sio2_released(void);

/* Para a linha "Vida:": tid do dono do SIO2 (-1 = livre) e ha quantos segundos. */
int watchdog_sio2_owner(int *held_secs);

#endif
