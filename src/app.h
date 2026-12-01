#ifndef PS2L_APP_H
#define PS2L_APP_H

#include <tamtypes.h>

typedef enum {
    SCREEN_HOME = 0,
    SCREEN_GAMES,
    SCREEN_EMULATORS,
    SCREEN_APPS,
    SCREEN_STORE,
    SCREEN_DOWNLOADS,
    SCREEN_SETTINGS,
    SCREEN_FILEMANAGER,
    SCREEN_UTILITIES,
    SCREEN_TEXT_EDITOR,
    SCREEN_WIZARD,
    SCREEN_MEDIA
} ScreenId;

typedef struct {
    ScreenId screen;
    unsigned accent_index; /* 0 azul 1 verde 2 laranja 3 roxo */
} AppState;

void app_init(void);
void app_tick(float dt);
void app_draw(void);
void app_goto(ScreenId id);
void app_draw_placeholder(const char *title_key);
AppState *app_state(void);
unsigned app_accent(void);

#endif
