#define NEWLIB_PORT_AWARE /* usa fileXio direto, como o hublink_server.c */
/*
 * Servidor FTP do HUB (RFC 959, mais MLSD/SIZE/MDTM/EPSV), para FileZilla, WinSCP e Explorador do Windows.
 *
 * - Uma thread so, sem nenhuma espera longa: cada volta do laco anda um pedaco de cada transferencia.
 * - O lwIP do ps2sdk aceita 5 conexoes TCP ao mesmo tempo (MEMP_NUM_TCP_PCB, tcpip.h) e 9 sockets no total. Por isso
 *   sao no maximo 2 clientes (2 de comando + 2 de dados) e o HUB Link fica desligado enquanto o FTP esta no ar.
 * - So modo passivo (PASV/EPSV): no ativo o PS2 teria de abrir a conexao, e o firewall do Windows a segura.
 * - Raiz "/": uma pasta por unidade (USB, MX4SIO, MMCE1, MMCE2, MC1, MC2).
 * - Arquivo novo e gravado direto. Se ja existe um com o nome, o envio vai para hubftpN.tmp e so troca no fim: um
 *   launcher.elf pela metade nunca toma o lugar do bom.
 * - O driver do MMCE nao sabe renomear (docs/sources.md): nele, e no memory card, a troca e por copia.
 */
#include "net/ftp_server.h"
#include "net/net_manager.h"
#include "games/covers_mgr.h"
#include "irx/irx_modules.h"
#include "util/log.h"

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <time.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <sys/time.h>
#include <kernel.h>
#include <tamtypes.h>
#include <io_common.h>
#include <fileXio_rpc.h>
#include <ps2ip.h>

extern void *_gp;

/* Valores do lwIP do ps2sdk (common/include/tcpip.h); os do newlib sao outros. O teste em Linux troca pelos dele. */
#ifndef LWIP_DONTWAIT
#define LWIP_DONTWAIT 0x08
#endif
#ifndef LWIP_PEEK
#define LWIP_PEEK 0x01
#endif

#define MAX_SESS     2
#define IO_CHUNK     (64 * 1024)
#define NET_CHUNK    (16 * 1024)
#define CARD_BLOCK   2048           /* pedido maior ao MMCE perde dados (mesmo limite do gerenciador de arquivos) */
#define PATH_MAX_LEN 240
#define MC_MAX_WRITE (1024 * 1024)  /* o mesmo limite do HUB Link */
#define COPY_MAX     (32u << 20)    /* troca por copia (sem renomear): ate este tamanho */
#define IDLE_S       300
#define KICK_IDLE_S  10             /* cheio: cai quem esta parado ha mais tempo que isto */
#define DATA_WAIT_S  15
#define STALL_S      45
#define LOGIN_FAILS  5
#define LOGIN_LOCK_S 60

typedef enum { OP_NONE = 0, OP_LIST, OP_MLSD, OP_NLST, OP_RETR, OP_STOR } Op;

typedef struct {
    int c;                 /* socket de comando, -1 = vaga */
    unsigned ip;
    int user_ok, logged, quit;
    time_t last;
    char line[512];
    int ln, skip;
    char cwd[PATH_MAX_LEN + 1];
    char rnfr[PATH_MAX_LEN + 1];
    unsigned long long rest;

    int pl;                /* espera a conexao de dados */
    int d;                 /* conexao de dados */
    Op op;
    int bad;               /* recv/send seguidos com erro */
    u8 *buf;
    int n, off, eof;
    /* arquivo */
    int fd, bus, card;
    int via_tmp;
    char path[PATH_MAX_LEN + 1];
    char tmp[PATH_MAX_LEN + 1];
    unsigned long long done, base, total;
    unsigned long long t0;
    /* pasta */
    DIR *dir;
    int root_i;
    char vname[64];
} Sess;

typedef struct { char name[16]; char dev[16]; } Unit;

static FtpStatus s_st;
static volatile int s_stop = 0;
static volatile int s_dirty = 0;
static int s_tid = -1;
static u8 s_stack[32 * 1024] __attribute__((aligned(16)));
static char s_pass[16];
static Sess s_sess[MAX_SESS];
static Unit s_units[8];
static int s_unit_n = 0;
static int s_pasv_next = 0;
static int s_fails = 0;
static time_t s_lock_until = 0;

static void set_status(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void set_status(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_st.status, sizeof(s_st.status), fmt, ap);
    va_end(ap);
}

/* Milissegundos desde que o servidor abriu. O clock() do ps2sdk tem 32 bits a 1 MHz e da a volta em 71 minutos, menos
 * que o envio de um jogo grande: aqui a diferenca e somada a cada volta do laco. So a thread do servidor chama. */
static unsigned long long now_ms(void)
{
    static unsigned last = 0;
    static unsigned long long us = 0;
    unsigned c = (unsigned)clock();
    us += (unsigned)(c - last);
    last = c;
    return us / 1000ULL;
}

static time_t now_s(void) { return (time_t)(now_ms() / 1000ULL); }

static void u64_str(unsigned long long v, char *out)
{
    char t[24];
    int i = 0, j = 0;
    do { t[i++] = (char)('0' + (int)(v % 10)); v /= 10; } while (v && i < 23);
    while (i > 0) out[j++] = t[--i];
    out[j] = '\0';
}

static int parse_u64(const char *s, unsigned long long *out)
{
    unsigned long long v = 0;
    if (*s < '0' || *s > '9') return 0;
    for (; *s >= '0' && *s <= '9'; s++) v = v * 10 + (unsigned)(*s - '0');
    *out = v;
    return *s == '\0' || *s == ' ';
}

static void reply(Sess *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void reply(Sess *s, const char *fmt, ...)
{
    char b[512];
    va_list ap;
    if (s->c < 0) return;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof(b) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(b) - 3) n = (int)sizeof(b) - 3;
    b[n++] = '\r';
    b[n++] = '\n';
    if (b[0] >= '4' && b[0] <= '5') {
        snprintf(s_st.last_error, sizeof(s_st.last_error), "%.*s", n - 2, b);
        log_warn("FTP: %.*s", n - 2, b);
    }
    for (int sent = 0, t = 0; sent < n && t < 100; ) {
        int k = send(s->c, b + sent, n - sent, LWIP_DONTWAIT);
        if (k > 0) { sent += k; continue; }
        t++;
        usleep(10 * 1000);
        if (t == 100) s->quit = 1;
    }
}

/* ─── Unidades e caminhos ──────────────────────────────────────────────────── */
static DIR *dir_open(const char *path)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    DIR *d = opendir(path);
    if (bus) sio2_unlock();
    return d;
}

static void dir_close(const char *path, DIR *d)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    closedir(d);
    if (bus) sio2_unlock();
}

static void unit_probe(const char *name, const char *dev)
{
    char p[20];
    snprintf(p, sizeof(p), "%s/", dev);
    DIR *d = dir_open(p);
    if (!d) return;
    dir_close(p, d);
    if (s_unit_n >= (int)(sizeof(s_units) / sizeof(s_units[0]))) return;
    snprintf(s_units[s_unit_n].name, sizeof(s_units[0].name), "%s", name);
    snprintf(s_units[s_unit_n].dev, sizeof(s_units[0].dev), "%s", dev);
    s_unit_n++;
}

static void units_refresh(void)
{
    s_unit_n = 0;
    int mx = mx4sio_is_loaded() ? mx4sio_get_unit() : -1;
    int usb = 0;
    for (int u = 0; u < 4; u++) {
        char dev[16], name[16];
        snprintf(dev, sizeof(dev), "mass%d:", u);
        if (u == mx) {
            unit_probe("MX4SIO", dev);
            continue;
        }
        if (usb == 0) snprintf(name, sizeof(name), "USB");
        else snprintf(name, sizeof(name), "USB%d", usb + 1);
        int before = s_unit_n;
        unit_probe(name, dev);
        if (s_unit_n > before) usb++;
    }
    if (mmce_is_loaded()) {
        unit_probe("MMCE1", "mmce0:");
        if (mmce1_allowed()) unit_probe("MMCE2", "mmce1:");
    }
    unit_probe("MC1", "mc0:");
    if (!mx4sio_is_loaded()) unit_probe("MC2", "mc1:"); /* com o MX4SIO o slot 2 nao responde como memory card */
}

/* Junta a pasta atual e o argumento: "/USB/DVD", sem "." nem "..". 0 = caminho invalido */
static int vpath_join(const Sess *s, const char *arg, char *out)
{
    char in[2 * PATH_MAX_LEN + 4];
    if (strlen(arg) > PATH_MAX_LEN) return 0;
    if (arg[0] == '/') snprintf(in, sizeof(in), "%s", arg);
    else snprintf(in, sizeof(in), "%s/%s", s->cwd, arg);
    int n = 0;
    const char *p = in;
    while (*p) {
        while (*p == '/') p++;
        const char *e = p;
        while (*e && *e != '/') {
            if (*e == '\\' || *e == ':' || (unsigned char)*e < 32) return 0;
            e++;
        }
        int k = (int)(e - p);
        if (k == 0) break;
        if (k == 1 && p[0] == '.') {
        } else if (k == 2 && p[0] == '.' && p[1] == '.') {
            while (n > 0 && out[--n] != '/') { }
        } else {
            if (n + 1 + k > PATH_MAX_LEN) return 0;
            out[n++] = '/';
            memcpy(out + n, p, k);
            n += k;
        }
        p = e;
    }
    if (n == 0) out[n++] = '/';
    out[n] = '\0';
    return 1;
}

/* "/USB/DVD/x.iso" -> "mass0:/DVD/x.iso". 0 = unidade que nao existe; 2 = a propria raiz da unidade */
static int vpath_real(const char *v, char *out)
{
    const char *u = v + 1, *e = strchr(u, '/');
    int k = e ? (int)(e - u) : (int)strlen(u);
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < s_unit_n; i++) {
            if ((int)strlen(s_units[i].name) != k || strncasecmp(s_units[i].name, u, k) != 0) continue;
            if (snprintf(out, PATH_MAX_LEN + 1, "%s%s", s_units[i].dev, e ? e : "/") > PATH_MAX_LEN) return 0;
            return (!e || !e[1]) ? 2 : 1;
        }
        if (pass == 0) units_refresh(); /* unidade ligada depois de o cliente entrar */
    }
    return 0;
}

static const char *base_name(const char *p)
{
    const char *b = strrchr(p, '/');
    return b ? b + 1 : p;
}

static int is_mc(const char *p) { return strncmp(p, "mc", 2) == 0; }
static int is_card(const char *p) { return strncmp(p, "mmce", 4) == 0 || is_mc(p); }

/* Arquivos da Sony: a mesma regra do HUB Link (hublink_server.c) */
static int is_sony_file(const char *p)
{
    const char *b = base_name(p);
    return strcasecmp(b, "POPS.ELF") == 0 || strcasecmp(b, "POPS.PAK") == 0 || strcasecmp(b, "POPS_IOX.PAK") == 0 ||
           strcasecmp(b, "IOPRP252.IMG") == 0 || strncasecmp(b, "SCPH", 4) == 0;
}

static int path_stat(const char *path, struct stat *st)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    int r = stat(path, st);
    if (bus) sio2_unlock();
    return r == 0;
}

/* Tamanho pelo proprio arquivo (o stat do newlib pode cortar acima de 2 GB). -1 = nao abriu */
static s64 file_size(const char *path)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    int fd = fileXioOpen(path, FIO_O_RDONLY, 0);
    s64 sz = fd >= 0 ? fileXioLseek64(fd, 0, SEEK_END) : -1;
    if (fd >= 0) fileXioClose(fd);
    if (bus) sio2_unlock();
    return sz;
}

static int file_remove(const char *path)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    int r = fileXioRemove(path);
    if (bus) sio2_unlock();
    return r;
}

static int block_write(int fd, int card, const u8 *p, int n)
{
    if (!card) return fileXioWrite(fd, p, n);
    int w = 0;
    while (w < n) {
        int b = n - w > CARD_BLOCK ? CARD_BLOCK : n - w;
        if (fileXioWrite(fd, p + w, b) != b) break;
        w += b;
    }
    return w;
}

/* Unidade sem "renomear": grava src por cima de dst. buf tem IO_CHUNK bytes. 1 = ok */
static int card_copy(const char *src, const char *dst, u8 *buf)
{
    int bus = sio2_path_uses_bus(src), ok = 1;
    if (bus) sio2_lock();
    fileXioRemove(dst);
    int a = fileXioOpen(src, FIO_O_RDONLY, 0);
    int b = a >= 0 ? fileXioOpen(dst, FIO_O_WRONLY | FIO_O_CREAT, 0666) : -1;
    if (bus) sio2_unlock();
    if (b < 0) ok = 0;
    while (ok) {
        if (bus) sio2_lock();
        int k = 0;
        while (k < IO_CHUNK) {
            int r = fileXioRead(a, buf + k, CARD_BLOCK);
            if (r < 0) ok = 0;
            if (r <= 0) break;
            k += r;
            if (r < CARD_BLOCK) break;
        }
        if (ok && k > 0 && block_write(b, 1, buf, k) != k) ok = 0;
        if (bus) sio2_unlock();
        if (k < IO_CHUNK) break;
    }
    if (bus) sio2_lock();
    if (a >= 0) fileXioClose(a);
    if (b >= 0 && fileXioClose(b) < 0) ok = 0;
    if (bus) sio2_unlock();
    return ok;
}

/* ─── Transferencias ───────────────────────────────────────────────────────── */
static void sock_close(int *s)
{
    if (*s >= 0) close(*s);
    *s = -1;
}

/* Capa nova: a tela troca a textura guardada, como faz o HUB Link */
static void cover_hook(const char *path)
{
    char id[96];
    if (!strstr(path, "/COVER/") || strstr(path, "/EMULADORES/")) return;
    snprintf(id, sizeof(id), "%s", base_name(path));
    char *dot = strrchr(id, '.');
    if (!dot || strcasecmp(dot, ".c16") != 0) return;
    *dot = '\0';
    int n = (int)strlen(id);
    if (n > 2 && strcmp(id + n - 2, "_s") == 0) id[n - 2] = '\0';
    covers_reload_id(id);
}

static int stor_finish(Sess *s, int ok)
{
    if (s->fd >= 0) {
        if (s->bus) sio2_lock();
        if (fileXioClose(s->fd) < 0) ok = 0;
        if (s->bus) sio2_unlock();
        s->fd = -1;
    }
    if (!s->via_tmp) return ok;
    if (!ok) {
        file_remove(s->tmp); /* o arquivo que ja existia fica como estava */
        return 0;
    }
    if (s->card) {
        ok = card_copy(s->tmp, s->path, s->buf);
    } else {
        ok = file_remove(s->path) >= 0 && fileXioRename(s->tmp, s->path) >= 0;
    }
    if (ok) {
        if (s->card) file_remove(s->tmp);
    } else {
        log_error("FTP: recebido inteiro em %s, mas nao virou %s", s->tmp, s->path);
    }
    return ok;
}

/* Termina a transferencia. msg = NULL: deu certo; senao e a resposta de erro ("426 ...") */
static void op_end(Sess *s, const char *msg)
{
    Op op = s->op;
    if (op == OP_NONE) return;
    unsigned ms = (unsigned)(now_ms() - s->t0);
    unsigned kbps = ms ? (unsigned)((s->done - s->base) * 1000ULL / 1024ULL / ms) : 0;
    if (op == OP_STOR) {
        int ok = stor_finish(s, msg == NULL);
        if (msg && msg[0] == '5' && !s->via_tmp && s->base == 0)
            file_remove(s->path); /* recusado (cheio, grande demais): nao da para continuar depois */
        if (!msg && !ok) msg = "451 Nao consegui terminar de gravar o arquivo";
        s_dirty = 1;
        if (ok) cover_hook(s->path);
    } else if (s->fd >= 0) {
        if (s->bus) sio2_lock();
        fileXioClose(s->fd);
        if (s->bus) sio2_unlock();
        s->fd = -1;
    }
    if (s->dir) {
        dir_close(s->path, s->dir);
        s->dir = NULL;
    }
    sock_close(&s->d);
    sock_close(&s->pl);
    free(s->buf);
    s->buf = NULL;
    s->op = OP_NONE;
    s->rest = 0;
    s->last = now_s();
    if (op == OP_STOR || op == OP_RETR) {
        s_st.busy = 0;
        if (!msg) {
            s_st.files++;
            if (ms) s_st.xfer_kbps = kbps;
            set_status("%s: %.60s", op == OP_STOR ? "Recebido" : "Enviado", base_name(s->path));
        } else {
            set_status("Interrompido: %.60s", base_name(s->path));
        }
        log_info("FTP: %s %s %s: %u KB em %u ms (%u KB/s)", op == OP_STOR ? "recebeu" : "enviou", s->path,
                 msg ? "NAO terminou" : "ok", (unsigned)((s->done - s->base) / 1024), ms, kbps);
    }
    if (msg) reply(s, "%s", msg);
    else reply(s, "226 Pronto");
}

static int op_begin(Sess *s, Op op)
{
    if (s->pl < 0 && s->d < 0) {
        reply(s, "425 Use o modo passivo (PASV)");
        return 0;
    }
    s->buf = memalign(64, IO_CHUNK);
    if (!s->buf) {
        reply(s, "451 Sem memoria");
        return 0;
    }
    s->op = op;
    s->n = s->off = s->eof = s->bad = 0;
    s->done = s->base = s->total = 0;
    s->fd = -1;
    s->via_tmp = 0;
    s->t0 = now_ms();
    s->last = now_s();
    return 1;
}

static void xfer_status(Sess *s)
{
    s_st.busy = 1;
    s_st.sending = s->op == OP_RETR;
    s_st.xfer_done = s->done;
    s_st.xfer_total = s->total;
    s_st.xfer_kbps = 0;
    snprintf(s_st.xfer_name, sizeof(s_st.xfer_name), "%.63s", base_name(s->path));
    set_status("%s %.60s", s->op == OP_RETR ? "Enviando" : "Recebendo", base_name(s->path));
}

static void xfer_tick(Sess *s)
{
    unsigned ms = (unsigned)(now_ms() - s->t0);
    s->last = now_s();
    s_st.xfer_done = s->done;
    s_st.xfer_total = s->total;
    if (ms > 500) s_st.xfer_kbps = (unsigned)((s->done - s->base) * 1000ULL / 1024ULL / ms);
}

static void list_line(Sess *s, const char *name, int is_dir, unsigned long long size, time_t mt)
{
    static const char mon[12][4] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    char sz[24], out[420];
    struct tm *tm = mt > 315532800 ? gmtime(&mt) : NULL; /* antes de 1980: a unidade nao informou */
    int n;
    u64_str(size, sz);
    if (s->op == OP_NLST) {
        n = snprintf(out, sizeof(out), "%s\r\n", name);
    } else if (s->op == OP_MLSD) {
        char md[32] = "", ss[40] = "";
        if (tm)
            snprintf(md, sizeof(md), "modify=%04d%02d%02d%02d%02d%02d;", (tm->tm_year + 1900) % 10000, tm->tm_mon + 1,
                     tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
        if (!is_dir) snprintf(ss, sizeof(ss), "size=%s;", sz);
        n = snprintf(out, sizeof(out), "type=%s;%s%s %s\r\n", is_dir ? "dir" : "file", ss, md, name);
    } else {
        n = snprintf(out, sizeof(out), "%s 1 ps2 ps2 %s %s %02d  %04d %s\r\n", is_dir ? "drwxrwxrwx" : "-rw-rw-rw-", sz,
                     mon[tm ? tm->tm_mon : 0], tm ? tm->tm_mday : 1, tm ? (tm->tm_year + 1900) % 10000 : 2000, name);
    }
    if (n > (int)sizeof(out) - 1) return; /* nome comprido demais para uma linha */
    memcpy(s->buf + s->n, out, n);
    s->n += n;
}

/* Enche o buffer com um pedaco da lista (ate 16 itens por volta, para o outro cliente nao esperar) */
static void list_fill(Sess *s)
{
    s->n = s->off = 0;
    if (!s->dir) {
        for (int i = 0; i < s_unit_n; i++) list_line(s, s_units[i].name, 1, 0, 0);
        s->eof = 1;
        return;
    }
    int pl = (int)strlen(s->path);
    const char *sep = (pl && s->path[pl - 1] == '/') ? "" : "/";
    for (int i = 0; i < 16; i++) {
        char full[PATH_MAX_LEN + 270], name[260];
        struct stat st;
        int ok = 0;
        if (s->bus) sio2_lock();
        struct dirent *e = readdir(s->dir);
        if (e) {
            snprintf(name, sizeof(name), "%s", e->d_name);
            snprintf(full, sizeof(full), "%s%s%s", s->path, sep, name);
            ok = stat(full, &st) == 0;
        }
        if (s->bus) sio2_unlock();
        if (!e) {
            s->eof = 1;
            return;
        }
        if (!ok || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        list_line(s, name, S_ISDIR(st.st_mode), (unsigned long long)st.st_size, st.st_mtime);
    }
}

static void step_send(Sess *s)
{
    if (s->off == s->n) {
        if (s->eof) {
            op_end(s, NULL);
            return;
        }
        if (s->op == OP_RETR) {
            if (s->bus) sio2_lock();
            int k = 0;
            if (s->card) { /* blocos de 2 KB */
                while (k < IO_CHUNK) {
                    int r = fileXioRead(s->fd, s->buf + k, CARD_BLOCK);
                    if (r < 0) k = -1;
                    if (r <= 0) break;
                    k += r;
                    if (r < CARD_BLOCK) break;
                }
            } else {
                k = fileXioRead(s->fd, s->buf, IO_CHUNK);
            }
            if (s->bus) sio2_unlock();
            if (k < 0 || (k == 0 && s->done < s->total)) {
                op_end(s, "451 Erro ao ler o arquivo no PS2");
                return;
            }
            s->off = 0;
            s->n = k;
            if (k == 0) s->eof = 1;
        } else {
            list_fill(s);
        }
        if (s->off == s->n) return; /* a proxima volta termina ou le mais */
    }
    int want = s->n - s->off > NET_CHUNK ? NET_CHUNK : s->n - s->off;
    int k = send(s->d, s->buf + s->off, want, LWIP_DONTWAIT);
    if (k <= 0) {
        if (++s->bad > 100) op_end(s, "426 A conexao caiu");
        else usleep(5 * 1000);
        return;
    }
    s->bad = 0;
    s->off += k;
    s->done += (unsigned)k;
    if (s->op == OP_RETR) xfer_tick(s);
    else s->last = now_s();
}

static int stor_flush(Sess *s)
{
    if (s->n == 0) return 1;
    if (is_mc(s->path) && s->done > MC_MAX_WRITE) {
        op_end(s, "552 O memory card so aceita arquivos ate 1 MB");
        return 0;
    }
    if (s->via_tmp && s->card && s->done > COPY_MAX) {
        op_end(s, "552 Neste cartao, apague o arquivo antigo antes de mandar um grande com o mesmo nome");
        return 0;
    }
    if (s->bus) sio2_lock();
    int w = block_write(s->fd, s->card, s->buf, s->n);
    if (s->bus) sio2_unlock();
    if (w != s->n) {
        op_end(s, "552 Erro ao gravar: unidade cheia, ou arquivo de 4 GB ou mais em FAT32");
        return 0;
    }
    s->n = 0;
    return 1;
}

/* Um recv por select: assim um erro aqui e erro de verdade, e nao "ainda nao chegou nada". Depois de um corte (RST) o
 * recv seguinte pode devolver 0, igual ao fim normal; por isso um 0 depois de um erro nunca conta como arquivo inteiro. */
static void step_recv(Sess *s)
{
    int k = recv(s->d, s->buf + s->n, IO_CHUNK - s->n, LWIP_DONTWAIT);
    if (k < 0) {
        if (++s->bad > 100) op_end(s, "426 A conexao caiu");
        else usleep(5 * 1000);
        return;
    }
    if (k == 0) {
        /* Se o comando tambem fechou, o programa do computador morreu no meio */
        char ch;
        fd_set rf;
        struct timeval tv = { 0, 0 };
        FD_ZERO(&rf);
        FD_SET(s->c, &rf);
        if (s->bad || (select(s->c + 1, &rf, NULL, NULL, &tv) > 0 && recv(s->c, &ch, 1, LWIP_PEEK | LWIP_DONTWAIT) <= 0)) {
            op_end(s, "426 A conexao caiu");
            return;
        }
        if (stor_flush(s)) op_end(s, NULL);
        return;
    }
    s->bad = 0;
    s->n += k;
    s->done += (unsigned)k;
    xfer_tick(s);
    if (s->n == IO_CHUNK) stor_flush(s);
}

/* ─── Comandos ─────────────────────────────────────────────────────────────── */
static void cmd_pasv(Sess *s, int extended)
{
    struct sockaddr_in a;
    sock_close(&s->pl);
    sock_close(&s->d);
    for (int i = 0; i < 8; i++) {
        int port = FTP_PASV_BASE + s_pasv_next;
        s_pasv_next = (s_pasv_next + 1) % FTP_PASV_N;
        int p = socket(AF_INET, SOCK_STREAM, 0);
        if (p < 0) break;
        int one = 1;
        setsockopt(p, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = INADDR_ANY;
        a.sin_port = htons(port);
        if (bind(p, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(p, 1) < 0) {
            close(p);
            continue;
        }
        s->pl = p;
        if (extended) {
            reply(s, "229 Modo passivo (|||%d|)", port);
        } else {
            char ip[24];
            snprintf(ip, sizeof(ip), "%s", net_manager_get_ip());
            for (char *q = ip; *q; q++)
                if (*q == '.') *q = ',';
            reply(s, "227 Modo passivo (%s,%d,%d)", ip, port >> 8, port & 255);
        }
        return;
    }
    reply(s, "425 Nao consegui abrir a porta de dados");
}

static void cmd_list(Sess *s, Op op, const char *arg)
{
    char v[PATH_MAX_LEN + 1];
    if (op != OP_MLSD) { /* "LIST -la pasta": as opcoes do ls nao mudam nada aqui */
        while (*arg == '-') {
            while (*arg && *arg != ' ') arg++;
            while (*arg == ' ') arg++;
        }
    }
    if (!vpath_join(s, arg, v)) { reply(s, "550 Caminho invalido"); return; }
    s->path[0] = '\0';
    s->bus = 0;
    DIR *d = NULL;
    if (strcmp(v, "/") == 0) {
        units_refresh();
    } else {
        if (vpath_real(v, s->path)) d = dir_open(s->path);
        if (!d) { reply(s, "550 Pasta nao encontrada"); return; }
        s->bus = sio2_path_uses_bus(s->path);
    }
    if (!op_begin(s, op)) {
        if (d) dir_close(s->path, d);
        return;
    }
    s->dir = d;
    reply(s, "150 Lista a caminho");
}

static void cmd_retr(Sess *s, const char *arg)
{
    char v[PATH_MAX_LEN + 1];
    unsigned long long rest = s->rest;
    s->rest = 0;
    if (!vpath_join(s, arg, v) || vpath_real(v, s->path) != 1) { reply(s, "550 Arquivo nao encontrado"); return; }
    if (is_sony_file(s->path)) { reply(s, "550 O HUB nao envia arquivos da Sony (BIOS e POPS)"); return; }
    struct stat st;
    if (path_stat(s->path, &st) && S_ISDIR(st.st_mode)) { reply(s, "550 Isto e uma pasta"); return; }
    int bus = sio2_path_uses_bus(s->path);
    if (bus) sio2_lock();
    int fd = fileXioOpen(s->path, FIO_O_RDONLY, 0);
    s64 size = fd >= 0 ? fileXioLseek64(fd, 0, SEEK_END) : -1;
    int ok = size >= 0 && rest <= (unsigned long long)size && fileXioLseek64(fd, (s64)rest, SEEK_SET) == (s64)rest;
    if (fd >= 0 && !ok) fileXioClose(fd);
    if (bus) sio2_unlock();
    if (!ok) { reply(s, "550 Nao consegui abrir o arquivo"); return; }
    if (!op_begin(s, OP_RETR)) {
        if (bus) sio2_lock();
        fileXioClose(fd);
        if (bus) sio2_unlock();
        return;
    }
    s->fd = fd;
    s->bus = bus;
    s->card = is_card(s->path);
    s->done = s->base = rest;
    s->total = (unsigned long long)size;
    xfer_status(s);
    char sz[24];
    u64_str((unsigned long long)size - rest, sz);
    reply(s, "150 Enviando (%s bytes)", sz);
}

static void cmd_stor(Sess *s, const char *arg, int append)
{
    char v[PATH_MAX_LEN + 1];
    unsigned long long rest = s->rest;
    s->rest = 0;
    if (!arg[0] || !vpath_join(s, arg, v) || vpath_real(v, s->path) != 1) {
        reply(s, "553 Escolha uma unidade (USB, MX4SIO, MMCE1...) antes de enviar");
        return;
    }
    if (is_sony_file(s->path)) { reply(s, "553 O HUB nao grava arquivos da Sony (BIOS e POPS)"); return; }
    struct stat st;
    if (path_stat(s->path, &st) && S_ISDIR(st.st_mode)) { reply(s, "553 Ja existe uma pasta com esse nome"); return; }
    s64 old = file_size(s->path);
    if (append && old > 0) rest = (unsigned long long)old;
    if (rest > 0 && (old < 0 || rest > (unsigned long long)old)) {
        reply(s, "554 O arquivo no PS2 e menor que o ponto pedido");
        return;
    }
    const char *target = s->path;
    int via_tmp = old >= 0 && rest == 0;
    if (via_tmp) {
        int dl = (int)(base_name(s->path) - s->path);
        if (dl + 12 > PATH_MAX_LEN) { reply(s, "553 Caminho comprido demais"); return; }
        snprintf(s->tmp, sizeof(s->tmp), "%.*shubftp%d.tmp", dl, s->path, (int)(s - s_sess));
        target = s->tmp;
    }
    int bus = sio2_path_uses_bus(s->path);
    if (bus) sio2_lock();
    int fd;
    if (rest > 0) {
        fd = fileXioOpen(target, FIO_O_WRONLY, 0666);
        if (fd >= 0 && fileXioLseek64(fd, (s64)rest, SEEK_SET) != (s64)rest) {
            fileXioClose(fd);
            fd = -1;
        }
    } else {
        if (via_tmp) fileXioRemove(target); /* sobra de uma queda de energia */
        fd = fileXioOpen(target, FIO_O_WRONLY | FIO_O_CREAT, 0666);
    }
    if (bus) sio2_unlock();
    if (fd < 0) { reply(s, "553 Nao consegui criar o arquivo no PS2"); return; }
    if (!op_begin(s, OP_STOR)) {
        if (bus) sio2_lock();
        fileXioClose(fd);
        if (bus) sio2_unlock();
        if (rest == 0) file_remove(target);
        return;
    }
    s->fd = fd;
    s->bus = bus;
    s->card = is_card(s->path);
    s->via_tmp = via_tmp;
    s->done = s->base = rest;
    xfer_status(s);
    reply(s, "150 Pode mandar");
}

static void cmd_rmd(Sess *s, const char *arg)
{
    char v[PATH_MAX_LEN + 1], p[PATH_MAX_LEN + 1];
    if (!vpath_join(s, arg, v) || vpath_real(v, p) != 1) { reply(s, "550 Pasta nao encontrada"); return; }
    DIR *d = dir_open(p);
    if (!d) { reply(s, "550 Pasta nao encontrada"); return; }
    int bus = sio2_path_uses_bus(p), empty = 1;
    if (bus) sio2_lock();
    struct dirent *e;
    while (empty && (e = readdir(d)) != NULL)
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) empty = 0;
    closedir(d);
    int r = empty ? fileXioRmdir(p) : -1;
    if (bus) sio2_unlock();
    if (!empty) { reply(s, "550 A pasta nao esta vazia"); return; }
    if (r < 0) { reply(s, "550 Nao consegui apagar a pasta"); return; }
    log_info("FTP: pasta apagada %s", p);
    s_dirty = 1;
    reply(s, "250 Pasta apagada");
}

static void cmd_rnto(Sess *s, const char *arg)
{
    char v[PATH_MAX_LEN + 1], p[PATH_MAX_LEN + 1], from[PATH_MAX_LEN + 1];
    snprintf(from, sizeof(from), "%s", s->rnfr);
    s->rnfr[0] = '\0';
    if (!from[0]) { reply(s, "503 Falta o RNFR"); return; }
    if (!vpath_join(s, arg, v) || vpath_real(v, p) != 1 || is_sony_file(p)) { reply(s, "553 Nome invalido"); return; }
    if (strncmp(from, p, strcspn(from, ":") + 1) != 0) { reply(s, "553 Nao da para mover entre unidades"); return; }
    if (strncmp(p, "mmce", 4) == 0) { reply(s, "553 O cartao MMCE nao permite renomear. Envie de novo com o outro nome"); return; }
    struct stat st;
    if (strcasecmp(from, p) != 0 && path_stat(p, &st)) { reply(s, "553 Ja existe um arquivo com esse nome"); return; }
    int bus = sio2_path_uses_bus(p);
    if (bus) sio2_lock();
    int r = fileXioRename(from, p);
    if (bus) sio2_unlock();
    if (r < 0) { reply(s, "553 Nao consegui renomear"); return; }
    log_info("FTP: %s virou %s", from, p);
    s_dirty = 1;
    reply(s, "250 Renomeado");
}

static void cmd_pass(Sess *s, const char *arg)
{
    if (s_lock_until && now_s() < s_lock_until) {
        reply(s, "530 Muitas senhas erradas. Espere um minuto");
        s->quit = 1;
        return;
    }
    if (!s->user_ok || !s_pass[0] || strcmp(arg, s_pass) != 0) {
        if (++s_fails >= LOGIN_FAILS) {
            s_fails = 0;
            s_lock_until = now_s() + LOGIN_LOCK_S;
            log_warn("FTP: %d senhas erradas, entrada fechada por %d s", LOGIN_FAILS, LOGIN_LOCK_S);
        }
        reply(s, "530 Usuario ou senha errados (veja na TV)");
        return;
    }
    s_fails = 0;
    s_lock_until = 0;
    s->logged = 1;
    units_refresh();
    set_status("Computador conectado");
    log_info("FTP: cliente entrou (%d unidades)", s_unit_n);
    reply(s, "230 Bem-vindo ao PS2 HUB");
}

static void handle_line(Sess *s, char *line)
{
    /* ABOR chega com bytes de controle do Telnet na frente */
    unsigned char *q = (unsigned char *)line;
    while (*q >= 0xF0) q++;
    char *cmd = (char *)q, *arg = cmd;
    while (*arg && *arg != ' ') {
        if (*arg >= 'a' && *arg <= 'z') *arg -= 32;
        arg++;
    }
    if (*arg) *arg++ = '\0';
    char v[PATH_MAX_LEN + 1], p[PATH_MAX_LEN + 1], num[24];
    struct stat st;

#define IS(x) (strcmp(cmd, x) == 0)
    if (IS("USER")) {
        s->user_ok = strcasecmp(arg, FTP_USER) == 0;
        s->logged = 0;
        reply(s, "331 Agora a senha que aparece na TV");
        return;
    }
    if (IS("PASS")) { cmd_pass(s, arg); return; }
    if (IS("QUIT")) { reply(s, "221 Ate mais"); s->quit = 1; return; }
    if (IS("SYST")) { reply(s, "215 UNIX Type: L8"); return; }
    if (IS("NOOP")) { reply(s, "200 Ok"); return; }
    if (IS("FEAT")) {
        reply(s, "211-Recursos\r\n UTF8\r\n SIZE\r\n MDTM\r\n REST STREAM\r\n MLST type*;size*;modify*;\r\n EPSV\r\n PASV\r\n211 Fim");
        return;
    }
    if (IS("AUTH") || IS("PROT") || IS("PBSZ")) { reply(s, "502 Sem criptografia: use so na rede de casa"); return; }
    if (!s->logged) { reply(s, "530 Entre com usuario e senha"); return; }

    if (IS("ABOR")) {
        if (s->op != OP_NONE) op_end(s, "426 Transferencia cancelada");
        reply(s, "226 Cancelado");
        return;
    }
    if (s->op != OP_NONE) { reply(s, "450 Ja ha uma transferencia nesta conexao"); return; }
    if (!IS("RNTO")) s->rnfr[0] = '\0';

    if (IS("PWD") || IS("XPWD")) {
        reply(s, "257 \"%s\"", s->cwd);
    } else if (IS("CWD") || IS("XCWD") || IS("CDUP") || IS("XCUP")) {
        const char *to = (IS("CDUP") || IS("XCUP")) ? ".." : arg;
        int ok = vpath_join(s, to, v);
        if (ok && strcmp(v, "/") != 0) {
            DIR *d = vpath_real(v, p) ? dir_open(p) : NULL;
            ok = d != NULL;
            if (d) dir_close(p, d);
        }
        if (ok) {
            snprintf(s->cwd, sizeof(s->cwd), "%s", v);
            reply(s, "250 Pasta aberta");
        } else {
            reply(s, "550 Pasta nao encontrada");
        }
    } else if (IS("TYPE") || IS("MODE") || IS("STRU") || IS("OPTS") || IS("CLNT")) {
        reply(s, "200 Ok"); /* sempre binario: no modo texto o PS2 receberia arquivos estragados */
    } else if (IS("ALLO")) {
        reply(s, "202 Nao precisa");
    } else if (IS("PASV")) {
        cmd_pasv(s, 0);
    } else if (IS("EPSV")) {
        cmd_pasv(s, 1);
    } else if (IS("PORT") || IS("EPRT")) {
        reply(s, "502 So modo passivo (PASV)");
    } else if (IS("LIST")) {
        cmd_list(s, OP_LIST, arg);
    } else if (IS("NLST")) {
        cmd_list(s, OP_NLST, arg);
    } else if (IS("MLSD")) {
        cmd_list(s, OP_MLSD, arg);
    } else if (IS("RETR")) {
        cmd_retr(s, arg);
    } else if (IS("STOR")) {
        cmd_stor(s, arg, 0);
    } else if (IS("APPE")) {
        cmd_stor(s, arg, 1);
    } else if (IS("REST")) {
        if (parse_u64(arg, &s->rest)) {
            u64_str(s->rest, num);
            reply(s, "350 Continua do byte %s", num);
        } else {
            s->rest = 0;
            reply(s, "501 Numero invalido");
        }
    } else if (IS("SIZE") || IS("MDTM")) {
        int ok = vpath_join(s, arg, v) && vpath_real(v, p) == 1 && path_stat(p, &st) && !S_ISDIR(st.st_mode);
        if (ok && IS("SIZE")) {
            s64 z = file_size(p);
            u64_str(z > 0 ? (unsigned long long)z : 0, num);
            if (z >= 0) { reply(s, "213 %s", num); return; }
        } else if (ok) {
            time_t mt = st.st_mtime;
            struct tm *tm = mt > 315532800 ? gmtime(&mt) : NULL;
            if (tm) {
                reply(s, "213 %04d%02d%02d%02d%02d%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour,
                      tm->tm_min, tm->tm_sec);
                return;
            }
        }
        reply(s, "550 Arquivo nao encontrado");
    } else if (IS("MKD") || IS("XMKD")) {
        if (!vpath_join(s, arg, v) || vpath_real(v, p) != 1) { reply(s, "550 Caminho invalido"); return; }
        int bus = sio2_path_uses_bus(p);
        if (bus) sio2_lock();
        int r = fileXioMkdir(p, 0777);
        if (bus) sio2_unlock();
        if (r < 0) reply(s, "550 Nao consegui criar a pasta (ja existe?)");
        else reply(s, "257 \"%s\" criada", v);
    } else if (IS("RMD") || IS("XRMD")) {
        cmd_rmd(s, arg);
    } else if (IS("DELE")) {
        if (!vpath_join(s, arg, v) || vpath_real(v, p) != 1 || !path_stat(p, &st) || S_ISDIR(st.st_mode)) {
            reply(s, "550 Arquivo nao encontrado");
        } else if (file_remove(p) < 0) {
            reply(s, "550 Nao consegui apagar");
        } else {
            log_info("FTP: apagado %s", p);
            s_dirty = 1;
            reply(s, "250 Apagado");
        }
    } else if (IS("RNFR")) {
        if (vpath_join(s, arg, v) && vpath_real(v, p) == 1 && !is_sony_file(p) && path_stat(p, &st)) {
            snprintf(s->rnfr, sizeof(s->rnfr), "%s", p);
            reply(s, "350 Agora o nome novo");
        } else {
            reply(s, "550 Arquivo nao encontrado");
        }
    } else if (IS("RNTO")) {
        cmd_rnto(s, arg);
    } else {
        reply(s, "502 Comando que o PS2 HUB nao tem");
    }
#undef IS
}

/* ─── Laco ─────────────────────────────────────────────────────────────────── */
static void sess_close(Sess *s)
{
    if (s->op != OP_NONE) op_end(s, "426 A conexao caiu");
    sock_close(&s->pl);
    sock_close(&s->d);
    sock_close(&s->c);
    s->logged = 0;
}

static void read_commands(Sess *s)
{
    char b[256];
    int k = recv(s->c, b, sizeof(b), LWIP_DONTWAIT);
    if (k == 0) { s->quit = 1; return; }
    if (k < 0) {
        if (++s->skip > 100) s->quit = 1;
        else usleep(5 * 1000);
        return;
    }
    s->skip = 0;
    s->last = now_s();
    for (int i = 0; i < k && !s->quit; i++) {
        if (b[i] == '\n') {
            if (s->ln < 0) {
                reply(s, "500 Linha comprida demais");
            } else {
                while (s->ln > 0 && s->line[s->ln - 1] == '\r') s->ln--;
                s->line[s->ln] = '\0';
                if (s->ln > 0) handle_line(s, s->line);
            }
            s->ln = 0;
        } else if (s->ln >= 0) {
            if (s->ln < (int)sizeof(s->line) - 1) s->line[s->ln++] = b[i];
            else s->ln = -1;
        }
    }
}

/* So a rede de casa: 10.x, 172.16-31.x, 192.168.x, 169.254.x e a propria maquina */
static int ip_is_local(unsigned ip_be)
{
    unsigned ip = ntohl(ip_be), a = ip >> 24, b = (ip >> 16) & 255;
    return a == 10 || a == 127 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) || (a == 169 && b == 254);
}

static void accept_client(int tcp)
{
    struct sockaddr_in a;
    socklen_t al = sizeof(a);
    int c = accept(tcp, (struct sockaddr *)&a, &al);
    if (c < 0) return;
    Sess *s = NULL;
    for (int i = 0; i < MAX_SESS && !s; i++)
        if (s_sess[i].c < 0) s = &s_sess[i];
    if (!s) { /* cheio: o FileZilla deixa a janela parada aberta e pede outra conexao para enviar */
        for (int i = 0; i < MAX_SESS; i++) {
            Sess *t = &s_sess[i];
            if (t->op == OP_NONE && now_s() - t->last >= KICK_IDLE_S && (!s || t->last < s->last)) s = t;
        }
        if (s) {
            reply(s, "421 Vaga usada por outra conexao");
            sess_close(s);
        }
    }
    if (!s || !ip_is_local(a.sin_addr.s_addr)) {
        static const char full[] = "421 O PS2 aceita 2 conexoes por vez\r\n";
        send(c, full, sizeof(full) - 1, LWIP_DONTWAIT);
        close(c);
        return;
    }
    memset(s, 0, sizeof(*s));
    s->c = c;
    s->pl = s->d = s->fd = -1;
    s->ip = a.sin_addr.s_addr;
    s->last = now_s();
    snprintf(s->cwd, sizeof(s->cwd), "/");
    reply(s, "220 PS2 HUB");
}

static void accept_data(Sess *s)
{
    struct sockaddr_in a;
    socklen_t al = sizeof(a);
    int d = accept(s->pl, (struct sockaddr *)&a, &al);
    if (d < 0) return;
    if (a.sin_addr.s_addr != s->ip) { /* outro aparelho tentando pegar o arquivo */
        close(d);
        return;
    }
    sock_close(&s->pl);
    s->d = d;
    s->t0 = now_ms();
    s->last = now_s();
}

static int listen_open(void)
{
    struct sockaddr_in a;
    int t = socket(AF_INET, SOCK_STREAM, 0);
    if (t < 0) return -1;
    int one = 1;
    setsockopt(t, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = INADDR_ANY;
    a.sin_port = htons(FTP_PORT);
    if (bind(t, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(t, 2) < 0) {
        close(t);
        return -1;
    }
    return t;
}

static void server_thread(void *arg)
{
    (void)arg;
    int tcp = -1;
    log_info("FTP: thread no ar");
    while (!s_stop) {
        now_ms();
        if (!net_manager_is_connected()) {
            for (int i = 0; i < MAX_SESS; i++)
                if (s_sess[i].c >= 0) sess_close(&s_sess[i]);
            s_st.clients = 0;
            set_status("Esperando a rede (%s)", net_manager_get_status_str());
            usleep(250 * 1000);
            continue;
        }
        if (tcp < 0) {
            tcp = listen_open();
            if (tcp < 0) {
                set_status("Nao consegui abrir a porta %d", FTP_PORT);
                usleep(1000 * 1000);
                continue;
            }
            s_st.listening = 1;
            log_info("FTP: ouvindo em %s:%d", net_manager_get_ip(), FTP_PORT);
        }
        if (s_st.clients == 0 && !s_st.busy) set_status("Esperando o computador");

        fd_set rf, wf;
        FD_ZERO(&rf);
        FD_ZERO(&wf);
        FD_SET(tcp, &rf);
        int mx = tcp;
#define WATCH(f, set) do { FD_SET(f, set); if ((f) > mx) mx = (f); } while (0)
        for (int i = 0; i < MAX_SESS; i++) {
            Sess *s = &s_sess[i];
            if (s->c < 0) continue;
            WATCH(s->c, &rf);
            if (s->pl >= 0) WATCH(s->pl, &rf);
            if (s->op == OP_STOR && s->d >= 0) WATCH(s->d, &rf);
            else if (s->op != OP_NONE && s->d >= 0) WATCH(s->d, &wf);
        }
#undef WATCH
        struct timeval tv = { 0, 200 * 1000 };
        int sel = select(mx + 1, &rf, &wf, NULL, &tv);
        int logged = 0;
        for (int i = 0; i < MAX_SESS; i++) {
            Sess *s = &s_sess[i];
            if (s->c < 0) continue;
            if (sel > 0) {
                /* Os conjuntos valem para os sockets de antes do select: cada um e conferido antes de ser trocado */
                int d = s->d, pl = s->pl;
                int d_r = d >= 0 && FD_ISSET(d, &rf), d_w = d >= 0 && FD_ISSET(d, &wf);
                if (pl >= 0 && FD_ISSET(pl, &rf)) accept_data(s);
                if (d_r && s->op == OP_STOR) step_recv(s);
                else if (d_w && s->op != OP_NONE && s->op != OP_STOR) step_send(s);
                if (FD_ISSET(s->c, &rf)) read_commands(s);
            }
            time_t idle = now_s() - s->last;
            if (s->op != OP_NONE && s->d < 0 && idle > DATA_WAIT_S) op_end(s, "425 A conexao de dados nao chegou");
            else if (s->op != OP_NONE && idle > STALL_S) op_end(s, "426 A conexao ficou parada");
            else if (s->op == OP_NONE && idle > IDLE_S) {
                reply(s, "421 Parado por muito tempo");
                s->quit = 1;
            }
            if (s->quit) sess_close(s);
            else if (s->logged) logged++;
        }
        s_st.clients = logged;
        if (sel > 0 && FD_ISSET(tcp, &rf)) accept_client(tcp);
    }
    for (int i = 0; i < MAX_SESS; i++)
        if (s_sess[i].c >= 0) sess_close(&s_sess[i]);
    if (tcp >= 0) close(tcp);
    s_st.listening = 0;
    s_st.running = 0;
    log_info("FTP: thread encerrada");
    ExitThread();
}

/* ─── API publica ──────────────────────────────────────────────────────────── */
void ftp_server_start(const char *password)
{
    if (s_tid >= 0) return;
    memset(&s_st, 0, sizeof(s_st));
    memset(s_sess, 0, sizeof(s_sess));
    for (int i = 0; i < MAX_SESS; i++) s_sess[i].c = s_sess[i].pl = s_sess[i].d = s_sess[i].fd = -1;
    snprintf(s_pass, sizeof(s_pass), "%s", password ? password : "");
    s_fails = 0;
    s_lock_until = 0;
    s_stop = 0;
    set_status("Ligando");
    ee_thread_t th = {
        .func = (void *)server_thread,
        .stack = s_stack,
        .stack_size = sizeof(s_stack),
        .gp_reg = &_gp,
        .initial_priority = 0x4A /* abaixo do desenho da tela, como o HUB Link */
    };
    s_tid = CreateThread(&th);
    if (s_tid >= 0) {
        s_st.running = 1;
        StartThread(s_tid, NULL);
    } else {
        set_status("Falha ao criar a tarefa do servidor");
        log_error("FTP: CreateThread falhou");
    }
}

void ftp_server_stop(void)
{
    if (s_tid < 0) return;
    s_stop = 1;
    for (int i = 0; i < 1500 && s_st.running; i++) usleep(10 * 1000);
    if (s_st.running) {
        log_warn("FTP: thread nao saiu a tempo, derrubando");
        TerminateThread(s_tid);
        s_st.running = 0;
        s_st.listening = 0;
    }
    DeleteThread(s_tid);
    s_tid = -1;
}

void ftp_server_status(FtpStatus *out)
{
    if (out) *out = s_st;
}

int ftp_server_take_dirty(void)
{
    int d = s_dirty;
    s_dirty = 0;
    return d;
}
