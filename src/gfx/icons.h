#ifndef PS2L_ICONS_H
#define PS2L_ICONS_H

#include <tamtypes.h>

typedef enum {
    ICON_GAMES = 0,
    ICON_APPS,
    ICON_STORE,
    ICON_DOWNLOADS,
    ICON_SETTINGS
} IconId;

/* Ícones em traço com primitivas (sem textura = 0 VRAM extra na Fase 1). */
void gfx_icon(IconId id, float cx, float cy, float size, u64 color);

#endif
