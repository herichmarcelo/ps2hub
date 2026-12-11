#ifndef PS2L_IGR_H
#define PS2L_IGR_H

#ifdef __cplusplus
extern "C" {
#endif

/* Confere o ee_core.elf ao lado do neutrino.elf e troca os antigos pelo que o HUB leva dentro dele. on_write e
 * chamada antes de gravar, para o aviso na tela.
 * Retorna 1 se os seis botoes podem ser ligados: o arquivo no lugar sabe voltar ao HUB. */
int igr_prepare_ee_core(const char *neutrino_elf, void (*on_write)(void));

/* Escreve no log como foi a ultima volta de um jogo (src/games/igr_report.h) e apaga o recado */
void igr_log_last_return(void);

#ifdef __cplusplus
}
#endif

#endif
