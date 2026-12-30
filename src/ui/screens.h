#ifndef PS2L_SCREENS_H
#define PS2L_SCREENS_H

void hub_init(void);
void hub_update(float dt);
void hub_draw(void);

void games_init(void);
void games_update(float dt);
void games_draw(void);

void emulators_init(void);
void emulators_update(float dt);
void emulators_draw(void);

void apps_init(void);
void apps_update(float dt);
void apps_draw(void);

void store_init(void);
void store_update(float dt);
void store_draw(void);
void store_cleanup(void);

void downloads_init(void);
void downloads_update(float dt);
void downloads_draw(void);

void settings_init(void);
void settings_update(float dt);
void settings_draw(void);
void settings_video_sync(void); /* o modo de video mudou fora da tela de Configuracoes */
void settings_remote_sync(void); /* tema ou idioma mudados pelo celular */
int settings_uses_start(void);  /* 1 = teclado aberto: START confirma o texto, nao volta ao inicio */

void filemanager_init(void);
void filemanager_update(float dt);
const char *filemanager_pane_path(int pane);
void filemanager_diag_reset(void); /* volta a registrar os primeiros quadros */ /* diagnostico: caminho atual do painel 0/1 */
void filemanager_draw(void);

void utilities_init(void);
void utilities_update(float dt);
void utilities_draw(void);
int utilities_uses_start(void); /* 1 = teclado aberto: START confirma o texto, nao volta ao inicio */

void text_editor_init(void);
void text_editor_update(float dt);
void text_editor_draw(void);

void wizard_init(void);
void wizard_update(float dt);
void wizard_draw(void);

void hms_init(void);
void hms_update(float dt);
void hms_draw(void);

/* Atualizacao pela internet (ui/update.c) */
void update_screen_init(void);
int  update_screen_uses_start(void);
void update_screen_update(float dt);
void update_screen_draw(void);

/* Servidor FTP (ui/ftp.c) */
void ftp_screen_init(void);
void ftp_screen_leave(void);
int  ftp_screen_uses_start(void);
void ftp_screen_update(float dt);
void ftp_screen_draw(void);
void hublink_init(void);
void hublink_update(float dt);
void hublink_draw(void);
/* Liga ou desliga o servidor do HUB Link fora da tela, conforme "HUB Link sempre ligado" (launcher.ini). */
void hublink_background_apply(void);
/* Chamada a cada quadro pelo app, em qualquer tela: botoes e pedidos do celular quando o servidor esta ligado. */
void hublink_background_tick(void);

#endif
