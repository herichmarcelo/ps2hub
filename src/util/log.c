#include "util/log.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"

#include <kernel.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#define LOG_LINES 8
#define LOG_LEN 256

static char s_lines[LOG_LINES][LOG_LEN];
static int s_next;
static int s_count;
static int s_debug;
static FILE *s_file;          /* host:launcher.log (PCSX2/ps2link): fica aberto */
static char s_log_path[96];   /* console real: cada linha abre, acrescenta e fecha o arquivo */
static int s_log_sema = -1;

/* partidas.txt: as linhas de cada jogo aberto, para a prova nao se perder depois de ligar o console duas vezes */
#define PLAY_MAX (128 * 1024)
static char s_play[6144] __attribute__((aligned(64)));
static int s_play_len = -1; /* -1 = nao esta guardando */

/* O MMCE (SD2PSX) so grava o arquivo no SD ao fechar: com o FILE* aberto, um travamento
 * deixava o SD sem nenhum launcher.log. Abrir/acrescentar/fechar por linha garante a linha salva. */
/* Diagnostico: quem esta gravando no log agora e em que fase (lido pelo vigia, que nao usa esta trava) */
static volatile int s_owner_tid = -1;
static volatile const char *s_owner_phase = "-";
static volatile clock_t s_owner_since = 0;

static void file_append(const char *text, int len)
{
    if (!s_log_path[0] || len <= 0)
        return;
    if (s_log_sema >= 0) WaitSema(s_log_sema);
    s_owner_since = clock();
    s_owner_tid = GetThreadId();
    static char abuf[512] __attribute__((aligned(64))); /* mmceman: gravar de buffer alinhado */
    if (len > (int)sizeof(abuf)) len = (int)sizeof(abuf);
    memcpy(abuf, text, len);
    s_owner_phase = "open";
    int fd = open(s_log_path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd >= 0) {
        s_owner_phase = "write";
        write(fd, abuf, len);
        s_owner_phase = "close";
        close(fd);
    }
    s_owner_phase = "-";
    s_owner_tid = -1;
    if (s_log_sema >= 0) SignalSema(s_log_sema);
}

int log_owner(const char **phase, int *held_secs)
{
    int t = s_owner_tid;
    if (phase) *phase = (const char *)s_owner_phase;
    if (held_secs) *held_secs = t >= 0 ? (int)((clock() - s_owner_since) / CLOCKS_PER_SEC) : 0;
    return t;
}

const char *log_file_path(void) { return s_log_path; }
int log_sema_id(void) { return s_log_sema; }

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
    if (s_log_path[0]) {
        char line[LOG_LEN + 8];
        int n = snprintf(line, sizeof(line), "[%s] %s\n", prefix, buf);
        if (n > (int)sizeof(line) - 1) n = (int)sizeof(line) - 1;
        file_append(line, n);
        if (s_play_len >= 0 && s_play_len + n < (int)sizeof(s_play)) {
            memcpy(s_play + s_play_len, line, n);
            s_play_len += n;
        }
    }
    push_line(prefix, buf);
}

void log_init(void)
{
    memset(s_lines, 0, sizeof(s_lines));
    s_next = 0;
    s_count = 0;
    s_debug = 0;
    s_log_path[0] = 0;
    if (s_log_sema < 0) {
        ee_sema_t sema;
        memset(&sema, 0, sizeof(sema));
        sema.init_count = 1;
        sema.max_count = 1;
        s_log_sema = CreateSema(&sema);
    }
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

/* No console real nao existe host:. Grava o log no dispositivo indicado (ex.: mass0:/launcher.log),
 * guardando o log do boot anterior como launcher_prev.log: depois de um travamento e de reiniciar,
 * o log da sessao que travou continua la. Cada linha e gravada na hora (abre/acrescenta/fecha). */

/* Copia src para dst em blocos de 2 KB (dispositivo sem rename, ex.: MMCE). */
static void copy_file_chunked(const char *src, const char *dst)
{
    int in = open(src, O_RDONLY);
    if (in < 0)
        return;
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out >= 0) {
        static char buf[2048] __attribute__((aligned(64)));
        int r;
        while ((r = read(in, buf, sizeof(buf))) > 0) {
            if (write(out, buf, r) != r)
                break;
        }
        close(out);
    }
    close(in);
}

void log_play_begin(const char *title)
{
    if (!s_log_path[0])
        return;
    s_play_len = 0;
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    log_info("==== %04d-%02d-%02d %02d:%02d %s ====", t ? t->tm_year + 1900 : 0, t ? t->tm_mon + 1 : 0, t ? t->tm_mday : 0,
             t ? t->tm_hour : 0, t ? t->tm_min : 0, title ? title : "");
}

void log_play_save(void)
{
    if (s_play_len <= 0 || !s_log_path[0]) {
        s_play_len = -1;
        return;
    }
    char path[112];
    snprintf(path, sizeof(path), "%s", s_log_path);
    char *name = strrchr(path, '/');
    name = name ? name + 1 : strchr(path, ':') + 1;
    snprintf(name, sizeof(path) - (size_t)(name - path), "partidas.txt");
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd >= 0 && lseek(fd, 0, SEEK_END) > PLAY_MAX) { /* cheio: recomeca */
        close(fd);
        remove(path);
        fd = open(path, O_WRONLY | O_CREAT, 0666);
    }
    if (fd >= 0) {
        write(fd, s_play, s_play_len);
        close(fd);
    }
    s_play_len = -1;
}

int log_open_file(const char *dir)
{
    if (s_file || s_log_path[0]) /* PCSX2 (host:) ou ja aberto */
        return 0;
    if (!dir || !dir[0])
        return -1;
    char cur[96], prev[96];
    snprintf(cur, sizeof(cur), "%slauncher.log", dir);
    snprintf(prev, sizeof(prev), "%slauncher_prev.log", dir);

    /* Guarda o log da sessao anterior (a que pode ter travado) */
    int fd = open(cur, O_RDONLY);
    if (fd >= 0) {
        close(fd);
        remove(prev);
        if (rename(cur, prev) != 0)
            copy_file_chunked(cur, prev);
        remove(cur);
    }

    /* Confere se da para criar o arquivo neste dispositivo */
    fd = open(cur, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return -1;
    close(fd);
    snprintf(s_log_path, sizeof(s_log_path), "%s", cur);

    char line[LOG_LEN + 8];
    int n = snprintf(line, sizeof(line), "[I] LOG: gravando em %s\n", cur);
    file_append(line, n);
    for (int i = 0; i < s_count; i++) { /* linhas emitidas antes de o arquivo existir */
        int idx = (s_next - s_count + i + LOG_LINES) % LOG_LINES;
        n = snprintf(line, sizeof(line), "%s\n", s_lines[idx]);
        if (n > (int)sizeof(line) - 1) n = (int)sizeof(line) - 1;
        file_append(line, n);
    }
    return 0;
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
    gfx_rect(16, gfx_h() - 180, gfx_w() - 32, 160, BG);
    gfx_alpha(0x80);

    for (i = 0; i < s_count; i++) {
        idx = (s_next - s_count + i + LOG_LINES) % LOG_LINES;
        int y = gfx_h() - 170 + i * 18;
        gfx_text(&gfx_font_mono, 24, y, s_lines[idx], TEXT2);
    }
}
