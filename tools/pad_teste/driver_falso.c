/* O driver ds34usb do HUB inteiro, ligado a um dongle de mentira igual ao 20BC:5500 lido no PC (leitura_20BC.txt): tres
 * interfaces HID, uma rodada de relatorios em todas a cada 16 ms. trava=1: so manda a proxima rodada depois que as tres
 * foram lidas (o que os numeros iguais da leitura sugerem). Tempo em ms simulados. */
#include DRIVER
#include <stdio.h>
#include <stdlib.h>

static u8 dev_desc[18] = {18, 1, 0x10, 1, 0, 0, 0, 64, 0xBC, 0x20, 0x00, 0x55, 0, 1, 1, 2, 0, 1};
static u8 cfg_desc[] = {9, 2, 84, 0, 3, 1, 0, 0x80, 50,
    9, 4, 0, 0, 1, 3, 0, 0, 0,  9, 0x21, 0x10, 1, 0, 1, 0x22, 100, 0,  7, 5, 0x81, 3, 64, 0, 10,
    9, 4, 1, 0, 1, 3, 0, 0, 0,  9, 0x21, 0x10, 1, 0, 1, 0x22, 100, 0,  7, 5, 0x82, 3, 64, 0, 10,
    9, 4, 2, 0, 1, 3, 0, 0, 0,  9, 0x21, 0x10, 1, 0, 1, 0x22, 50, 0,  7, 5, 0x83, 3, 64, 0, 10};
static struct { int aberto; void *buf; int len; sceUsbdDoneCallback cb; void *arg; } ep[8]; /* 0 controle, 1..3 entradas */
static int sem[32], nsem, alarme = -1, agora, trava, cheio[4], cmd;
static void *alarme_arg;
static u8 pad_rep[9] = {0, 0, 0x0F, 0x80, 0x80, 0x80, 0x80, 0, 0};
static const u8 vazio[9] = {0, 0, 0x0F, 0x80, 0x80, 0x80, 0x80, 0, 0}, midia[3] = {2, 0, 0};

static void tick(void)
{
    agora++;
    if (alarme >= 0 && agora >= alarme) { alarme = -1; timeout(alarme_arg); }
    if (ep[0].cb) { sceUsbdDoneCallback c = ep[0].cb; ep[0].cb = NULL; c(0, 0, ep[0].arg); }
    if (agora % 16 == 0 && (!trava || !(cheio[1] | cheio[2] | cheio[3])))
        cheio[1] = cheio[2] = cheio[3] = 1;
    for (int i = 1; i < 4; i++)
        if (cheio[i] && ep[i].aberto && ep[i].buf) {
            const u8 *r = i == 1 ? pad_rep : i == 2 ? vazio : midia;
            int n = i == 3 ? 3 : 9;
            memcpy(ep[i].buf, r, n);
            ep[i].buf = NULL; cheio[i] = 0;
            ep[i].cb(0, n, ep[i].arg);
        }
}

int CreateMutex(int v) { sem[++nsem] = v; return nsem; }
int WaitSema(int s) { int g = 0; while (!sem[s]) { tick(); if (++g > 100000) { printf("driver preso\n"); exit(3); } } sem[s] = 0; return 0; }
int PollSema(int s) { if (!sem[s]) return -1; sem[s] = 0; return 0; }
int SignalSema(int s) { sem[s] = 1; return 0; }
int iSignalSema(int s) { return SignalSema(s); }
int SetAlarm(iop_sys_clock_t *c, unsigned (*f)(void *), void *a) { alarme = agora + 5; alarme_arg = a; return 0; }
int CancelAlarm(unsigned (*f)(void *), void *a) { alarme = -1; return 0; }
int DelayThread(int us) { return 0; }
int CreateThread(iop_thread_t *t) { return 1; }
int StartThread(int t, void *a) { return 0; }
int GetThreadId(void) { return 1; }
void SifInitRpc(int a) {} void SifSetRpcQueue(void *a, int b) {} void SifRpcLoop(void *a) {}
void SifRegisterRpc(void *a, int b, void *c, void *d, void *e, void *f, void *g) {}
#undef mips_memcpy
#undef mips_memset
void mips_memcpy(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
void mips_memset(void *d, int c, unsigned n) { memset(d, c, n); }

static sceUsbdLddOps *ldd;
static int ligado = 1; /* dongle na porta USB */
static void falso_conecta(void) { if (ldd && ldd->probe(1)) ldd->connect(1); }
int sceUsbdRegisterLdd(sceUsbdLddOps *d) { ldd = d; if (ligado) falso_conecta(); return 0; }
int sceUsbdUnregisterLdd(sceUsbdLddOps *d) { return 0; }
void *sceUsbdScanStaticDescriptor(int dev, void *p, u8 type)
{
    if (type == USB_DT_DEVICE) return dev_desc;
    if (type == USB_DT_CONFIG) return cfg_desc;
    u8 *q = (p == NULL || p == dev_desc) ? cfg_desc : (u8 *)p + *(u8 *)p;
    for (; q < cfg_desc + sizeof(cfg_desc); q += q[0]) if (q[1] == type) return q;
    return NULL;
}
int sceUsbdOpenPipe(int dev, UsbEndpointDescriptor *e) { int i = e ? (e->bEndpointAddress & 7) : 0; ep[i].aberto = 1; ep[i].buf = NULL; return i; }
int sceUsbdOpenPipeAligned(int dev, UsbEndpointDescriptor *e) { return sceUsbdOpenPipe(dev, e); }
int sceUsbdClosePipe(int i)
{
    void *b = ep[i].buf;
    ep[i].aberto = 0; ep[i].buf = NULL;
    if (i && b) ep[i].cb(USB_RC_ABORTED, 0, ep[i].arg);
    return 0;
}
int sceUsbdTransferPipe(int i, void *d, u32 n, void *opt, sceUsbdDoneCallback cb, void *arg)
{
    if (i < 0 || !ep[i].aberto) return USB_RC_BADPIPE;
    if (i && ep[i].buf) return USB_RC_BUSY;
    if (i) ep[i].buf = d;
    ep[i].cb = cb; ep[i].arg = arg; ep[i].len = n;
    return 0;
}

#ifdef JOGO /* driver do jogo (modules/pademu), usado por teste_jogo.c */
void falso_inicio(int t, int com_dongle) { trava = t; ligado = com_dongle; }
void falso_poe(void) { ligado = 1; falso_conecta(); }
void falso_tira(void) { ligado = 0; for (int i = 1; i < 4; i++) cheio[i] = 0; ldd->disconnect(1); }
void falso_passa(int ms) { while (ms-- > 0) tick(); }
void falso_pad(const u8 *r) { memcpy(pad_rep, r, 9); }
#else
void falso_liga(int t)
{
    static u8 bloco[256];
    trava = t; agora = 0;
    _start(0, NULL);
    bloco[0] = 1; /* mapeador aberto */
    ds34usb_set_profiles(bloco);
}
void falso_quadro(void) { u8 d[18]; ds34usb_get_data((char *)d, 18, 0); int f = agora + 16 - agora % 16; while (agora < f) tick(); }
void falso_raw(int port, u8 *out) { ds34usb_get_raw(out, port); }
void falso_pad(const u8 *r) { memcpy(pad_rep, r, 9); }
void falso_fecha(void) { static u8 b[256]; ds34usb_set_profiles(b); for (int i = 0; i < 50; i++) tick(); }
#endif
