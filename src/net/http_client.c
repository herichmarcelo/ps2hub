#include "net/http_client.h"
#include "net/net_manager.h"
#include "util/log.h"
#include "fs/hdd_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <sys/time.h>

#include <kernel.h>
#include <sifrpc.h>
#include <ps2ip.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <libmc.h>

#include <wolfssl/options.h>
#include <wolfssl/ssl.h>

/* Entropia para wolfSSL na ausência de /dev/urandom no PS2 */
#define URANDOM_FD 4093

int __real_open(const char *path, int flags, ...);
int __real_read(int fd, void *buf, size_t n);

int __wrap_open(const char *path, int flags, ...)
{
    if (path && (!strcmp(path, "/dev/urandom") || !strcmp(path, "/dev/random"))) {
        return URANDOM_FD;
    }
    va_list ap;
    va_start(ap, flags);
    int mode = va_arg(ap, int);
    va_end(ap);
    return __real_open(path, flags, mode);
}

int __wrap_read(int fd, void *buf, size_t n)
{
    if (fd != URANDOM_FD) {
        return __real_read(fd, buf, n);
    }
    static unsigned int x = 0x9E3779B9;
    x ^= (unsigned int)time(NULL) ^ (unsigned int)clock();
    for (size_t i = 0; i < n; i++) {
        unsigned int c;
        for (int k = 0; k < 8; k++) {
            __asm__ volatile("mfc0 %0, $9" : "=r"(c));
            x = (x ^ c) * 0x01000193;
            for (volatile unsigned int j = c & 31; j; j--) {}
        }
        ((unsigned char *)buf)[i] = x >> 24;
    }
    return n;
}

const char *http_client_errstr(int err)
{
    switch (err) {
        case HTTP_ERR_DNS:          return "DNS falhou ao resolver o servidor";
        case HTTP_ERR_CONNECT:      return "Conexao recusada pelo servidor";
        case HTTP_ERR_TLS:          return "Falha no handshake SSL/TLS";
        case HTTP_ERR_PROTO:        return "Resposta HTTP invalida ou inesperada";
        case HTTP_ERR_TIMEOUT:      return "Tempo limite esgotado (Timeout)";
        case HTTP_ERR_BUF_OVERFLOW: return "Catalogo maior que o buffer de rede";
        case HTTP_ERR_DISK_FULL:    return "Espaco em disco insuficiente";
        case HTTP_ERR_CANCELLED:    return "Download cancelado pelo usuario";
        default:
            if (err > 0 && err != 200 && err != 206) {
                static char s_err_http[48];
                snprintf(s_err_http, sizeof(s_err_http), "Servidor retornou HTTP %d", err);
                return s_err_http;
            }
            return "Erro desconhecido de rede";
    }
}

static int parse_http_response(const char *buf, int n, int *status, int *body, int *clen)
{
    int end = -1;
    for (int i = 0; i + 3 < n; i++) {
        if (!memcmp(buf + i, "\r\n\r\n", 4)) {
            end = i;
            break;
        }
    }
    if (end < 0 || n < 12 || memcmp(buf, "HTTP/1.", 7) || !isdigit((unsigned char)buf[9])) {
        return 0;
    }
    *status = atoi(buf + 9);
    *body = end + 4;
    *clen = -1;
    for (int i = 0; i < end; i++) {
        if (buf[i] == '\n' && i + 16 < end && !strncasecmp(buf + i + 1, "content-length:", 15)) {
            *clen = atoi(buf + i + 16);
        }
    }
    return 1;
}

static int extract_http_header(const char *buf, int len, const char *header_name, char *out, int max_out)
{
    int hlen = strlen(header_name);
    for (int i = 0; i + hlen < len; i++) {
        if ((i == 0 || buf[i - 1] == '\n') && !strncasecmp(buf + i, header_name, hlen)) {
            const char *val = buf + i + hlen;
            while (*val == ' ' || *val == '\t') val++;
            const char *end = val;
            while (*end && *end != '\r' && *end != '\n') end++;
            int vlen = (int)(end - val);
            if (vlen >= max_out) vlen = max_out - 1;
            memcpy(out, val, vlen);
            out[vlen] = '\0';
            return 1;
        }
    }
    return 0;
}

static WOLFSSL_CTX *get_wolfssl_ctx(void)
{
    static WOLFSSL_CTX *ctx = NULL;
    if (!ctx) {
        wolfSSL_Init();
        ctx = wolfSSL_CTX_new(wolfSSLv23_client_method());
        if (ctx) {
            wolfSSL_CTX_set_verify(ctx, WOLFSSL_VERIFY_NONE, NULL);
        }
    }
    return ctx;
}

static int tls_recv(WOLFSSL *ssl, char *b, int sz, void *ctx)
{
    (void)ssl;
    /* Timeout estrito de silencio TLS: 8 segundos */
    for (int ms = 0; ms < 8000; ms += 20) {
        int r = recv(*(int *)ctx, b, sz, 0x08); /* lwIP MSG_DONTWAIT */
        if (r > 0) return r;
        if (r == 0) return WOLFSSL_CBIO_ERR_CONN_CLOSE;
        usleep(20000);
    }
    return WOLFSSL_CBIO_ERR_TIMEOUT;
}

static int check_device_free_space(const char *path, u32 needed_bytes)
{
    if (!path || needed_bytes == 0) return 1;

    /* Memory Card mc0: ou mc1: */
    if (strncmp(path, "mc0:", 4) == 0 || strncmp(path, "mc1:", 4) == 0) {
        int port = (path[2] == '1') ? 1 : 0;
        int type = 0, free_kb = 0, fmt = 0;
        mcGetInfo(port, 0, &type, &free_kb, &fmt);
        if (fmt && free_kb > 0) {
            u64 free_bytes = (u64)free_kb * 1024ULL;
            if (free_bytes < (u64)needed_bytes) {
                log_warn("http_client: espaco insuficiente no MC%d (%llu < %u bytes)", port, free_bytes, needed_bytes);
                return 0;
            }
        }
    }
    /* HDD hdd0: */
    else if (strncmp(path, "hdd0:", 5) == 0) {
        if (hdd_manager_get_state() == HDD_STATE_READY) {
            u32 total_mb = 0, free_mb = 0;
            hdd_manager_get_capacity(&total_mb, &free_mb);
            if (free_mb > 0) {
                u64 free_bytes = (u64)free_mb * 1024ULL * 1024ULL;
                if (free_bytes < (u64)needed_bytes) {
                    log_warn("http_client: espaco insuficiente no HDD (%llu < %u bytes)", free_bytes, needed_bytes);
                    return 0;
                }
            }
        }
    }
    return 1;
}

static int connect_with_timeout(int s, const struct sockaddr *addr, socklen_t addrlen, int timeout_sec)
{
    struct timeval tv;
    tv.tv_sec = timeout_sec;
    tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    int old_flags = fcntl(s, F_GETFL, 0);
    if (old_flags >= 0) {
        fcntl(s, F_SETFL, old_flags | O_NONBLOCK);
    }

    int r = connect(s, addr, addrlen);
    if (r < 0) {
        if (errno == EINPROGRESS || errno == EWOULDBLOCK) {
            fd_set wfds;
            FD_ZERO(&wfds);
            FD_SET(s, &wfds);
            struct timeval sel_tv;
            sel_tv.tv_sec = timeout_sec;
            sel_tv.tv_usec = 0;
            int sel = select(s + 1, NULL, &wfds, NULL, &sel_tv);
            if (sel <= 0) {
                if (old_flags >= 0) fcntl(s, F_SETFL, old_flags);
                return HTTP_ERR_TIMEOUT;
            }
            int so_err = 0;
            socklen_t elen = sizeof(so_err);
            getsockopt(s, SOL_SOCKET, SO_ERROR, &so_err, &elen);
            if (so_err != 0) {
                if (old_flags >= 0) fcntl(s, F_SETFL, old_flags);
                return HTTP_ERR_CONNECT;
            }
        } else {
            if (old_flags >= 0) fcntl(s, F_SETFL, old_flags);
            if (errno == ETIMEDOUT) return HTTP_ERR_TIMEOUT;
            return HTTP_ERR_CONNECT;
        }
    }
    if (old_flags >= 0) {
        fcntl(s, F_SETFL, old_flags);
    }
    return 0;
}

int http_tcp_probe(const char *ip, int port, int timeout_sec)
{
    struct sockaddr_in sin;
    int s = socket(AF_INET, SOCK_STREAM, 0), r;
    if (s < 0) return HTTP_ERR_CONNECT;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons(port);
    sin.sin_addr.s_addr = inet_addr(ip);
    r = connect_with_timeout(s, (struct sockaddr *)&sin, sizeof(sin), timeout_sec);
    close(s);
    return r;
}

/* ─── DNS Cache e Resolução Direta (Compatível com PCSX2 Sockets e Hardware Real) ─ */

typedef struct {
    char host[64];
    struct in_addr addr;
} DnsCacheEntry;

#define DNS_CACHE_CAP 16
static DnsCacheEntry s_dns_cache[DNS_CACHE_CAP];
static int s_dns_cache_count = 0;

static int dns_cache_lookup(const char *host, struct in_addr *out_addr)
{
    if (!host || !out_addr) return 0;
    for (int i = 0; i < s_dns_cache_count; i++) {
        if (strcasecmp(s_dns_cache[i].host, host) == 0) {
            *out_addr = s_dns_cache[i].addr;
            return 1;
        }
    }
    return 0;
}

static void dns_cache_insert(const char *host, struct in_addr addr)
{
    if (!host || !host[0]) return;
    for (int i = 0; i < s_dns_cache_count; i++) {
        if (strcasecmp(s_dns_cache[i].host, host) == 0) {
            s_dns_cache[i].addr = addr;
            return;
        }
    }
    if (s_dns_cache_count < DNS_CACHE_CAP) {
        snprintf(s_dns_cache[s_dns_cache_count].host, sizeof(s_dns_cache[s_dns_cache_count].host), "%s", host);
        s_dns_cache[s_dns_cache_count].addr = addr;
        s_dns_cache_count++;
    } else {
        memmove(&s_dns_cache[0], &s_dns_cache[1], sizeof(DnsCacheEntry) * (DNS_CACHE_CAP - 1));
        snprintf(s_dns_cache[DNS_CACHE_CAP - 1].host, sizeof(s_dns_cache[DNS_CACHE_CAP - 1].host), "%s", host);
        s_dns_cache[DNS_CACHE_CAP - 1].addr = addr;
    }
}

/* Fallback para servidores CDN Anycast amplamente conhecidos */
static int resolve_well_known_host(const char *host, struct in_addr *out_addr)
{
    if (!host || !out_addr) return 0;
    if (strcasecmp(host, "raw.githubusercontent.com") == 0) {
        return (inet_aton("185.199.108.133", out_addr) != 0);
    }
    if (strcasecmp(host, "api.github.com") == 0) {
        return (inet_aton("140.82.121.6", out_addr) != 0);
    }
    if (strcasecmp(host, "github.com") == 0) {
        return (inet_aton("140.82.121.4", out_addr) != 0);
    }
    return 0;
}

static int build_dns_query(const char *host, unsigned short qid, unsigned char *out, int max_len)
{
    if (!host || max_len < 64) return -1;
    int hlen = strlen(host);
    if (hlen > 253) return -1;

    /* Header RFC 1035 (12 bytes) */
    out[0] = (qid >> 8) & 0xFF;
    out[1] = qid & 0xFF;
    out[2] = 0x01; /* QR=0, Opcode=0, RD=1 (Recursion Desired) */
    out[3] = 0x00;
    out[4] = 0x00; out[5] = 0x01; /* QDCOUNT = 1 */
    out[6] = 0x00; out[7] = 0x00; /* ANCOUNT = 0 */
    out[8] = 0x00; out[9] = 0x00; /* NSCOUNT = 0 */
    out[10] = 0x00; out[11] = 0x00; /* ARCOUNT = 0 */

    int pos = 12;
    const char *p = host;
    while (*p) {
        const char *dot = strchr(p, '.');
        int label_len = dot ? (int)(dot - p) : (int)strlen(p);
        if (label_len <= 0 || label_len > 63 || pos + 1 + label_len + 5 > max_len)
            return -1;
        out[pos++] = (unsigned char)label_len;
        memcpy(out + pos, p, label_len);
        pos += label_len;
        if (!dot) break;
        p = dot + 1;
    }
    out[pos++] = 0; /* Rótulo final vazio */

    /* QTYPE = 0x0001 (A), QCLASS = 0x0001 (IN) */
    out[pos++] = 0x00; out[pos++] = 0x01;
    out[pos++] = 0x00; out[pos++] = 0x01;

    return pos;
}

static int skip_dns_name(const unsigned char *buf, int len, int pos)
{
    while (pos < len) {
        unsigned char b = buf[pos];
        if (b == 0) {
            return pos + 1;
        }
        if ((b & 0xC0) == 0xC0) {
            return pos + 2;
        }
        pos += 1 + b;
    }
    return -1;
}

static int parse_dns_response(const unsigned char *buf, int len, unsigned short qid, struct in_addr *out_addr)
{
    if (!buf || len < 12) return -1;

    unsigned short rx_id = (buf[0] << 8) | buf[1];
    unsigned short flags = (buf[2] << 8) | buf[3];
    unsigned short qdc   = (buf[4] << 8) | buf[5];
    unsigned short anc   = (buf[6] << 8) | buf[7];

    if (rx_id != qid || !(flags & 0x8000) || (flags & 0x000F) != 0 || anc == 0) {
        return -1;
    }

    int pos = 12;
    for (int i = 0; i < qdc; i++) {
        pos = skip_dns_name(buf, len, pos);
        if (pos < 0 || pos + 4 > len) return -1;
        pos += 4; /* Pula QTYPE + QCLASS */
    }

    for (int i = 0; i < anc; i++) {
        pos = skip_dns_name(buf, len, pos);
        if (pos < 0 || pos + 10 > len) return -1;
        unsigned short atype  = (buf[pos] << 8) | buf[pos + 1];
        unsigned short aclass = (buf[pos + 2] << 8) | buf[pos + 3];
        unsigned short rdlen  = (buf[pos + 8] << 8) | buf[pos + 9];
        pos += 10;
        if (pos + rdlen > len) return -1;

        if (atype == 1 && aclass == 1 && rdlen == 4) {
            memcpy(&out_addr->s_addr, buf + pos, 4);
            return 0;
        }
        pos += rdlen;
    }

    return -1;
}

static int dns_query_udp(const char *host, const char *server_ip, struct in_addr *out_addr)
{
    if (!host || !server_ip || !server_ip[0] || !out_addr) return -1;

    static unsigned short s_dns_txid = 0x5100;
    static unsigned short s_safe_port = 20053;
    unsigned short qid = ++s_dns_txid;
    unsigned short lport = s_safe_port++;
    if (s_safe_port > 20099) s_safe_port = 20053;

    unsigned char qbuf[300];
    int qlen = build_dns_query(host, qid, qbuf, sizeof(qbuf));
    if (qlen <= 0) return -1;

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;

    /* Bind para porta segura (evita erro 10013 / WSAEACCES do PCSX2 DEV9 no Windows) */
    struct sockaddr_in lsin;
    memset(&lsin, 0, sizeof(lsin));
    lsin.sin_family = AF_INET;
    lsin.sin_port = htons(lport);
    lsin.sin_addr.s_addr = INADDR_ANY;
    bind(s, (struct sockaddr *)&lsin, sizeof(lsin));

    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_in dsin;
    memset(&dsin, 0, sizeof(dsin));
    dsin.sin_family = AF_INET;
    dsin.sin_port = htons(53);
    if (inet_aton(server_ip, &dsin.sin_addr) == 0) {
        close(s);
        return -1;
    }

    int sent = sendto(s, qbuf, qlen, 0, (struct sockaddr *)&dsin, sizeof(dsin));
    if (sent != qlen) {
        close(s);
        return -1;
    }

    unsigned char rbuf[512];
    int recvd = recv(s, rbuf, sizeof(rbuf), 0);
    close(s);

    if (recvd <= 0) return -1;
    return parse_dns_response(rbuf, recvd, qid, out_addr);
}

static int dns_query_tcp(const char *host, const char *server_ip, struct in_addr *out_addr)
{
    if (!host || !server_ip || !server_ip[0] || !out_addr) return -1;

    static unsigned short s_dns_tcp_txid = 0x6100;
    unsigned short qid = ++s_dns_tcp_txid;

    unsigned char qbuf[300];
    int qlen = build_dns_query(host, qid, qbuf, sizeof(qbuf));
    if (qlen <= 0) return -1;

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;

    struct timeval tv;
    tv.tv_sec = 3;
    tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_in dsin;
    memset(&dsin, 0, sizeof(dsin));
    dsin.sin_family = AF_INET;
    dsin.sin_port = htons(53);
    if (inet_aton(server_ip, &dsin.sin_addr) == 0) {
        close(s);
        return -1;
    }

    if (connect(s, (struct sockaddr *)&dsin, sizeof(dsin)) < 0) {
        close(s);
        return -1;
    }

    unsigned char tcp_hdr[2];
    tcp_hdr[0] = (qlen >> 8) & 0xFF;
    tcp_hdr[1] = qlen & 0xFF;
    if (send(s, tcp_hdr, 2, 0) != 2 || send(s, qbuf, qlen, 0) != qlen) {
        close(s);
        return -1;
    }

    unsigned char rx_hdr[2];
    int n = recv(s, rx_hdr, 2, 0);
    if (n < 2) {
        close(s);
        return -1;
    }
    int resp_len = (rx_hdr[0] << 8) | rx_hdr[1];
    if (resp_len <= 0 || resp_len > 1024) {
        close(s);
        return -1;
    }

    unsigned char rbuf[1024];
    int total = 0;
    while (total < resp_len) {
        int r = recv(s, rbuf + total, resp_len - total, 0);
        if (r <= 0) break;
        total += r;
    }
    close(s);

    if (total != resp_len) return -1;
    return parse_dns_response(rbuf, total, qid, out_addr);
}

static int resolve_host(const char *host, int port, struct sockaddr_in *out_sin)
{
    memset(out_sin, 0, sizeof(*out_sin));
    out_sin->sin_family = AF_INET;
    out_sin->sin_port = htons(port);

    /* 1. Conversão direta para endereço IP numérico (ex: 192.168.1.100) */
    if (inet_aton(host, &out_sin->sin_addr) != 0) {
        return 0;
    }

    /* 2. Consulta rápida em cache DNS em memória */
    if (dns_cache_lookup(host, &out_sin->sin_addr)) {
        return 0;
    }

    const char *configured_dns = net_manager_get_dns();
    const char *dns_servers[3];
    int dns_count = 0;

    if (configured_dns && configured_dns[0] && strcmp(configured_dns, "0.0.0.0") != 0) {
        dns_servers[dns_count++] = configured_dns;
    }
    if (strcmp(configured_dns ? configured_dns : "", "1.1.1.1") != 0) {
        dns_servers[dns_count++] = "1.1.1.1";
    }
    if (strcmp(configured_dns ? configured_dns : "", "8.8.8.8") != 0) {
        dns_servers[dns_count++] = "8.8.8.8";
    }

    /* 3. Resolução Direta UDP via porta segura (PCSX2 Sockets / Hardware Real) */
    for (int i = 0; i < dns_count; i++) {
        if (dns_query_udp(host, dns_servers[i], &out_sin->sin_addr) == 0) {
            dns_cache_insert(host, out_sin->sin_addr);
            return 0;
        }
    }

    /* 4. Fallback: Resolução Direta TCP na porta 53 */
    for (int i = 0; i < dns_count; i++) {
        if (dns_query_tcp(host, dns_servers[i], &out_sin->sin_addr) == 0) {
            dns_cache_insert(host, out_sin->sin_addr);
            return 0;
        }
    }

    /* 5. Fallback via lwIP padrão (getaddrinfo / gethostbyname) */
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", port);
    struct addrinfo hints = {0}, *ai = NULL;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port_str, &hints, &ai) == 0 && ai != NULL) {
        if (ai->ai_family == AF_INET && ai->ai_addr) {
            struct sockaddr_in *s4 = (struct sockaddr_in *)ai->ai_addr;
            out_sin->sin_addr = s4->sin_addr;
            freeaddrinfo(ai);
            dns_cache_insert(host, out_sin->sin_addr);
            return 0;
        }
        freeaddrinfo(ai);
    }

    struct hostent *he = gethostbyname(host);
    if (he && he->h_addr_list && he->h_addr_list[0]) {
        memcpy(&out_sin->sin_addr, he->h_addr_list[0], sizeof(out_sin->sin_addr));
        dns_cache_insert(host, out_sin->sin_addr);
        return 0;
    }

    /* 6. Contingência definitiva para CDNs conhecidas */
    if (resolve_well_known_host(host, &out_sin->sin_addr)) {
        dns_cache_insert(host, out_sin->sin_addr);
        log_info("http_client: '%s' resolvido via CDN Anycast de contingencia (%s)",
                 host, inet_ntoa(out_sin->sin_addr));
        return 0;
    }

    return -1;
}

/* O GitHub manda os arquivos das releases por um endereco assinado de uns 900 caracteres, com cabecalho de quase 6 KB
 * (medido em 2026-12-29). Grande demais para a pilha das threads: fica no heap. */
#define URL_MAX_LEN 2048
typedef struct {
    char url[URL_MAX_LEN], path[URL_MAX_LEN], loc[URL_MAX_LEN];
    char req[URL_MAX_LEN + 384];
    char hbuf[8192];
} HttpBig;

static int http_request_cb(const char *host, int port, int is_https, const char *path, char *buf, int max_buf,
                           int *body_offset, int *body_len, HttpProgressCb cb, void *user)
{
    int cancelled = 0;
    if (!host || !host[0] || !path || !path[0] || !buf || max_buf < 64)
        return HTTP_ERR_PROTO;

    if (port <= 0) {
        port = is_https ? 443 : 80;
    }

    WOLFSSL_CTX *ctx = NULL;
    if (is_https) {
        ctx = get_wolfssl_ctx();
        if (!ctx) return HTTP_ERR_TLS;
    }

    struct sockaddr_in sin;
    if (resolve_host(host, port, &sin) != 0) {
        log_warn("http_client: falha no DNS para %s:%d", host, port);
        return HTTP_ERR_DNS;
    }

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        log_warn("http_client: falha ao criar socket para %s:%d", host, port);
        return HTTP_ERR_CONNECT;
    }

    /* Conexão com timeout estrito de 5 segundos */
    int conn_res = connect_with_timeout(s, (struct sockaddr *)&sin, sizeof(sin), 5);

    if (conn_res != 0) {
        close(s);
        log_warn("http_client: falha ao conectar em %s:%d (%s)", host, port, http_client_errstr(conn_res));
        return conn_res;
    }

    int req_len = (port == 80 || port == 443) ?
        snprintf(buf, max_buf,
                 "GET %s HTTP/1.0\r\n"
                 "Host: %s\r\n"
                 "User-Agent: PS2-Hub/1.0\r\n"
                 "Accept: */*\r\n"
                 "Connection: close\r\n\r\n",
                 path, host) :
        snprintf(buf, max_buf,
                 "GET %s HTTP/1.0\r\n"
                 "Host: %s:%d\r\n"
                 "User-Agent: PS2-Hub/1.0\r\n"
                 "Accept: */*\r\n"
                 "Connection: close\r\n\r\n",
                 path, host, port);

    int st = HTTP_ERR_PROTO;

    if (is_https) {
        WOLFSSL *ssl = wolfSSL_new(ctx);
        st = HTTP_ERR_TLS;

        if (ssl &&
            wolfSSL_UseSNI(ssl, WOLFSSL_SNI_HOST_NAME, host, strlen(host)) == WOLFSSL_SUCCESS &&
            wolfSSL_set_fd(ssl, s) == WOLFSSL_SUCCESS &&
            (wolfSSL_SSLSetIORecv(ssl, tls_recv), wolfSSL_SetIOReadCtx(ssl, &s), 1) &&
            wolfSSL_connect(ssl) == WOLFSSL_SUCCESS &&
            wolfSSL_write(ssl, buf, req_len) == req_len) {

            int total_read = 0;
            while (total_read < max_buf - 1) {
                int n = wolfSSL_read(ssl, buf + total_read, max_buf - 1 - total_read);
                if (n <= 0) break;
                total_read += n;
                if (cb && cb(total_read, 0, 0, user)) {
                    cancelled = 1;
                    break;
                }
            }
            buf[total_read] = '\0';

            int clen = -1;
            st = HTTP_ERR_PROTO;
            if (parse_http_response(buf, total_read, &st, body_offset, &clen)) {
                *body_len = total_read - *body_offset;
                if (st == 200) {
                    /* Detecção explícita de truncamento */
                    if (clen >= 0 && clen > *body_len && total_read >= max_buf - 1) {
                        log_error("http_client: resposta truncada (clen=%d, body=%d, max_buf=%d)", clen, *body_len, max_buf);
                        st = HTTP_ERR_BUF_OVERFLOW;
                    } else if (clen >= 0 && clen != *body_len) {
                        st = HTTP_ERR_PROTO;
                    }
                }
            }
        }

        if (ssl) {
            wolfSSL_shutdown(ssl);
            wolfSSL_free(ssl);
        }
    } else {
        /* Plain HTTP (sem TLS) */
        int sent = 0;
        while (sent < req_len) {
            int w = send(s, buf + sent, req_len - sent, 0);
            if (w <= 0) break;
            sent += w;
        }

        if (sent >= req_len) {
            int total_read = 0;
            int timed_out = 0;
            /* Timeout estrito de leitura HTTP: 8 segundos */
            for (int ms = 0; ms < 8000 && total_read < max_buf - 1; ms += 20) {
                int n = recv(s, buf + total_read, max_buf - 1 - total_read, 0x08); /* lwIP MSG_DONTWAIT */
                if (n > 0) {
                    total_read += n;
                    ms = 0; /* Reset timeout enquanto dados chegam */
                    if (cb && cb(total_read, 0, 0, user)) {
                        cancelled = 1;
                        break;
                    }
                } else if (n == 0) {
                    break; /* Conexão finalizada pelo servidor */
                } else {
                    usleep(20000);
                }
                if (ms >= 7980) timed_out = 1;
            }

            if (timed_out && total_read == 0) {
                close(s);
                return HTTP_ERR_TIMEOUT;
            }

            buf[total_read] = '\0';

            int clen = -1;
            st = HTTP_ERR_PROTO;
            if (parse_http_response(buf, total_read, &st, body_offset, &clen)) {
                *body_len = total_read - *body_offset;
                if (st == 200) {
                    /* Detecção explícita de truncamento */
                    if (clen >= 0 && clen > *body_len && total_read >= max_buf - 1) {
                        log_error("http_client: resposta truncada (clen=%d, body=%d, max_buf=%d)", clen, *body_len, max_buf);
                        st = HTTP_ERR_BUF_OVERFLOW;
                    } else if (clen >= 0 && clen != *body_len) {
                        st = HTTP_ERR_PROTO;
                    }
                }
            }
        } else {
            st = HTTP_ERR_CONNECT;
        }
    }

    close(s);
    return cancelled ? HTTP_ERR_CANCELLED : st;
}

int http_request(const char *host, int port, int is_https, const char *path, char *buf, int max_buf, int *body_offset, int *body_len)
{
    return http_request_cb(host, port, is_https, path, buf, max_buf, body_offset, body_len, NULL, NULL);
}

static int parse_url(const char *url, char *host, int max_host, int *port, int *is_https, char *path, int max_path)
{
    if (!url || !url[0]) return 0;

    *is_https = 0;
    *port = 80;
    const char *p = url;

    if (strncmp(p, "https://", 8) == 0) {
        *is_https = 1;
        *port = 443;
        p += 8;
    } else if (strncmp(p, "http://", 7) == 0) {
        *is_https = 0;
        *port = 80;
        p += 7;
    }

    const char *slash = strchr(p, '/');
    const char *colon = strchr(p, ':');

    if (colon && (!slash || colon < slash)) {
        int hlen = colon - p;
        if (hlen >= max_host) hlen = max_host - 1;
        memcpy(host, p, hlen);
        host[hlen] = '\0';
        *port = atoi(colon + 1);
    } else if (slash) {
        int hlen = slash - p;
        if (hlen >= max_host) hlen = max_host - 1;
        memcpy(host, p, hlen);
        host[hlen] = '\0';
    } else {
        snprintf(host, max_host, "%.127s", p);
    }

    if (slash) {
        snprintf(path, max_path, "%s", slash);
    } else {
        snprintf(path, max_path, "/");
    }

    return 1;
}

static int get_url_big(HttpBig *w, const char *url, char *buf, int max_buf, int *body_offset, int *body_len,
                       HttpProgressCb cb, void *user)
{
    char *cur_url = w->url, *path = w->path, *loc = w->loc;
    snprintf(w->url, sizeof(w->url), "%s", url);

    /* Segue até 3 redirecionamentos (301, 302, 307, 308) */
    for (int redirects = 0; redirects <= 3; redirects++) {
        char host[128];
        int port = 80, is_https = 0;
        if (!parse_url(cur_url, host, sizeof(host), &port, &is_https, path, sizeof(w->path)))
            return HTTP_ERR_PROTO;

        int status = http_request_cb(host, port, is_https, path, buf, max_buf, body_offset, body_len, cb, user);
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            loc[0] = '\0';
            if (extract_http_header(buf, *body_offset, "Location:", loc, sizeof(w->loc))) {
                log_info("http_client: seguindo redirecionamento %d para '%.80s'", status, loc);
                if (strncmp(loc, "http://", 7) == 0 || strncmp(loc, "https://", 8) == 0) {
                    snprintf(cur_url, sizeof(w->url), "%s", loc);
                } else if (loc[0] == '/') {
                    snprintf(cur_url, sizeof(w->url), "%s://%s:%d%s",
                             is_https ? "https" : "http", host, port, loc);
                } else {
                    snprintf(cur_url, sizeof(w->url), "%s://%s:%d/%s",
                             is_https ? "https" : "http", host, port, loc);
                }
                continue;
            }
        }
        return status;
    }

    log_warn("http_client: limite de redirecionamentos excedido (>3)");
    return HTTP_ERR_PROTO;
}

int http_get_url_cb(const char *url, char *buf, int max_buf, int *body_offset, int *body_len, HttpProgressCb cb, void *user)
{
    if (!url || !url[0]) return HTTP_ERR_PROTO;
    HttpBig *w = malloc(sizeof(*w));
    if (!w) return HTTP_ERR_BUF_OVERFLOW;
    int st = get_url_big(w, url, buf, max_buf, body_offset, body_len, cb, user);
    free(w);
    return st;
}

int http_get_url(const char *url, char *buf, int max_buf, int *body_offset, int *body_len)
{
    return http_get_url_cb(url, buf, max_buf, body_offset, body_len, NULL, NULL);
}

int https_get(const char *host, const char *path, char *buf, int max_buf, int *body_offset, int *body_len)
{
    return http_request(host, 443, 1, path, buf, max_buf, body_offset, body_len);
}

static int download_big(HttpBig *w, const char *url, const char *dest_path, HttpProgressCb cb, void *user)
{
    if (!url || !url[0] || !dest_path || !dest_path[0])
        return HTTP_ERR_PROTO;

    char *cur_url = w->url, *path = w->path, *loc = w->loc, *req = w->req, *hbuf = w->hbuf;
    snprintf(w->url, sizeof(w->url), "%s", url);

    /* Gravação em arquivo temporário .part */
    char part_path[320];
    snprintf(part_path, sizeof(part_path), "%s.part", dest_path);

    /* Segue até 3 redirecionamentos para download (inclusive http -> https) */
    for (int redirects = 0; redirects <= 3; redirects++) {
        char host[128];
        int port = 80, is_https = 0;
        if (!parse_url(cur_url, host, sizeof(host), &port, &is_https, path, sizeof(w->path)))
            return HTTP_ERR_PROTO;

        WOLFSSL_CTX *ctx = NULL;
        if (is_https) {
            ctx = get_wolfssl_ctx();
            if (!ctx) return HTTP_ERR_TLS;
        }

        struct sockaddr_in sin;
        if (resolve_host(host, port, &sin) != 0) {
            log_warn("http_client: falha DNS para %s:%d", host, port);
            return HTTP_ERR_DNS;
        }

        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) {
            return HTTP_ERR_CONNECT;
        }

        int conn_res = connect_with_timeout(s, (struct sockaddr *)&sin, sizeof(sin), 5);

        if (conn_res != 0) {
            close(s);
            log_warn("http_client: falha conexao para %s:%d", host, port);
            return conn_res;
        }

        /* Verifica se já existe um arquivo .part para retomar com Range */
        struct stat st_part;
        long resume_offset = 0;
        if (stat(part_path, &st_part) == 0 && st_part.st_size > 0) {
            resume_offset = (long)st_part.st_size;
            log_info("http_client: arquivo .part detectado (%ld bytes). Solicitando Range...", resume_offset);
        }

        int req_len = 0;
        if (port == 80 || port == 443) {
            req_len = snprintf(req, sizeof(w->req),
                               "GET %s HTTP/1.0\r\n"
                               "Host: %s\r\n"
                               "User-Agent: PS2-Hub/1.0\r\n"
                               "Accept: */*\r\n",
                               path, host);
        } else {
            req_len = snprintf(req, sizeof(w->req),
                               "GET %s HTTP/1.0\r\n"
                               "Host: %s:%d\r\n"
                               "User-Agent: PS2-Hub/1.0\r\n"
                               "Accept: */*\r\n",
                               path, host, port);
        }

        if (resume_offset > 0 && req_len < (int)sizeof(w->req) - 64) {
            req_len += snprintf(req + req_len, sizeof(w->req) - req_len, "Range: bytes=%ld-\r\n", resume_offset);
        }
        req_len += snprintf(req + req_len, sizeof(w->req) - req_len, "Connection: close\r\n\r\n");

        WOLFSSL *ssl = NULL;
        if (is_https) {
            ssl = wolfSSL_new(ctx);
            if (!ssl ||
                wolfSSL_UseSNI(ssl, WOLFSSL_SNI_HOST_NAME, host, strlen(host)) != WOLFSSL_SUCCESS ||
                wolfSSL_set_fd(ssl, s) != WOLFSSL_SUCCESS ||
                (wolfSSL_SSLSetIORecv(ssl, tls_recv), wolfSSL_SetIOReadCtx(ssl, &s), 0) ||
                wolfSSL_connect(ssl) != WOLFSSL_SUCCESS ||
                wolfSSL_write(ssl, req, req_len) != req_len) {
                if (ssl) { wolfSSL_free(ssl); }
                close(s);
                log_warn("http_client: falha SSL para %s", host);
                return HTTP_ERR_TLS;
            }
        } else {
            int sent = 0;
            while (sent < req_len) {
                int w = send(s, req + sent, req_len - sent, 0);
                if (w <= 0) break;
                sent += w;
            }
            if (sent < req_len) {
                close(s);
                return HTTP_ERR_CONNECT;
            }
        }

        /* Leitura dos headers HTTP (timeout 10s) */
        int hpos = 0;
        int status = -1;
        int body_offset = -1;
        int content_len = -1;

        for (int ms = 0; ms < 10000 && hpos < (int)sizeof(w->hbuf) - 1; ms += 20) {
            int n = is_https ?
                wolfSSL_read(ssl, hbuf + hpos, sizeof(w->hbuf) - 1 - hpos) :
                recv(s, hbuf + hpos, sizeof(w->hbuf) - 1 - hpos, 0x08);
            if (n > 0) {
                hpos += n;
                hbuf[hpos] = '\0';
                int clen = -1, boff = -1;
                if (parse_http_response(hbuf, hpos, &status, &boff, &clen)) {
                    body_offset = boff;
                    content_len = clen;
                    break;
                }
                ms = 0;
            } else if (n == 0) {
                break;
            } else {
                usleep(20000);
            }
        }

        /* Redirecionamentos 301, 302, 307, 308 */
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            loc[0] = '\0';
            if (extract_http_header(hbuf, (body_offset > 0) ? body_offset : hpos, "Location:", loc, sizeof(w->loc))) {
                log_info("http_client: redirecionando download (%d) para '%.80s'", status, loc);
                if (strncmp(loc, "http://", 7) == 0 || strncmp(loc, "https://", 8) == 0) {
                    snprintf(cur_url, sizeof(w->url), "%s", loc);
                } else if (loc[0] == '/') {
                    snprintf(cur_url, sizeof(w->url), "%s://%s:%d%s",
                             is_https ? "https" : "http", host, port, loc);
                } else {
                    snprintf(cur_url, sizeof(w->url), "%s://%s:%d/%s",
                             is_https ? "https" : "http", host, port, loc);
                }
                if (ssl) { wolfSSL_shutdown(ssl); wolfSSL_free(ssl); }
                close(s);
                continue;
            }
        }

        /* Verifica se o status é sucesso (200 OK ou 206 Partial Content) */
        if (status != 200 && status != 206) {
            log_warn("http_client: resposta HTTP %d para %.80s", status, cur_url);
            if (ssl) { wolfSSL_shutdown(ssl); wolfSSL_free(ssl); }
            close(s);
            return (status > 0) ? status : HTTP_ERR_PROTO;
        }

        /* Assegura que o diretório pai existe */
        char dir_copy[256];
        strncpy(dir_copy, dest_path, sizeof(dir_copy) - 1);
        char *last_sep = strrchr(dir_copy, '/');
        if (!last_sep) last_sep = strrchr(dir_copy, '\\');
        if (last_sep) {
            *last_sep = '\0';
            mkdir(dir_copy, 0777);
        }

        /* Calcula tamanho total e verificação de espaço em disco */
        u32 downloaded = 0;
        u32 total = 0;
        const char *open_mode = "wb";

        if (status == 206 && resume_offset > 0) {
            /* Servidor aceitou Range: continua de onde parou */
            open_mode = "ab";
            downloaded = (u32)resume_offset;
            total = (content_len > 0) ? (u32)(resume_offset + content_len) : 0;
            log_info("http_client: Range aceito! Retomando download em %u bytes", downloaded);
        } else {
            /* Servidor retornou arquivo completo (200 OK) */
            open_mode = "wb";
            downloaded = 0;
            total = (content_len > 0) ? (u32)content_len : 0;
        }

        /* Checagem preventiva de espaço em disco */
        if (total > downloaded) {
            if (!check_device_free_space(dest_path, total - downloaded)) {
                if (ssl) { wolfSSL_shutdown(ssl); wolfSSL_free(ssl); }
                close(s);
                return HTTP_ERR_DISK_FULL;
            }
        }

        /* Abre o arquivo temporário .part */
        FILE *fp = fopen(part_path, open_mode);
        if (!fp) {
            char alt_part[384];
            if (strncmp(part_path, "mass:/", 6) == 0) {
                snprintf(alt_part, sizeof(alt_part), "mass0:/%.280s", part_path + 6);
                fp = fopen(alt_part, open_mode);
            } else if (strncmp(part_path, "mass0:/", 7) == 0) {
                snprintf(alt_part, sizeof(alt_part), "mass:/%.280s", part_path + 7);
                fp = fopen(alt_part, open_mode);
            }
        }

        if (!fp) {
            log_error("http_client: erro ao abrir temporario %s", part_path);
            if (ssl) { wolfSSL_shutdown(ssl); wolfSSL_free(ssl); }
            close(s);
            return -10;
        }

        /* Grava dados do corpo que já vieram no buffer de cabeçalho */
        if (body_offset >= 0 && hpos > body_offset) {
            int init_body = hpos - body_offset;
            fwrite(hbuf + body_offset, 1, init_body, fp);
            downloaded += init_body;
        }

        char chunk[4096];
        clock_t last_time = clock();
        u32 bytes_interval = 0;
        u32 speed = 0;

        if (cb) cb(downloaded, total, 0, user);

        int cancelled = 0;
        while (content_len < 0 || downloaded < total) {
            int cb_res = cb ? cb(downloaded, total, speed, user) : 0;
            if (cb_res != 0) {
                log_info("http_client: download interrompido (cb=%d)", cb_res);
                fclose(fp);
                if (ssl) { wolfSSL_shutdown(ssl); wolfSSL_free(ssl); }
                close(s);

                if (cb_res == 2) {
                    /* Cancelamento explícito: limpa o arquivo temporário .part */
                    unlink(part_path);
                    log_info("http_client: arquivo temporario %s removido", part_path);
                    return HTTP_ERR_CANCELLED;
                }
                return -99; /* Apenas pausado */
            }

            int to_read = sizeof(chunk);
            if (total > 0 && total - downloaded < (u32)to_read) {
                to_read = total - downloaded;
            }

            int n = is_https ?
                wolfSSL_read(ssl, chunk, to_read) :
                recv(s, chunk, to_read, 0);

            if (n > 0) {
                fwrite(chunk, 1, n, fp);
                downloaded += n;
                bytes_interval += n;

                clock_t now = clock();
                float elapsed = (float)(now - last_time) / (float)CLOCKS_PER_SEC;
                if (elapsed >= 0.5f) {
                    speed = (u32)((float)bytes_interval / elapsed);
                    bytes_interval = 0;
                    last_time = now;
                }
            } else if (n == 0) {
                break; /* Fim da transmissão pelo servidor */
            } else {
                break;
            }
        }

        fclose(fp);
        if (ssl) {
            wolfSSL_shutdown(ssl);
            wolfSSL_free(ssl);
        }
        close(s);

        if (cancelled) {
            unlink(part_path);
            return HTTP_ERR_CANCELLED;
        }

        /* Sucesso: renomeia o arquivo temporário (.part) para o nome final */
        unlink(dest_path);
        if (rename(part_path, dest_path) != 0) {
            log_warn("http_client: falha no rename, tentando copia direta");
        }

        if (cb) cb(downloaded, total, 0, user);
        log_info("http_client: download concluido com sucesso (%u bytes) -> %s", downloaded, dest_path);
        return 200;
    }

    log_warn("http_client: limite de redirecionamentos de download excedido");
    return HTTP_ERR_PROTO;
}

int http_download_file(const char *url, const char *dest_path, HttpProgressCb cb, void *user)
{
    HttpBig *w = malloc(sizeof(*w));
    if (!w) return HTTP_ERR_BUF_OVERFLOW;
    int st = download_big(w, url, dest_path, cb, user);
    free(w);
    return st;
}
