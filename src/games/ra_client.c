#define NEWLIB_PORT_AWARE /* fileXio direto (ISO maior que 2 GB), como o iso9660.c */
/*
 * Conquistas (RetroAchievements) pelo celular: hash do jogo, pergunta ao cliente e lista de enderecos para o agente
 * do Neutrino. Ver ra_client.h. Baseado no NULD (ref_nuld/achievements.c e launcher.c:1395-1427, GPL-3.0, como o HUB).
 *
 * Diferencas em relacao ao NULD, com o motivo:
 * - A lista do xeRAbora 2.x pode trazer cadeias de ponteiro no formato "RAN2"; o agente do pacote (NULD v1.2.14) so le
 *   enderecos diretos e o NULD recusava qualquer cauda que nao fosse "RANL". Aqui a cauda e cortada e so os enderecos
 *   diretos vao para o arquivo (docs/sources.md, "Conquistas").
 * - A lista de conquistas e pedida a pagina do cliente pelo hash (o app HUB Link aceita o hash no lugar do id), entao
 *   o PS2 nao precisa perguntar o id ao site do RA por HTTPS.
 */
#include "games/ra_client.h"
#include "games/ra/ra_snap.h" /* ra_watch.h junto */
#include "games/iso9660.h"
#include "games/covers_mgr.h"
#include "net/net_manager.h"
#include "net/http_client.h"
#include "irx/irx_modules.h"
#include "util/ini.h"
#include "util/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <malloc.h>
#include <sys/stat.h>
#include <kernel.h>
#include <tamtypes.h>
#include <io_common.h>
#include <fileXio_rpc.h>
#include <ps2ip.h>
#include <arpa/inet.h>
#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/md5.h>

extern void *_gp;

#define RA_MAX_EXE   (64u << 20) /* rcheevos MAX_BUFFER_SIZE */
#define RA_CHUNK     896         /* bytes de lista por RAC1 (xeRAbora protocol.h XERABORA_CHUNK) */
/* No lwIP do ps2sdk nao ha SO_RCVTIMEO: a resposta e lida sem esperar, de 20 em 20 ms (NULD, phase16-results.md,
 * bug 2). 0x08 e o MSG_DONTWAIT do lwIP do ps2sdk (common/include/tcpip.h:1650). O teste em Linux troca pelo dele. */
#ifndef LWIP_DONTWAIT
#define LWIP_DONTWAIT 0x08
#endif
#define RA_TITLES 128 /* titulos para o aviso dentro do jogo (bloco RATL do NULD) */
#define RA_TITLE  28

static volatile int s_abort = 0;

/* ─── Nome do jogo ─────────────────────────────────────────────────────────── */
void ra_serial(const char *id, char *out, int n)
{
    /* "SLUS-21376" -> "SLUS_213.76"; "SLUS_213.76" fica igual */
    char d[16];
    int k = 0;
    for (const char *p = id; *p && k < (int)sizeof(d) - 1; p++)
        if (isalnum((unsigned char)*p)) d[k++] = (char)toupper((unsigned char)*p);
    d[k] = '\0';
    if (k == 9 && isalpha((unsigned char)d[0]) && isdigit((unsigned char)d[4]))
        snprintf(out, n, "%.4s_%.3s.%.2s", d, d + 4, d + 7);
    else
        snprintf(out, n, "%s", id);
}

/* ─── Hash (rcheevos rc_hash_ps2 e rc_hash_psx) ─────────────────────────────── */
typedef struct { int fd; int bus; } IsoCtx;

static int fx_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
    IsoCtx *c = (IsoCtx *)ctx;
    s64 off = (s64)lba * 2048;
    int ok;
    if (c->bus) sio2_lock();
    ok = fileXioLseek64(c->fd, off, FIO_SEEK_SET) >= 0 && fileXioRead(c->fd, buf, n) == (int)n;
    if (c->bus) sio2_unlock();
    return ok;
}

int ra_hash_iso(const char *iso_path, char *out, unsigned *exe_size, volatile int *abort)
{
    static unsigned char buf[64 * 1024] __attribute__((aligned(64)));
    char name[64]; /* rcheevos: exe_name[64] */
    unsigned lba = 0, size = 0;
    IsoCtx c = { -1, sio2_path_uses_bus(iso_path) };
    if (c.bus) sio2_lock();
    c.fd = fileXioOpen(iso_path, FIO_O_RDONLY);
    if (c.bus) sio2_unlock();
    if (c.fd < 0)
        return 0;
    int ok = iso9660_boot2_exe(fx_read, &c, name, sizeof(name), &lba, &size);
    if (ok) {
        if (size > RA_MAX_EXE) size = RA_MAX_EXE;
        wc_Md5 m;
        unsigned char d[16];
        wc_InitMd5(&m);
        wc_Md5Update(&m, (const byte *)name, strlen(name));
        for (unsigned done = 0; done < size && ok;) {
            if (abort && *abort) { ok = 0; break; }
            unsigned n = size - done < sizeof(buf) ? size - done : sizeof(buf);
            ok = fx_read(&c, lba + done / 2048, buf, n);
            if (ok) wc_Md5Update(&m, buf, n);
            done += n;
        }
        wc_Md5Final(&m, d);
        for (int i = 0; ok && i < 16; i++) sprintf(out + 2 * i, "%02x", d[i]);
        if (ok && exe_size) *exe_size = size;
    }
    if (c.bus) sio2_lock();
    fileXioClose(c.fd);
    if (c.bus) sio2_unlock();
    return ok;
}

/* VCD do POPStarter: 1 MiB de cabecalho, depois o disco cru, 2352 bytes por setor, os 2048 de dados 24 bytes
 * dentro (o mesmo que iso9660.c vcd_read e o OPL do xeRAbora, src/rahash.c VCD_HEADER). */
static int vcd_fx_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
    IsoCtx *c = (IsoCtx *)ctx;
    int ok = 1;
    if (c->bus) sio2_lock();
    for (unsigned k = 0; ok && k * 2048 < n; k++) {
        unsigned part = n - k * 2048 < 2048 ? n - k * 2048 : 2048;
        s64 off = 0x100000 + (s64)(lba + k) * 2352 + 24;
        ok = fileXioLseek64(c->fd, off, FIO_SEEK_SET) >= 0 && fileXioRead(c->fd, (u8 *)buf + k * 2048, part) == (int)part;
    }
    if (c->bus) sio2_unlock();
    return ok;
}

/* rcheevos rc_hash_psx (hash_disc.c:928-979): executavel do BOOT (ou PSX.EXE), tamanho do cabecalho PS-X EXE
 * (+2048) quando ha o marcador, MD5 do nome + conteudo. */
int ra_hash_vcd(const char *vcd_path, char *out, unsigned *exe_size)
{
    static unsigned char buf[64 * 1024] __attribute__((aligned(64)));
    char name[64];
    unsigned lba = 0, size = 0;
    IsoCtx c = { -1, sio2_path_uses_bus(vcd_path) };
    int ok;
    if (c.bus) sio2_lock();
    c.fd = fileXioOpen(vcd_path, FIO_O_RDONLY);
    if (c.bus) sio2_unlock();
    if (c.fd < 0)
        return 0;
    ok = iso9660_boot_exe(vcd_fx_read, &c, 1, name, sizeof(name), &lba, &size);
    if (!ok && iso9660_find(vcd_fx_read, &c, "PSX.EXE", &lba, &size)) {
        snprintf(name, sizeof(name), "PSX.EXE");
        ok = 1;
    }
    if (ok && (ok = vcd_fx_read(&c, lba, buf, 2048)) != 0) {
        if (memcmp(buf, "PS-X EXE", 7) == 0)
            size = ((unsigned)buf[31] << 24 | (unsigned)buf[30] << 16 | (unsigned)buf[29] << 8 | buf[28]) + 2048;
        if (size > RA_MAX_EXE) size = RA_MAX_EXE;
        wc_Md5 m;
        unsigned char d[16];
        wc_InitMd5(&m);
        wc_Md5Update(&m, (const byte *)name, strlen(name));
        for (unsigned done = 0; done < size && ok;) {
            unsigned n = size - done < sizeof(buf) ? size - done : sizeof(buf);
            ok = vcd_fx_read(&c, lba + done / 2048, buf, n);
            if (ok) wc_Md5Update(&m, buf, n);
            done += n;
        }
        wc_Md5Final(&m, d);
        for (int i = 0; ok && i < 16; i++) sprintf(out + 2 * i, "%02x", d[i]);
        if (ok && exe_size) *exe_size = size;
    }
    if (c.bus) sio2_lock();
    fileXioClose(c.fd);
    if (c.bus) sio2_unlock();
    return ok;
}

/* Hash guardado em <casa>/RA/<serial>.txt: o executavel so e lido na primeira vez */
static void cache_path(const char *serial, char *out, int n)
{
    snprintf(out, n, "%s/RA/%s.txt", covers_home_root(), serial);
}

static int path_is_vcd(const char *p)
{
    const char *dot = strrchr(p, '.');
    return dot && strcasecmp(dot, ".vcd") == 0;
}

static int hash_cached(const GameItem *g, const char *serial, char *hash, volatile int *abort)
{
    char p[160], line[64];
    cache_path(serial, p, sizeof(p));
    FILE *f = fopen(p, "r");
    if (f) {
        int ok = fgets(line, sizeof(line), f) && strlen(line) >= 32;
        fclose(f);
        if (ok) {
            memcpy(hash, line, 32);
            hash[32] = '\0';
            return 1;
        }
    }
    unsigned exe = 0;
    clock_t t0 = clock();
    if (path_is_vcd(g->path) ? !ra_hash_vcd(g->path, hash, &exe) : !ra_hash_iso(g->path, hash, &exe, abort)) {
        log_warn("Conquistas: %s: nao deu para calcular o hash de %s", serial, g->path);
        return 0;
    }
    log_info("Conquistas: %s: hash %s em %d ms (executavel de %u bytes)", serial, hash,
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC), exe);
    char dir[140];
    snprintf(dir, sizeof(dir), "%s/RA", covers_home_root());
    mkdir(dir, 0777);
    if ((f = fopen(p, "w"))) {
        fprintf(f, "%s\n", hash);
        fclose(f);
    }
    return 1;
}

/* ─── Cliente na rede (UDP 18194) ─────────────────────────────────────────── */
static int s_sock = -1;
static int s_found = 0; /* 0 nao procurado, 1 achado, -1 ninguem respondeu */
static struct sockaddr_in s_srv;
static char s_me[16], s_srv_ip[16];

static void sock_close(void)
{
    if (s_sock >= 0) close(s_sock);
    s_sock = -1;
}

/* Espera ate 1 s um pacote que comeca com tag. Resposta de texto perde os espacos do fim; a crua (RAC1) fica como
 * veio. Tamanho, ou -1. */
static int wait_reply(const char *tag, char *r, int max, int raw)
{
    struct sockaddr_in from;
    for (int ms = 0; ms < 1000 && !s_abort;) {
        socklen_t fl = sizeof(from);
        int n = recvfrom(s_sock, r, max - 1, LWIP_DONTWAIT, (struct sockaddr *)&from, &fl);
        if (n < 0) { usleep(20000); ms += 20; continue; }
        r[n] = '\0';
        while (!raw && n && r[n - 1] == ' ') r[--n] = '\0';
        if (strncmp(r, tag, strlen(tag)) == 0) {
            if (!strcmp(tag, "RAO1 OK")) s_srv = from;
            return n;
        }
    }
    return -1;
}

/* Joga fora respostas que sobraram de pedidos anteriores: o cliente pode responder duas vezes (send_reply_both no
 * xeRAbora client/src/console.c) e o RAA1 nao diz de qual jogo e */
static void drain(void)
{
    char b[RA_CHUNK + 128];
    struct sockaddr_in from;
    socklen_t fl = sizeof(from);
    for (int i = 0; i < 64 && recvfrom(s_sock, b, sizeof(b), LWIP_DONTWAIT, (struct sockaddr *)&from, &fl) > 0; i++)
        fl = sizeof(from);
}

/* Manda msg e espera a resposta (wait_reply) */
static int ask(const struct sockaddr_in *to, const char *msg, const char *tag, char *r, int max, int raw)
{
    drain();
    sendto(s_sock, msg, strlen(msg), 0, (const struct sockaddr *)to, sizeof(*to));
    return wait_reply(tag, r, max, raw);
}

static int find_client(void)
{
    if (s_found) return s_found;
    if (!net_manager_is_connected()) return -1;
    snprintf(s_me, sizeof(s_me), "%s", net_manager_get_ip());
    if (s_sock < 0) {
        s_sock = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_port = htons(RA_PORT);
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        int on = 1;
        if (s_sock < 0 || bind(s_sock, (struct sockaddr *)&a, sizeof(a)) < 0) {
            log_warn("Conquistas: nao abri a porta UDP %d", RA_PORT);
            sock_close();
            return -1;
        }
        setsockopt(s_sock, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
    }
    const LauncherConfig *cfg = ini_get();
    const char *server = (cfg && cfg->ra_server[0]) ? cfg->ra_server : "";
    struct sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(RA_PORT);
    to.sin_addr.s_addr = server[0] ? inet_addr(server) : htonl(INADDR_BROADCAST);
    char msg[64], r[256];
    snprintf(msg, sizeof(msg), "RAP1 %s %d", s_me, RA_PORT);
    for (int t = 0; t < 3 && !s_abort; t++) { /* UDP: um pacote perdido e pedido de novo */
        if (ask(&to, msg, "RAO1 OK", r, sizeof(r), 0) > 0) {
            s_srv.sin_port = htons(RA_PORT);
            snprintf(s_srv_ip, sizeof(s_srv_ip), "%s", inet_ntoa(s_srv.sin_addr));
            log_info("Conquistas: cliente %.30s em %s (PS2 %s)", r + 8, s_srv_ip, s_me);
            return s_found = 1;
        }
    }
    log_warn("Conquistas: nenhum cliente respondeu (%s, PS2 %s)", server[0] ? server : "broadcast", s_me);
    return s_found = -1;
}

/* RAQ1: RA_ST_SET com bytes/chunks/count/title, ou outro estado */
static int raq(const char *hash, const char *serial, int *bytes, int *chunks, int *count, char *title, int tn)
{
    if (find_client() < 0) return RA_ST_NOSERVER;
    char msg[128], r[256];
    snprintf(msg, sizeof(msg), "RAQ1 %s %s %s %d", hash, serial, s_me, RA_PORT);
    for (int t = 0; t < 100 && !s_abort; t++) { /* WAIT: o cliente esta buscando o conjunto no site (segundos) */
        if (ask(&s_srv, msg, "RAA1", r, sizeof(r), 0) < 0) continue;
        if (!strncmp(r, "RAA1 NO", 7)) return RA_ST_NOSET;
        if (strncmp(r, "RAA1 OK", 7)) { usleep(200000); continue; }
        /* "RAA1 OK <bytes> <chunks> <total> <ganhas> <sem suporte> <titulo>" (xeRAbora client/src/console.c:478);
         * um cliente antigo manda so os dois primeiros numeros */
        int unlocked = 0, unsup = 0, at = 0;
        *bytes = *chunks = *count = 0;
        title[0] = '\0';
        if (sscanf(r + 7, "%d %d %d %d %d %n", bytes, chunks, count, &unlocked, &unsup, &at) >= 5 && at)
            snprintf(title, tn, "%s", r + 7 + at);
        return *bytes > 0 ? RA_ST_SET : RA_ST_NOSET;
    }
    return RA_ST_FAIL;
}

/* Cabecalho e enderecos diretos validos: quantos bytes guardar (a cauda de cadeias fica de fora), 0 se invalida */
static int wl_direct_len(const unsigned char *b, int n)
{
    struct ra_watch_file h;
    if (n < (int)sizeof(h)) return 0;
    memcpy(&h, b, sizeof(h));
    if (h.magic != RA_WATCH_MAGIC || h.version != RA_WATCH_VERSION || h.count == 0 || h.count > RA_WATCH_MAX ||
        n < (int)(sizeof(h) + 4 * h.count) || h.bytes > RA_SNAP_MAX_BYTES)
        return 0;
    unsigned sum = 0, e;
    for (unsigned i = 0; i < h.count; i++) {
        memcpy(&e, b + sizeof(h) + 4 * i, 4);
        unsigned s = RA_WATCH_SIZE(e);
        if (s != 1 && s != 2 && s != 4) return 0;
        sum += s;
    }
    return sum == h.bytes ? (int)(sizeof(h) + 4 * h.count) : 0;
}

/* RAG1/RAC1: a lista inteira em out; tamanho util (so enderecos diretos), ou < 0 */
static int fetch_watchlist(const char *hash, const char *serial, unsigned char *out, int max, int *count)
{
    int bytes = 0, chunks = 0;
    char title[64], msg[128];
    static char r[RA_CHUNK + 128];
    int st = raq(hash, serial, &bytes, &chunks, count, title, sizeof(title));
    if (st != RA_ST_SET) return -st;
    if (bytes <= 0 || bytes > max || chunks != (bytes + RA_CHUNK - 1) / RA_CHUNK) return -100;
    for (int i = 0; i < chunks; i++) {
        int got = 0;
        snprintf(msg, sizeof(msg), "RAG1 %s %d %s %d", hash, i, s_me, RA_PORT);
        for (int t = 0; t < 5 && !got && !s_abort; t++) {
            sendto(s_sock, msg, strlen(msg), 0, (const struct sockaddr *)&s_srv, sizeof(s_srv));
            /* o cliente pode responder duas vezes (send_reply_both): pedaco velho e lido e jogado fora */
            for (int k = 0; k < 4 && !got; k++) {
                int n = wait_reply("RAC1 ", r, sizeof(r), 1), idx = -1, len = -1, at = 0;
                if (n < 0) break;
                if (sscanf(r + 5, "%d %d %n", &idx, &len, &at) == 2 && at && idx == i &&
                    len == (i < chunks - 1 ? RA_CHUNK : bytes - i * RA_CHUNK) && 5 + at + len <= n) {
                    memcpy(out + i * RA_CHUNK, r + 5 + at, len);
                    got = 1;
                }
            }
        }
        if (!got) return -101;
    }
    int direct = wl_direct_len(out, bytes);
    if (direct > 0 && direct < bytes)
        log_info("Conquistas: %s: lista com cauda de ponteiros (%d bytes) cortada; o agente le so enderecos diretos",
                 serial, bytes - direct);
    return direct > 0 ? direct : -102;
}

/* ─── Lista de conquistas (pagina do cliente, porta 18280) ────────────────── */
static const char *json_key(const char *p, const char *end, const char *key)
{
    int kl = strlen(key);
    for (; p + kl + 3 <= end; p++)
        if (p[0] == '"' && !memcmp(p + 1, key, kl) && p[kl + 1] == '"' && p[kl + 2] == ':') return p + kl + 3;
    return NULL;
}

static const char *json_text(const char *p, const char *end, char *out, int n)
{
    int k = 0;
    for (; p < end && *p != '"'; p++) {
        unsigned c = (unsigned char)*p;
        if (c >= 0x80) { /* UTF-8 que ja veio pronto passa igual */
            if (k + 1 < n) out[k++] = (char)c;
            continue;
        }
        if (c == '\\' && p + 1 < end) {
            c = (unsigned char)*++p;
            if (c == 'n' || c == 't') c = ' ';
            else if (c == 'u' && p + 4 < end) {
                char hex[5] = { p[1], p[2], p[3], p[4], 0 };
                c = strtoul(hex, NULL, 16);
                p += 4;
                if (c >= 0xD800 && c < 0xE000) c = '?';
            }
        }
        char u[3];
        int m = c < 0x80 ? (u[0] = c, 1) : c < 0x800 ? (u[0] = 0xC0 | c >> 6, u[1] = 0x80 | (c & 63), 2) : (u[0] = '?', 1);
        if (k + m < n) { memcpy(out + k, u, m); k += m; }
    }
    out[k] = '\0';
    return p < end ? p + 1 : end;
}

/* "achievements":[{"id":..,"title":"..","description":"..","points":..,"mode":<0 = falta>}] do /state do xeRAbora
 * (client/src/webui.c:622-634); tambem aceita "earned":"<data ou vazio>" do /game (formato que o NULD le) */
static int parse_game(const char *json, int n, RaAchievement *out, int max)
{
    const char *end = json + n, *p = json_key(json, end, "achievements"), *q;
    int count = 0;
    while (p && *p != '[') p = json_key(p, end, "achievements");
    if (!p) return 0;
    for (p++; p < end && *p != ']' && count < max;) {
        if (*p != '{') { p++; continue; }
        const char *o = p;
        for (int in = 0; p < end && (in || *p != '}'); p++)
            if (*p == '\\' && in) p++;
            else if (*p == '"') in = !in;
        RaAchievement *a = &out[count++];
        memset(a, 0, sizeof(*a));
        if ((q = json_key(o, p, "title")) && *q == '"') json_text(q + 1, p, a->title, sizeof(a->title));
        if ((q = json_key(o, p, "description")) && *q == '"') json_text(q + 1, p, a->desc, sizeof(a->desc));
        if ((q = json_key(o, p, "points"))) a->points = (short)atoi(q);
        if ((q = json_key(o, p, "id"))) a->id = atoi(q);
        a->earned = ((q = json_key(o, p, "earned")) && ((q[0] == '"' && q[1] != '"') || q[0] == 't')) ||
                    ((q = json_key(o, p, "mode")) && atoi(q) > 0);
        p++;
    }
    return count;
}

/* Lista pela pagina do cliente: GET /state traz o conjunto que o cliente tem carregado, com o hash dele
 * ("game":{"id":..,"hash":"..",...}, client/src/webui.c:573-577). A consulta RAQ1 carrega o conjunto (comentario em
 * webui.c:563-566); se o cliente estiver com outro jogo, pergunta de novo por este e tenta mais uma vez.
 * O /game?id= do xeRAbora quer o numero do jogo no RA (webui.c:1460, strtoul), que o PS2 nao tem. */
static int game_list_by_hash(const char *hash, const char *serial, RaAchievement *out, int max)
{
    if (!s_srv_ip[0]) return -1;
    int max_json = 256 * 1024, n = -404; /* build_state usa 256 KB */
    char *buf = malloc(max_json), want[48];
    if (!buf) return -1;
    snprintf(want, sizeof(want), "\"hash\":\"%s\"", hash);
    for (int t = 0; t < 2 && !s_abort; t++) {
        int body = 0, len = 0;
        int st = http_request(s_srv_ip, RA_PAGE_PORT, 0, "/state", buf, max_json, &body, &len);
        if (st != 200) { n = st < 0 ? st : -st; break; }
        buf[body + len < max_json ? body + len : max_json - 1] = '\0';
        const char *h = strstr(buf + body, want);
        if (h) { n = parse_game(h, (int)(buf + body + len - h), out, max); break; }
        int b, c, cnt;
        char title[8];
        if (t == 0 && raq(hash, serial, &b, &c, &cnt, title, sizeof(title)) != RA_ST_SET) break;
    }
    free(buf);
    return n;
}

/* ISO (nao ZSO) em pendrive, MMCE ou MX4SIO. Rede (SMB): o jogo com conquistas para de carregar em cerca de um
 * minuto (docs/sources.md, "Conquistas"). HD: o NULD nao testou. ZSO: comprimido, o hash do rcheevos nao vale. */
static int ra_local_iso(const GameItem *g)
{
    if (g->format != FORMAT_ISO || (g->device != DEV_USB && g->device != DEV_MMCE && g->device != DEV_MX4SIO))
        return 0;
    const char *dot = strrchr(g->filename, '.');
    return !(dot && strcasecmp(dot, ".zso") == 0);
}

/* PS1 em .VCD num aparelho local: o hash serve para o celular consultar a lista (so consulta; o PS2 nao manda
 * conquistas de PS1 pelo HUB). */
static int ra_local_vcd(const GameItem *g)
{
    return g->platform == PLATFORM_PS1 && g->format == FORMAT_VCD &&
           (g->device == DEV_USB || g->device == DEV_MMCE || g->device == DEV_MX4SIO);
}

/* ─── Tarefa de fundo ──────────────────────────────────────────────────────── */
#define RA_SLOTS 48
typedef struct {
    char path[GAME_PATH_LEN];
    char hash[33];
    char serial[16];
    int state;
    int count;
    char title[64];
} RaSlot;

static RaSlot s_slots[RA_SLOTS];
static int s_slot_next = 0;
static int s_sema = -1;
static int s_tid = -1;
static volatile int s_running = 0;
static volatile int s_job = 0;        /* 1 = consultar s_job_game */
static GameItem s_job_game;
static volatile int s_list_job = 0;   /* 1 = buscar a lista de s_list_path */
static char s_list_path[GAME_PATH_LEN];
static char s_list_serial[16];
static RaAchievement *s_list_out;
static int s_list_max;
static volatile int s_list_result = 0;
static const char *s_notice = NULL;
static int s_notice_shown_noserver = 0;
static u8 s_stack[32 * 1024] __attribute__((aligned(16)));

static void lock(void)   { if (s_sema >= 0) WaitSema(s_sema); }
static void unlock(void) { if (s_sema >= 0) SignalSema(s_sema); }

/* Fila de hashes pedidos pelo HUB Link: a tarefa de fundo calcula um por vez quando nao tem consulta da tela.
 * Guarda tambem os prontos, para nao abrir o arquivo do cache a cada pedido do app. */
#define RA_HQ 128
typedef struct {
    char path[GAME_PATH_LEN];
    char serial[16];
    char hash[33];
    int state; /* RA_HASH_PENDING, RA_HASH_READY, RA_HASH_FAILED; 0 com path vazio = livre */
} RaHashItem;
static RaHashItem s_hq[RA_HQ];
static int s_hq_next = 0;

static RaSlot *slot_for(const char *path, int create)
{
    for (int i = 0; i < RA_SLOTS; i++)
        if (s_slots[i].path[0] && !strcmp(s_slots[i].path, path)) return &s_slots[i];
    if (!create) return NULL;
    RaSlot *s = &s_slots[s_slot_next];
    s_slot_next = (s_slot_next + 1) % RA_SLOTS;
    memset(s, 0, sizeof(*s));
    snprintf(s->path, sizeof(s->path), "%s", path);
    return s;
}

static void do_query(const GameItem *g)
{
    char serial[16], hash[33] = "", title[64] = "";
    int count = 0, st;
    ra_serial(g->game_id, serial, sizeof(serial));
    if (!net_manager_is_connected()) {
        st = RA_ST_FAIL;
        if (!s_notice) s_notice = "Conquistas: sem rede";
    } else if (!hash_cached(g, serial, hash, &s_abort)) {
        st = RA_ST_FAIL;
    } else {
        int bytes, chunks;
        st = raq(hash, serial, &bytes, &chunks, &count, title, sizeof(title));
        if (st == RA_ST_NOSERVER && !s_notice_shown_noserver) {
            s_notice_shown_noserver = 1;
            s_notice = "Conquistas: celular nao encontrado";
        }
        log_info("Conquistas: %s %s: estado %d, %d conquistas, %s", serial, hash, st, count, title);
    }
    lock();
    RaSlot *s = slot_for(g->path, 1);
    snprintf(s->hash, sizeof(s->hash), "%s", hash);
    snprintf(s->serial, sizeof(s->serial), "%s", serial);
    s->state = s_abort ? RA_ST_NONE : st;
    s->count = count;
    snprintf(s->title, sizeof(s->title), "%s", title);
    unlock();
}

/* 1 = calculou (ou tentou) um hash da fila */
static int hash_queue_step(void)
{
    GameItem g;
    char serial[16];
    int idx = -1;
    lock();
    for (int i = 0; i < RA_HQ; i++)
        if (s_hq[i].path[0] && s_hq[i].state == RA_HASH_PENDING) { idx = i; break; }
    if (idx >= 0) {
        memset(&g, 0, sizeof(g));
        snprintf(g.path, sizeof(g.path), "%s", s_hq[idx].path);
        snprintf(serial, sizeof(serial), "%s", s_hq[idx].serial);
    }
    unlock();
    if (idx < 0) return 0;
    char hash[33] = "";
    int ok = hash_cached(&g, serial, hash, &s_abort);
    if (s_abort) return 1; /* partida: fica na fila */
    lock();
    if (!strcmp(s_hq[idx].path, g.path)) {
        snprintf(s_hq[idx].hash, sizeof(s_hq[idx].hash), "%s", ok ? hash : "");
        s_hq[idx].state = ok ? RA_HASH_READY : RA_HASH_FAILED;
    }
    unlock();
    return 1;
}

static void worker(void *arg)
{
    (void)arg;
    while (s_running) {
        if (s_job) {
            GameItem g = s_job_game;
            s_job = 0;
            do_query(&g);
        } else if (s_list_job) {
            char hash[33] = "";
            lock();
            RaSlot *s = slot_for(s_list_path, 0);
            if (s) {
                snprintf(hash, sizeof(hash), "%s", s->hash);
                snprintf(s_list_serial, sizeof(s_list_serial), "%s", s->serial);
            }
            unlock();
            s_list_result = hash[0] ? game_list_by_hash(hash, s_list_serial, s_list_out, s_list_max) : -1;
            log_info("Conquistas: lista de %s: %d", s_list_path, s_list_result);
            s_list_job = 0;
        } else if (!hash_queue_step()) {
            usleep(30000);
        }
    }
    s_tid = -1;
    ExitThread();
}

static void sema_init(void)
{
    if (s_sema < 0) {
        ee_sema_t sm = { .init_count = 1, .max_count = 1, .option = 0 };
        s_sema = CreateSema(&sm);
    }
}

/* Chamada pela tela (thread principal) e pelo HUB Link (thread dele): o teste e a marca ficam sob o semaforo para
 * as duas nao criarem duas tarefas na mesma pilha. */
static void start_worker(void)
{
    sema_init();
    lock();
    if (s_running || s_tid >= 0) { unlock(); return; }
    s_abort = 0;
    s_running = 1;
    unlock();
    ee_thread_t th = { .func = (void *)worker, .stack = s_stack, .stack_size = sizeof(s_stack),
                       .gp_reg = &_gp, .initial_priority = 0x4C /* como a tarefa de capas */ };
    s_tid = CreateThread(&th);
    if (s_tid >= 0) StartThread(s_tid, NULL);
    else { s_running = 0; log_error("Conquistas: CreateThread falhou"); }
}

void ra_client_request(const GameItem *g)
{
    const LauncherConfig *cfg = ini_get();
    if (!g || !cfg || !cfg->ra_enabled || g->platform != PLATFORM_PS2 || !g->game_id[0]) return;
    if (!ra_local_iso(g)) return;
    lock();
    RaSlot *s = slot_for(g->path, 0);
    int known = s && s->state != RA_ST_NONE && s->state != RA_ST_FAIL;
    unlock();
    if (known || s_job) return;
    start_worker();
    lock();
    s = slot_for(g->path, 1);
    s->state = RA_ST_WORKING;
    unlock();
    s_job_game = *g;
    s_job = 1;
}

int ra_client_hash_for(const GameItem *g, char *out, char *serial)
{
    out[0] = serial[0] = '\0';
    if (!g || !g->game_id[0]) return RA_HASH_NONE;
    ra_serial(g->game_id, serial, 16);
    if (!(g->platform == PLATFORM_PS2 && ra_local_iso(g)) && !ra_local_vcd(g)) return RA_HASH_NONE;
    sema_init();
    lock();
    for (int i = 0; i < RA_HQ; i++) {
        if (!s_hq[i].path[0] || strcmp(s_hq[i].path, g->path) != 0) continue;
        int st = s_hq[i].state;
        if (st == RA_HASH_READY) memcpy(out, s_hq[i].hash, 33);
        unlock();
        if (st == RA_HASH_PENDING && !s_running && !s_abort) start_worker();
        return st;
    }
    unlock();
    /* No disco desde uma vez anterior? (o arquivo do cache tem so o hash na primeira linha) */
    char p[160], line[64];
    cache_path(serial, p, sizeof(p));
    int st = RA_HASH_PENDING;
    FILE *f = fopen(p, "r");
    if (f) {
        if (fgets(line, sizeof(line), f) && strspn(line, "0123456789abcdef") >= 32) {
            memcpy(out, line, 32);
            out[32] = '\0';
            st = RA_HASH_READY;
        }
        fclose(f);
    }
    lock();
    RaHashItem *it = &s_hq[s_hq_next];
    s_hq_next = (s_hq_next + 1) % RA_HQ;
    snprintf(it->path, sizeof(it->path), "%s", g->path);
    snprintf(it->serial, sizeof(it->serial), "%s", serial);
    snprintf(it->hash, sizeof(it->hash), "%s", out);
    it->state = st;
    unlock();
    if (st == RA_HASH_PENDING && !s_running && !s_abort) start_worker();
    return st;
}

int ra_client_hash_pending(void)
{
    int n = 0;
    lock();
    for (int i = 0; i < RA_HQ; i++)
        if (s_hq[i].path[0] && s_hq[i].state == RA_HASH_PENDING) n++;
    unlock();
    return n;
}

int ra_client_status(const char *path, int *count, char *title, int tn)
{
    int st = RA_ST_NONE;
    lock();
    RaSlot *s = path ? slot_for(path, 0) : NULL;
    if (s) {
        st = s->state;
        if (count) *count = s->count;
        if (title && tn > 0) snprintf(title, tn, "%s", s->title);
    }
    unlock();
    return st;
}

const char *ra_client_take_notice(void)
{
    const char *n = s_notice;
    s_notice = NULL;
    return n;
}

/* 0 = pedido feito; a tela chama de novo ate devolver != 0: > 0 quantas, < 0 falhou */
int ra_client_game_list(const char *path, RaAchievement *out, int max)
{
    static int asked = 0;
    if (asked && strcmp(path, s_list_path) != 0 && !s_list_job)
        asked = 0; /* outro jogo: pede de novo */
    if (!asked) {
        start_worker();
        if (s_list_job || !s_running) return s_running ? 0 : -1;
        snprintf(s_list_path, sizeof(s_list_path), "%s", path);
        s_list_out = out;
        s_list_max = max;
        s_list_result = 0;
        s_list_job = 1;
        asked = 1;
        return 0;
    }
    if (s_list_job) return 0;
    asked = 0;
    return s_list_result ? s_list_result : -1;
}

void ra_client_stop(void)
{
    if (!s_running) { sock_close(); return; }
    s_abort = 1;
    s_running = 0;
    for (int i = 0; i < 150 && s_tid >= 0; i++) usleep(10000); /* ate 1,5 s, como o NULD */
    if (s_tid >= 0) {
        log_warn("Conquistas: tarefa nao parou a tempo, derrubando");
        TerminateThread(s_tid);
        DeleteThread(s_tid);
        s_tid = -1;
    }
    sock_close();
    s_found = 0;
    s_job = 0;
    s_list_job = 0;
    lock();
    for (int i = 0; i < RA_SLOTS; i++)
        if (s_slots[i].state == RA_ST_WORKING) s_slots[i].state = RA_ST_NONE;
    unlock();
}

void ra_client_resume(void)
{
    s_abort = 0;
    /* a tarefa volta sozinha no proximo pedido da tela */
}

/* ─── Partida pelo Neutrino ────────────────────────────────────────────────── */
/* Titulos das conquistas que faltam, para o aviso dentro do jogo: RA_TITLES entradas {id, titulo} e depois
 * {quantas, "RATL"} (NULD, launcher.c:1365-1393). A letra do ee_core so tem 0x20-0x5f: maiusculas, sem acento. */
static int titles_block(const RaAchievement *list, int n, unsigned char *out)
{
    int k = 0;
    for (int a = 0; a < n && k < RA_TITLES; a++) {
        if (list[a].earned || list[a].id <= 0) continue;
        unsigned char *e = out + k++ * (4 + RA_TITLE);
        memcpy(e, &list[a].id, 4);
        char *t = (char *)e + 4;
        int m = 0;
        for (const unsigned char *s = (const unsigned char *)list[a].title; *s && m < RA_TITLE - 1; s++) {
            unsigned c = *s;
            if (c == 0xC3 && s[1]) {
                unsigned d = *++s | 0x20;
                c = d >= 0xA0 && d <= 0xA5 ? 'A' : d >= 0xA8 && d <= 0xAB ? 'E' : d >= 0xAC && d <= 0xAF ? 'I'
                  : d >= 0xB2 && d <= 0xB6 ? 'O' : d >= 0xB9 && d <= 0xBC ? 'U' : d == 0xB1 ? 'N' : d == 0xA7 ? 'C' : '?';
            } else if (c >= 0x80) {
                while ((s[1] & 0xC0) == 0x80) s++;
                c = '?';
            }
            if (c >= 'a' && c <= 'z') c -= 32;
            t[m++] = c > 0x5F ? '?' : (char)c;
        }
        memset(t + m, 0, RA_TITLE - m);
    }
    unsigned tail[2] = { (unsigned)k, 0x4C544152 }; /* "RATL" */
    memcpy(out + k * (4 + RA_TITLE), tail, 8);
    return k * (4 + RA_TITLE) + 8;
}

int ra_client_prepare_launch(const GameItem *g, const char *neutrino_elf, char *cfg_arg, int cn, char *ra_arg, int rn)
{
    const LauncherConfig *cfg = ini_get();
    cfg_arg[0] = ra_arg[0] = '\0';
    if (!g || !cfg || !cfg->ra_enabled || g->platform != PLATFORM_PS2 || !g->game_id[0]) return 0;
    if (!ra_local_iso(g)) {
        log_info("Conquistas: %s fica sem conquistas (so jogos ISO em pendrive, MMCE ou MX4SIO)", g->path);
        return 0;
    }
    if (!neutrino_elf || !net_manager_is_connected()) {
        log_warn("Conquistas: sem rede na partida: jogo sem conquistas");
        return 0;
    }

    static unsigned char wl[RA_WATCH_MAX * 4 + 2048 + RA_TITLES * (4 + RA_TITLE) + 8];
    static RaAchievement list[256];
    char serial[16], hash[33], dir[256], wlp[300], tomlp[300];
    int count = 0;
    s_abort = 0;
    ra_serial(g->game_id, serial, sizeof(serial));
    if (!hash_cached(g, serial, hash, &s_abort)) return 0;
    int len = fetch_watchlist(hash, serial, wl, sizeof(wl) - RA_TITLES * (4 + RA_TITLE) - 8, &count);
    if (len <= 0) {
        log_info("Conquistas: %s sem lista de enderecos (%d): jogo sem conquistas", serial, len);
        sock_close();
        s_found = 0;
        return 0;
    }
    int nl = game_list_by_hash(hash, serial, list, (int)(sizeof(list) / sizeof(list[0])));
    int titles = 0;
    if (nl > 0) {
        len += titles_block(list, nl, wl + len);
        memcpy(&titles, wl + len - 8, 4);
    }

    /* neutrino.elf em <pasta>/neutrino.elf: lista e ra.toml em <pasta>/config, onde o -cfg= procura */
    snprintf(dir, sizeof(dir), "%s", neutrino_elf);
    char *slash = strrchr(dir, '/');
    if (!slash) slash = strchr(dir, ':');
    if (slash) slash[1] = '\0';
    snprintf(wlp, sizeof(wlp), "%sconfig/ra.wl", dir);
    snprintf(tomlp, sizeof(tomlp), "%sconfig/ra.toml", dir);

    int bus = sio2_path_uses_bus(wlp), ok;
    if (bus) sio2_lock();
    FILE *f = fopen(wlp, "wb");
    ok = f && fwrite(wl, 1, len, f) == (size_t)len;
    if (f) ok &= fclose(f) == 0;
    if (ok && (f = fopen(tomlp, "w"))) {
        /* smap e ministack (sem DHCP: o IP que o HUB tem agora) e o agente, depois deles (load_order 30) */
        ok = fprintf(f, "# Gravado pelo PS2 HUB a cada partida com conquistas\n"
                        "name = \"PS2 HUB RetroAchievements\"\n"
                        "depends = [\"i_dev9_hidden\"]\n"
                        "[[module]]\nfile = \"smap.irx\"\nenv = [\"EE\"]\n"
                        "[[module]]\nfile = \"ministack.irx\"\nargs = [\"ip=%s\"]\nenv = [\"EE\"]\n"
                        "[[module]]\nfile = \"raagent.irx\"\nargs = [\"srv=%s\", \"me=%s\"]\nenv = [\"EE\"]\n"
                        "load_order = 30\n",
                     s_me, s_srv_ip, s_me) > 0;
        ok &= fclose(f) == 0;
    } else {
        ok = 0;
    }
    if (bus) sio2_unlock();
    sock_close();
    s_found = 0;

    log_info("Conquistas: %s lista %d bytes (%d conquistas, %d titulos), PS2 %s, cliente %s: %s", serial, len, count,
             titles, s_me, s_srv_ip, ok ? "ligadas" : "falha ao gravar, jogo sem conquistas");
    if (!ok) return 0;
    snprintf(cfg_arg, cn, "-cfg=ra");
    snprintf(ra_arg, rn, "-ra=%s", wlp);
    return 1;
}
