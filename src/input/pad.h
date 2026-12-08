#ifndef PS2L_PAD_H
#define PS2L_PAD_H

#include <stdint.h>

int pad_init(void);
void pad_shutdown(void);
void pad_poll(void);
void pad_wait_ready(int max_ms);

int pad_pressed(uint32_t mask);
int pad_held(uint32_t mask);

#endif
