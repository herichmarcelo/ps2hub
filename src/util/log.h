#ifndef PS2L_LOG_H
#define PS2L_LOG_H

void log_init(void);
void log_info(const char *fmt, ...);
void log_warn(const char *fmt, ...);
int log_open_file(const char *dir); /* dir com barra final, ex.: "mass0:/" */
void log_error(const char *fmt, ...);

/* Overlay de debug (SELECT). */
int log_debug_visible(void);
void log_toggle_debug(void);
void log_draw_overlay(void);

#endif
