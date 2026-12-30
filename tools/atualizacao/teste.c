/* Teste no PC de src/net/update.c: pendrive (renomeia) e MMCE (so copia), com falhas de rede, disco cheio e troca que
 * falha. Rodar: sh tools/atualizacao/teste.sh */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fileXio_rpc.h"
#include "kernel.h"
#include "net/http_client.h"
#include "net/sha256.h"
#include "net/update.h"
#include "util/ini.h"

char g_boot_path[256];
void *_gp;
static LauncherConfig cfg;
LauncherConfig *ini_get(void) { return &cfg; }
int sio2_path_uses_bus(const char *p) { return !strncmp(p, "mmce", 4); }
static int held, bad_lock;
void sio2_lock(void) { if (held) bad_lock++; held = 1; }
void sio2_unlock(void) { if (!held) bad_lock++; held = 0; }
void log_info(const char *f, ...) { (void)f; }
void log_warn(const char *f, ...) { (void)f; }
void log_error(const char *f, ...) { (void)f; }
const char *http_client_errstr(int e) { static char b[16]; snprintf(b, 16, "%d", e); return b; }

static void *(*fn)(void *);
int CreateThread(ee_thread_t *t) { fn = (void *(*)(void *))t->func; return 1; }
int StartThread(int id, void *a) { (void)id; fn(a); return 0; } /* na hora: o teste e sequencial */
void ExitThread(void) {}
int DeleteThread(int id) { (void)id; return 0; }

/* Disco */
static int budget = -1, ren_fail = -1, corrupt_path;
static int wr_fail_final;
static char fdpath[64][400];
static const char *hm(const char *p) {
    static char b[4][400]; static int k; char *o = b[k++ & 3]; const char *c = strchr(p, ':');
    snprintf(o, 400, "/tmp/d/%.*s/%s", (int)(c - p), p, c[1] == '/' ? c + 2 : c + 1); return o;
}
int fileXioOpen(const char *p, int f, int m) { int d = open(hm(p), f, m); if (d >= 0) snprintf(fdpath[d], 400, "%s", p); return d; }
s64 fileXioLseek64(int fd, s64 o, int w) { return lseek(fd, o, w); }
int fileXioRead(int fd, void *b, int n) { if (!strncmp(fdpath[fd], "mmce", 4) && !held) bad_lock++; return read(fd, b, n); }
int fileXioWrite(int fd, const void *b, int n) {
    const char *p = fdpath[fd]; int l = strlen(p);
    if (!strncmp(p, "mmce", 4) && (!held || n > 2048)) bad_lock++;
    if (budget >= 0 && (budget -= n) < 0) return -28;
    if (wr_fail_final && l > 4 && strcmp(p + l - 4, ".new") && strcmp(p + l - 4, ".old") && wr_fail_final-- > 0) return -5;
    if (corrupt_path && l > 4 && !strcmp(p + l - 4, ".new")) { char *x = malloc(n); memcpy(x, b, n); x[0] ^= 1; int r = write(fd, x, n); free(x); return r; }
    return write(fd, b, n);
}
int fileXioClose(int fd) { return close(fd); }
int fileXioRemove(const char *p) { return unlink(hm(p)); }
int fileXioRename(const char *a, const char *b) {
    if (!strncmp(a, "mmce", 4)) return -134;
    if (ren_fail >= 0 && ren_fail-- == 0) return -5;
    if (!access(hm(b), 0)) return -17;
    return rename(hm(a), hm(b));
}

/* Rede: www[] */
static struct { char name[32]; u8 *d; int n; int status; int cut; int flip; } www[8];
static int gets_n, cancel_at;
int http_get_url_cb(const char *url, char *buf, int max, int *off, int *len, HttpProgressCb cb, void *u) {
    const char *b = strrchr(url, '/') + 1; gets_n++;
    for (int i = 0; i < 8; i++) if (!strcmp(www[i].name, b)) {
        if (www[i].status) return www[i].status;
        int n = www[i].n; if (n + 200 > max) return HTTP_ERR_BUF_OVERFLOW;
        if (cb) for (int k = 0; k < n; k += 50000) { if (cancel_at && k >= cancel_at) update_cancel(); if (cb(k, 0, 0, u)) return HTTP_ERR_CANCELLED; }
        memset(buf, 'H', 200); memcpy(buf + 200, www[i].d, n); if (www[i].flip) buf[200 + n / 2] ^= 1;
        *off = 200; *len = n - www[i].cut; return 200;
    }
    return 404;
}
int http_get_url(const char *url, char *b, int m, int *o, int *l) { return http_get_url_cb(url, b, m, o, l, 0, 0); }
int upd_verify(const char *t, int len, const unsigned char *sig, int sl) { char h[65]; sha256_buffer(t, len, h); return sl == 64 && !memcmp(sig, h, 64); }

static int fails, total;
#define OK(c, ...) do { total++; if (!(c)) { fails++; printf("FALHA linha %d: ", __LINE__); printf(__VA_ARGS__); printf("  [%s]\n", st.error); } } while (0)
static UpdStatus st;
static u8 *mk(int n, int seed) { u8 *b = malloc(n); srand(seed); for (int i = 0; i < n; i++) b[i] = rand(); return b; }
static void put(const char *p, const u8 *d, int n) { FILE *f = fopen(hm(p), "wb"); fwrite(d, 1, n, f); fclose(f); }
static int same(const char *p, const u8 *d, int n) { FILE *f = fopen(hm(p), "rb"); if (!f) return 0; u8 *b = malloc(n + 1); int r = fread(b, 1, n + 1, f); fclose(f); r = r == n && !memcmp(b, d, n); free(b); return r; }
static int has(const char *p) { return !access(hm(p), 0); }
static char dir[64], L[128], O[128], N[128], x[200], man[8000], sig[65];
static u8 *l0, *l1, *o0, *o1, *n1;
enum { LN0 = 900001, LN1 = 700123, ON = 300000, NN = 145076 };
static void serve(const char *ver) {
    char h[3][65]; sha256_buffer(l1, LN1, h[0]); sha256_buffer(o1, ON, h[1]); sha256_buffer(n1, NN, h[2]);
    int n = snprintf(man, sizeof man, "ps2hub-update 1\nversao = %s\narquivo = launcher.elf launcher.elf %d %s\nse-existir = RIPTOPL.ELF SYS-LOAD/opl/RIPTOPL.ELF %d %s\n"
        "se-existir = neutrino.elf SYS-LOAD/neutrino/neutrino.elf %d %s\nnovidades:\nMUDADO\n- Edição nova\n", ver, LN1, h[0], ON, h[1], NN, h[2]);
    sha256_buffer(man, n, sig);
    memset(www, 0, sizeof www);
    struct { const char *n; void *d; int l; } w[] = { {"update.txt", man, n}, {"update.sig", sig, 64}, {"launcher.elf", l1, LN1}, {"RIPTOPL.ELF", o1, ON}, {"neutrino.elf", n1, NN} };
    for (int i = 0; i < 5; i++) { strcpy(www[i].name, w[i].n); www[i].d = w[i].d; www[i].n = w[i].l; }
}
/* HUB antigo com o OPL antigo; o neutrino.elf ja e o novo; sem mexer no launcher.ini */
static void reset(const char *home) {
    system("rm -rf /tmp/d; mkdir -p /tmp/d/mass0/SYS-LOAD/opl /tmp/d/mass0/SYS-LOAD/neutrino /tmp/d/mass0/PS2HUB/SYS-LOAD/opl /tmp/d/mass0/PS2HUB/SYS-LOAD/neutrino /tmp/d/mmce0/SYS-LOAD/opl /tmp/d/mmce0/SYS-LOAD/neutrino");
    snprintf(dir, 64, "%s", home); snprintf(g_boot_path, 256, "%s/HUB2.ELF", home);
    snprintf(L, 128, "%s/HUB2.ELF", home); snprintf(O, 128, "%s/SYS-LOAD/opl/RIPTOPL.ELF", home); snprintf(N, 128, "%s/SYS-LOAD/neutrino/neutrino.elf", home);
    put(L, l0, LN0); put(O, o0, ON); put(N, n1, NN);
    budget = -1; ren_fail = -1; corrupt_path = 0; wr_fail_final = 0; cancel_at = 0; gets_n = 0; serve("9.9");
}
static const char *P(const char *base, const char *e) { snprintf(x, 200, "%s%s", base, e); return x; }
static void check(void) { update_check_start(); update_status(&st); }
static void inst(void) { check(); update_install_start(); update_status(&st); }
static void intact(const char *what) {
    OK(st.state == UPD_ERROR, "%s: devia dar erro (%d)", what, st.state); OK(st.error[0], "%s: sem mensagem", what);
    OK(same(L, l0, LN0), "%s: launcher antigo mudou", what); OK(same(O, o0, ON), "%s: OPL antigo mudou", what);
    OK(!has(P(L, ".new")) && !has(P(O, ".new")), "%s: sobrou .new", what);
}
/* O estado "instalada" bloqueia novas buscas de proposito; cada caso de sucesso roda num processo */
static void caso_ok(const char *h) {
    reset(h); inst();
    OK(st.state == UPD_DONE, "instalar (%d)", st.state); OK(same(L, l1, LN1), "launcher novo"); OK(same(O, o1, ON), "OPL novo");
    OK(same(P(L, ".old"), l0, LN0), "copia do launcher antigo"); OK(!has(P(O, ".old")), "OPL.old devia sair"); OK(!has(P(L, ".new")), ".new sobrou");
    OK(gets_n == 4, "o neutrino igual nao se baixa (%d pedidos)", gets_n); OK(st.files == 2, "files %d", st.files);
}
static void caso_sem_opl(const char *h) {
    reset(h); remove(hm(O)); put(P(L, ".old"), l0, 100); put(P(L, ".new"), l0, 50); inst();
    OK(st.state == UPD_DONE && same(L, l1, LN1), "sem OPL"); OK(!has(O), "OPL apagado voltou"); OK(same(P(L, ".old"), l0, LN0), ".old velho trocado");
}
static void caso_retry(const char *h) { /* MMCE: a primeira gravacao final falha, a segunda vale */
    reset(h); remove(hm(O)); wr_fail_final = 1; inst(); OK(st.state == UPD_DONE && same(L, l1, LN1), "segunda tentativa");
}
static int cheio;
static void caso_cheio(const char *h) { /* espaco acaba no meio da troca: o HUB tem de estar inteiro, novo ou antigo */
    reset(h); budget = cheio; inst(); int novo = same(L, l1, LN1) && same(O, o1, ON), velho = same(L, l0, LN0) && same(O, o0, ON);
    OK(st.state == UPD_DONE ? novo : velho || strstr(st.error, "copie de novo"), "disco cheio em %d: estado %d", cheio, st.state);
    if (!novo && !velho) printf("  cheio em %d: %s; .old inteiro: %d\n", cheio, st.error, same(P(L, ".old"), l0, LN0) || same(P(O, ".old"), o0, ON));
}
static void run(void (*f)(const char *), const char *h) {
    fflush(stdout); int p = fork(), s; if (!p) { fails = total = 0; f(h); if (bad_lock) { printf("FALHA trava %d\n", bad_lock); fails++; } printf("%s %d conferencias, %d falhas\n", h, total, fails); fflush(stdout); _exit(fails > 0); }
    waitpid(p, &s, 0); total++; if (s) fails++;
}
int main(void) {
    l0 = mk(LN0, 1); l1 = mk(LN1, 2); o0 = mk(ON, 3); o1 = mk(ON, 4); n1 = mk(NN, 5);
    OK(upd_newer("2.1", "2.0") && upd_newer("2.0.10", "2.0.9") && upd_newer("v3", "2.9.9") && upd_newer("2.0", "1.0.95-dev.217"), "mais nova");
    OK(!upd_newer("2.0", "2.0-dev.3") && !upd_newer("2.0", "2.0.0") && !upd_newer("1.0.92", "2.0") && !upd_newer("lixo", "1"), "nao e mais nova");
    static UpdManifest m; reset("mass0:"); serve("9.9");
    OK(upd_parse(man, &m) && m.n == 3 && !strcmp(m.notes, "MUDADO\n- Edição nova\n") && m.f[1].only_if_exists, "ler a lista");
#define H64 "88d0391f0b9e8c4edd72ff5d30630e21e8e2c86ee20578aa45323c3c0cdd07d6"
    const char *ruins[] = { "ps2hub-update 2\nversao = 9\narquivo = a a 10 " H64 "\n", "ps2hub-update 1\nversao = 9\narquivo = a ../a 10 " H64 "\n", "ps2hub-update 1\nversao = 9\narquivo = a mc0:/a 10 " H64 "\n",
        "ps2hub-update 1\nversao = 9\narquivo = a /a 10 " H64 "\n", "ps2hub-update 1\nversao = 9\narquivo = a a -1 " H64 "\n", "ps2hub-update 1\nversao = 9\narquivo = a a 10 abc\n", "ps2hub-update 1\nversao = 9\n", "" };
    for (int i = 0; i < 8; i++) OK(!upd_parse(ruins[i], &m), "lista ruim %d aceita", i);
    static char big[20000]; int k = sprintf(big, "ps2hub-update 1\nversao = 9\narquivo = a a 10 " H64 "\nnovidades:\nx"); while (k < 15000) k += sprintf(big + k, "ç");
    OK(upd_parse(big, &m) && strlen(m.notes) < UPD_NOTES_MAX && strlen(m.notes) % 2 == 1, "novidades compridas cortam letra (%d)", (int)strlen(m.notes));

    const char *homes[] = { "mass0:/PS2HUB", "mass0:", "mmce0:" };
    for (int h = 0; h < 3; h++) {
        const char *H = homes[h];
        #define R() reset(H)
        R(); serve("0.0"); check(); OK(st.state == UPD_NONE && !update_should_tell(), "mesma versao");
        R(); www[0].status = 404; check(); OK(st.state == UPD_NONE, "release sem update.txt");
        R(); www[0].status = HTTP_ERR_DNS; check(); OK(st.state == UPD_ERROR, "sem internet");
        R(); man[60] ^= 1; check(); OK(st.state == UPD_ERROR && strstr(st.error, "Assinatura"), "texto mexido");
        R(); www[1].status = 404; check(); OK(st.state == UPD_ERROR, "sem assinatura");
        R(); check(); OK(st.state == UPD_AVAILABLE && update_should_tell(), "ha nova"); strcpy(cfg.update_skip, "9.9"); OK(!update_should_tell(), "pulada"); cfg.update_skip[0] = 0;
        R(); www[2].cut = 1000; inst(); intact("arquivo cortado");
        R(); www[2].flip = 1; inst(); intact("arquivo trocado");
        R(); www[3].status = 404; inst(); intact("OPL faltando");
        R(); www[2].status = HTTP_ERR_TIMEOUT; inst(); intact("rede caiu");
        R(); cancel_at = 100000; inst(); intact("cancelada");
        R(); budget = 400000; inst(); intact("disco cheio");
        R(); budget = LN1 + 1000; inst(); intact("disco cheio no segundo");
        R(); corrupt_path = 1; inst(); intact("gravou errado");
        if (h < 2) for (int r = 0; r < 4; r++) { R(); ren_fail = r; inst(); intact("renomear falhou"); }
        else for (cheio = LN1 + ON + 1000; cheio < 2 * (LN1 + ON) + LN0 + 400000; cheio += 150000) run(caso_cheio, H);
        if (h == 2) { R(); wr_fail_final = 2; inst(); intact("MMCE: as duas gravacoes falham"); }
        R(); remove(hm(L)); inst(); OK(st.state == UPD_ERROR && strstr(st.error, "arquivo do HUB"), "HUB noutra unidade");
        R(); strcpy(g_boot_path, "host:launcher.elf"); inst(); OK(st.state == UPD_ERROR, "aberto de host:");
        run(caso_ok, H); run(caso_sem_opl, H); if (h == 2) run(caso_retry, H);
    }
    OK(!bad_lock, "trava do SIO2 ou bloco grande: %d", bad_lock);
    printf("%d testes, %d falhas\n", total, fails);
    return fails > 0;
}
