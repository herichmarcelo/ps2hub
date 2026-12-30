#define NEWLIB_PORT_AWARE /* usa fileXio direto, como o filer_ops.c (arquivos maiores que 2 GB) */
/*
 * HUB Link: servidor que deixa o app do celular gerenciar o HUB pela rede local.
 *
 * - Descoberta: o celular manda "HUBLINK?" em broadcast UDP para a porta 47990 e recebe um JSON com IP e porta.
 * - API: HTTP/1.1 na porta 47989. Uma conexao por vez, um pedido por conexao (Connection: close).
 * - Pareamento: a TV mostra um codigo de 6 digitos; POST /api/parear com o codigo devolve um token, que vai no
 *   cabecalho X-Hub-Token de todos os outros pedidos. 5 erros seguidos travam o pareamento por 60 s.
 * - So escreve em pendrive (mass*), MMCE e memory card (ate 1 MB). Nunca grava os arquivos do POPS da Sony.
 *
 * Tudo roda numa thread propria. O que mexe na lista de jogos (varrer de novo) e feito pela thread principal,
 * em hublink_server_main_tick().
 */
#include "net/hublink_server.h"
#include "net/net_manager.h"
#include "games/scan.h"
#include "games/config.h"
#include "games/covers_mgr.h"
#include "games/ra_client.h"
#include "games/favorites.h"
#include "games/emu_manager.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "ui/games.h"
#include "fs/filer_ops.h"
#include "irx/irx_modules.h"
#include "input/pad.h"
#include "app.h"
#include "ui/screens.h"
#include "util/log.h"

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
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
#include <libpad.h>

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif

extern void *_gp;

#define REQ_HDR_MAX   4096
#define IO_CHUNK      (64 * 1024)
#define MMCE_BLOCK    2048          /* o mesmo limite do gerenciador de arquivos: pedido grande ao MMCE perde dados */
#define RECV_TIMEOUT_S 8
#define PAIR_MAX_FAILS 5
#define PAIR_LOCK_S    60
#define MC_MAX_WRITE   (1024 * 1024)

/* ─── Estado ───────────────────────────────────────────────────────────────── */
static HubLinkStatus s_st;
static volatile int s_stop = 0;
static int s_tid = -1;
static u8 s_stack[48 * 1024] __attribute__((aligned(16)));
static char s_token[40] = "";
static int s_fail_count = 0;
static clock_t s_lock_until = 0;
static volatile int s_rescan_req = 0;
static int s_list_sema = -1;
static unsigned s_seed = 0;

static char s_hdr[REQ_HDR_MAX + 1];
static u8 s_io[IO_CHUNK] __attribute__((aligned(64)));

static void set_status(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void set_status(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_st.status, sizeof(s_st.status), fmt, ap);
    va_end(ap);
}

/* 32 bits por chamada (dois passos do gerador, cada um com 24 bits uteis, misturados ao relogio) */
static unsigned rnd(void)
{
    s_seed = s_seed * 1103515245u + 12345u + (unsigned)clock();
    unsigned hi = s_seed >> 8;
    s_seed = s_seed * 1103515245u + 12345u + (unsigned)clock();
    return (hi << 16) ^ (s_seed >> 8);
}

static void list_lock(void)   { if (s_list_sema >= 0) WaitSema(s_list_sema); }
static void list_unlock(void) { if (s_list_sema >= 0) SignalSema(s_list_sema); }

/* ─── Saida com buffer ─────────────────────────────────────────────────────── */
typedef struct {
    int s;
    int n;
    int err;
    char buf[4096];
} Out;

static int send_all(int s, const void *data, int len)
{
    const char *p = (const char *)data;
    while (len > 0) {
        int w = send(s, p, len, 0);
        if (w <= 0) return -1;
        p += w;
        len -= w;
    }
    return 0;
}

static void out_flush(Out *o)
{
    if (o->n > 0 && !o->err) {
        if (send_all(o->s, o->buf, o->n) < 0) o->err = 1;
    }
    o->n = 0;
}

static void out_put(Out *o, const char *data, int len)
{
    while (len > 0 && !o->err) {
        int room = (int)sizeof(o->buf) - o->n;
        if (room == 0) { out_flush(o); continue; }
        int k = len < room ? len : room;
        memcpy(o->buf + o->n, data, k);
        o->n += k;
        data += k;
        len -= k;
    }
}

static void out_str(Out *o, const char *s) { out_put(o, s, (int)strlen(s)); }

static void out_fmt(Out *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void out_fmt(Out *o, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n >= (int)sizeof(tmp)) n = (int)sizeof(tmp) - 1;
    out_put(o, tmp, n);
}

static void u64_str(unsigned long long v, char *out)
{
    char tmp[24];
    int i = 0;
    do { tmp[i++] = (char)('0' + (int)(v % 10)); v /= 10; } while (v && i < 23);
    int j = 0;
    while (i > 0) out[j++] = tmp[--i];
    out[j] = '\0';
}

static void out_u64(Out *o, unsigned long long v)
{
    char b[24];
    u64_str(v, b);
    out_str(o, b);
}

/* Quantos bytes forma a sequencia UTF-8 que comeca em p (0 = invalida) */
static int utf8_len(const unsigned char *p)
{
    int n;
    if (p[0] < 0x80) return 1;
    else if ((p[0] & 0xE0) == 0xC0) n = 2;
    else if ((p[0] & 0xF0) == 0xE0) n = 3;
    else if ((p[0] & 0xF8) == 0xF0) n = 4;
    else return 0;
    for (int i = 1; i < n; i++)
        if ((p[i] & 0xC0) != 0x80) return 0;
    return n;
}

/* Texto JSON entre aspas. Bytes que nao sao UTF-8 valido viram \u00XX (leitura Latin-1 do nome do arquivo). */
static void out_json_str(Out *o, const char *s)
{
    out_put(o, "\"", 1);
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    while (*p) {
        unsigned char c = *p;
        if (c == '"' || c == '\\') {
            char e[2] = {'\\', (char)c};
            out_put(o, e, 2);
            p++;
        } else if (c < 0x20) {
            out_fmt(o, "\\u%04x", c);
            p++;
        } else if (c < 0x80) {
            out_put(o, (const char *)p, 1);
            p++;
        } else {
            int n = utf8_len(p);
            if (n > 0) {
                out_put(o, (const char *)p, n);
                p += n;
            } else {
                out_fmt(o, "\\u%04x", c);
                p++;
            }
        }
    }
    out_put(o, "\"", 1);
}

static const char *status_text(int code)
{
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 409: return "Conflict";
    case 413: return "Payload Too Large";
    case 423: return "Locked";
    case 429: return "Too Many Requests";
    default:  return "Internal Server Error";
    }
}

/* Cabecalho de resposta JSON sem tamanho: a conexao fecha no fim (Connection: close) */
static void out_json_head(Out *o, int code)
{
    out_fmt(o, "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nConnection: close\r\n\r\n",
            code, status_text(code));
}

static void reply_error(Out *o, int code, const char *msg)
{
    out_json_head(o, code);
    out_str(o, "{\"ok\":false,\"erro\":");
    out_json_str(o, msg);
    out_str(o, "}");
    snprintf(s_st.last_error, sizeof(s_st.last_error), "%s", msg);
}

static void reply_ok(Out *o)
{
    out_json_head(o, 200);
    out_str(o, "{\"ok\":true}");
}

/* ─── Pedido ───────────────────────────────────────────────────────────────── */
typedef struct {
    int s;
    char method[8];
    char path[128];
    char query[1024];
    char token[48];
    long long content_length;   /* -1 = sem corpo */
    const char *extra;          /* bytes do corpo que vieram junto com o cabecalho */
    int extra_len;
} Req;

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Valor de um parametro da query, ja decodificado (%XX e +). 1 se achou. */
static int qparam(const Req *r, const char *name, char *out, int out_sz)
{
    int nl = (int)strlen(name);
    const char *p = r->query;
    out[0] = '\0';
    while (*p) {
        const char *amp = strchr(p, '&');
        int seg = amp ? (int)(amp - p) : (int)strlen(p);
        if (seg > nl && p[nl] == '=' && strncmp(p, name, nl) == 0) {
            const char *v = p + nl + 1;
            int vl = seg - nl - 1, j = 0;
            for (int i = 0; i < vl && j < out_sz - 1; i++) {
                if (v[i] == '%' && i + 2 < vl && hexval(v[i + 1]) >= 0 && hexval(v[i + 2]) >= 0) {
                    out[j++] = (char)(hexval(v[i + 1]) * 16 + hexval(v[i + 2]));
                    i += 2;
                } else if (v[i] == '+') {
                    out[j++] = ' ';
                } else {
                    out[j++] = v[i];
                }
            }
            out[j] = '\0';
            return 1;
        }
        if (!amp) break;
        p = amp + 1;
    }
    return 0;
}

static long long qparam_ll(const Req *r, const char *name, long long def)
{
    char b[32];
    if (!qparam(r, name, b, sizeof(b)) || !b[0]) return def;
    long long v = 0;
    for (const char *p = b; *p; p++) {
        if (*p < '0' || *p > '9') return def;
        v = v * 10 + (*p - '0');
    }
    return v;
}

/* Le o cabecalho. 0 = ok, -1 = conexao caiu ou pedido estranho. */
static int read_request(int s, Req *r)
{
    int n = 0;
    char *end = NULL;
    memset(r, 0, sizeof(*r));
    r->s = s;
    r->content_length = -1;
    while (n < REQ_HDR_MAX) {
        int k = recv(s, s_hdr + n, REQ_HDR_MAX - n, 0);
        if (k <= 0) return -1;
        n += k;
        s_hdr[n] = '\0';
        end = strstr(s_hdr, "\r\n\r\n");
        if (end) break;
    }
    if (!end) return -1;
    *end = '\0';
    r->extra = end + 4;
    r->extra_len = n - (int)(end + 4 - s_hdr);

    /* Linha do pedido: METODO /caminho?query HTTP/1.1 */
    char *line_end = strstr(s_hdr, "\r\n");
    if (line_end) *line_end = '\0';
    char *sp1 = strchr(s_hdr, ' ');
    if (!sp1) return -1;
    *sp1 = '\0';
    snprintf(r->method, sizeof(r->method), "%s", s_hdr);
    char *target = sp1 + 1;
    char *sp2 = strchr(target, ' ');
    if (sp2) *sp2 = '\0';
    char *q = strchr(target, '?');
    if (q) {
        *q = '\0';
        snprintf(r->query, sizeof(r->query), "%s", q + 1);
    }
    snprintf(r->path, sizeof(r->path), "%s", target);

    /* Cabecalhos que importam */
    char *h = line_end ? line_end + 2 : NULL;
    while (h && *h) {
        char *nl = strstr(h, "\r\n");
        if (nl) *nl = '\0';
        char *colon = strchr(h, ':');
        if (colon) {
            *colon = '\0';
            char *v = colon + 1;
            while (*v == ' ') v++;
            if (strcasecmp(h, "Content-Length") == 0) r->content_length = atoll(v);
            else if (strcasecmp(h, "X-Hub-Token") == 0) snprintf(r->token, sizeof(r->token), "%s", v);
        }
        h = nl ? nl + 2 : NULL;
    }
    return 0;
}

/* Le ate max bytes do corpo (o que veio junto com o cabecalho primeiro). Retorna bytes lidos, -1 se caiu. */
static int body_read(Req *r, void *dst, int max)
{
    if (r->extra_len > 0) {
        int k = r->extra_len < max ? r->extra_len : max;
        memcpy(dst, r->extra, k);
        r->extra += k;
        r->extra_len -= k;
        return k;
    }
    int k = recv(r->s, dst, max, 0);
    return k > 0 ? k : -1;
}

/* Corpo pequeno inteiro (JSON). Retorna tamanho ou -1. */
static int body_small(Req *r, char *dst, int max)
{
    if (r->content_length < 0 || r->content_length >= max) return -1;
    int want = (int)r->content_length, got = 0;
    while (got < want) {
        int k = body_read(r, dst + got, want - got);
        if (k <= 0) return -1;
        got += k;
    }
    dst[got] = '\0';
    return got;
}

/* JSON simples: "chave": "texto" ou "chave": numero. 1 se achou. */
static const char *json_find(const char *js, const char *key)
{
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(js, pat);
    if (!p) return NULL;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != ':') return NULL;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static int json_str(const char *js, const char *key, char *out, int out_sz)
{
    const char *p = json_find(js, key);
    out[0] = '\0';
    if (!p || *p != '"') return 0;
    p++;
    int j = 0;
    while (*p && *p != '"' && j < out_sz - 1) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') out[j++] = '\n';
            else if (*p == 't') out[j++] = '\t';
            else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                int cp = hexval(p[1]) * 4096 + hexval(p[2]) * 256 + hexval(p[3]) * 16 + hexval(p[4]);
                if (cp < 0x80) out[j++] = (char)cp;
                else if (cp < 0x800 && j < out_sz - 2) {
                    out[j++] = (char)(0xC0 | (cp >> 6));
                    out[j++] = (char)(0x80 | (cp & 0x3F));
                } else if (j < out_sz - 3) {
                    out[j++] = (char)(0xE0 | (cp >> 12));
                    out[j++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    out[j++] = (char)(0x80 | (cp & 0x3F));
                }
                p += 4;
            } else out[j++] = *p;
            p++;
        } else {
            out[j++] = *p++;
        }
    }
    out[j] = '\0';
    return 1;
}

static int json_int(const char *js, const char *key, int *out)
{
    const char *p = json_find(js, key);
    if (!p) return 0;
    if (*p == 't') { *out = 1; return 1; }  /* true */
    if (*p == 'f') { *out = 0; return 1; }  /* false */
    if (*p != '-' && (*p < '0' || *p > '9')) return 0;
    *out = atoi(p);
    return 1;
}

/* ─── Caminhos ─────────────────────────────────────────────────────────────── */
static int is_mc(const char *p) { return strncmp(p, "mc0:", 4) == 0 || strncmp(p, "mc1:", 4) == 0; }

/* Leitura: unidades montadas que o HUB usa. Escrita: so pendrive, MMCE e memory card. */
static int path_ok(const char *p, int for_write)
{
    static const char *const k_read[]  = { "mass:", "mass0:", "mass1:", "mass2:", "mmce0:", "mmce1:",
                                           "mc0:", "mc1:", "pfs0:", "smb:", NULL };
    static const char *const k_write[] = { "mass:", "mass0:", "mass1:", "mass2:", "mmce0:", "mmce1:",
                                           "mc0:", "mc1:", NULL };
    if (!p || !p[0] || strlen(p) > 400) return 0;
    if (strstr(p, "..") || strchr(p, '\\')) return 0;
    const char *const *list = for_write ? k_write : k_read;
    for (int i = 0; list[i]; i++)
        if (strncmp(p, list[i], strlen(list[i])) == 0) return 1;
    return 0;
}

static const char *base_name(const char *p)
{
    const char *s = strrchr(p, '/');
    if (!s) s = strrchr(p, ':');
    return s ? s + 1 : p;
}

/* Arquivos da Sony que o HUB nunca grava nem envia (regra do projeto) */
static int is_sony_file(const char *p)
{
    const char *b = base_name(p);
    return strcasecmp(b, "POPS.ELF") == 0 || strcasecmp(b, "POPS_IOX.PAK") == 0 ||
           strcasecmp(b, "IOPRP252.IMG") == 0 || strncasecmp(b, "SCPH", 4) == 0;
}

static int safe_id(const char *id)
{
    if (!id || !id[0] || strlen(id) > 90) return 0;
    for (const char *p = id; *p; p++)
        if (strchr("\\/:*?\"<>|", *p)) return 0;
    return strstr(id, "..") == NULL;
}

/* Raiz da unidade ("mass0:" de "mass0:/DVD/x.iso") */
static void root_of(const char *p, char *out, int sz)
{
    const char *c = strchr(p, ':');
    int n = c ? (int)(c - p + 1) : 0;
    if (n >= sz) n = sz - 1;
    memcpy(out, p, n);
    out[n] = '\0';
}

/* Jogo da lista com esse caminho (a lista nao muda enquanto list_lock esta preso) */
static const GameItem *game_by_path(const char *path)
{
    int n = games_get_count(PLATFORM_ALL);
    for (int i = 0; i < n; i++) {
        const GameItem *g = games_get_at(PLATFORM_ALL, i);
        if (g && strcmp(g->path, path) == 0) return g;
    }
    return NULL;
}

static int write_whole(const char *path, const void *data, int len);

/* ─── Pareamento salvo ─────────────────────────────────────────────────────── */
/* <casa>/HUBLINK/pareamento.txt: codigo, token e nome do aparelho, uma linha cada. Durante o jogo o HUB sai da
 * memoria; sem este arquivo cada volta ao HUB criava codigo e token novos e o celular tinha de parear de novo.
 * Codigo novo so pelo botao da tela HUB Link (hublink_server_new_code). */
static void pair_path(char *dir, int dn, char *path, int pn)
{
    snprintf(dir, dn, "%s/HUBLINK", covers_home_root());
    snprintf(path, pn, "%s/pareamento.txt", dir);
}

static void pair_save(void)
{
    char dir[200], path[240], buf[160];
    pair_path(dir, sizeof(dir), path, sizeof(path));
    int n = snprintf(buf, sizeof(buf), "%s\n%s\n%s\n", s_st.code, s_token, s_st.device);
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    fileXioMkdir(dir, 0777);
    int ok = write_whole(path, buf, n);
    if (bus) sio2_unlock();
    if (!ok) log_warn("HUB Link: nao gravei %s (o celular vai parear de novo depois do jogo)", path);
}

/* 1 = codigo (e token, se ja pareado) lidos do arquivo */
static int pair_load(void)
{
    char dir[200], path[240], code[16] = "", tok[48] = "", dev[48] = "";
    pair_path(dir, sizeof(dir), path, sizeof(path));
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    FILE *f = fopen(path, "r");
    if (f) {
        if (!fgets(code, sizeof(code), f)) code[0] = '\0';
        if (!fgets(tok, sizeof(tok), f)) tok[0] = '\0';
        if (!fgets(dev, sizeof(dev), f)) dev[0] = '\0';
        fclose(f);
    }
    if (bus) sio2_unlock();
    code[strcspn(code, "\r\n")] = tok[strcspn(tok, "\r\n")] = dev[strcspn(dev, "\r\n")] = '\0';
    if (strlen(code) != 6 || strspn(code, "0123456789") != 6) return 0;
    if (strlen(tok) != 24 || strspn(tok, "0123456789abcdef") != 24) tok[0] = '\0';
    memcpy(s_st.code, code, 7); /* 6 digitos conferidos acima + o zero do fim */
    memcpy(s_token, tok, 25); /* 24 letras conferidas acima (ou vazio) + o zero do fim */
    snprintf(s_st.device, sizeof(s_st.device), "%s", dev);
    return 1;
}

static void pair_new_code(void)
{
    snprintf(s_st.code, sizeof(s_st.code), "%06u", rnd() % 1000000u);
    s_token[0] = '\0';
    s_st.device[0] = '\0';
    pair_save();
}

/* ─── Rotas ────────────────────────────────────────────────────────────────── */
static void route_pair(Req *r, Out *o)
{
    char body[512], code[16], dev[48];
    if (clock() < s_lock_until) {
        reply_error(o, 429, "Muitas tentativas. Espere 1 minuto e tente de novo.");
        return;
    }
    if (body_small(r, body, sizeof(body)) < 0 || !json_str(body, "codigo", code, sizeof(code))) {
        reply_error(o, 400, "Pedido sem o codigo");
        return;
    }
    if (strcmp(code, s_st.code) != 0) {
        if (++s_fail_count >= PAIR_MAX_FAILS) {
            s_fail_count = 0;
            s_lock_until = clock() + PAIR_LOCK_S * CLOCKS_PER_SEC;
            log_warn("HUB Link: %d codigos errados, pareamento travado por %d s", PAIR_MAX_FAILS, PAIR_LOCK_S);
        }
        reply_error(o, 403, "Codigo errado. Confira o codigo na TV.");
        return;
    }
    s_fail_count = 0;
    if (!json_str(body, "aparelho", dev, sizeof(dev)) || !dev[0]) snprintf(dev, sizeof(dev), "celular");
    snprintf(s_token, sizeof(s_token), "%08x%08x%08x", rnd(), rnd(), rnd());
    snprintf(s_st.device, sizeof(s_st.device), "%s", dev);
    pair_save();
    log_info("HUB Link: pareado com '%s'", dev);
    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"token\":");
    out_json_str(o, s_token);
    out_str(o, ",\"nome\":\"PS2 HUB\",\"versao\":");
    out_json_str(o, APP_VERSION);
    out_str(o, "}");
}

static void route_info(Req *r, Out *o)
{
    (void)r;
    char roots[8][16];
    int nroots = 0, counts[8] = {0};
    const char *home = covers_home_root();

    list_lock();
    int n = games_get_count(PLATFORM_ALL);
    for (int i = 0; i < n; i++) {
        const GameItem *g = games_get_at(PLATFORM_ALL, i);
        if (!g) continue;
        char rt[16];
        root_of(g->path, rt, sizeof(rt));
        int k;
        for (k = 0; k < nroots; k++) if (strcmp(roots[k], rt) == 0) break;
        if (k == nroots && nroots < 8) snprintf(roots[nroots++], sizeof(roots[0]), "%s", rt);
        if (k < 8) counts[k]++;
    }
    list_unlock();

    char home_rt[16];
    root_of(home, home_rt, sizeof(home_rt));
    int has_home = 0;
    for (int k = 0; k < nroots; k++) if (strcmp(roots[k], home_rt) == 0) has_home = 1;
    if (!has_home && nroots < 8) { snprintf(roots[nroots], sizeof(roots[0]), "%s", home_rt); counts[nroots++] = 0; }

    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"nome\":\"PS2 HUB\",\"versao\":");
    out_json_str(o, APP_VERSION);
    out_str(o, ",\"casa\":");
    out_json_str(o, home);
    out_str(o, ",\"ip\":");
    out_json_str(o, net_manager_get_ip());
    out_fmt(o, ",\"jogos\":%d,\"unidades\":[", n);
    for (int k = 0; k < nroots; k++) {
        out_str(o, k ? ",{\"raiz\":" : "{\"raiz\":");
        out_json_str(o, roots[k]);
        /* Espaco livre: o HUB ainda nao tem uma leitura confiavel para todas as unidades (null = nao sabe) */
        out_fmt(o, ",\"jogos\":%d,\"livre_mb\":null,\"gravavel\":%s}", counts[k],
                path_ok(roots[k], 1) ? "true" : "false");
    }
    out_str(o, "]}");
}

static const char *platform_name(GamePlatform p)
{
    return p == PLATFORM_PS1 ? "ps1" : (p == PLATFORM_APPS ? "app" : "ps2");
}

static const char *media_name(const GameItem *g)
{
    switch (g->device) {
    case DEV_MMCE:   return "MMCE";
    case DEV_MX4SIO: return "MX4SIO";
    case DEV_HDD:    return "HD";
    case DEV_SMB:    return "SMB";
    case DEV_HOST:   return "PC";
    case DEV_USB:    return "USB";
    default:         return "OUTRA";
    }
}

static void route_games(Req *r, Out *o)
{
    char unit[16];
    qparam(r, "unidade", unit, sizeof(unit));

    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"jogos\":[");
    list_lock();
    int n = games_get_count(PLATFORM_ALL), first = 1;
    for (int i = 0; i < n && !o->err; i++) {
        const GameItem *g = games_get_at(PLATFORM_ALL, i);
        if (!g) continue;
        if (unit[0] && strncmp(g->path, unit, strlen(unit)) != 0) continue;
        char id[96] = "", key[GAMES_COVER_KEY_LEN], rt[16];
        covers_game_file_id(g, id, sizeof(id));
        games_cover_key(g, key, sizeof(key));
        root_of(g->path, rt, sizeof(rt));
        int sq = (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS);
        int has = (g->platform != PLATFORM_APPS) ? covers_has_cover(key, sq) : 0;

        out_str(o, first ? "{" : ",{");
        first = 0;
        out_str(o, "\"titulo\":");     out_json_str(o, g->title);
        out_str(o, ",\"id\":");        out_json_str(o, g->game_id);
        out_str(o, ",\"capa_id\":");   out_json_str(o, id);
        out_str(o, ",\"arquivo\":");   out_json_str(o, g->filename);
        out_str(o, ",\"caminho\":");   out_json_str(o, g->path);
        out_str(o, ",\"unidade\":");   out_json_str(o, rt);
        char skey[FAV_KEY_LEN];
        favs_key(NULL, g, skey, sizeof(skey));
        out_str(o, ",\"chave\":");     out_json_str(o, skey);
        out_fmt(o, ",\"midia\":\"%s\"", media_name(g));
        out_fmt(o, ",\"plataforma\":\"%s\",\"formato\":\"%s\",\"tamanho_mb\":%u,\"tem_capa\":%s,"
                   "\"capa_quadrada\":%s}",
                platform_name(g->platform),
                g->format == FORMAT_VCD ? "vcd" : (g->format == FORMAT_ELF ? "elf" : "iso"),
                (unsigned)g->size_mb, has ? "true" : "false", sq ? "true" : "false");
    }
    list_unlock();
    out_str(o, "]}");
}

/* GET /api/conquistas: hash (rcheevos) de cada jogo de PS2 que pode ter conquistas (ISO no pendrive, MMCE ou
 * MX4SIO) e de cada PS1 em .VCD nos mesmos aparelhos (so para o celular consultar a lista). O que falta entra na fila do ra_client e e calculado em segundo plano; o app pergunta de novo enquanto
 * "calculando" > 0. O celular usa o hash para achar o jogo no RetroAchievements; o PS2 nao fala com a internet. */
static void route_achievements(Req *r, Out *o)
{
    (void)r;
    const LauncherConfig *cfg = ini_get();
    GameItem *g = malloc(sizeof(GameItem)); /* copia: a lista fica livre enquanto le o disco */
    if (!g) { reply_error(o, 500, "Sem memoria"); return; }
    out_json_head(o, 200);
    out_fmt(o, "{\"ok\":true,\"ligadas\":%s,\"jogos\":[", (cfg && cfg->ra_enabled) ? "true" : "false");
    int first = 1;
    for (int i = 0; !o->err && !s_stop; i++) {
        list_lock();
        const GameItem *x = (i < games_get_count(PLATFORM_ALL)) ? games_get_at(PLATFORM_ALL, i) : NULL;
        int end = (i >= games_get_count(PLATFORM_ALL));
        if (x) *g = *x;
        list_unlock();
        if (end) break;
        if (!x || (g->platform != PLATFORM_PS2 && g->platform != PLATFORM_PS1)) continue;
        char hash[33], serial[16];
        int st = ra_client_hash_for(g, hash, serial);
        if (st == RA_HASH_NONE) continue;
        out_str(o, first ? "{" : ",{");
        first = 0;
        out_str(o, "\"caminho\":"); out_json_str(o, g->path);
        out_str(o, ",\"id\":");     out_json_str(o, g->game_id);
        out_str(o, ",\"serial\":"); out_json_str(o, serial);
        out_str(o, g->platform == PLATFORM_PS1 ? ",\"plataforma\":\"ps1\"" : ",\"plataforma\":\"ps2\"");
        out_str(o, ",\"hash\":");
        if (st == RA_HASH_READY) out_json_str(o, hash); else out_str(o, "null");
        out_fmt(o, ",\"estado\":\"%s\"}",
                st == RA_HASH_READY ? "pronto" : (st == RA_HASH_PENDING ? "calculando" : "falhou"));
    }
    free(g);
    out_fmt(o, "],\"calculando\":%d}", ra_client_hash_pending());
}

/* Envia um arquivo inteiro com Content-Length. 0 = ok, -1 = nao abriu. */
static int send_file(Out *o, const char *path, const char *ctype)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    int fd = fileXioOpen(path, FIO_O_RDONLY, 0);
    s64 size = (fd >= 0) ? fileXioLseek64(fd, 0, SEEK_END) : -1;
    if (fd >= 0) fileXioLseek64(fd, 0, SEEK_SET);
    if (bus) sio2_unlock();
    if (fd < 0 || size < 0) {
        if (fd >= 0) fileXioClose(fd);
        return -1;
    }
    out_fmt(o, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nConnection: close\r\nContent-Length: ", ctype);
    out_u64(o, (unsigned long long)size);
    out_str(o, "\r\n\r\n");
    out_flush(o);
    s64 left = size;
    while (left > 0 && !o->err && !s_stop) {
        int want = left > IO_CHUNK ? IO_CHUNK : (int)left;
        if (bus) sio2_lock();
        int k = fileXioRead(fd, s_io, want);
        if (bus) sio2_unlock();
        if (k <= 0) break;
        if (send_all(o->s, s_io, k) < 0) { o->err = 1; break; }
        left -= k;
    }
    fileXioClose(fd);
    return 0;
}

/* GET /api/capa?id=SLUS-20946[&tamanho=p] -> .c16 cru (o app converte para imagem) */
/* Capa de ROM de emulador: <pasta do console>/COVER/<nome da ROM sem extensao>[_s].c16, o mesmo nome que
 * covers_mgr.c usa ao gravar (emu_cover_name e emu_save_image_as_c16). As capas de emulador nao ficam na COVER da
 * casa do HUB, por isso o "id" sozinho nao acha (era o "..." em todos os cards de emulador no app). 1 = caminho pronto. */
static int emu_cover_path(const char *console, const char *rom, int small, char *out, int n)
{
    const EmuConsole *c = emu_find_console(console);
    /* so o nome do arquivo (sem pasta nem ".."); ate 159 letras, o tamanho de "arquivo" na rota */
    if (!c || !c->cover_dir[0] || !rom[0] || strpbrk(rom, "\\/:") || strstr(rom, "..")) return 0;
    char name[160];
    const char *in = rom;
    while (*in == ' ' || *in == '\t') in++;
    snprintf(name, sizeof(name), "%s", in);
    char *dot = strrchr(name, '.');
    if (dot && dot != name) *dot = '\0';
    size_t l = strlen(name);
    while (l > 0 && (name[l - 1] == ' ' || name[l - 1] == '\t')) name[--l] = '\0';
    if (!name[0]) return 0;
    snprintf(out, n, "%s/%s%s.c16", c->cover_dir, name, small ? "_s" : "");
    return 1;
}

/* GET /api/capa?id=X[&tamanho=p]: capa de PS2/PS1/app na COVER da casa.
 * GET /api/capa?console=SNES&arquivo=<rom>[&tamanho=p]: capa de ROM de emulador (GET /api/biblioteca). */
static void route_cover_get(Req *r, Out *o)
{
    char id[96], sz[4], path[512], con[32], rom[160];
    qparam(r, "id", id, sizeof(id));
    qparam(r, "tamanho", sz, sizeof(sz));
    qparam(r, "console", con, sizeof(con));
    qparam(r, "arquivo", rom, sizeof(rom));
    if (con[0]) {
        if (!emu_cover_path(con, rom, sz[0] == 'p', path, sizeof(path))) {
            reply_error(o, 400, "Emulador ou nome de ROM invalido");
            return;
        }
        if (send_file(o, path, "application/octet-stream") < 0)
            reply_error(o, 404, "Esta ROM ainda nao tem capa");
        return;
    }
    if (!safe_id(id)) { reply_error(o, 400, "Nome de capa invalido"); return; }
    covers_file_path(id, sz[0] == 'p', path, sizeof(path));
    if (send_file(o, path, "application/octet-stream") < 0)
        reply_error(o, 404, "Este jogo ainda nao tem capa");
}

static int c16_ok(const u8 *p, unsigned w, unsigned h)
{
    unsigned hdr[4];
    memcpy(hdr, p, 16);
    return memcmp(p, "C16\0", 4) == 0 && hdr[1] == w && hdr[2] == h;
}

static int write_whole(const char *path, const void *data, int len)
{
    int step = strncmp(path, "mmce", 4) == 0 ? MMCE_BLOCK : len, ok = 1;
    remove(path); /* o MMCE recusa zerar um arquivo que ja existe */
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    setvbuf(f, NULL, _IONBF, 0);
    for (int i = 0; ok && i < len; i += step) {
        int n = len - i < step ? len - i : step;
        ok = fwrite((const u8 *)data + i, n, 1, f) == 1;
    }
    if (fclose(f) != 0) ok = 0;
    if (!ok) remove(path);
    return ok;
}

/* PUT /api/capa?id=X  corpo = <id>.c16 (grande) seguido de <id>_s.c16 (pequena), ja no formato do HUB.
 * Retrato 256x368 + 184x264, ou quadrada (PS1/apps) 256x256 + 184x184. */
static void route_cover_put(Req *r, Out *o)
{
    char id[96], big_path[384], small_path[384], dir[300];
    qparam(r, "id", id, sizeof(id));
    if (!safe_id(id)) { reply_error(o, 400, "Nome de capa invalido"); return; }

    const long long tall = 16 + 256 * 368 * 2 + 16 + 184 * 264 * 2;
    const long long sq   = 16 + 256 * 256 * 2 + 16 + 184 * 184 * 2;
    if (r->content_length != tall && r->content_length != sq) {
        reply_error(o, 400, "Capa em formato errado (o app manda .c16 grande + pequena)");
        return;
    }
    int is_sq = (r->content_length == sq);
    int len = (int)r->content_length;
    u8 *buf = (u8 *)memalign(64, len);
    if (!buf) { reply_error(o, 500, "Sem memoria para a capa"); return; }
    int got = 0;
    while (got < len) {
        int k = body_read(r, buf + got, len - got);
        if (k <= 0) break;
        got += k;
    }
    int big_len = 16 + 256 * (is_sq ? 256 : 368) * 2;
    if (got != len || !c16_ok(buf, 256, is_sq ? 256 : 368) || !c16_ok(buf + big_len, 184, is_sq ? 184 : 264)) {
        free(buf);
        reply_error(o, 400, "Capa incompleta ou corrompida");
        return;
    }

    snprintf(dir, sizeof(dir), "%s/COVER", covers_home_root());
    covers_file_path(id, 0, big_path, sizeof(big_path));
    covers_file_path(id, 1, small_path, sizeof(small_path));
    int bus = sio2_path_uses_bus(big_path);
    if (bus) sio2_lock();
    fileXioMkdir(dir, 0777);
    /* Mesma ordem do HUB: some o _s (marca de capa pronta), grava a grande e por ultimo a pequena */
    remove(small_path);
    int ok = write_whole(big_path, buf, big_len) && write_whole(small_path, buf + big_len, len - big_len);
    if (bus) sio2_unlock();
    free(buf);

    if (!ok) { reply_error(o, 500, "Nao consegui gravar a capa no PS2"); return; }
    covers_reload_id(id);
    log_info("HUB Link: capa gravada %s", big_path);
    set_status("Capa recebida: %.60s", id);
    reply_ok(o);
}

static void route_cover_delete(Req *r, Out *o)
{
    char id[96], p1[384], p2[384];
    qparam(r, "id", id, sizeof(id));
    if (!safe_id(id)) { reply_error(o, 400, "Nome de capa invalido"); return; }
    covers_file_path(id, 1, p2, sizeof(p2));
    covers_file_path(id, 0, p1, sizeof(p1));
    int bus = sio2_path_uses_bus(p1);
    if (bus) sio2_lock();
    remove(p2);
    remove(p1);
    if (bus) sio2_unlock();
    covers_reload_id(id);
    log_info("HUB Link: capa apagada %s", p1);
    reply_ok(o);
}

static void out_config(Out *o, const GameConfig *c)
{
    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"id\":");
    out_json_str(o, c->game_id);
    out_fmt(o, ",\"motor\":%d,\"trapacas\":%d,\"video\":%d,\"video_compat\":%d,\"memory_card\":%d,"
               "\"leitura_rapida\":%d,\"leitura_sincrona\":%d,\"unhook\":%d,\"emul_dl\":%d,"
               "\"fix_overrun\":%d,\"boot_rapido\":%d,\"gsm\":",
            c->runner, c->cheats_enabled, c->video_mode, c->video_compat, c->mc_mode, c->gc_fast_read,
            c->gc_sync_read, c->gc_unhook, c->gc_emul_dl, c->gc_fix_overrun, c->fast_boot);
    out_json_str(o, c->gsm_mode);
    out_str(o, "}");
}

static void route_options(Req *r, Out *o, int write)
{
    char id[GAME_ID_LEN];
    qparam(r, "id", id, sizeof(id));
    if (!id[0] || strchr(id, '/') || strchr(id, '\\')) { reply_error(o, 400, "Jogo sem ID"); return; }
    GameConfig c;
    memset(&c, 0, sizeof(c));
    game_config_load(id, &c);
    for (int i = 0, n = games_get_count(PLATFORM_ALL); i < n; i++) {
        const GameItem *x = games_get_at(PLATFORM_ALL, i);
        if (x && x->platform == PLATFORM_PS2 && strcmp(x->game_id, id) == 0) {
            game_config_apply_ps2_default(&c); /* o celular mostra o mesmo motor que o HUB vai usar */
            break;
        }
    }
    snprintf(c.game_id, sizeof(c.game_id), "%s", id);
    if (write) {
        char body[1024];
        if (body_small(r, body, sizeof(body)) < 0) { reply_error(o, 400, "Opcoes em formato errado"); return; }
        int v;
        if (json_int(body, "motor", &v))            c.runner = v ? 1 : 0;
        if (json_int(body, "trapacas", &v))         c.cheats_enabled = v ? 1 : 0;
        if (json_int(body, "video", &v) && v >= 0 && v <= 3) c.video_mode = v;
        if (json_int(body, "video_compat", &v))     c.video_compat = v ? 1 : 0;
        if (json_int(body, "memory_card", &v) && v >= 0 && v <= 3) c.mc_mode = v;
        if (json_int(body, "leitura_rapida", &v))   c.gc_fast_read = v ? 1 : 0;
        if (json_int(body, "leitura_sincrona", &v)) c.gc_sync_read = v ? 1 : 0;
        if (json_int(body, "unhook", &v))           c.gc_unhook = v ? 1 : 0;
        if (json_int(body, "emul_dl", &v))          c.gc_emul_dl = v ? 1 : 0;
        if (json_int(body, "fix_overrun", &v))      c.gc_fix_overrun = v ? 1 : 0;
        if (json_int(body, "boot_rapido", &v))      c.fast_boot = v ? 1 : 0;
        json_str(body, "gsm", c.gsm_mode, sizeof(c.gsm_mode));
        if (!game_config_save(&c)) { reply_error(o, 500, "Nao consegui gravar o juegos.ini"); return; }
        log_info("HUB Link: opcoes de %s gravadas", id);
    }
    out_config(o, &c);
}

/* POST /api/jogo/renomear?caminho=...&novo_nome=Nome (a extensao do arquivo continua a mesma) */
static void route_game_rename(Req *r, Out *o)
{
    char path[GAME_PATH_LEN], name[GAME_TITLE_LEN], dst[GAME_PATH_LEN + 8];
    qparam(r, "caminho", path, sizeof(path));
    qparam(r, "novo_nome", name, sizeof(name));
    if (!path_ok(path, 1)) { reply_error(o, 403, "Esta unidade nao aceita mudancas pelo HUB Link"); return; }
    if (!safe_id(name)) { reply_error(o, 400, "Nome novo invalido (sem / \\ : * ? \" < > |)"); return; }
    list_lock();
    const GameItem *g = game_by_path(path);
    list_unlock();
    if (!g) { reply_error(o, 404, "Jogo nao encontrado na lista"); return; }

    const char *ext = strrchr(base_name(path), '.');
    snprintf(dst, sizeof(dst), "%.*s%s%s", (int)(base_name(path) - path), path, name, ext ? ext : "");
    if (strcmp(dst, path) == 0) { reply_ok(o); return; }
    if (filer_op_rename(path, dst) < 0) { reply_error(o, 500, "Nao consegui renomear"); return; }
    log_info("HUB Link: renomeado %s -> %s", path, dst);
    s_rescan_req = 1;
    reply_ok(o);
}

/* DELETE /api/jogo?caminho=...&confirmar=sim */
static void route_game_delete(Req *r, Out *o)
{
    char path[GAME_PATH_LEN], conf[8];
    qparam(r, "caminho", path, sizeof(path));
    qparam(r, "confirmar", conf, sizeof(conf));
    if (strcmp(conf, "sim") != 0) { reply_error(o, 400, "Falta confirmar=sim"); return; }
    if (!path_ok(path, 1)) { reply_error(o, 403, "Esta unidade nao aceita mudancas pelo HUB Link"); return; }
    list_lock();
    const GameItem *g = game_by_path(path);
    list_unlock();
    if (!g) { reply_error(o, 404, "Jogo nao encontrado na lista"); return; }
    if (filer_op_delete(path) < 0) { reply_error(o, 500, "Nao consegui apagar"); return; }
    log_info("HUB Link: jogo apagado %s", path);
    s_rescan_req = 1;
    reply_ok(o);
}

/* GET /api/arquivos?caminho=mass0:/DVD */
static void route_list(Req *r, Out *o, const char *forced)
{
    char path[400], full[520];
    if (forced) snprintf(path, sizeof(path), "%s", forced);
    else qparam(r, "caminho", path, sizeof(path));
    if (!path_ok(path, 0)) { reply_error(o, 403, "Caminho fora das unidades do HUB"); return; }
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    DIR *d = opendir(path);
    if (!d) {
        char alt[404];
        snprintf(alt, sizeof(alt), "%s/", path);
        d = opendir(alt);
    }
    if (bus) sio2_unlock();
    if (!d) { reply_error(o, 404, "Pasta nao encontrada"); return; }

    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"caminho\":");
    out_json_str(o, path);
    out_str(o, ",\"itens\":[");
    int first = 1;
    size_t pl = strlen(path);
    const char *sep = (pl && (path[pl - 1] == '/' || path[pl - 1] == ':')) ? "" : "/";
    for (;;) {
        if (bus) sio2_lock();
        struct dirent *e = readdir(d);
        struct stat st;
        int is_dir = 0;
        unsigned long long size = 0;
        if (e) {
            snprintf(full, sizeof(full), "%s%s%s", path, sep, e->d_name);
            if (stat(full, &st) == 0) {
                is_dir = S_ISDIR(st.st_mode);
                size = (unsigned long long)st.st_size;
            }
        }
        if (bus) sio2_unlock();
        if (!e || o->err) break;
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        out_str(o, first ? "{\"nome\":" : ",{\"nome\":");
        first = 0;
        out_json_str(o, e->d_name);
        out_fmt(o, ",\"pasta\":%s,\"tamanho\":", is_dir ? "true" : "false");
        out_u64(o, size);
        out_str(o, "}");
    }
    if (bus) sio2_lock();
    closedir(d);
    if (bus) sio2_unlock();
    out_str(o, "]}");
}

static void route_file_get(Req *r, Out *o)
{
    char path[400];
    qparam(r, "caminho", path, sizeof(path));
    if (!path_ok(path, 0)) { reply_error(o, 403, "Caminho fora das unidades do HUB"); return; }
    if (is_sony_file(path)) { reply_error(o, 403, "O HUB Link nao envia arquivos da Sony"); return; }
    if (send_file(o, path, "application/octet-stream") < 0) reply_error(o, 404, "Arquivo nao encontrado");
}

static s64 file_size(const char *path)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    int fd = fileXioOpen(path, FIO_O_RDONLY, 0);
    s64 sz = (fd >= 0) ? fileXioLseek64(fd, 0, SEEK_END) : -1;
    if (fd >= 0) fileXioClose(fd);
    if (bus) sio2_unlock();
    return sz;
}

/* ─── Envio para cartao (MMCE e memory card), que nao tem "renomear" ─────────
 * Ate CARD_COPY_MAX: recebe em <caminho>.parcial e, completo, copia para o nome final (o antigo so sai nessa hora).
 * Acima disso a copia passaria dos 90 s que o app espera: grava direto no nome final, e o .parcial e so uma marca
 * de "incompleto" com o texto DIRECT_MARK. */
#define CARD_COPY_MAX (8LL * 1024 * 1024)
static const char DIRECT_MARK[16] = "PS2HUB-DIRETO-1";

static int is_card(const char *p) { return strncmp(p, "mmce", 4) == 0 || is_mc(p); }

static int card_write(int fd, const u8 *p, int n)
{
    int w = 0;
    while (w < n) {
        int b = n - w > MMCE_BLOCK ? MMCE_BLOCK : n - w;
        if (fileXioWrite(fd, p + w, b) != b) break;
        w += b;
    }
    return w;
}

static int has_direct_mark(const char *part)
{
    static u8 b[64] __attribute__((aligned(64)));
    sio2_lock();
    int fd = fileXioOpen(part, FIO_O_RDONLY, 0);
    int n = fd >= 0 ? fileXioRead(fd, b, sizeof(DIRECT_MARK)) : 0;
    if (fd >= 0) fileXioClose(fd);
    sio2_unlock();
    return n == (int)sizeof(DIRECT_MARK) && memcmp(b, DIRECT_MARK, sizeof(DIRECT_MARK)) == 0;
}

static int put_direct_mark(const char *part)
{
    static u8 b[64] __attribute__((aligned(64)));
    memcpy(b, DIRECT_MARK, sizeof(DIRECT_MARK));
    int fd = fileXioOpen(part, FIO_O_WRONLY | FIO_O_CREAT, 0666);
    int ok = fd >= 0 && fileXioWrite(fd, b, sizeof(DIRECT_MARK)) == (int)sizeof(DIRECT_MARK);
    if (fd >= 0 && fileXioClose(fd) < 0) ok = 0;
    return ok;
}

/* src por cima de dst, soltando a trava a cada bloco para o controle e as telas andarem. 1 = copiou tudo */
static int card_copy(const char *src, const char *dst, s64 size)
{
    sio2_lock();
    fileXioRemove(dst);
    int a = fileXioOpen(src, FIO_O_RDONLY, 0);
    int b = a >= 0 ? fileXioOpen(dst, FIO_O_WRONLY | FIO_O_CREAT, 0666) : -1;
    sio2_unlock();
    s64 pos = 0;
    while (b >= 0 && pos < size) {
        int n = size - pos > IO_CHUNK ? IO_CHUNK : (int)(size - pos), k = 0;
        sio2_lock();
        while (k < n) {
            int g = fileXioRead(a, s_io + k, n - k > MMCE_BLOCK ? MMCE_BLOCK : n - k);
            if (g <= 0) break;
            k += g;
        }
        int ok = k == n && card_write(b, s_io, n) == n;
        sio2_unlock();
        if (!ok) break;
        pos += n;
    }
    int ok = b >= 0 && pos == size;
    sio2_lock();
    if (a >= 0) fileXioClose(a);
    if (b >= 0 && fileXioClose(b) < 0) ok = 0;
    sio2_unlock();
    return ok && file_size(dst) == size;
}

/* GET /api/envio?caminho=... -> quanto do envio ja esta no PS2 (.parcial), para retomar */
static void route_upload_state(Req *r, Out *o)
{
    char path[400], part[420];
    qparam(r, "caminho", path, sizeof(path));
    if (!path_ok(path, 1)) { reply_error(o, 403, "Esta unidade nao aceita envios"); return; }
    snprintf(part, sizeof(part), "%s.parcial", path);
    s64 p = file_size(part), f = file_size(path);
    if (is_card(path) && p >= 0) {
        if (has_direct_mark(part)) {
            p = f;
            f = -1; /* o que esta no nome final ainda e o envio incompleto */
        } else if (p > CARD_COPY_MAX) {
            p = 0; /* sobra da 1.0.95 para tras, que nao conseguia terminar: recomeca */
        }
    }
    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"parcial\":");
    out_u64(o, p > 0 ? (unsigned long long)p : 0);
    out_fmt(o, ",\"existe\":%s}", f >= 0 ? "true" : "false");
}

/* PUT /api/arquivo?caminho=...&inicio=N&total=T  corpo = bytes de N ate N+Content-Length.
 * Grava em <caminho>.parcial e so no fim troca para o nome final. Se o .parcial nao tiver exatamente N bytes,
 * responde 409 com o tamanho que ele tem, e o app continua dali. */
static void route_upload(Req *r, Out *o)
{
    char path[400], part[420], dir[400];
    qparam(r, "caminho", path, sizeof(path));
    long long start = qparam_ll(r, "inicio", -1), total = qparam_ll(r, "total", -1);
    long long len = r->content_length;

    if (!path_ok(path, 1)) { reply_error(o, 403, "Esta unidade nao aceita envios"); return; }
    if (is_sony_file(path)) { reply_error(o, 403, "O HUB Link nao grava arquivos da Sony (BIOS e POPS)"); return; }
    if (start < 0 || total <= 0 || len < 0 || start + len > total) { reply_error(o, 400, "Envio sem inicio/total"); return; }
    if (total > 0xFFFFFFFFLL) {
        reply_error(o, 413, "Arquivo maior que 4 GB nao cabe em FAT32. Use ZSO ou o HD interno.");
        return;
    }
    if (is_mc(path) && total > MC_MAX_WRITE) { reply_error(o, 413, "O memory card so aceita arquivos ate 1 MB"); return; }

    snprintf(part, sizeof(part), "%s.parcial", path);
    int bus = sio2_path_uses_bus(path);
    int card = is_card(path);
    int direct = card && total > CARD_COPY_MAX;
    const char *out = direct ? path : part;

    if (direct && start > 0 && !has_direct_mark(part)) {
        out_json_head(o, 409); /* nao ha envio direto comecado: o app volta ao inicio */
        out_str(o, "{\"ok\":false,\"erro\":\"Envio fora de ordem\",\"parcial\":0}");
        return;
    }

    if (bus) sio2_lock();
    int fd;
    if (start == 0) {
        /* Pasta de destino (um nivel, ex. DVD/) e arquivo zerado */
        snprintf(dir, sizeof(dir), "%.*s", (int)(base_name(path) - path - 1), path);
        if (dir[0] && dir[strlen(dir) - 1] != ':') fileXioMkdir(dir, 0777);
        fileXioRemove(part);
        if (direct) {
            fd = put_direct_mark(part) ? 0 : -1; /* a marca vem antes: sem ela, um pedaco passaria por arquivo pronto */
            if (fd >= 0) fileXioRemove(path);
        } else {
            fd = 0;
        }
        if (fd >= 0) fd = fileXioOpen(out, FIO_O_WRONLY | FIO_O_CREAT | (card ? 0 : FIO_O_TRUNC), 0666);
    } else {
        fd = fileXioOpen(out, FIO_O_WRONLY, 0666);
    }
    s64 cur = (fd >= 0) ? fileXioLseek64(fd, 0, SEEK_END) : -1;
    if (bus) sio2_unlock();

    if (fd < 0) { reply_error(o, 500, "Nao consegui abrir o arquivo no PS2"); return; }
    if (cur != start) {
        if (bus) sio2_lock();
        fileXioClose(fd);
        if (bus) sio2_unlock();
        out_json_head(o, 409);
        out_str(o, "{\"ok\":false,\"erro\":\"Envio fora de ordem\",\"parcial\":");
        out_u64(o, cur > 0 ? (unsigned long long)cur : 0);
        out_str(o, "}");
        return;
    }

    snprintf(s_st.xfer_name, sizeof(s_st.xfer_name), "%s", base_name(path));
    s_st.xfer_total = (unsigned long long)total;
    s_st.xfer_done = (unsigned long long)start;
    set_status("Recebendo %.60s", s_st.xfer_name);

    long long left = len;
    int err = 0;
    clock_t t0 = clock();
    while (left > 0 && !s_stop) {
        int want = left > IO_CHUNK ? IO_CHUNK : (int)left;
        int got = 0;
        while (got < want) {
            int k = body_read(r, s_io + got, want - got);
            if (k <= 0) break;
            got += k;
        }
        if (got <= 0) { err = 1; break; }
        if (bus) sio2_lock();
        int w = card ? card_write(fd, s_io, got) : fileXioWrite(fd, s_io, got);
        if (bus) sio2_unlock();
        if (w != got) { err = 2; break; }
        left -= got;
        s_st.xfer_done += (unsigned long long)got;
        if (got < want) { err = 1; break; }
    }
    unsigned ms = (unsigned)((clock() - t0) * 1000 / CLOCKS_PER_SEC);
    if (ms > 0) s_st.xfer_kbps = (unsigned)(((unsigned long long)(len - left) * 1000ULL / 1024ULL) / ms);

    if (bus) sio2_lock();
    fileXioClose(fd);
    if (bus) sio2_unlock();

    if (err || left > 0) {
        log_warn("HUB Link: envio de %s parou em %u KB (%s)", path,
                 (unsigned)(s_st.xfer_done / 1024), err == 2 ? "erro ao gravar" : "conexao caiu");
        reply_error(o, 500, err == 2 ? "Erro ao gravar (disco cheio?)" : "A conexao caiu no meio do bloco");
        return;
    }

    int done = (start + len == total);
    if (done) {
        int rn = 0;
        if (card) {
            if (!direct) {
                set_status("Terminando %.60s", s_st.xfer_name);
                if (!card_copy(part, path, total) && !card_copy(part, path, total)) rn = -1;
            }
            /* Mesmo com erro o .parcial sai: completo, ele faria o app achar que o envio terminou */
            sio2_lock();
            if (rn < 0) fileXioRemove(path);
            fileXioRemove(part);
            sio2_unlock();
        } else {
            fileXioRemove(path);
            rn = fileXioRename(part, path);
        }
        if (rn < 0) { reply_error(o, 500, card ? "Recebi tudo, mas nao consegui gravar no cartao (cheio?)"
                                                        : "Recebi tudo, mas nao consegui dar o nome final"); return; }
        log_info("HUB Link: arquivo recebido %s (%u KB, ultimo bloco %u KB/s)", path,
                 (unsigned)(total / 1024), s_st.xfer_kbps);
        set_status("Recebido: %.60s", s_st.xfer_name);
        s_st.xfer_total = 0;
        s_rescan_req = 1;
    }
    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"parcial\":");
    out_u64(o, (unsigned long long)(start + len));
    out_fmt(o, ",\"concluido\":%s,\"kbps\":%u}", done ? "true" : "false", s_st.xfer_kbps);
}

static void route_vmc(Req *r, Out *o)
{
    char vpath[300];
    snprintf(vpath, sizeof(vpath), "%s/VMC", covers_home_root());
    route_list(r, o, vpath);
}

/* ─── Controle remoto ──────────────────────────────────────────────────────── */
static const struct { const char *name; u32 mask; } s_buttons[] = {
    { "cima", PAD_UP },       { "baixo", PAD_DOWN },     { "esquerda", PAD_LEFT }, { "direita", PAD_RIGHT },
    { "x", PAD_CROSS },       { "circulo", PAD_CIRCLE }, { "triangulo", PAD_TRIANGLE },
    { "quadrado", PAD_SQUARE }, { "start", PAD_START },  { "select", PAD_SELECT },
    { "l1", PAD_L1 }, { "l2", PAD_L2 }, { "r1", PAD_R1 }, { "r2", PAD_R2 },
};

static volatile int s_play_req = 0;
static char s_play_path[GAME_PATH_LEN];
static char s_play_console[32]; /* emulador (SNES, MEGADRIVE...) ou vazio para Meus Jogos */
/* Jogo selecionado em Meus Jogos, copiado a cada quadro pela thread principal (protegido por s_list_sema) */
static char s_sel_title[128], s_sel_id[32], s_sel_path[GAME_PATH_LEN];

/* POST /api/botao {"botao":"baixo"} (ou ?botao=baixo): um toque, como no controle 1 */
static void route_button(Req *r, Out *o)
{
    char body[256] = "", b[16] = "";
    if (!qparam(r, "botao", b, sizeof(b))) {
        if (body_small(r, body, sizeof(body)) < 0 || !json_str(body, "botao", b, sizeof(b))) {
            reply_error(o, 400, "Pedido sem o botao");
            return;
        }
    }
    for (unsigned i = 0; i < sizeof(s_buttons) / sizeof(s_buttons[0]); i++) {
        if (strcasecmp(b, s_buttons[i].name) == 0) {
            if (!pad_inject(s_buttons[i].mask)) {
                reply_error(o, 429, "Muitos botoes de uma vez. Espere um pouco.");
                return;
            }
            reply_ok(o);
            return;
        }
    }
    reply_error(o, 400, "Botao desconhecido");
}

static const char *screen_name(ScreenId s)
{
    switch (s) {
    case SCREEN_HOME: return "inicio";
    case SCREEN_GAMES: return "jogos";
    case SCREEN_EMULATORS: return "emuladores";
    case SCREEN_APPS: return "apps";
    case SCREEN_STORE: return "loja";
    case SCREEN_DOWNLOADS: return "downloads";
    case SCREEN_SETTINGS: return "configuracoes";
    case SCREEN_FILEMANAGER: return "arquivos";
    case SCREEN_UTILITIES: return "utilitarios";
    case SCREEN_TEXT_EDITOR: return "editor";
    case SCREEN_WIZARD: return "assistente";
    case SCREEN_MEDIA: return "midia";
    case SCREEN_HUBLINK: return "hublink";
    case SCREEN_UPDATE: return "atualizacao";
    case SCREEN_FTP: return "ftp";
    }
    return "outra";
}

/* GET /api/estado: tela aberta e, em Meus Jogos, o jogo selecionado */
static void route_state(Req *r, Out *o)
{
    (void)r;
    /* Copia feita pela thread principal em hublink_server_main_tick: a lista da tela nao e lida daqui */
    ScreenId sc = app_state()->screen;
    char title[128], id[32], path[GAME_PATH_LEN];
    list_lock();
    snprintf(title, sizeof(title), "%s", s_sel_title);
    snprintf(id, sizeof(id), "%s", s_sel_id);
    snprintf(path, sizeof(path), "%s", s_sel_path);
    list_unlock();
    out_json_head(o, 200);
    out_fmt(o, "{\"ok\":true,\"tela\":\"%s\"", screen_name(sc));
    if (path[0]) {
        out_str(o, ",\"jogo\":{\"titulo\":");
        out_json_str(o, title);
        out_str(o, ",\"id\":");
        out_json_str(o, id);
        out_str(o, ",\"caminho\":");
        out_json_str(o, path);
        out_str(o, "}");
    }
    out_str(o, "}");
}

/* ─── Estatisticas, biblioteca dos emuladores e configuracoes ─────────────────────────────────────────── */

/* Pedidos que mudam o HUB: feitos na tarefa principal (hublink_server_main_tick), como o "Jogar" */
static volatile int s_stars_req = 0;
static char s_stars_key[FAV_KEY_LEN];
static int s_stars_val = 0;
static volatile int s_cfg_req = 0;
static int s_cfg_theme = -1, s_cfg_lang = -1, s_cfg_video = -1;

/* GET /api/estatisticas: vezes, tempo (so das partidas que voltaram pelo atalho) e nota de cada jogo */
static void route_stats(Req *r, Out *o)
{
    (void)r;
    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"tempo_so_com_atalho\":true,\"jogos\":[");
    for (int i = 0, first = 1; !o->err; i++) {
        GameStats st;
        const char *k = stats_key_at(i, &st);
        if (!k) break;
        out_str(o, first ? "{\"chave\":" : ",{\"chave\":");
        first = 0;
        out_json_str(o, k);
        out_fmt(o, ",\"vezes\":%u,\"segundos\":%u,\"estrelas\":%d,\"ultima\":%ld}", st.plays, st.seconds, st.stars,
                st.last);
    }
    out_str(o, "]}");
}

/* POST /api/jogo/nota?chave=PS2|SLUS_213.76&estrelas=0..5 (0 tira a nota) */
static void route_stars(Req *r, Out *o)
{
    char key[FAV_KEY_LEN], sv[8];
    qparam(r, "chave", key, sizeof(key));
    qparam(r, "estrelas", sv, sizeof(sv));
    int v = sv[0] ? atoi(sv) : -1;
    if (!key[0] || strchr(key, '\n') || strchr(key, '\r')) { reply_error(o, 400, "Jogo sem chave"); return; }
    if (v < 0 || v > 5 || !isdigit((unsigned char)sv[0])) { reply_error(o, 400, "Estrelas de 0 a 5"); return; }
    if (s_stars_req) { reply_error(o, 409, "Outra nota ainda esta sendo gravada"); return; }
    snprintf(s_stars_key, sizeof(s_stars_key), "%s", key);
    s_stars_val = v;
    s_stars_req = 1;
    reply_ok(o);
}

/* GET /api/biblioteca: jogos de cada emulador (SNES, Mega Drive, WonderSwan, POPS, PS1...). Os de PS2 e de PS1 do
 * Meus Jogos vem de /api/jogos. A pasta e lida aqui, com a trava do barramento se ela fica no MMCE/MX4SIO. */
typedef struct {
    char file[128];
    char id[48];
    char title[96];
    char path[384]; /* pasta real + nome (subpasta ou Ember); 384 = o tamanho que a varredura usa em emu_manager.c */
} LibRom;

typedef struct {
    LibRom *v;
    int n, max;
} LibList;

static void lib_cb(const EmuConsole *c, const char *dir, const char *rom, const char *game_id, const char *title,
                   void *ud)
{
    (void)c;
    LibList *l = (LibList *)ud;
    if (l->n >= l->max) return;
    LibRom *x = &l->v[l->n++];
    snprintf(x->file, sizeof(x->file), "%s", rom);
    snprintf(x->id, sizeof(x->id), "%s", game_id ? game_id : "");
    snprintf(x->title, sizeof(x->title), "%s", title ? title : rom);
    snprintf(x->path, sizeof(x->path), "%s%s", dir ? dir : "", rom);
}

static void route_library(Req *r, Out *o)
{
    (void)r;
    LibList l = {0};
    l.max = MAX_EMU_ROMS;
    l.v = (LibRom *)malloc(sizeof(LibRom) * l.max);
    if (!l.v) { reply_error(o, 500, "Sem memoria"); return; }
    out_json_head(o, 200);
    out_str(o, "{\"ok\":true,\"plataformas\":[");
    int nc = emu_get_console_count(), firstc = 1;
    for (int i = 0; i < nc && !o->err; i++) {
        const EmuConsole *c = emu_get_console(i);
        if (!c || !c->is_available) continue;
        const char *dir = c->roms_dir[0] ? c->roms_dir : c->dir_path;
        l.n = 0;
        int bus = sio2_path_uses_bus(dir);
        if (bus) sio2_lock();
        emu_for_each_rom_console_dir(c->id, lib_cb, &l);
        if (bus) sio2_unlock();
        if (l.n == 0) continue;
        out_str(o, firstc ? "{\"id\":" : ",{\"id\":");
        firstc = 0;
        out_json_str(o, c->id);
        out_str(o, ",\"nome\":");
        out_json_str(o, c->name);
        out_str(o, ",\"jogos\":[");
        for (int k = 0; k < l.n && !o->err; k++) {
            char key[FAV_KEY_LEN], rt[16];
            snprintf(key, sizeof(key), "EMU|%s|%s", c->id, l.v[k].file);
            root_of(l.v[k].path, rt, sizeof(rt));
            out_str(o, k ? ",{\"titulo\":" : "{\"titulo\":");
            out_json_str(o, l.v[k].title);
            out_str(o, ",\"arquivo\":");  out_json_str(o, l.v[k].file);
            out_str(o, ",\"capa_id\":");  out_json_str(o, l.v[k].id);
            out_str(o, ",\"chave\":");    out_json_str(o, key);
            out_str(o, ",\"unidade\":");  out_json_str(o, rt);
            out_str(o, ",\"caminho\":");  out_json_str(o, l.v[k].path);
            out_str(o, "}");
        }
        out_str(o, "]}");
    }
    out_str(o, "]}");
    free(l.v);
}

/* GET /api/config: tema, idioma e modo de video (com as listas). PUT /api/config com {"tema":i} ou {"idioma":id}
 * ou {"video":modo}. O video passa pela confirmacao da TV (app_video_change): sem START/X, volta sozinho. */
static void route_config(Req *r, Out *o, int write)
{
    if (write) {
        char body[256];
        if (body_small(r, body, sizeof(body)) < 0) { reply_error(o, 400, "Configuracao em formato errado"); return; }
        int v, any = 0;
        if (s_cfg_req) { reply_error(o, 409, "A mudanca anterior ainda nao foi aplicada"); return; }
        s_cfg_theme = s_cfg_lang = s_cfg_video = -1;
        if (json_int(body, "tema", &v)) {
            if (v < 0 || v >= theme_get_count()) { reply_error(o, 400, "Tema invalido"); return; }
            s_cfg_theme = v; any = 1;
        }
        if (json_int(body, "idioma", &v)) {
            if (i18n_find_available_index((LangId)v) < 0) { reply_error(o, 400, "Idioma invalido"); return; }
            s_cfg_lang = v; any = 1;
        }
        if (json_int(body, "video", &v)) {
            if (v < 0 || v >= GFX_VIDEO_MODE_COUNT) { reply_error(o, 400, "Modo de video invalido"); return; }
            s_cfg_video = v; any = 1;
        }
        if (!any) { reply_error(o, 400, "Nada para mudar (tema, idioma ou video)"); return; }
        s_cfg_req = 1;
        reply_ok(o);
        return;
    }
    out_json_head(o, 200);
    out_fmt(o, "{\"ok\":true,\"tema\":%d,\"temas\":[", theme_get_current_index());
    for (int i = 0; i < theme_get_count() && !o->err; i++) {
        const ThemeDef *t = theme_get(i);
        out_str(o, i ? "," : "");
        out_json_str(o, t ? t->name : "");
    }
    out_fmt(o, "],\"idioma\":%d,\"idiomas\":[", (int)i18n_get());
    for (int i = 0; i < i18n_get_available_count() && !o->err; i++) {
        out_fmt(o, "%s{\"id\":%d,\"nome\":", i ? "," : "", (int)i18n_get_available_id(i));
        out_json_str(o, i18n_get_available_name(i));
        out_str(o, "}");
    }
    out_fmt(o, "],\"video\":%d,\"confirmando\":%s,\"videos\":[", gfx_get_video_mode(),
            app_video_confirm_active() ? "true" : "false");
    for (int i = 0; i < GFX_VIDEO_MODE_COUNT && !o->err; i++) {
        out_str(o, i ? "," : "");
        out_json_str(o, gfx_video_mode_name(i));
    }
    out_str(o, "]}");
}

/* POST /api/jogar?caminho=... (ou ?id=SLUS-20946): abre o jogo pelo mesmo caminho do menu */
static void route_play(Req *r, Out *o)
{
    char path[GAME_PATH_LEN] = "", id[32] = "", con[32] = "";
    qparam(r, "caminho", path, sizeof(path));
    qparam(r, "id", id, sizeof(id));
    qparam(r, "console", con, sizeof(con));
    if (s_play_req) {
        reply_error(o, 409, "Ja estou abrindo um jogo");
        return;
    }
    if (con[0]) {
        /* Jogo de emulador (GET /api/biblioteca): a tela do emulador acha a ROM pelo caminho na tarefa principal */
        const EmuConsole *c = emu_find_console(con);
        if (!c || !c->is_available || !path[0] || !path_ok(path, 0)) {
            reply_error(o, 404, "Emulador ou ROM nao encontrados no HUB");
            return;
        }
        snprintf(s_play_console, sizeof(s_play_console), "%s", c->id);
        snprintf(s_play_path, sizeof(s_play_path), "%s", path);
        s_play_req = 1;
        log_info("HUB Link: celular pediu para abrir %s no emulador %s", s_play_path, s_play_console);
        reply_ok(o);
        return;
    }
    s_play_console[0] = '\0';
    list_lock();
    const GameItem *g = NULL;
    if (path[0]) {
        g = game_by_path(path);
    } else if (id[0]) {
        int n = games_get_count(PLATFORM_ALL);
        for (int i = 0; i < n && !g; i++) {
            const GameItem *x = games_get_at(PLATFORM_ALL, i);
            if (x && x->platform != PLATFORM_APPS && strcasecmp(x->game_id, id) == 0) g = x;
        }
    }
    if (g) snprintf(s_play_path, sizeof(s_play_path), "%s", g->path);
    list_unlock();
    if (!g) {
        reply_error(o, 404, "Jogo nao encontrado na lista do HUB");
        return;
    }
    s_play_req = 1;
    log_info("HUB Link: celular pediu para abrir %s", s_play_path);
    reply_ok(o);
}

static void handle_client(int c)
{
    static Out o;
    Req r;
    struct timeval tv = { RECV_TIMEOUT_S, 0 };
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    memset(&o, 0, sizeof(o));
    o.s = c;
    if (read_request(c, &r) < 0) return;
    s_st.requests++;

    const char *m = r.method, *p = r.path;
    int is_get = strcmp(m, "GET") == 0, is_put = strcmp(m, "PUT") == 0;
    int is_post = strcmp(m, "POST") == 0, is_del = strcmp(m, "DELETE") == 0;

    if (is_post && strcmp(p, "/api/parear") == 0) {
        route_pair(&r, &o);
    } else if (!s_token[0] || strcmp(r.token, s_token) != 0) {
        reply_error(&o, 401, "Celular nao pareado. Digite o codigo da TV.");
    } else if (is_get && strcmp(p, "/api/info") == 0) {
        route_info(&r, &o);
    } else if (is_get && strcmp(p, "/api/jogos") == 0) {
        route_games(&r, &o);
    } else if (is_get && strcmp(p, "/api/conquistas") == 0) {
        route_achievements(&r, &o);
    } else if (strcmp(p, "/api/capa") == 0) {
        if (is_get) route_cover_get(&r, &o);
        else if (is_put) route_cover_put(&r, &o);
        else if (is_del) route_cover_delete(&r, &o);
        else reply_error(&o, 400, "Metodo nao suportado");
    } else if (strcmp(p, "/api/jogo/opcoes") == 0 && (is_get || is_put)) {
        route_options(&r, &o, is_put);
    } else if (is_post && strcmp(p, "/api/jogo/renomear") == 0) {
        route_game_rename(&r, &o);
    } else if (is_del && strcmp(p, "/api/jogo") == 0) {
        route_game_delete(&r, &o);
    } else if (is_get && strcmp(p, "/api/arquivos") == 0) {
        route_list(&r, &o, NULL);
    } else if (strcmp(p, "/api/arquivo") == 0 && (is_get || is_put)) {
        if (is_get) route_file_get(&r, &o);
        else route_upload(&r, &o);
    } else if (is_get && strcmp(p, "/api/envio") == 0) {
        route_upload_state(&r, &o);
    } else if (is_get && strcmp(p, "/api/vmc") == 0) {
        route_vmc(&r, &o);
    } else if (is_post && strcmp(p, "/api/recarregar") == 0) {
        s_rescan_req = 1;
        reply_ok(&o);
    } else if (is_post && strcmp(p, "/api/botao") == 0) {
        route_button(&r, &o);
    } else if (is_get && strcmp(p, "/api/estado") == 0) {
        route_state(&r, &o);
    } else if (is_post && strcmp(p, "/api/jogar") == 0) {
        route_play(&r, &o);
    } else if (is_get && strcmp(p, "/api/estatisticas") == 0) {
        route_stats(&r, &o);
    } else if (is_post && strcmp(p, "/api/jogo/nota") == 0) {
        route_stars(&r, &o);
    } else if (is_get && strcmp(p, "/api/biblioteca") == 0) {
        route_library(&r, &o);
    } else if (strcmp(p, "/api/config") == 0 && (is_get || is_put)) {
        route_config(&r, &o, is_put);
    } else {
        reply_error(&o, 404, "Rota desconhecida");
    }
    out_flush(&o);
    log_info("HUB Link: %s %s -> %s", m, p, o.err ? "conexao caiu" : "respondido");
}

/* ─── Descoberta (UDP) ─────────────────────────────────────────────────────── */
static void handle_udp(int u)
{
    char buf[64], resp[192];
    struct sockaddr_in from;
    socklen_t fl = sizeof(from);
    int k = recvfrom(u, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&from, &fl);
    if (k <= 0) return;
    buf[k] = '\0';
    if (strncmp(buf, "HUBLINK?", 8) != 0) return;
    int n = snprintf(resp, sizeof(resp), "{\"nome\":\"PS2 HUB\",\"versao\":\"%s\",\"ip\":\"%s\",\"porta\":%d}",
                     APP_VERSION, net_manager_get_ip(), HUBLINK_HTTP_PORT);
    sendto(u, resp, n, 0, (struct sockaddr *)&from, fl);
}

static int open_sockets(int *tcp, int *udp)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = INADDR_ANY;

    *tcp = socket(AF_INET, SOCK_STREAM, 0);
    if (*tcp < 0) return -1;
    /* Religar logo depois de fechar (tela HUB Link aberta de novo): sem isto o bind falha enquanto as conexoes
     * antigas estao em TIME_WAIT (60 s no Linux do teste). No lwIP do PS2 so vale se ele foi compilado com
     * SO_REUSE (suspeita); se nao, o setsockopt falha e nada muda. */
    int one = 1;
    setsockopt(*tcp, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    a.sin_port = htons(HUBLINK_HTTP_PORT);
    if (bind(*tcp, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(*tcp, 2) < 0) {
        close(*tcp);
        *tcp = -1;
        return -1;
    }
    *udp = socket(AF_INET, SOCK_DGRAM, 0);
    if (*udp >= 0) {
        a.sin_port = htons(HUBLINK_UDP_PORT);
        if (bind(*udp, (struct sockaddr *)&a, sizeof(a)) < 0) {
            close(*udp);
            *udp = -1; /* sem descoberta: o celular ainda pode digitar o IP */
            log_warn("HUB Link: porta UDP %d ocupada, busca automatica desligada", HUBLINK_UDP_PORT);
        }
    }
    return 0;
}

static void server_thread(void *arg)
{
    (void)arg;
    int tcp = -1, udp = -1;
    s_st.running = 1;
    log_info("HUB Link: thread no ar");

    while (!s_stop) {
        if (!net_manager_is_connected()) {
            set_status("Esperando a rede (%s)", net_manager_get_status_str());
            usleep(250 * 1000);
            continue;
        }
        if (tcp < 0) {
            if (open_sockets(&tcp, &udp) < 0) {
                set_status("Nao consegui abrir a porta %d", HUBLINK_HTTP_PORT);
                usleep(1000 * 1000);
                continue;
            }
            s_st.listening = 1;
            set_status("Esperando o celular");
            log_info("HUB Link: ouvindo em %s:%d (UDP %d)", net_manager_get_ip(), HUBLINK_HTTP_PORT, HUBLINK_UDP_PORT);
        }

        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(tcp, &rf);
        int mx = tcp;
        if (udp >= 0) { FD_SET(udp, &rf); if (udp > mx) mx = udp; }
        struct timeval tv = { 0, 200 * 1000 };
        int sel = select(mx + 1, &rf, NULL, NULL, &tv);
        if (sel <= 0) continue;

        if (udp >= 0 && FD_ISSET(udp, &rf)) handle_udp(udp);
        if (FD_ISSET(tcp, &rf)) {
            struct sockaddr_in ca;
            socklen_t cl = sizeof(ca);
            int c = accept(tcp, (struct sockaddr *)&ca, &cl);
            if (c >= 0) {
                handle_client(c);
                close(c);
                if (s_st.xfer_total == 0 && s_st.device[0] && strncmp(s_st.status, "Recebido", 8) != 0 &&
                    strncmp(s_st.status, "Capa", 4) != 0)
                    set_status("Conectado: %.40s", s_st.device);
            }
        }
    }

    if (udp >= 0) close(udp);
    if (tcp >= 0) close(tcp);
    s_st.listening = 0;
    s_st.running = 0;
    log_info("HUB Link: thread encerrada");
    ExitThread();
}

/* ─── API publica ──────────────────────────────────────────────────────────── */
void hublink_server_start(void)
{
    if (s_st.running) return;
    if (s_list_sema < 0) {
        ee_sema_t sm = { .init_count = 1, .max_count = 1, .option = 0 };
        s_list_sema = CreateSema(&sm);
    }
    memset(&s_st, 0, sizeof(s_st));
    s_seed ^= (unsigned)clock() * 2654435761u ^ (unsigned)(uintptr_t)&s_st;
    if (pair_load())
        log_info("HUB Link: pareamento salvo lido (%s)", s_token[0] ? "celular continua pareado" : "sem celular");
    else
        pair_new_code();
    s_fail_count = 0;
    s_lock_until = 0;
    s_stop = 0;
    set_status("Ligando");

    ee_thread_t th = {
        .func = (void *)server_thread,
        .stack = s_stack,
        .stack_size = sizeof(s_stack),
        .gp_reg = &_gp,
        .initial_priority = 0x4A /* abaixo do desenho da tela, como os downloads */
    };
    s_tid = CreateThread(&th);
    if (s_tid >= 0) {
        s_st.running = 1;
        StartThread(s_tid, NULL);
    } else {
        set_status("Falha ao criar a tarefa do servidor");
        log_error("HUB Link: CreateThread falhou");
    }
}

void hublink_server_stop(void)
{
    if (s_tid < 0) return;
    s_stop = 1;
    /* O pedido em andamento termina em ate RECV_TIMEOUT_S; depois disso a thread e derrubada */
    for (int i = 0; i < (RECV_TIMEOUT_S + 2) * 100 && s_st.running; i++) usleep(10 * 1000);
    if (s_st.running) {
        log_warn("HUB Link: thread nao saiu a tempo, derrubando");
        TerminateThread(s_tid);
        s_st.running = 0;
        s_st.listening = 0;
    }
    DeleteThread(s_tid);
    s_tid = -1;
    s_token[0] = '\0';
}

void hublink_server_new_code(void)
{
    list_lock(); /* o servidor le s_token e s_st.code na thread dele */
    pair_new_code();
    s_fail_count = 0;
    s_lock_until = 0;
    list_unlock();
    log_info("HUB Link: codigo novo; o celular precisa parear de novo");
}

void hublink_server_status(HubLinkStatus *out)
{
    if (out) *out = s_st;
}

void hublink_server_main_tick(void)
{
    if (!s_st.running)
        return;
    {
        /* Jogo selecionado, para GET /api/estado (a thread do servidor nao le a lista da tela) */
        const GameItem *g = NULL;
        if (app_state()->screen == SCREEN_GAMES && !games_is_emulator_mode())
            g = games_selected();
        list_lock();
        snprintf(s_sel_title, sizeof(s_sel_title), "%s", g ? g->title : "");
        snprintf(s_sel_id, sizeof(s_sel_id), "%s", g ? g->game_id : "");
        snprintf(s_sel_path, sizeof(s_sel_path), "%s", g ? g->path : "");
        list_unlock();
    }
    if (s_rescan_req) {
        s_rescan_req = 0;
        list_lock();
        log_info("HUB Link: varrendo os jogos de novo");
        games_scan_all();
        list_unlock();
    }
    if (s_play_req) {
        /* "Jogar" no celular: Meus Jogos, o jogo selecionado e um X, para valer o mesmo caminho do menu
         * (opcoes do jogo, motor, avisos de erro) */
        if (s_play_console[0]) {
            games_enter_emulator(s_play_console);
            app_goto(SCREEN_GAMES);
        } else if (app_state()->screen != SCREEN_GAMES || games_is_emulator_mode()) {
            games_enter_normal();
            app_goto(SCREEN_GAMES);
        }
        list_lock();
        int found = games_select_path(s_play_path);
        list_unlock();
        if (found) {
            pad_inject(PAD_CROSS);
            log_info("HUB Link: abrindo %s (X no jogo selecionado)", s_play_path);
        } else {
            log_warn("HUB Link: %s nao esta em Meus Jogos", s_play_path);
        }
        s_play_req = 0;
    }
    if (s_stars_req) {
        stats_set_stars(s_stars_key, s_stars_val);
        s_stars_req = 0;
    }
    if (s_cfg_req) {
        LauncherConfig *cfg = ini_get();
        if (s_cfg_lang >= 0 && cfg) {
            cfg->lang = s_cfg_lang;
            i18n_set((LangId)s_cfg_lang);
            log_info("HUB Link: idioma %d pelo celular", s_cfg_lang);
        }
        if (s_cfg_theme >= 0 && cfg && theme_set_current_by_index(s_cfg_theme) == 0) {
            const ThemeDef *th = theme_get_current();
            if (th) snprintf(cfg->theme, sizeof(cfg->theme), "%s", th->key);
            cfg->accent_index = s_cfg_theme; /* como a tela de Configuracoes (settings.c) */
            log_info("HUB Link: tema %d pelo celular", s_cfg_theme);
        }
        if ((s_cfg_lang >= 0 || s_cfg_theme >= 0) && cfg) {
            ini_save(cfg);
            settings_remote_sync();
        }
        if (s_cfg_video >= 0) {
            log_info("HUB Link: modo de video %d pelo celular (espera a confirmacao da TV)", s_cfg_video);
            app_video_change(s_cfg_video);
        }
        s_cfg_req = 0;
    }
}
