#ifndef PS2L_FAVORITES_H
#define PS2L_FAVORITES_H

#include "games/game.h"
#include <stddef.h>

/* Favoritos e ultimos jogados. Ficam em favoritos.txt e recentes.txt na pasta do HUB, uma chave por linha:
 *   PS2|SLUS_210.65   PS1|SCUS_944.26   APP|mass:/APPS/x.elf   EMU|SNES|Aladdin.sfc
 * Um jogo que sumiu (pendrive tirado) nao aparece nas listas, mas a linha fica no arquivo. */

#define FAV_KEY_LEN 320

/* Le os arquivos. Pode ser chamada varias vezes: so le de novo enquanto nenhum arquivo foi achado. */
void favs_load(void);

/* Chave do jogo. console = NULL ou "" na tela Meus Jogos; o id do console (SNES, POPS...) nos emuladores. */
void favs_key(const char *console, const GameItem *g, char *out, size_t n);

int favs_is_fav(const char *key);
int favs_toggle(const char *key);         /* devolve 1 se ficou favorito, 0 se saiu; grava o arquivo */
void favs_recent_push(const char *key);   /* poe no topo dos ultimos jogados e grava */
int favs_recent_count(void);
const char *favs_recent_at(int i);        /* 0 = o mais recente */
unsigned favs_generation(void);           /* muda a cada alteracao: serve para refazer listas */

/* PT-BR (aba de jogos dublados / legendados): "(BR)" no nome entra sozinho; L3 marca os outros (ptbr.txt). */
int favs_name_is_br(const GameItem *g);
int favs_br_marked(const char *key);
int favs_br_toggle(const char *key);      /* devolve 1 se ficou marcado; grava o arquivo */

/* Estatisticas (estatisticas.txt, nos mesmos lugares dos favoritos), uma linha por jogo:
 *   chave|vezes|segundos|estrelas|ultima_vez        (ultima_vez em segundos desde 1970, relogio do PS2)
 * e no maximo uma linha "!partida|inicio|chave" com o jogo aberto por ultimo, para somar o tempo na volta.
 * O tempo so e somado quando o jogo volta ao HUB pelo atalho (igr_came_back). */
typedef struct {
    unsigned plays;    /* vezes que o jogo foi aberto pelo HUB */
    unsigned seconds;  /* tempo das partidas que voltaram pelo atalho */
    int stars;         /* 0 = sem nota, 1 a 5 */
    long last;         /* ultima vez que foi aberto (0 = nunca) */
} GameStats;

#define STATS_MAX_SESSION_S (24 * 60 * 60) /* partida maior que 24 h e descartada (padrao do design D7) */

void stats_boot(void);                            /* le o arquivo e fecha a partida aberta (chamar depois do ini) */
void stats_game_started(const char *key);         /* +1 vez e partida aberta; grava */
int stats_get(const char *key, GameStats *out);   /* 1 se o jogo tem linha */
int stats_set_stars(const char *key, int stars);  /* 0 a 5; devolve 1 se gravou */
int stats_count(void);
const char *stats_key_at(int i, GameStats *out);

#endif
