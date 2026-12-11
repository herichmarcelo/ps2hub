#ifndef PS2L_UI_TEXT_H
#define PS2L_UI_TEXT_H

#include "gfx/gfx.h"

/* Textos e cabecalho que precisam caber na tela. Medidas em pontos (gfx_w / gfx_h). */

/* 1 = arrumacao compacta: 480i, 480p, 576i/p, 1080i (960x540) e VGA ate 800x600 */
int ui_compact(void);
/* Cabecalho compacto (linha em y = 84): titulo em cima, selos ou abas embaixo, sem um cobrir o outro */
int ui_title_y(void);
/* Altura dos selos do cabecalho: 50 na arrumacao compacta, 86 na de 720p */
int ui_tag_y(void);

/* Copia s em out; se passar de max_w, corta e termina em "..." */
void ui_fit(const gfx_font *f, const char *s, int max_w, char *out, int n);
/* Desenha s numa linha de no maximo max_w; devolve a largura usada */
int ui_text(const gfx_font *f, int x, int y, int max_w, const char *s, unsigned rgb);
/* Texto no meio de w com a letra f; se nao couber, a de dados; se ainda nao couber, corta com "..." */
void ui_center(const gfx_font *f, int x, int y, int w, const char *s, unsigned rgb);
/* Titulo de janela: letra de titulo; se nao couber em max_w, letra de interface na mesma altura. Devolve a largura */
int ui_head(int x, int y, int max_w, const char *s, unsigned rgb);
/* Titulo na faixa do topo de uma janela (comeca em y, altura h): mesma escolha de letra, no meio da altura */
void ui_bar_head(int x, int y, int h, int max_w, const char *s, unsigned rgb);
/* Titulo no meio da tela */
void ui_head_center(int y, const char *s, unsigned rgb);
/* Desenha s em ate max_lines linhas, quebrando entre palavras; devolve quantas linhas usou */
int ui_text_wrap(const gfx_font *f, int x, int y, int max_w, int line_h, int max_lines, const char *s, unsigned rgb);
/* Texto comprido num espaco de max_w x max_h: letra de interface; se nao couber inteiro, a de dados, que e menor.
   Devolve a altura usada */
int ui_text_block(int x, int y, int max_w, int max_h, const char *s, unsigned rgb);
/* O mesmo, com as linhas no meio da altura */
int ui_text_block_mid(int x, int y, int max_w, int max_h, const char *s, unsigned rgb);
/* Letreiro do rodape do tema Sly Cooper: no meio do espaco livre entre x0 e x1, ou nao aparece */
void ui_sly_emblem(int x0, int x1, int y);
/* Fila de abas com L1 e R1 nas pontas, entre x e x1. Quando nao cabe (480i, "Letra grande"), L1 e R1 ficam parados e a
   fila anda ate a aba ativa aparecer. glow = 1: com brilho na aba ativa, nos temas arredondados */
void ui_tabs(int x, int y, int x1, const char *const *keys, int count, int active, int glow);
/* y do texto para as maiusculas ficarem no meio de uma caixa que comeca em y e tem altura h */
int ui_mid(const gfx_font *f, int y, int h);
/* Barra de rolagem de 4 pontos de largura; nao desenha nada quando a lista cabe inteira */
void ui_list_bar(int x, int y, int h, int total, int vis, int top);
/* Caminho de arquivo: se nao couber, corta o comeco ("...pasta/arquivo.elf") */
void ui_path(const gfx_font *f, int x, int y, int max_w, const char *s, unsigned rgb);

#endif
