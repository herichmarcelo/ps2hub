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

void filemanager_init(void);
void filemanager_update(float dt);
void filemanager_draw(void);

void utilities_init(void);
void utilities_update(float dt);
void utilities_draw(void);

void text_editor_init(void);
void text_editor_update(float dt);
void text_editor_draw(void);

void wizard_init(void);
void wizard_update(float dt);
void wizard_draw(void);

void hms_init(void);
void hms_update(float dt);
void hms_draw(void);

#endif
