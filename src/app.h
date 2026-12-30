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
    SCREEN_MEDIA,
    SCREEN_HUBLINK, /* HUB Link: o celular gerencia jogos e capas pela rede */
    SCREEN_FTP,     /* Servidor FTP: o computador abre as unidades do PS2 */
    SCREEN_UPDATE   /* Atualizacao: novidades da versao nova e a escolha de instalar */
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
/* Troca o modo de video com rede de seguranca. 480i/576i: grava na hora. HD/VGA: mostra o modo, pede START e so
 * entao grava; sem resposta volta ao modo que estava gravado. */
void app_video_change(int mode);
/* O usuario viu a imagem neste modo e confirmou: grava, e os proximos boots nao perguntam de novo */
void app_video_keep(int mode);
int app_video_confirm_active(void);

#endif
