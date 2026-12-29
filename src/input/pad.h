#ifndef PS2L_PAD_H
#define PS2L_PAD_H

#include <stdint.h>

int pad_init(void);
void pad_shutdown(void);
void pad_poll(void);
void pad_wait_ready(int max_ms);

int pad_pressed(uint32_t mask);
int pad_held(uint32_t mask);

/* HUB Link: um toque de botao vindo do celular (mascara PAD_*). Pode ser chamado de outra thread.
 * O botao fica apertado por 2 quadros e solto por 1, como um toque no controle 1. 0 = fila cheia. */
int pad_inject(uint32_t mask);

#endif
