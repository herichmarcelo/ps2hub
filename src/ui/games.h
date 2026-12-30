#ifndef PS2L_GAMES_H
#define PS2L_GAMES_H

#include <stddef.h>
#include "games/game.h"

/* Chave da capa de um jogo: "ID|NOME", so "ID" ou so "NOME" (no maximo 63 caracteres). A tela pede a
 * capa com ela e a tarefa de capas tira dela o nome do arquivo em COVER, entao os dois chegam sempre
 * ao mesmo arquivo, ate quando o nome e cortado. */
#define GAMES_COVER_KEY_LEN 128 /* "SNES_<slug>|<nome do arquivo>": com 64 o nome era cortado e a capa nao era achada */
void games_cover_key(const GameItem *g, char *out_key, size_t max_len);

void games_init(void);
void games_update(float dt);
void games_draw(void);
/* Tela inicial: capa de um jogo de Meus Jogos. big = o destaque, desenhado uma vez por quadro */
void games_draw_cover(const GameItem *g, int x, int y, int w, int h, int big);
int games_uses_start(void); /* 1 = aviso de erro aberto: START fecha o aviso, nao volta ao inicio */

void games_enter_normal(void);
void games_enter_emulator(const char *console_id);
int  games_is_emulator_mode(void);
/* HUB Link: escolhe o jogo pelo caminho (vista Todos de Meus Jogos); 1 = achado */
int  games_select_path(const char *path);
/* Abre o jogo selecionado no proximo quadro, como um X. pad_inject nao serve quando o X que pediu ainda esta apertado */
void games_play_selected(void);
/* HUB Link: jogo selecionado em Meus Jogos, ou NULL */
const GameItem *games_selected(void);
const char *games_get_emulator_console(void);

/* Modo diagnostico (L1 ao entrar em Meus Jogos): sem rede, capas, SMB e icones de save. */
extern int g_games_diag;

#endif
