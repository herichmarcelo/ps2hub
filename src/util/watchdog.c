#include "watchdog.h"
#include "log.h"
#include "irx/irx_modules.h"
#include "gfx/gfx.h"
#include <kernel.h>
#include <debug.h>
#include <rom0_info.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#ifndef APP_VERSION
#define APP_VERSION "?"
#endif

#define WD_MAX_TID 64  /* threads acompanhadas (o log mostra tids ate ~20) */
#define WD_MAX_FD 64   /* descritores da libcglue */
#define WD_PATH_LEN 72

static volatile unsigned s_main_ticks = 0;
static volatile const char *s_main_step = "boot";
static volatile const char *s_dl_step = "-";
static volatile int s_sio2_owner = -1;
static volatile clock_t s_sio2_since = 0;
static volatile int s_stopped = 0;
static volatile int s_last_stalled = 0;
static int s_main_tid = -1;
static int s_tid = -1;
static int s_writer_tid = -1;
static int s_writer_sema = -1;
static int s_screen_on = 0;

/* Pedido de gravacao do retrato: o vigia pede, o gravador grava. Se o gravador nao
 * terminar, o acesso a arquivos parou e o vigia mostra o retrato na tela. */
static volatile unsigned s_write_req = 0;
static volatile unsigned s_write_done = 0;
static volatile int s_write_len = 0;
static volatile clock_t s_write_since = 0;

/* Operacao de arquivo em andamento em cada thread (wrappers de _open/_read/_write/_close/_stat) */
static volatile const char *s_io_op[WD_MAX_TID];
static char s_io_path[WD_MAX_TID][WD_PATH_LEN];
static volatile clock_t s_io_since[WD_MAX_TID];
static char s_fd_path[WD_MAX_FD][WD_PATH_LEN];

static unsigned char s_stack[8192] __attribute__((aligned(16)));
static unsigned char s_writer_stack[8192] __attribute__((aligned(16)));
static char s_report[3072] __attribute__((aligned(64))); /* mmceman: gravar de buffer alinhado */
static char s_screen[3072];

static int secs_since(clock_t t)
{
    return (int)((clock() - t) / CLOCKS_PER_SEC);
}

/* Acrescenta texto sem nunca passar do fim do buffer. */
static int add(char *buf, int size, int n, const char *fmt, ...)
{
    if (n >= size - 1)
        return n;
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf + n, size - n, fmt, ap);
    va_end(ap);
    if (r < 0)
        return n;
    n += r;
    return n >= size ? size - 1 : n;
}

static const char *status_name(int st)
{
    switch (st) {
    case THS_RUN: return "RODANDO";
    case THS_READY: return "PRONTA";
    case THS_WAIT: return "ESPERA";
    case THS_SUSPEND: return "SUSPENSA";
    case THS_WAITSUSPEND: return "ESP+SUSP";
    case THS_DORMANT: return "DORMENTE";
    default: return "?";
    }
}

/* Fim do caminho (a parte que identifica o arquivo), para caber numa linha da tela. */
static const char *path_tail(const char *p, int max)
{
    int len = (int)strlen(p);
    return len > max ? p + (len - max) : p;
}

/* Retrato completo: passos, dono do log e do SIO2, e o estado + operacao de arquivo de cada thread. */
static int build_report(char *buf, int size, int stalled)
{
    int n = 0;
    const char *phase = "-";
    int log_secs = 0, sio2_secs = 0;
    int log_tid = log_owner(&phase, &log_secs);
    int sio2_tid = watchdog_sio2_owner(&sio2_secs);
    int wpend = (s_write_done != s_write_req) ? secs_since(s_write_since) : 0;
    n = add(buf, size, n, "=== VIGIA v%s t=%ds | principal tid=%d parada ha %ds\n", APP_VERSION,
            (int)(clock() / CLOCKS_PER_SEC), s_main_tid, stalled);
    n = add(buf, size, n, " passo='%s'\n capas_dl='%s'\n", (const char *)s_main_step, (const char *)s_dl_step);
    n = add(buf, size, n, " LOG tid=%d fase=%s ha %ds | SIO2 tid=%d ha %ds | gravacao vigia pendente ha %ds\n",
            log_tid, phase, log_tid >= 0 ? log_secs : 0, sio2_tid, sio2_tid >= 0 ? sio2_secs : 0, wpend);
    n = add(buf, size, n, " semaforos: log=%d sio2=%d vsync=%d | vigia tid=%d gravador tid=%d\n", log_sema_id(),
            sio2_sema_id(), gfx_vsync_sema_id(), s_tid, s_writer_tid);
    for (int t = 1; t < WD_MAX_TID; t++) {
        ee_thread_status_t st;
        memset(&st, 0, sizeof(st));
        if (ReferThreadStatus(t, &st) < 0 || st.status == 0)
            continue;
        char wait[20] = "-";
        if (st.status & THS_WAIT) {
            if (st.waitType == TSW_SEMA)
                snprintf(wait, sizeof(wait), "sema#%u", (unsigned)st.waitId);
            else if (st.waitType == TSW_SLEEP)
                snprintf(wait, sizeof(wait), "sleep");
        }
        n = add(buf, size, n, " t%-2d %-8s p%-3d %-8s f=%08x", t, status_name(st.status), st.current_priority, wait,
                (unsigned)(unsigned long)st.func);
        const char *op = (const char *)s_io_op[t];
        if (op)
            n = add(buf, size, n, " %s %s %ds", op, path_tail(s_io_path[t], 34), secs_since(s_io_since[t]));
        n = add(buf, size, n, "\n");
    }
    return n;
}

/* vigia.txt na mesma pasta do launcher.log */
static void vigia_path(char *out, int size)
{
    const char *lp = log_file_path();
    out[0] = 0;
    if (!lp || !lp[0])
        return;
    const char *slash = strrchr(lp, '/');
    if (!slash)
        slash = strrchr(lp, ':');
    int dir = slash ? (int)(slash - lp) + 1 : 0;
    snprintf(out, size, "%.*svigia.txt", dir, lp);
}

/* Tela de texto do ps2sdk (debug): escreve direto no GS, sem passar pelo IOP. */
static void screen_show(int stalled)
{
    build_report(s_screen, sizeof(s_screen), stalled);
    if (!s_screen_on) {
        init_scr();
        s_screen_on = 1;
    } else {
        scr_clear();
    }
    scr_setXY(0, 0);
    scr_printf("PS2 HUB %s - O VIGIA DETECTOU UM TRAVAMENTO\n", APP_VERSION);
    scr_printf("Fotografe esta tela. Depois desligue e mande o launcher.log\n\n");
    char *p = s_screen;
    while (*p) {
        char *e = strchr(p, '\n');
        if (e)
            *e = 0;
        scr_printf("%s\n", p);
        if (!e)
            break;
        p = e + 1;
    }
}

static void writer_thread(void *arg)
{
    (void)arg;
    char path[96];
    for (;;) {
        WaitSema(s_writer_sema);
        unsigned req = s_write_req;
        if (!s_stopped) {
            vigia_path(path, sizeof(path));
            if (path[0]) {
                int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
                if (fd >= 0) {
                    write(fd, s_report, s_write_len);
                    close(fd);
                }
                const char *ph;
                int secs = 0;
                int lt = log_owner(&ph, &secs);
                if (!(lt >= 0 && secs >= 3)) /* log preso: nao entra na fila dele */
                    log_warn("Vigia: retrato gravado em %s | principal parada ha %ds | passo='%s'", path,
                             (int)s_last_stalled, (const char *)s_main_step);
            }
        }
        s_write_done = req;
    }
}

static void watchdog_thread(void *arg)
{
    (void)arg;
    unsigned last = 0;
    int stalled = 0;      /* segundos sem a thread principal avancar */
    int log_reported = 0; /* ja pediu retrato por log preso nesta ocorrencia */
    int screen_next = 0;  /* proxima atualizacao da tela (em segundos parados) */
    for (;;) {
        usleep(1000000);
        if (s_stopped)
            continue;
        unsigned now = s_main_ticks;
        if (now == 0) /* boot: so comeca a contar depois do primeiro quadro */
            continue;
        if (now != last) {
            if (stalled >= 3)
                log_info("Vigia: thread principal voltou a andar apos %ds parada", stalled);
            last = now;
            stalled = 0;
            screen_next = 0;
        } else {
            stalled++;
        }
        s_last_stalled = stalled;

        const char *phase;
        int log_secs = 0;
        int log_tid = log_owner(&phase, &log_secs);
        int log_stuck = (log_tid >= 0 && log_secs >= 3);
        if (!log_stuck)
            log_reported = 0;

        int writer_idle = (s_write_done == s_write_req);
        int want = (stalled == 3 || (stalled > 3 && stalled % 10 == 0)) || (log_stuck && !log_reported);
        if (want && writer_idle) {
            s_write_len = build_report(s_report, sizeof(s_report), stalled);
            s_write_since = clock();
            s_write_req++;
            SignalSema(s_writer_sema);
            if (log_stuck)
                log_reported = 1;
            writer_idle = 0;
        }

        /* Gravacao parada ha 8 s com a principal parada: o acesso a arquivos travou. */
        int wpend = writer_idle ? 0 : secs_since(s_write_since);
        if (stalled >= 8 && wpend >= 8 && stalled >= screen_next) {
            screen_show(stalled);
            screen_next = stalled + 10;
        }
    }
}

static int start_thread(void (*fn)(void *), unsigned char *stack, int stack_size)
{
    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = (void *)fn;
    th.stack = stack;
    th.stack_size = stack_size;
    th.gp_reg = &_gp;
    th.initial_priority = 0; /* a mais alta: a thread principal roda com prioridade 1 (log da 1.0.81) */
    int tid = CreateThread(&th);
    if (tid >= 0)
        StartThread(tid, NULL);
    return tid;
}

void watchdog_start(void)
{
    if (s_tid >= 0)
        return;
    s_main_tid = GetThreadId();
    /* O init_scr da tela de texto le o nome da ROM: aquecido agora, depois ele nao precisa do IOP. */
    char rom[32];
    memset(rom, 0, sizeof(rom));
    GetRomName(rom);
    ee_sema_t sema;
    memset(&sema, 0, sizeof(sema));
    sema.init_count = 0;
    sema.max_count = 1;
    s_writer_sema = CreateSema(&sema);
    s_writer_tid = start_thread(writer_thread, s_writer_stack, sizeof(s_writer_stack));
    s_tid = start_thread(watchdog_thread, s_stack, sizeof(s_stack));
    log_info("Vigia: iniciado (tid=%d, gravador tid=%d, thread principal tid=%d) | ROM='%.14s' em cache para a "
             "tela de texto | comeca apos o primeiro quadro",
             s_tid, s_writer_tid, s_main_tid, rom);
}

void watchdog_stop(void) { s_stopped = 1; }
void watchdog_resume(void) { s_stopped = 0; }
void watchdog_main_tick(void) { s_main_ticks++; }
void watchdog_step_main(const char *step) { s_main_step = step; }
void watchdog_step_dl(const char *step) { s_dl_step = step; }

void watchdog_sio2_taken(void)
{
    s_sio2_since = clock();
    s_sio2_owner = GetThreadId();
}

void watchdog_sio2_released(void) { s_sio2_owner = -1; }

int watchdog_sio2_owner(int *held_secs)
{
    int o = s_sio2_owner;
    if (held_secs)
        *held_secs = o >= 0 ? secs_since(s_sio2_since) : 0;
    return o;
}

/* ─── Operacao de arquivo por thread ────────────────────────────────────────────────
 * O linker desvia _open/_read/_write/_close/_stat (a base de open/fopen/fread/fwrite/
 * stat da libc) para ca (Makefile: --wrap). So anota e chama a funcao original. */
int __real__open(const char *path, int flags, ...);
int __real__read(int fd, void *buf, size_t n);
int __real__write(int fd, const void *buf, size_t n);
int __real__close(int fd);
int __real__stat(const char *path, struct stat *st);

static void io_begin(const char *op, const char *path, int fd)
{
    int t = GetThreadId();
    if (t <= 0 || t >= WD_MAX_TID)
        return;
    if (!path) {
        if (fd == 1 || fd == 2)
            path = fd == 1 ? "stdout" : "stderr"; /* printf do log tambem vai ao IOP */
        else
            path = (fd >= 0 && fd < WD_MAX_FD && s_fd_path[fd][0]) ? s_fd_path[fd] : "?";
    }
    strncpy(s_io_path[t], path, WD_PATH_LEN - 1);
    s_io_path[t][WD_PATH_LEN - 1] = 0;
    s_io_since[t] = clock();
    s_io_op[t] = op;
}

static void io_end(void)
{
    int t = GetThreadId();
    if (t > 0 && t < WD_MAX_TID)
        s_io_op[t] = NULL;
}

int __wrap__open(const char *path, int flags, ...)
{
    va_list ap;
    va_start(ap, flags);
    int mode = va_arg(ap, int);
    va_end(ap);
    io_begin("open", path ? path : "?", -1);
    int fd = __real__open(path, flags, mode);
    io_end();
    if (fd >= 0 && fd < WD_MAX_FD && path) {
        strncpy(s_fd_path[fd], path, WD_PATH_LEN - 1);
        s_fd_path[fd][WD_PATH_LEN - 1] = 0;
    }
    return fd;
}

int __wrap__read(int fd, void *buf, size_t n)
{
    io_begin("read", NULL, fd);
    int r = __real__read(fd, buf, n);
    io_end();
    return r;
}

int __wrap__write(int fd, const void *buf, size_t n)
{
    io_begin("write", NULL, fd);
    int r = __real__write(fd, buf, n);
    io_end();
    return r;
}

int __wrap__close(int fd)
{
    io_begin("close", NULL, fd);
    int r = __real__close(fd);
    io_end();
    return r;
}

int __wrap__stat(const char *path, struct stat *st)
{
    io_begin("stat", path ? path : "?", -1);
    int r = __real__stat(path, st);
    io_end();
    return r;
}
