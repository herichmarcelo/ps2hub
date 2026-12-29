#ifndef PS2L_INTRO_H
#define PS2L_INTRO_H

/* Tela de entrada do boot: logo H e jogos achados por dispositivo, desenhada por uma thread de prioridade baixa
 * enquanto a principal procura jogos e emuladores. Entre start e stop nada mais pode usar o gfx. */
void intro_start(void);
void intro_set_stage(int stage); /* 0 = jogos, 1 = emuladores */
void intro_stop(void);           /* espera o quadro em andamento e grava no log quadros e tempo */

#endif
