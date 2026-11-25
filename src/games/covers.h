#ifndef PS2L_COVERS_H
#define PS2L_COVERS_H

#include "games/game.h"
#include <tamtypes.h>

void covers_init(void);

/* Desenha a capa na posição (x, y) com dimensões (w, h).
   Se houver imagem carregada em cache LRU, desenha a textura.
   Caso contrário, renderiza o placeholder estilizado com disco. */
void covers_draw(const GameItem *game, float x, float y, float w, float h);

#endif
