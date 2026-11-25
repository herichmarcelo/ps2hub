#include "util/log.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LOG_LINES 8
#define LOG_LEN 256

static char s_lines[LOG_LINES][LOG_LEN];
static int s_next;
static int s_count;
static int s_debug;
static FILE *s_file;

static void push_line(const char *prefix, const char *msg)
{
    snprintf(s_lines[s_next], LOG_LEN, "%s %.240s", prefix, msg);
    s_next = (s_next + 1) % LOG_LINES;
    if (s_count < LOG_LINES)
        s_count++;
}

static void emit(const char *prefix, const char *fmt, va_list ap)
{
    char buf[LOG_LEN];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    printf("[%s] %s\n", prefix, buf);
    if (s_file) {
        fprintf(s_file, "[%s] %s\n", prefix, buf);
        fflush(s_file);
    }
    push_line(prefix, buf);
}

void log_init(void)
{
    memset(s_lines, 0, sizeof(s_lines));
    s_next = 0;
    s_count = 0;
    s_debug = 0;
    /* host: só existe com ps2link / HostFS no PCSX2. Falha em silêncio. */
    s_file = fopen("host:launcher.log", "w");
}

void log_info(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    emit("I", fmt, ap);
    va_end(ap);
}

void log_warn(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    emit("W", fmt, ap);
    va_end(ap);
}

void log_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    emit("E", fmt, ap);
    va_end(ap);
}

int log_debug_visible(void)
{
    return s_debug;
}

void log_toggle_debug(void)
{
    s_debug = !s_debug;
}

void log_draw_overlay(void)
{
    int i;
    int idx;

    if (!s_debug)
        return;

    gfx_alpha(0x70);
    gfx_rect(16, GFX_H - 180, GFX_W - 32, 160, BG);
    gfx_alpha(0x80);

    for (i = 0; i < s_count; i++) {
        idx = (s_next - s_count + i + LOG_LINES) % LOG_LINES;
        int y = GFX_H - 170 + i * 18;
        gfx_text(&gfx_font_mono, 24, y, s_lines[idx], TEXT2);
    }
}
