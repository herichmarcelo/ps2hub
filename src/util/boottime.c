#include "util/boottime.h"
#include "util/log.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define BOOT_MARK_MAX 24

static clock_t s_t0, s_last;
static int s_started = 0, s_done = 0, s_n = 0;
static const char *s_name[BOOT_MARK_MAX];
static unsigned s_ms[BOOT_MARK_MAX];

static unsigned ms_between(clock_t a, clock_t b)
{
    return (unsigned)(((long long)(b - a) * 1000) / CLOCKS_PER_SEC);
}

void boot_mark(const char *stage)
{
    clock_t now = clock();
    if (!s_started) { /* primeira chamada: o inicio do main ja foi marcado por boot_mark("inicio") */
        s_started = 1;
        s_t0 = s_last = now;
        return;
    }
    if (s_done) return;
    unsigned d = ms_between(s_last, now);
    s_last = now;
    if (s_n < BOOT_MARK_MAX) { s_name[s_n] = stage; s_ms[s_n] = d; s_n++; }
    log_info("BOOT-TEMPO: %s %u ms (total %u ms)", stage, d, ms_between(s_t0, now));
}

void boot_mark_done(void)
{
    if (!s_started || s_done) return;
    boot_mark("primeiro quadro");
    s_done = 1;
    char line[600];
    int p = snprintf(line, sizeof(line), "BOOT-TEMPO resumo: total %u ms |", ms_between(s_t0, s_last));
    for (int i = 0; i < s_n && p > 0 && p < (int)sizeof(line) - 1; i++)
        p += snprintf(line + p, sizeof(line) - (size_t)p, " %s=%u", s_name[i], s_ms[i]);
    log_info("%s", line);
}
