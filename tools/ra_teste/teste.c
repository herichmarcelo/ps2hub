/* Teste do src/games/ra_client.c em Linux, com substitutos das funcoes do PS2. Os caminhos "mass0:/x" viram
 * /data/mass0/x (inc/ps2ip.h).
 *   teste hash <arquivo.iso>           imprime o hash do HUB (ra_hash_iso)
 *   teste jogo <ip do PS2> <ip do cliente>   conversa com o cliente_falso e confere o ra.wl e o ra.toml */
#include <pthread.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include "kernel.h"
#include "fileXio_rpc.h"
#include "games/ra_client.h"
#include "util/ini.h"
#include "lista_teste.h"

void *_gp;
const char *hmap(const char *p)
{
    static __thread char b[4][600];
    static __thread int k;
    char *o = b[k++ & 3];
    const char *c = strchr(p, ':');
    if (!c || p[0] == '/') { snprintf(o, 600, "%s", p); return o; }
    snprintf(o, 600, "/data/%.*s/%s", (int)(c - p), p, c[1] == '/' ? c + 2 : c + 1);
    return o;
}
static pthread_t th[8];
static void *(*fn[8])(void *);
static int nth;
int CreateThread(ee_thread_t *t) { fn[nth] = (void *(*)(void *))t->func; return nth++; }
int StartThread(int id, void *a) { return pthread_create(&th[id], 0, fn[id], a); }
void ExitThread(void) { pthread_exit(0); }
int TerminateThread(int id) { (void)id; return 0; }
int DeleteThread(int id) { (void)id; return 0; }
static sem_t sm[8];
static int nsm;
int CreateSema(ee_sema_t *s) { sem_init(&sm[nsm], 0, s->init_count); return nsm++; }
int WaitSema(int id) { return sem_wait(&sm[id]); }
int SignalSema(int id) { return sem_post(&sm[id]); }
int fileXioOpen(const char *p, int f, ...) { return open(hmap(p), f, 0644); }
int fileXioLseek(int fd, int o, int w) { return (int)lseek(fd, o, w); }
s64 fileXioLseek64(int fd, s64 o, int w) { return lseek(fd, o, w); }
int fileXioRead(int fd, void *b, int n) { return read(fd, b, n); }
int fileXioClose(int fd) { return close(fd); }
int sio2_path_uses_bus(const char *p) { (void)p; return 0; }
void sio2_lock(void) {}
void sio2_unlock(void) {}
static const char *me = "127.0.0.1";
int net_manager_is_connected(void) { return 1; }
const char *net_manager_get_ip(void) { return me; }
const char *covers_home_root(void) { return "mass0:"; }
static LauncherConfig cfg;
LauncherConfig *ini_get(void) { return &cfg; }
static void lg(const char *t, const char *f, va_list ap) { printf("[%s] ", t); vprintf(f, ap); printf("\n"); fflush(stdout); }
void log_info(const char *f, ...) { va_list a; va_start(a, f); lg("info", f, a); va_end(a); }
void log_warn(const char *f, ...) { va_list a; va_start(a, f); lg("warn", f, a); va_end(a); }
void log_error(const char *f, ...) { va_list a; va_start(a, f); lg("erro", f, a); va_end(a); }

/* HTTP simples (o do HUB usa lwIP e wolfSSL); mesma assinatura e mesmo retorno */
int http_request(const char *host, int port, int is_https, const char *path, char *buf, int max, int *body, int *len)
{
    (void)is_https;
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
    inet_pton(AF_INET, host, &a.sin_addr);
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) < 0) { close(s); return -2; }
    char q[300];
    int n = snprintf(q, sizeof(q), "GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", path, host);
    send(s, q, n, 0);
    int got = 0, r;
    while (got < max - 1 && (r = recv(s, buf + got, max - 1 - got, 0)) > 0) got += r;
    close(s);
    buf[got] = '\0';
    char *e = strstr(buf, "\r\n\r\n");
    if (!e) return -4;
    *body = (int)(e + 4 - buf);
    *len = got - *body;
    return atoi(buf + 9);
}

static int ok_n, fail_n;
static void check(const char *name, int cond, const char *extra)
{
    printf("%s %s %s\n", cond ? "OK   " : "FALHA", name, extra ? extra : "");
    fflush(stdout);
    if (cond) ok_n++; else fail_n++;
}

static long file_read(const char *p, unsigned char *b, int max)
{
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    long n = fread(b, 1, max, f);
    fclose(f);
    return n;
}

static int wait_state(const char *path)
{
    int st = RA_ST_WORKING;
    for (int i = 0; i < 300 && st == RA_ST_WORKING; i++) {
        usleep(50000);
        st = ra_client_status(path, NULL, NULL, 0);
    }
    return st;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "hash")) {
        char h[33] = "";
        unsigned sz = 0;
        int ok = ra_hash_iso(argv[2], h, &sz, NULL);
        printf("%s %u\n", ok ? h : "FALHOU", sz);
        return !ok;
    }
    if (argc == 3 && !strcmp(argv[1], "hashvcd")) {
        char h[33] = "";
        unsigned sz = 0;
        int ok = ra_hash_vcd(argv[2], h, &sz);
        printf("%s %u\n", ok ? h : "FALHOU", sz);
        return !ok;
    }
    if (argc != 4 || strcmp(argv[1], "jogo")) return 2;
    me = argv[2];
    cfg.ra_enabled = 1;
    snprintf(cfg.ra_server, sizeof(cfg.ra_server), "%s", argv[3]);

    char serial[16];
    ra_serial("SLUS-20946", serial, sizeof(serial));
    check("serial SLUS-20946 -> SLUS_209.46", !strcmp(serial, "SLUS_209.46"), serial);
    ra_serial("SLUS_209.46", serial, sizeof(serial));
    check("serial SLUS_209.46 fica igual", !strcmp(serial, "SLUS_209.46"), serial);

    GameItem g;
    memset(&g, 0, sizeof(g));
    snprintf(g.title, sizeof(g.title), "Jogo de Teste");
    snprintf(g.game_id, sizeof(g.game_id), "SLUS-20946");
    snprintf(g.path, sizeof(g.path), "mass0:/DVD/teste1.iso");
    snprintf(g.filename, sizeof(g.filename), "teste1.iso");
    g.platform = PLATFORM_PS2;
    g.format = FORMAT_ISO;
    g.device = DEV_USB;

    GameItem smb = g;
    smb.device = DEV_SMB;
    snprintf(smb.path, sizeof(smb.path), "smb0:/DVD/teste1.iso");
    ra_client_request(&smb);
    check("jogo na rede (SMB) nao e consultado", ra_client_status(smb.path, NULL, NULL, 0) == RA_ST_NONE, NULL);
    GameItem zso = g;
    snprintf(zso.path, sizeof(zso.path), "mass0:/DVD/teste1.zso");
    snprintf(zso.filename, sizeof(zso.filename), "teste1.zso");
    ra_client_request(&zso);
    check("ZSO nao e consultado", ra_client_status(zso.path, NULL, NULL, 0) == RA_ST_NONE, NULL);

    ra_client_request(&g);
    int count = 0;
    char title[64] = "", ex[160];
    int st = wait_state(g.path);
    ra_client_status(g.path, &count, title, sizeof(title));
    snprintf(ex, sizeof(ex), "estado %d, %d conquistas, \"%s\"", st, count, title);
    check("consulta (com RAA1 WAIT antes): jogo com 3 conquistas", st == RA_ST_SET && count == 3 && !strcmp(title, "Jogo de Teste"), ex);

    char cache[64] = "";
    FILE *cf = fopen("/data/mass0/RA/SLUS_209.46.txt", "r");
    if (cf) { if (!fgets(cache, sizeof(cache), cf)) cache[0] = 0; fclose(cf); }
    check("hash guardado em <casa>/RA/SLUS_209.46.txt", strlen(cache) >= 32, cache);

    static RaAchievement list[16];
    int n = 0;
    for (int i = 0; i < 200 && (n = ra_client_game_list(g.path, list, 16)) == 0; i++) usleep(50000);
    snprintf(ex, sizeof(ex), "%d: [%s|%d|%d] [%s|%d] [%s|%s]", n, n > 0 ? list[0].title : "", n > 0 ? list[0].points : 0,
             n > 0 ? list[0].earned : -1, n > 1 ? list[1].title : "", n > 1 ? list[1].earned : -1,
             n > 2 ? list[2].title : "", n > 2 ? list[2].desc : "");
    check("lista pelo /state da pagina 18280 (aspas, \\u00f3, UTF-8, mode ganha/falta)",
          n == 3 && !strcmp(list[0].title, "Primeira \"vit\xc3\xb3ria\"") && list[0].earned == 1 && list[0].points == 5 &&
              !strcmp(list[1].title, "Cora\xc3\xa7\xc3\xa3o de le\xc3\xa3o") && list[1].earned == 0 && list[2].earned == 0 &&
              !strcmp(list[2].desc, "Linha nova"),
          ex);

    GameItem other = g;
    snprintf(other.path, sizeof(other.path), "mass0:/DVD/teste2.iso");
    snprintf(other.game_id, sizeof(other.game_id), "SLES-55166");
    ra_client_request(&other);
    st = wait_state(other.path);
    snprintf(ex, sizeof(ex), "estado %d", st);
    check("jogo que o cliente nao conhece -> sem conjunto", st == RA_ST_NOSET, ex);

    memset(list, 0, sizeof(list));
    for (int i = 0; i < 200 && (n = ra_client_game_list(g.path, list, 16)) == 0; i++) usleep(50000);
    snprintf(ex, sizeof(ex), "%d: [%s]", n, n > 0 ? list[1].title : "");
    check("lista com o cliente carregado em outro jogo: pergunta de novo e le a certa", n == 3 &&
          !strcmp(list[1].title, "Cora\xc3\xa7\xc3\xa3o de le\xc3\xa3o"), ex);

    /* Fila de hashes do HUB Link (GET /api/conquistas) */
    char hh[33], hs[16], want_h[33] = "";
    unsigned wsz = 0;
    ra_hash_iso("mass0:/DVD/teste3.iso", want_h, &wsz, NULL);
    GameItem g3 = g;
    snprintf(g3.path, sizeof(g3.path), "mass0:/DVD/teste3.iso");
    snprintf(g3.filename, sizeof(g3.filename), "teste3.iso");
    snprintf(g3.game_id, sizeof(g3.game_id), "SLUS-99993");
    int hst = ra_client_hash_for(&g3, hh, hs);
    snprintf(ex, sizeof(ex), "estado %d, serial %s, fila %d", hst, hs, ra_client_hash_pending());
    check("hash pelo HUB Link: jogo novo entra na fila", hst == RA_HASH_PENDING && !strcmp(hs, "SLUS_999.93") &&
          ra_client_hash_pending() >= 1, ex);
    for (int i = 0; i < 200 && (hst = ra_client_hash_for(&g3, hh, hs)) == RA_HASH_PENDING; i++) usleep(50000);
    snprintf(ex, sizeof(ex), "estado %d, %s (direto: %s)", hst, hh, want_h);
    check("hash pelo HUB Link: a tarefa de fundo calcula, igual ao ra_hash_iso", hst == RA_HASH_READY &&
          !strcmp(hh, want_h) && ra_client_hash_pending() == 0, ex);
    char c3[64] = "";
    cf = fopen("/data/mass0/RA/SLUS_999.93.txt", "r");
    if (cf) { if (!fgets(c3, sizeof(c3), cf)) c3[0] = 0; fclose(cf); }
    check("hash pelo HUB Link: guardado em <casa>/RA/SLUS_999.93.txt", !strncmp(c3, want_h, 32), c3);
    GameItem g1b = g;
    snprintf(g1b.path, sizeof(g1b.path), "mass0:/DVD/outra copia.iso");
    hst = ra_client_hash_for(&g1b, hh, hs);
    snprintf(ex, sizeof(ex), "estado %d, %s", hst, hh);
    check("hash pelo HUB Link: com o arquivo guardado responde na hora", hst == RA_HASH_READY && !strncmp(hh, cache, 32), ex);
    GameItem ps1 = g;
    ps1.platform = PLATFORM_PS1;
    int n1 = ra_client_hash_for(&smb, hh, hs), n2 = ra_client_hash_for(&zso, hh, hs), n3 = ra_client_hash_for(&ps1, hh, hs);
    snprintf(ex, sizeof(ex), "smb %d, zso %d, ps1 %d", n1, n2, n3);
    check("hash pelo HUB Link: SMB, ZSO e PS1 em ISO ficam de fora", n1 == RA_HASH_NONE && n2 == RA_HASH_NONE && n3 == RA_HASH_NONE, ex);
    GameItem v = g;
    v.platform = PLATFORM_PS1;
    v.format = FORMAT_VCD;
    snprintf(v.path, sizeof(v.path), "mass0:/DVD/ps1/ps1a.VCD");
    snprintf(v.game_id, sizeof(v.game_id), "SLUS-00001");
    char want_v[33] = "";
    unsigned vsz = 0;
    ra_hash_vcd("mass0:/DVD/ps1/ps1a.VCD", want_v, &vsz);
    for (int i = 0; i < 200 && (hst = ra_client_hash_for(&v, hh, hs)) == RA_HASH_PENDING; i++) usleep(50000);
    snprintf(ex, sizeof(ex), "estado %d, serial %s, %s (direto: %s)", hst, hs, hh, want_v);
    check("hash pelo HUB Link: PS1 em .VCD entra na fila, igual ao ra_hash_vcd", hst == RA_HASH_READY &&
          !strcmp(hs, "SLUS_000.01") && !strcmp(hh, want_v) && want_v[0], ex);
    GameItem bad = g;
    snprintf(bad.path, sizeof(bad.path), "mass0:/DVD/nao existe.iso");
    snprintf(bad.game_id, sizeof(bad.game_id), "SLUS-99994");
    for (int i = 0; i < 200 && (hst = ra_client_hash_for(&bad, hh, hs)) == RA_HASH_PENDING; i++) usleep(50000);
    snprintf(ex, sizeof(ex), "estado %d", hst);
    check("hash pelo HUB Link: arquivo que nao abre -> falhou (sem ficar na fila)", hst == RA_HASH_FAILED &&
          ra_client_hash_pending() == 0, ex);

    ra_client_stop();
    mkdir("/data/mass0/NEUTRINO", 0777);
    mkdir("/data/mass0/NEUTRINO/config", 0777);
    char a1[16], a2[256];
    int r = ra_client_prepare_launch(&g, "mass0:/NEUTRINO/neutrino.elf", a1, sizeof(a1), a2, sizeof(a2));
    snprintf(ex, sizeof(ex), "%d \"%s\" \"%s\"", r, a1, a2);
    check("partida: -cfg=ra -ra=mass0:/NEUTRINO/config/ra.wl", r == 1 && !strcmp(a1, "-cfg=ra") &&
          !strcmp(a2, "-ra=mass0:/NEUTRINO/config/ra.wl"), ex);

    static unsigned char want[4096], got[8192];
    int direct = 0;
    lt_build(want, cache, &direct);
    long gl = file_read("/data/mass0/NEUTRINO/config/ra.wl", got, sizeof(got));
    snprintf(ex, sizeof(ex), "ra.wl %ld bytes, enderecos %d bytes", gl, direct);
    check("ra.wl: cabecalho e 300 enderecos iguais aos do cliente (2 pedacos, cauda RAN2/RAH1 fora)",
          gl > direct && !memcmp(got, want, direct), ex);
    unsigned tl[2] = { 0, 0 };
    if (gl >= 8) memcpy(tl, got + gl - 8, 8);
    char t0[29] = "", t1[29] = "";
    if (gl == direct + 2 * 32 + 8) {
        memcpy(t0, got + direct + 4, 28);
        memcpy(t1, got + direct + 36, 28);
    }
    snprintf(ex, sizeof(ex), "%u titulos: \"%s\" \"%s\"", tl[0], t0, t1);
    check("ra.wl: titulos das que faltam (RATL), maiusculas sem acento", tl[1] == 0x4C544152 && tl[0] == 2 &&
          !strcmp(t0, "CORACAO DE LEAO") && !strcmp(t1, "FINAL SECRETO"), ex);

    char toml[1024] = "", want_ip[64], want_ag[96];
    long tn = file_read("/data/mass0/NEUTRINO/config/ra.toml", (unsigned char *)toml, sizeof(toml) - 1);
    toml[tn > 0 ? tn : 0] = 0;
    snprintf(want_ip, sizeof(want_ip), "\"ip=%s\"", me);
    snprintf(want_ag, sizeof(want_ag), "\"srv=%s\", \"me=%s\"", argv[3], me);
    check("ra.toml: smap, ministack com o IP do PS2, raagent com o cliente, load_order 30",
          strstr(toml, "smap.irx") && strstr(toml, want_ip) && strstr(toml, want_ag) && strstr(toml, "load_order = 30") &&
          strstr(toml, "i_dev9_hidden"), NULL);
    printf("----- ra.toml -----\n%s-------------------\n", toml);

    r = ra_client_prepare_launch(&other, "mass0:/NEUTRINO/neutrino.elf", a1, sizeof(a1), a2, sizeof(a2));
    check("partida de jogo sem conjunto: sem -ra=", r == 0 && !a1[0] && !a2[0], NULL);
    cfg.ra_enabled = 0;
    r = ra_client_prepare_launch(&g, "mass0:/NEUTRINO/neutrino.elf", a1, sizeof(a1), a2, sizeof(a2));
    check("conquistas desligadas: sem -ra=", r == 0, NULL);

    printf("\n%d ok, %d falha(s)\n", ok_n, fail_n);
    return fail_n != 0;
}
