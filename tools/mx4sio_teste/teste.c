/* Cartao SD simulado, byte a byte, para testar spisd_init_card() do driver do MX4SIO no PC.
 * Nao prova o que o cartao de verdade faz: prova o que o driver faz com um cartao que so aceita CMD12 no meio de uma leitura. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mx4sio.h"
#include "spi_sdcard_driver.h"

dma_command_t cmd; int sio2_event_flag;
static int absent, streaming, strict, idle, n12, pos, cn, acmd, busy41;
static uint8_t out[64], pkt[6]; static int oh, ot;
static void push(int b) { out[ot++ % 64] = b; }

static void command(void)
{
    int c = pkt[0] & 0x3F, app = acmd;
    acmd = 0;
    if (c == 12) { n12++; streaming = 0; oh = ot = 0; push(0x7F); push(0x00); for (int i = 0; i < 8; i++) push(0x00); return; }
    if (streaming) { if (c == 0 && !strict) { streaming = 0; idle = 1; oh = ot = 0; push(0xFF); push(1); } return; }
    push(0xFF);
    if (c == 0) { idle = 1; busy41 = 3; push(1); }
    else if (c == 8) { push(1); push(0); push(0); push(1); push(0xAA); }
    else if (c == 55) { acmd = 1; push(idle); }
    else if (c == 41 && app) { if (busy41-- <= 0) idle = 0; push(idle); }
    else if (c == 58) { push(idle); push(0xC0); push(0xFF); push(0x80); push(0); }
    else push(idle | 4);
}
static uint8_t xfer(uint8_t tx)
{
    uint8_t rx = 0xFF;
    if (absent) return rx;
    if (oh != ot) rx = out[oh++ % 64];
    else if (streaming) { int p = pos++ % 560; rx = p < 512 ? rand() : p < 514 ? rand() : p == 559 ? 0xFE : 0xFF; }
    if (cn || (tx & 0xC0) == 0x40) { pkt[cn++] = tx; if (cn == 6) { cn = 0; command(); } }
    return rx;
}
uint8_t mx_sio2_write_byte(uint8_t b) { return xfer(b); }
uint8_t mx_sio2_write_dummy(void) { return xfer(0xFF); }
void mx_sio2_tx_pio(uint8_t *b, uint32_t n) { while (n--) xfer(*b++); }
void mx_sio2_rx_pio(uint8_t *b, uint32_t n) { while (n--) *b++ = xfer(0xFF); }
uint8_t mx_sio2_wait_equal(uint8_t v, uint32_t n) { while (n--) if (xfer(0xFF) == v) return 0; return 1; }
uint8_t mx_sio2_wait_not_equal(uint8_t v, uint32_t n) { uint8_t r = v; while (n-- && r == v) r = xfer(0xFF); return r; }
void mx_sio2_lock(uint8_t t) {} void mx_sio2_unlock(uint8_t t) {} void mx_sio2_set_baud(uint8_t b) {}
void mx_sio2_start_rx_dma(uint8_t *b) {} void mx_sio2_start_tx_dma(uint8_t *b) {}
void reverse_buffer(uint32_t *b, uint32_t c) {}
int WaitEventFlag(int a, u32 b, int c, u32 *d) { return 0; } int ClearEventFlag(int a, u32 b) { return 0; }

static int run(int ab, int st, int sc, int tries)
{
    absent = ab; streaming = st; strict = sc; idle = 0; n12 = cn = acmd = 0; oh = ot = 0; pos = rand() % 560;
    while (tries--) if (spisd_init_card() == SPISD_RESULT_OK) return 1;
    return 0;
}
int main(void)
{
    enum { N = 1000 };
    int cold = 0, cold12 = 0, none = 0, none12 = 0, easy = 0, cut = 0;
    srand(1);
    for (int i = 0; i < N; i++) {
        cold += run(0, 0, 0, 1); cold12 += n12;
        if (i < 50) { none += run(1, 0, 0, 1); none12 += n12; }
        easy += run(0, 1, 0, 3);
        cut += run(0, 1, 1, 3);
    }
    printf("ligado do zero: %d/%d (CMD12 mandados: %d)\n", cold, N, cold12);
    printf("sem cartao, achou: %d/50 (CMD12 mandados: %d)\n", none, none12);
    printf("leitura cortada, cartao aceita CMD0: %d/%d em ate 3 buscas\n", easy, N);
    printf("leitura cortada, cartao so aceita CMD12: %d/%d em ate 3 buscas\n", cut, N);
    return !(cold == N && !cold12 && !none && !none12 && easy == N && cut == N);
}
