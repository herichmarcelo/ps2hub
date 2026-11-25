#ifndef PS2L_GAMES_H
#define PS2L_GAMES_H

void games_init(void);
void games_update(float dt);
void games_draw(void);

void games_enter_normal(void);
void games_enter_emulator(const char *console_id);
int  games_is_emulator_mode(void);
const char *games_get_emulator_console(void);

#endif
