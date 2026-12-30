/* PS2 de mentira para o ftp_server.c: "mass0:/x" vira /data/mass0/x. Unidades: pendrive, MX4SIO, MMCE e memory card. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include "kernel.h"
#include "fileXio_rpc.h"
#include "net/ftp_server.h"
void *_gp;
const char *hmap(const char *p) {
    static __thread char b[4][900]; static __thread int k; char *o = b[k++ & 3]; const char *c = strchr(p, ':');
    if (!c) { snprintf(o, 900, "%s", p); return o; }
    snprintf(o, 900, "/data/%.*s/%s", (int)(c - p), p, c[1] == '/' ? c + 2 : c + 1); return o;
}
/* Como no PS2: 32 bits a 1 MHz. Comeca 3 segundos antes de dar a volta */
clock_t wall_clock(void) {
    static unsigned base; static int ok; struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    unsigned us = (unsigned)(t.tv_sec * 1000000ull + t.tv_nsec / 1000);
    if (!ok) { ok = 1; base = 0u - 3000000u - us; }
    return (clock_t)(unsigned)(us + base);
}
static pthread_t th; static void *(*fn)(void *);
int CreateThread(ee_thread_t *t) { fn = (void *(*)(void *))t->func; return 1; }
int StartThread(int id, void *a) { (void)id; return pthread_create(&th, 0, fn, a); }
void ExitThread(void) { pthread_exit(0); }
int TerminateThread(int id) { printf("[teste] THREAD DERRUBADA %d\n", id); return 0; }
int DeleteThread(int id) { (void)id; return 0; }
int fileXioOpen(const char *p, int f, int m) { return open(hmap(p), f, m); }
s64 fileXioLseek64(int fd, s64 o, int w) { return lseek(fd, o, w); }
static int held; static pthread_mutex_t bus = PTHREAD_MUTEX_INITIALIZER;
/* O MMCE perde dados com pedidos maiores que 2 KB, e unidade no SIO2 so com a trava */
static void card(int fd, int n) {
    char l[64], t[300]; snprintf(l, 64, "/proc/self/fd/%d", fd); int k = readlink(l, t, 299); t[k > 0 ? k : 0] = 0;
    int c = strstr(t, "/mmce") || strstr(t, "/mc0"), m = strstr(t, "/mass1") != 0;
    if (c && n > 2048) { printf("[teste] FALHA: pedido de %d bytes ao cartao\n", n); fflush(stdout); }
    if ((c || m) && !held) { printf("[teste] FALHA: SIO2 sem a trava\n"); fflush(stdout); }
}
int fileXioRead(int fd, void *b, int n) { card(fd, n); return read(fd, b, n); }
int fileXioWrite(int fd, const void *b, int n) { card(fd, n); int k = write(fd, b, n); return k < 0 ? -errno : k; }
int fileXioClose(int fd) { return close(fd); }
int fileXioRemove(const char *p) { return unlink(hmap(p)); }
int fileXioRmdir(const char *p) { return rmdir(hmap(p)); }
int fileXioRename(const char *a, const char *b) {
    if (!strncmp(a, "mmce", 4) || !strncmp(a, "mc", 2)) { printf("[teste] rename recusado no cartao\n"); return -134; }
    if (access(hmap(b), 0) == 0) return -17; /* FAT: nao troca por cima */
    return rename(hmap(a), hmap(b));
}
int fileXioMkdir(const char *p, int m) { return mkdir(hmap(p), m); }
int sio2_path_uses_bus(const char *p) { return !strncmp(p, "mmce", 4) || !strncmp(p, "mc", 2) || !strncmp(p, "mass1", 5); }
void sio2_lock(void) { pthread_mutex_lock(&bus); held = 1; }
void sio2_unlock(void) { held = 0; pthread_mutex_unlock(&bus); }
int mx4sio_is_loaded(void) { return 1; } int mx4sio_get_unit(void) { return 1; }
int mmce_is_loaded(void) { return 1; } int mmce1_allowed(void) { return 0; }
int net_manager_is_connected(void) { return 1; }
const char *net_manager_get_ip(void) { return "127.0.0.1"; }
const char *net_manager_get_status_str(void) { return "ok"; }
void covers_reload_id(const char *id) { printf("[teste] capa %s\n", id); fflush(stdout); }
static void lg(const char *t, const char *f, va_list ap) { printf("[%s] ", t); vprintf(f, ap); printf("\n"); fflush(stdout); }
void log_info(const char *f, ...) { va_list a; va_start(a, f); lg("info", f, a); va_end(a); }
void log_warn(const char *f, ...) { va_list a; va_start(a, f); lg("warn", f, a); va_end(a); }
void log_error(const char *f, ...) { va_list a; va_start(a, f); lg("erro", f, a); va_end(a); }
int main(void) {
    const char *d[] = { "/data", "/data/mass0", "/data/mass1", "/data/mass2", "/data/mmce0", "/data/mc0", "/data/mass0/DVD", "/data/mass0/COVER" };
    for (unsigned i = 0; i < sizeof d / sizeof *d; i++) mkdir(d[i], 0777);
    ftp_server_start("123456");
    for (;;) {
        usleep(20000);
        if (access("/data/parar", 0) == 0) {
            clock_t a = wall_clock(); ftp_server_stop();
            printf("[teste] parou em %u ms, mudou=%d\n", (unsigned)(wall_clock() - a) / 1000, ftp_server_take_dirty()); fflush(stdout);
            unlink("/data/parar"); FILE *f = fopen("/data/parou", "w"); fclose(f); usleep(300000); ftp_server_start("123456");
        }
    }
}
