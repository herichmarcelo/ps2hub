#ifndef PS2L_NEUTRINO_H
#define PS2L_NEUTRINO_H

#include "games/game.h"
#include "games/config.h"

/* Localiza o executável neutrino.elf seguindo a ordem de precedência do nhddl */
int neutrino_find_elf(char *out_path, int max_len);

/* Verifica se o neutrino.elf encontrado suporta a flag -gsm= */
int neutrino_supports_gsm(void);

/* Prepara os argumentos e inicia o jogo via Neutrino */
int neutrino_launch(const GameItem *game, const GameConfig *cfg);

/* Localiza o executável OPNPS2LD.ELF (OPL) nos dispositivos suportados */
int opl_find_elf(char *out_path, int max_len);

/* Prepara argumentos BDM/mini, CFG/<ID>.cfg, CHT e executa o jogo via OPL */
int opl_launch(const GameItem *game, const GameConfig *cfg);

#endif
