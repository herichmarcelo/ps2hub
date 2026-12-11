#ifndef PS2L_LOG_H
#define PS2L_LOG_H

void log_init(void);
void log_info(const char *fmt, ...);
void log_warn(const char *fmt, ...);
int log_open_file(const char *dir); /* dir com barra final, ex.: "mass0:/" */
void log_error(const char *fmt, ...);

/* Diagnostico (vigia): tid que esta gravando no log (-1 = ninguem), fase e ha quantos segundos. */
int log_owner(const char **phase, int *held_secs);
const char *log_file_path(void);
int log_sema_id(void); /* "" se o log nao esta em arquivo */

/* Overlay de debug (SELECT). */
int log_debug_visible(void);
void log_toggle_debug(void);
void log_draw_overlay(void);

#endif
