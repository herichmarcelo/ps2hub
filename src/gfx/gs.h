#ifndef PS2L_GS_H
#define PS2L_GS_H

#include <gsKit.h>
#include <gsToolkit.h>

int gfx_init(void);
void gfx_begin_frame(void);
void gfx_end_frame(void);

GSGLOBAL *gfx_gs(void);
GSFONTM *gfx_font(void);

int gfx_width(void);
int gfx_height(void);
float gfx_safe_x(void);
float gfx_safe_y(void);

#endif
