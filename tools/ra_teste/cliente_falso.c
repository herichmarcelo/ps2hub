/* Cliente de conquistas falso para o teste: responde como o xeRAbora 2.2.0 (client/src/console.c) sem falar com o site
 * do RA. UDP 18194: RAP1 -> RAO1, RAQ1 -> WAIT na primeira vez e depois OK (hash conhecido) ou NO, RAG1 -> RAC1 (cada
 * resposta sai duas vezes, como o send_reply_both). TCP 18280: GET /game?id=<hash> com a lista de conquistas.
 * Uso: cliente_falso <hash conhecido> */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "lista_teste.h"

static const char *known;
static char loaded[40] = ""; /* conjunto carregado no rc_client: o da ultima consulta RAQ1 que o cliente conhece */
static unsigned char wl[4096];
static int wl_len, direct;

static void reply(int s, struct sockaddr_in *to, const char *m, int n)
{
    char b[1024];
    memset(b, ' ', sizeof(b));
    memcpy(b, m, n);
    int pad = n < 128 ? 128 : (n + 63) / 64 * 64; /* PROTOCOL.md: multiplo de 64, no minimo 128 */
    for (int k = 0; k < 2; k++) sendto(s, b, pad, 0, (struct sockaddr *)to, sizeof(*to));
}

/* Mesmo desenho do /state do xeRAbora (client/src/webui.c:449-640): bloco "follow" com "hash":"" antes, depois
 * "game" com o hash carregado e as conquistas com "mode" (0 = falta) */
static const char *STATE_HEAD = "{\"connected\":false,\"follow\":{\"on\":false,\"game\":{\"id\":0,\"serial\":\"\",\"hash\":\"\"}},";
static const char *STATE_ACH =
    "\"title\":\"Jogo de Teste\",\"checked_only\":1,\"rp\":\"\",\"achievements\":["
    "{\"id\":11,\"title\":\"Primeira \\\"vit\\u00f3ria\\\"\",\"description\":\"Ven\\u00e7a a primeira fase\",\"badge\":\"1\",\"measured\":\"\",\"points\":5,\"state\":2,\"percent\":0.0,\"type\":0,\"bucket\":5,\"subset\":0,\"mode\":1},"
    "{\"id\":12,\"title\":\"Coração de leão\",\"description\":\"Sem perder vida\",\"badge\":\"2\",\"measured\":\"\",\"points\":25,\"state\":1,\"percent\":0.0,\"type\":0,\"bucket\":2,\"subset\":0,\"mode\":0},"
    "{\"id\":13,\"title\":\"final secreto\",\"description\":\"Linha\\nnova\",\"badge\":\"3\",\"measured\":\"\",\"points\":50,\"state\":1,\"percent\":0.0,\"type\":0,\"bucket\":2,\"subset\":0,\"mode\":0}"
    "],\"subsets\":[],\"tracking\":[]}}";

static void *http(void *a)
{
    (void)a;
    int s = socket(AF_INET, SOCK_STREAM, 0), on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    struct sockaddr_in ad = { .sin_family = AF_INET, .sin_port = htons(18280), .sin_addr.s_addr = INADDR_ANY };
    bind(s, (struct sockaddr *)&ad, sizeof(ad));
    listen(s, 4);
    for (;;) {
        int c = accept(s, 0, 0);
        char q[1024] = "";
        int n = recv(c, q, sizeof(q) - 1, 0);
        q[n > 0 ? n : 0] = '\0';
        char out[8192], js[6000];
        if (strncmp(q, "GET /state ", 11) == 0) {
            int jl = snprintf(js, sizeof(js), "%s\"game\":{\"id\":%d,\"serial\":\"\",\"hash\":\"%s\",%s", STATE_HEAD,
                              loaded[0] ? 1234 : 0, loaded, loaded[0] ? STATE_ACH : "\"achievements\":[]}}");
            n = snprintf(out, sizeof(out), "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: %d\r\n"
                         "Connection: close\r\n\r\n%s", jl, js);
        } else
            n = snprintf(out, sizeof(out), "HTTP/1.1 404 Not Found\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}");
        printf("[falso] http %.60s -> %s\n", q, strncmp(out + 9, "200", 3) ? "404" : "200");
        fflush(stdout);
        send(c, out, n, 0);
        close(c);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    known = argv[1];
    wl_len = lt_build(wl, known, &direct);
    pthread_t t;
    pthread_create(&t, 0, http, 0);
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in ad = { .sin_family = AF_INET, .sin_port = htons(18194), .sin_addr.s_addr = INADDR_ANY };
    bind(s, (struct sockaddr *)&ad, sizeof(ad));
    int asked = 0;
    printf("[falso] pronto, hash conhecido %s, lista %d bytes\n", known, wl_len);
    fflush(stdout);
    for (;;) {
        char p[1024], m[1100], hash[64] = "";
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(s, p, sizeof(p) - 1, 0, (struct sockaddr *)&from, &fl);
        if (n <= 0) continue;
        p[n] = '\0';
        printf("[falso] <- %.70s\n", p);
        fflush(stdout);
        int idx = -1;
        if (!strncmp(p, "RAP1 ", 5)) {
            n = snprintf(m, sizeof(m), "RAO1 OK teste-falso/2.2.0");
        } else if (!strncmp(p, "RAQ1 ", 5) && sscanf(p + 5, "%63s", hash) == 1) {
            if (!asked++) n = snprintf(m, sizeof(m), "RAA1 WAIT");
            else if (!strcmp(hash, known) && snprintf(loaded, sizeof(loaded), "%s", hash))
                n = snprintf(m, sizeof(m), "RAA1 OK %d %d %u %u %u %s", wl_len, (wl_len + 895) / 896, 3, 1, 0,
                             "Jogo de Teste");
            else {
                loaded[0] = '\0'; /* o rc_client descarrega o conjunto anterior */
                n = snprintf(m, sizeof(m), "RAA1 NO game not found");
            }
        } else if (!strncmp(p, "RAG1 ", 5) && sscanf(p + 5, "%63s %d", hash, &idx) == 2 && !strcmp(hash, known) &&
                   idx >= 0 && idx * 896 < wl_len) {
            int take = wl_len - idx * 896 > 896 ? 896 : wl_len - idx * 896;
            int h = snprintf(m, sizeof(m), "RAC1 %d %d ", idx, take);
            memcpy(m + h, wl + idx * 896, take);
            n = h + take;
        } else {
            continue;
        }
        reply(s, &from, m, n);
    }
}
