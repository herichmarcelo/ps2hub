#ifndef HUB_EXIT_H
#define HUB_EXIT_H

/* PS2 HUB: volta ao HUB pelos seis botoes (hub_exit.c) */
void hub_before_reset(void);
void hub_after_reset(int forced);
void hub_exit(char *path);

#endif
