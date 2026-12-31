#ifndef PS2L_EMBER_H
#define PS2L_EMBER_H

#include "games/game.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Localiza o executável ember.elf nos diretórios do sistema */
int ember_find_elf(char *out_path, int max_len);

/* Retorna 1 se o motor Ember está disponível em disco/USB, 0 caso contrário */
int ember_is_available(void);

/* Inicia o jogo de PlayStation 1 usando o motor Ember. Retorna 1 se nao abriu e ja avisou na tela, -1 em outra falha. */
int ember_launch(const GameItem *game);

#ifdef __cplusplus
}
#endif

#endif /* PS2L_EMBER_H */
