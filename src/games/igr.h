#ifndef PS2L_IGR_H
#define PS2L_IGR_H

#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Confere o ee_core.elf ao lado do neutrino.elf e troca os antigos pelo que o HUB leva dentro dele. on_write e
 * chamada antes de gravar, para o aviso na tela.
 * Retorna 1 se os seis botoes podem ser ligados: o arquivo no lugar sabe voltar ao HUB. */
int igr_prepare_ee_core(const char *neutrino_elf, void (*on_write)(void));

/* O mesmo para o Neutrino novo (SYS-LOAD/neutrino16): so confere, nunca troca. 1 = tem a volta ao HUB */
int igr_check_new_core(const char *neutrino_elf);

/* Escreve no log como foi a ultima volta de um jogo (src/games/igr_report.h) e apaga o recado */
void igr_log_last_return(void);

/* 1 se o HUB foi aberto pela volta de um jogo (atalho do controle), com o recado valido. when = a hora em que o HUB
 * leu o recado, pelo relogio do PS2. Vale depois de igr_log_last_return. */
int igr_came_back(time_t *when);

#ifdef __cplusplus
}
#endif

#endif
