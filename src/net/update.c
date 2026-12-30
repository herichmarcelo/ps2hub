/* Atualizacao do HUB pela internet: ver update.h. O formato assinado e a troca "baixa tudo, confere, so entao troca" vem
 * do NULD (GPL-3.0). Aqui a troca tambem funciona no cartao MMCE, que nao renomeia arquivos (docs/sources.md), e volta
 * atras quando um arquivo falha. */
#define NEWLIB_PORT_AWARE
#include "net/update.h"
#include "net/http_client.h"
#include "net/net_manager.h"
#include "net/sha256.h"
#include "irx/irx_modules.h"
#include "util/ini.h"
#include "util/log.h"

#include <kernel.h>
#include <fileXio_rpc.h>
#include <io_common.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef APP_VERSION
#define APP_VERSION "0"
#endif

/* "latest" e a ultima release estavel: as marcadas como teste (pre-release) nao chegam aqui */
#define UPD_URL "https://github.com/herichmarcelo/ps2hub/releases/latest/download/"
#define TXT_MAX (32 * 1024)
#define HEAD_ROOM (16 * 1024)   /* o cabecalho HTTP vem no mesmo buffer do arquivo */
#define FILE_MAX (6 << 20)
#define IO_CHUNK (32 * 1024)
#define CARD_BLOCK 2048

extern char g_boot_path[256];
extern void *_gp;

int upd_verify(const char *text, int len, const unsigned char *sig, int siglen);

static UpdStatus s_st;
static UpdManifest s_man;
static char s_base[200];
static volatile int s_cancel = 0;
static volatile int s_running = 0;
static int s_tid = -1;
static u8 s_stack[96 * 1024] __attribute__((aligned(16)));

/* ─── Texto assinado ───────────────────────────────────────────────────────── */

static int vnum(const char *v, int *n)
{
    int k = 0;
    if (*v == 'v' || *v == 'V') v++;
    while (k < 4 && *v >= '0' && *v <= '9') {
        n[k++] = (int)strtol(v, (char **)&v, 10);
        if (*v != '.') break;
        v++;
    }
    return k;
}

int upd_newer(const char *a, const char *b)
{
    int x[4] = {0}, y[4] = {0};
    if (!vnum(a, x) || !vnum(b, y)) return 0;
    for (int k = 0; k < 4; k++)
        if (x[k] != y[k]) return x[k] > y[k];
    return 0;
}

static int hex64(const char *s)
{
    if (strlen(s) != 64) return 0;
    for (; *s; s++)
        if (!((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f'))) return 0;
    return 1;
}

int upd_parse(const char *t, UpdManifest *m)
{
    memset(m, 0, sizeof(*m));
    if (strncmp(t, "ps2hub-update 1", 15) != 0) return 0; /* formato futuro: melhor nao adivinhar */
    while (*t) {
        int full = (int)strcspn(t, "\r\n");
        char line[320], key[16];
        int n = full < (int)sizeof(line) - 1 ? full : (int)sizeof(line) - 1;
        memcpy(line, t, n);
        line[n] = 0;
        t += full;
        if (*t == '\r') t++;
        if (*t == '\n') t++;
        if (strcmp(line, "novidades:") == 0) {
            int k = 0;
            for (; *t && k < UPD_NOTES_MAX - 1; t++)
                if (*t != '\r') m->notes[k++] = *t;
            while (k > 0 && ((unsigned char)m->notes[k - 1] & 0xC0) == 0x80 && *t) k--; /* nao corta uma letra no meio */
            if (*t && k > 0 && ((unsigned char)m->notes[k - 1] & 0xC0) == 0xC0) k--;
            m->notes[k] = 0;
            break;
        }
        if (sscanf(line, "versao = %15s", m->version) == 1) continue;
        UpdFile f;
        memset(&f, 0, sizeof(f));
        if (sscanf(line, "%15s = %47s %95s %d %64s", key, f.asset, f.dest, &f.size, f.sha) != 5) continue;
        f.only_if_exists = strcmp(key, "se-existir") == 0;
        if (!f.only_if_exists && strcmp(key, "arquivo") != 0) continue;
        if (m->n >= UPD_MAXF || f.size <= 0 || f.size > FILE_MAX || !hex64(f.sha) || strchr(f.asset, '/') ||
            strstr(f.dest, "..") || strchr(f.dest, ':') || strchr(f.dest, '\\') || f.dest[0] == '/')
            return 0; /* nada sai da pasta do HUB */
        m->f[m->n++] = f;
    }
    int x[4];
    return vnum(m->version, x) > 0 && m->n > 0;
}

/* ─── Arquivos ─────────────────────────────────────────────────────────────── */

static void lock(const char *p) { if (sio2_path_uses_bus(p)) sio2_lock(); }
static void unlock(const char *p) { if (sio2_path_uses_bus(p)) sio2_unlock(); }
static int can_rename(const char *p) { return strncmp(p, "mass", 4) == 0; }

static int f_remove(const char *p)
{
    lock(p);
    int r = fileXioRemove(p);
    unlock(p);
    return r;
}

static int f_rename(const char *a, const char *b)
{
    lock(a);
    int r = fileXioRename(a, b);
    unlock(a);
    return r;
}

/* Tamanho (-1 = nao ha) e, se hex != NULL, o SHA-256 do que esta gravado */
static int f_check(const char *path, char *hex)
{
    lock(path);
    int fd = fileXioOpen(path, FIO_O_RDONLY, 0);
    unlock(path);
    if (fd < 0) return -1;
    int total = 0, bad = 0;
    u8 *b = memalign(64, IO_CHUNK);
    SHA256_CTX c;
    sha256_init(&c);
    if (!hex) {
        lock(path);
        total = (int)fileXioLseek64(fd, 0, SEEK_END);
        unlock(path);
    } else if (!b) bad = 1;
    else for (;;) {
        lock(path);
        int r = fileXioRead(fd, b, IO_CHUNK);
        unlock(path);
        if (r < 0) bad = 1;
        if (r <= 0) break;
        sha256_update(&c, b, r);
        total += r;
    }
    lock(path);
    fileXioClose(fd);
    unlock(path);
    free(b);
    if (bad) return -1;
    if (hex) {
        u8 h[SHA256_BLOCK_SIZE];
        sha256_final(&c, h);
        for (int i = 0; i < SHA256_BLOCK_SIZE; i++) sprintf(hex + 2 * i, "%02x", h[i]);
    }
    return total;
}

static int is_file(const char *path, const UpdFile *f)
{
    char hex[SHA256_HEX_LEN];
    return f_check(path, hex) == f->size && strcmp(hex, f->sha) == 0;
}

/* Grava de um buffer (buf) ou de outro arquivo (src). 1 = gravou tudo */
static int f_write(const char *dst, const u8 *buf, int len, const char *src)
{
    int ok = 1, in = -1, card = strncmp(dst, "mmce", 4) == 0;
    u8 *b = memalign(64, IO_CHUNK); /* de um endereco sem alinhamento o MMCE ja perdeu dados (boot_installer.c) */
    if (!b) return 0;
    lock(dst);
    fileXioRemove(dst); /* no MMCE, abrir pedindo para zerar um arquivo que existe da erro */
    if (src) in = fileXioOpen(src, FIO_O_RDONLY, 0);
    int out = (!src || in >= 0) ? fileXioOpen(dst, FIO_O_WRONLY | FIO_O_CREAT, 0666) : -1;
    unlock(dst);
    if (out < 0) ok = 0;
    s_st.done = 0;
    for (int pos = 0; ok; ) {
        int n;
        lock(dst);
        if (src) {
            n = fileXioRead(in, b, IO_CHUNK);
            if (n < 0) ok = 0;
        } else {
            n = len - pos < IO_CHUNK ? len - pos : IO_CHUNK;
            if (n > 0) memcpy(b, buf + pos, n);
        }
        for (int w = 0; ok && w < n; ) {
            int k = card && n - w > CARD_BLOCK ? CARD_BLOCK : n - w;
            if (fileXioWrite(out, b + w, k) != k) ok = 0;
            w += k;
        }
        unlock(dst);
        if (n <= 0) break;
        pos += n;
        s_st.done = pos;
    }
    lock(dst);
    if (in >= 0) fileXioClose(in);
    if (out >= 0 && fileXioClose(out) < 0) ok = 0;
    unlock(dst);
    free(b);
    return ok;
}

/* O launcher.elf novo vai para onde o HUB foi aberto, mesmo com outro nome; o resto, para dentro da mesma pasta */
static void dest_path(const UpdFile *f, const char *ext, char *out, int n)
{
    if (strcmp(f->dest, "launcher.elf") == 0) {
        snprintf(out, n, "%s%s", g_boot_path, ext);
        return;
    }
    char home[256];
    snprintf(home, sizeof(home), "%s", g_boot_path);
    char *e = strrchr(home, '/');
    if (!e && (e = strchr(home, ':'))) e++;
    if (e) *e = 0;
    snprintf(out, n, "%s/%s%s", home, f->dest, ext);
}

/* path vira path.old e path.new vira path. 1 = trocou; 0 = path continua (ou voltou a ser) o antigo; -1 = estragou */
static int swap_in(const UpdFile *f)
{
    char p[360], np[360], op[360], hex[SHA256_HEX_LEN], hex2[SHA256_HEX_LEN];
    dest_path(f, "", p, sizeof(p));
    dest_path(f, ".new", np, sizeof(np));
    dest_path(f, ".old", op, sizeof(op));
    int had = f_check(p, NULL) >= 0;
    if (can_rename(p)) {
        f_remove(op);
        if (had && f_rename(p, op) < 0) return 0;
        if (f_rename(np, p) >= 0) return 1;
        return !had || f_rename(op, p) >= 0 ? 0 : -1;
    }
    /* Sem renomear: guarda uma copia conferida do antigo antes de encostar nele */
    if (had) {
        int n = f_check(p, hex);
        if (n < 0 || !f_write(op, NULL, 0, p) || f_check(op, hex2) != n || strcmp(hex, hex2) != 0) return 0;
    }
    for (int i = 0; i < 2; i++)
        if (f_write(p, NULL, 0, np) && is_file(p, f)) return 1;
    if (!had) {
        f_remove(p);
        return 0;
    }
    return f_write(p, NULL, 0, op) && f_check(p, hex2) >= 0 && strcmp(hex, hex2) == 0 ? 0 : -1;
}

/* Desfaz uma troca que ja tinha dado certo */
static int swap_back(const UpdFile *f, int had)
{
    char p[360], op[360];
    dest_path(f, "", p, sizeof(p));
    dest_path(f, ".old", op, sizeof(op));
    if (!had) {
        f_remove(p);
        return 1;
    }
    if (!can_rename(p)) return f_write(p, NULL, 0, op);
    f_remove(p);
    return f_rename(op, p) >= 0;
}

/* ─── Trabalho ─────────────────────────────────────────────────────────────── */

static void fail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void fail(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_st.error, sizeof(s_st.error), fmt, ap);
    va_end(ap);
    log_warn("Atualizacao: %s", s_st.error);
}

static int progress(u32 got, u32 total, u32 rate, void *user)
{
    (void)total; (void)rate; (void)user;
    s_st.done = (int)got < s_st.total ? (int)got : s_st.total;
    return s_cancel ? 2 : 0;
}

static UpdState do_check(void)
{
    const LauncherConfig *cfg = ini_get();
    snprintf(s_base, sizeof(s_base), "%s", cfg && cfg->update_url[0] ? cfg->update_url : UPD_URL); /* outro: so para testes */
    char *t = malloc(TXT_MAX), *g = malloc(HEAD_ROOM), url[256];
    int off = 0, len = 0, soff = 0, slen = 0;
    UpdState r = UPD_ERROR;
    snprintf(url, sizeof(url), "%supdate.txt", s_base);
    int st = t && g ? http_get_url(url, t, TXT_MAX, &off, &len) : HTTP_ERR_BUF_OVERFLOW;
    if (st == 404) {
        log_info("Atualizacao: a ultima release nao traz update.txt");
        r = UPD_NONE;
    } else if (st != 200) {
        fail("Sem resposta do GitHub: %s", http_client_errstr(st));
    } else {
        t[off + len] = 0;
        snprintf(url, sizeof(url), "%supdate.sig", s_base);
        st = http_get_url(url, g, HEAD_ROOM, &soff, &slen);
        if (st != 200) fail("Assinatura não chegou: %s", http_client_errstr(st));
        else if (!upd_verify(t + off, len, (const unsigned char *)g + soff, slen)) fail("Assinatura inválida: atualização recusada");
        else if (!upd_parse(t + off, &s_man)) fail("Lista de arquivos inválida");
        else {
            r = upd_newer(s_man.version, APP_VERSION) ? UPD_AVAILABLE : UPD_NONE;
            log_info("Atualizacao: ultima %s, esta %s%s", s_man.version, APP_VERSION, r == UPD_AVAILABLE ? ": NOVA" : "");
        }
    }
    free(t);
    free(g);
    return r;
}

static UpdState do_install(void)
{
    int todo[UPD_MAXF] = {0}, had[UPD_MAXF] = {0}, n_todo = 0, big = 0, ok = 1;
    char p[360], np[360], op[360], url[256];

    if (strncmp(g_boot_path, "mass", 4) != 0 && strncmp(g_boot_path, "mmce", 4) != 0) {
        fail("O HUB foi aberto de um lugar que não dá para atualizar");
        return UPD_ERROR;
    }
    if (f_check(g_boot_path, NULL) <= 0) { /* a unidade massN: muda de numero quando se troca o pendrive de porta */
        fail("Não achei o arquivo do HUB em %.40s", g_boot_path);
        return UPD_ERROR;
    }
    for (int k = 0; k < s_man.n; k++) {
        dest_path(&s_man.f[k], "", p, sizeof(p));
        had[k] = f_check(p, NULL) >= 0;
        if ((!had[k] && s_man.f[k].only_if_exists) || is_file(p, &s_man.f[k])) continue;
        todo[k] = 1;
        n_todo++;
        if (s_man.f[k].size > big) big = s_man.f[k].size;
    }
    s_st.files = n_todo;
    char *buf = n_todo ? malloc(big + HEAD_ROOM) : NULL;
    if (n_todo && !buf) {
        fail("Memória insuficiente (%d KB)", (big + HEAD_ROOM) / 1024);
        return UPD_ERROR;
    }

    /* 1. Baixa e confere tudo, ao lado dos arquivos atuais, sem encostar neles */
    for (int k = 0, i = 0; k < s_man.n && ok; k++) {
        const UpdFile *f = &s_man.f[k];
        if (!todo[k]) continue;
        int off = 0, len = 0;
        s_st.file = ++i;
        s_st.done = 0;
        s_st.total = f->size;
        snprintf(s_st.name, sizeof(s_st.name), "%s", f->asset);
        s_st.state = UPD_DOWNLOADING;
        snprintf(url, sizeof(url), "%s%s", s_base, f->asset);
        int st = http_get_url_cb(url, buf, big + HEAD_ROOM, &off, &len, progress, NULL);
        char hex[SHA256_HEX_LEN] = "";
        if (st == 200) sha256_buffer(buf + off, len, hex);
        if (st == HTTP_ERR_CANCELLED) fail("Cancelada. Nada foi mudado");
        else if (st != 200) fail("%s: %s", f->asset, http_client_errstr(st));
        else if (len != f->size || strcmp(hex, f->sha) != 0) fail("%s chegou diferente do original", f->asset);
        ok = !s_st.error[0];
        if (!ok) break;
        dest_path(f, ".new", np, sizeof(np));
        s_st.state = UPD_WRITING;
        if (!f_write(np, (const u8 *)buf + off, len, NULL) || !is_file(np, f)) {
            fail("Não consegui gravar %s (falta espaço?)", f->asset);
            ok = 0;
        }
        log_info("Atualizacao: %s %d bytes %s", f->asset, len, ok ? "ok" : "ERRO");
    }
    free(buf);

    /* 2. Troca; o launcher.elf por ultimo. Se um falhar, os que ja foram voltam */
    int swapped[UPD_MAXF] = {0}, broken = 0;
    s_st.state = UPD_WRITING;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < s_man.n && ok; k++) {
            const UpdFile *f = &s_man.f[k];
            if (!todo[k] || (strcmp(f->dest, "launcher.elf") == 0) != pass) continue;
            snprintf(s_st.name, sizeof(s_st.name), "%s", f->asset);
            s_st.total = f->size;
            int r = swap_in(f);
            if (r == 1) {
                swapped[k] = 1;
                continue;
            }
            ok = 0;
            broken = r < 0;
            fail("Não consegui trocar %s%s", f->asset, broken ? ": copie de novo pelo PC" : ". A versão antiga continua");
        }
    for (int k = 0; k < s_man.n && !ok; k++)
        if (swapped[k] && !swap_back(&s_man.f[k], had[k])) {
            broken = 1;
            fail("%s ficou incompleto: copie de novo pelo PC", s_man.f[k].asset);
        }
    for (int k = 0; k < s_man.n && !broken; k++) { /* com erro grave, ficam as copias .new e .old para consertar no PC */
        if (!todo[k]) continue;
        dest_path(&s_man.f[k], ".new", np, sizeof(np));
        dest_path(&s_man.f[k], ".old", op, sizeof(op));
        if (f_check(np, NULL) >= 0) f_remove(np);
        /* Fica so o launcher.elf.old, para quem quiser voltar */
        if (ok && had[k] && strcmp(s_man.f[k].dest, "launcher.elf") != 0) f_remove(op);
    }
    if (!ok) return UPD_ERROR;
    log_info("Atualizacao: %s instalada (%d arquivos)", s_man.version, n_todo);
    return UPD_DONE;
}

static void worker(void *arg)
{
    UpdState r = arg ? do_install() : do_check();
    s_st.state = r;
    s_running = 0;
    ExitThread();
}

static int start(int install)
{
    if (s_running) return 0;
    if (s_tid >= 0) {
        for (int i = 0; i < 50 && DeleteThread(s_tid) < 0; i++) usleep(1000); /* a anterior esta no ExitThread */
        s_tid = -1;
    }
    memset(&s_st, 0, sizeof(s_st));
    s_st.state = install ? UPD_DOWNLOADING : UPD_CHECKING;
    s_cancel = 0;
    ee_thread_t th = {
        .func = (void *)worker,
        .stack = s_stack,
        .stack_size = sizeof(s_stack),
        .gp_reg = &_gp,
        .initial_priority = 0x4B /* abaixo do desenho da tela e da rede */
    };
    s_running = 1;
    s_tid = CreateThread(&th);
    if (s_tid < 0) {
        s_running = 0;
        fail("Falha ao criar a tarefa");
        s_st.state = UPD_ERROR;
        return 0;
    }
    StartThread(s_tid, (void *)(install ? 1L : 0L));
    return 1;
}

/* ─── API publica ──────────────────────────────────────────────────────────── */

void update_check_start(void)
{
    if (s_st.state != UPD_DONE) start(0);
}

void update_install_start(void)
{
    if (s_man.n > 0 && s_st.state != UPD_DONE) start(1);
}

void update_cancel(void) { s_cancel = 1; }

void update_status(UpdStatus *out) { *out = s_st; }

const UpdManifest *update_manifest(void) { return &s_man; }

int update_busy(void) { return s_running && s_st.state != UPD_CHECKING; }

int update_should_tell(void)
{
    const LauncherConfig *cfg = ini_get();
    return s_st.state == UPD_AVAILABLE && !(cfg && strcmp(cfg->update_skip, s_man.version) == 0);
}
