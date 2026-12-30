/* Modelo do canal SIF0 no PC: as duas rotinas da interrupcao, copiadas na forma do PS2SDK (sifcmd.c e
 * netman/rpc_server.c), com e sem a protecao de src/net/sif0_guard.c. Nao prova nada sobre o console. */
#include <stdio.h>
#include <stdlib.h>
typedef int s32;
#define DMAC_SIF0 5
#define SIF0_GUARD_TESTE
static int ligado, pendente;
#define SIF0_LIGADO() ligado
#define SIF0_ESPERANDO() pendente

static int resposta, quadro;                      /* o que ainda nao foi lido */
static int por_cima, no_meio, religou, lidas;     /* defeitos e contagem */
static s32 (*fila[4])(s32); static int nfila;
static int protegido, atraso;

s32 __real_AddDmacHandler(s32 c, s32 (*h)(s32), s32 next)
{
    (void)c;
    if (next == 0) { for (int i = nfila; i; i--) fila[i] = fila[i - 1]; fila[0] = h; }
    else fila[nfila] = h;
    return ++nfila;
}
void __real_isceSifSetDChain(void)
{
    if (ligado) no_meio++;        /* religado durante uma transferencia */
    if (resposta) por_cima++;     /* o IOP pode gravar em cima da resposta */
    ligado = 1; religou++;
}
#include "../../src/net/sif0_guard.c"

static void religar(void) { if (protegido) __wrap_isceSifSetDChain(); else __real_isceSifSetDChain(); }
int _SifCmdIntHandler(int c)
{
    (void)c;
    if (resposta) {
        resposta = 0; lidas++; religar();
        if (atraso) { ligado = 0; pendente = 1; } /* outra transferencia acaba antes da rotina da rede */
    }
    return 0;
}
static s32 rede(s32 c) { (void)c; if (quadro) religar(); return 0; }
static s32 outra(s32 c) { (void)c; return 0; }

static int erros;
static void ok(int v, const char *s) { printf("%s %s\n", v ? "ok   " : "FALHA", s); erros += !v; }
static void interrupcao(int r, int q)
{
    ligado = 0; pendente = 0; resposta = r; quadro = q; por_cima = no_meio = religou = lidas = 0;
    for (int i = 0; i < nfila; i++) fila[i](DMAC_SIF0);
}
static void montar(int p)
{
    nfila = 0; protegido = p; atraso = 0;
    s32 (*add)(s32, s32 (*)(s32), s32) = p ? __wrap_AddDmacHandler : __real_AddDmacHandler;
    add(DMAC_SIF0, _SifCmdIntHandler, 0);
    add(DMAC_SIF0, rede, 0);
}
int main(void)
{
    montar(0); interrupcao(1, 1);
    ok(por_cima == 1 && no_meio == 1, "sem protecao: o modelo mostra os dois defeitos");
    montar(1);
    ok(fila[0] == _SifCmdIntHandler && fila[1] == rede_por_ultimo, "respostas primeiro, rede por ultimo");
    interrupcao(1, 1);
    ok(!por_cima && !no_meio && lidas == 1 && ligado, "resposta e quadro juntos: canal religado uma vez");
    ok(sif0_guard_count() == 1, "o encontro foi contado");
    interrupcao(0, 1);
    ok(religou == 1 && !no_meio, "so um quadro: a rede religa o canal");
    interrupcao(1, 0);
    ok(religou == 1 && lidas == 1, "so uma resposta: religa como antes");
    interrupcao(0, 0);
    ok(religou == 0, "nada a ler: ninguem religa");
    atraso = 1; interrupcao(1, 1);
    ok(religou == 1 && !ligado && pendente, "outra interrupcao esperando: deixa para ela");
    atraso = 0; interrupcao(1, 1);
    ok(lidas == 1 && ligado && !por_cima, "e a seguinte e lida inteira");
    nfila = 0; __wrap_AddDmacHandler(1, outra, 0);
    ok(fila[0] == outra, "outros canais nao mudam");
    printf("%d falha(s)\n", erros);
    return erros != 0;
}
