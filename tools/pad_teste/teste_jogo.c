/* O modulo do jogo inteiro (modules/pademu: pademu.c + ds34usb.c + padprofile.c) com o dongle 20BC:5500 de mentira. O
 * modulo recebe os argumentos como o ee_core do OPL manda (8 bytes + bloco de 180) e "o jogo" pede o controle a cada
 * 16 ms, como a biblioteca de controles faz. O controle original tambem e de mentira: responde sempre 0x5F nos botoes. */
#include <stdio.h>
#include <stdlib.h>
#include "iop_falso.h"
int RegisterLibraryEntries(void *t);
int SetRebootTimeLibraryHandlingMode(void *t, int m);
int ReleaseLibraryEntries(struct irx_export_table *t);
#include "modules/pademu/pademu.c"
#include "include/padfile.h"

void falso_inicio(int, int); void falso_poe(void); void falso_tira(void); void falso_passa(int); void falso_pad(const u8 *);
struct irx_export_table _exp_pademu;
int RegisterLibraryEntries(void *t) { return 0; }
int SetRebootTimeLibraryHandlingMode(void *t, int m) { return 0; }
void *GetExportTable(char *n, int v) { static int t; return strcmp(n, "loadcore") ? NULL : &t; }
u32 GetExportTableSize(void *t) { return 0; }
void *GetExportEntry(void *t, u32 e) { return NULL; }
void *HookExportEntry(void *t, u32 e, void *f) { return NULL; }
int ReleaseLibraryEntries(struct irx_export_table *t) { return 0; }
void padMacroInit(u32 s) {} /* sem macros */
bool padMacroPerform(struct ds2report *r, bool ps) { return false; }

static int orig; /* pedidos atendidos pelo controle original */
static u8 in[64], out[64];
static int duas; /* o jogo pede as duas portas numa vez so */

static void sio_original(sio2_transfer_data_t *td)
{
    int k = duas ? 2 : 1, n = td->in_size / k;
    for (int p = 0; p < k; p++) {
        u8 *o = td->out + p * n;
        memset(o, 0xFF, n);
        if (td->in[p * n] != 0x01) continue; /* o modulo zerou o pedido: a porta nao responde */
        o[1] = 0x41; o[2] = 0x5A; o[3] = o[4] = 0x5F;
        if (p == 0) orig++;
    }
}

/* Um pedido do jogo. Devolve 'o' (original), 'u' (USB), '-' (porta vazia); b = botoes (bit em 0 = apertado) */
static int pede(u16 *b, u8 *eixos)
{
    sio2_transfer_data_t td;
    int antes = orig, n = duas ? 9 : 9;
    memset(&td, 0, sizeof(td)); memset(in, 0, sizeof(in)); memset(out, 0, sizeof(out));
    in[0] = 0x01; in[1] = 0x42;
    if (duas) { in[9] = 0x01; in[10] = 0x42; }
    td.regdata[0] = 0x40; td.regdata[1] = duas ? 0x41 : 0;
    td.in = in; td.out = out; td.in_size = td.out_size = duas ? 18 : n;
    pademu_hookSio2man(&td, sio_original);
    falso_passa(16);
    *b = out[3] | (out[4] << 8);
    if (eixos) memcpy(eixos, out + 5, 4);
    if (out[2] != 0x5A) return '-';
    return out[3] == 0x5F && orig > antes ? 'o' : 'u';
}

static int espera(int quem, int max)
{
    u16 b;
    for (int i = 0; i < max; i++) if (pede(&b, NULL) == quem) return i;
    return -1;
}

static int falhas;
#define CONFERE(nome, c) do { int ok = (c); printf("  %-58s %s\n", nome, ok ? "ok" : "FALHOU"); falhas += !ok; } while (0)

int main(int argc, char **argv)
{
    int trava = atoi(argv[1]);
    char txt[4096], err[96], args[8 + PAD_BLOCK_SIZE] = {0}, *av[2] = {"pademu", args};
    pad_def_t def;
    unsigned char mapa[PAD_B_COUNT];
    u16 b;
    u8 e[4];
    duas = atoi(argv[2]);

    FILE *f = fopen(argv[3], "rb");
    int n = fread(txt, 1, sizeof(txt), f);
    if (padDefParse(txt, n, 0x20BC, 0x5500, &def, err, sizeof(err))) { printf("perfil: %s\n", err); return 2; }
    memset(mapa, PAD_REMAP_SAME, sizeof(mapa));
    padBlockPack(&def, 1, mapa, (unsigned char *)args + 8);
    int cfg = (256 >> 8) | (1 << 19); /* $PadEmuSettings=256 do HUB, como o OPL e o ee_core entregam */
    memcpy(args, &cfg, 4);

    falso_inicio(trava, 0);
    if (_start(2, av) != 0) { printf("modulo nao ficou\n"); return 2; }

    int so_orig = 1;
    for (int i = 0; i < 100; i++) so_orig &= pede(&b, NULL) == 'o';
    CONFERE("sem dongle: controle original segue na porta 1", so_orig);

    falso_poe();
    int t = espera('u', 200);
    CONFERE("dongle ligado: assume a porta 1", t > 0);

    /* botoes: bit do relatorio (medido no PC) -> bit do DualShock 2 */
    static const struct { const char *n; int byte, bit; u16 ds2; } B[] = {
        {"X", 0, 0, 0x4000}, {"bola", 0, 1, 0x2000}, {"quadrado", 0, 3, 0x8000}, {"triangulo", 0, 4, 0x1000},
        {"L1", 0, 6, 0x0400}, {"R1", 0, 7, 0x0800}, {"L2", 1, 0, 0x0100}, {"R2", 1, 1, 0x0200},
        {"SELECT", 1, 2, 0x0001}, {"START", 1, 3, 0x0008}, {"L3", 1, 5, 0x0002}, {"R3", 1, 6, 0x0004}};
    static const u16 dir[4] = {0x0010, 0x0020, 0x0040, 0x0080}; /* cima, direita, baixo, esquerda */
    int certos = 0;
    for (int i = 0; i < 16; i++) {
        u8 r[9] = {0, 0, 0x0F, 0x80, 0x80, 0x80, 0x80, 0, 0};
        u16 quer = i < 12 ? B[i].ds2 : dir[i - 12], a, s;
        if (i < 12) r[B[i].byte] |= 1 << B[i].bit; else r[2] = (i - 12) * 2;
        falso_pad(r); for (int k = 0; k < 6; k++) pede(&a, NULL);
        r[0] = r[1] = 0; r[2] = 0x0F;
        falso_pad(r); for (int k = 0; k < 6; k++) pede(&s, NULL);
        if (a == (u16)~quer && s == 0xFFFF) certos++;
        else if (i < 12) printf("    %s: veio %04x/%04x\n", B[i].n, a, s);
    }
    printf("  botoes e direcoes certos: %d/16\n", certos);
    falhas += certos != 16;

    u8 r[9] = {0, 0, 0x0F, 0x00, 0xFF, 0xFF, 0x00, 0, 0};
    falso_pad(r); for (int k = 0; k < 6; k++) pede(&b, e);
    CONFERE("alavancas nos extremos", e[2] == 0x00 && e[3] == 0xFF && e[0] == 0xFF && e[1] == 0x00);

    int longo = 1, mortos = 0;
    r[3] = r[4] = r[5] = r[6] = 0x80;
    for (int i = 0; i < 4000; i++) { /* ~1 min de jogo */
        r[0] = (i / 8) & 1; falso_pad(r);
        int q = pede(&b, NULL);
        if (q != 'u') longo = 0;
        if (i % 8 == 7 && b != (r[0] ? 0xBFFF : 0xFFFF)) mortos++;
    }
    CONFERE("um minuto apertando X: nenhum aperto perdido", longo && !mortos);

    falso_tira();
    t = espera('o', 200);
    CONFERE("dongle tirado: controle original volta", t >= 0);
    falso_poe();
    t = espera('u', 200);
    r[0] = 1; falso_pad(r); for (int k = 0; k < 6; k++) pede(&b, NULL);
    CONFERE("dongle posto de novo: volta a responder", t >= 0 && b == 0xBFFF);
    return falhas ? 1 : 0;
}
