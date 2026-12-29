#include "input/pad.h"
#include "input/usb_pad_mgr.h"
#include "util/log.h"

#include <kernel.h>
#include <libpad.h>
#include <unistd.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <string.h>

static char s_pad_buf[256] __attribute__((aligned(64)));
static uint32_t s_held;
static uint32_t s_pressed;
static int s_ready;

/* Toques vindos do celular (HUB Link). Fila de um produtor (thread do servidor) e um consumidor (pad_poll). */
#define REMOTE_Q 16
static volatile uint32_t s_rq[REMOTE_Q];
static volatile unsigned s_rq_head, s_rq_tail; /* head: proximo a gravar; tail: proximo a ler */
static uint32_t s_r_mask;
static int s_r_frames; /* > 0: apertado; 0: solto; -1: um quadro solto antes do proximo */

int pad_inject(uint32_t mask)
{
    unsigned h = s_rq_head;
    if (((h + 1) % REMOTE_Q) == s_rq_tail)
        return 0;
    s_rq[h] = mask;
    s_rq_head = (h + 1) % REMOTE_Q;
    return 1;
}

static uint32_t remote_poll(void)
{
    if (s_r_frames > 0) {
        s_r_frames--;
        if (s_r_frames == 0)
            s_r_frames = -1; /* solta por um quadro: dois toques iguais seguidos contam como dois */
        return s_r_mask;
    }
    if (s_r_frames < 0) {
        s_r_frames = 0;
        return 0;
    }
    if (s_rq_tail != s_rq_head) {
        s_r_mask = s_rq[s_rq_tail];
        s_rq_tail = (s_rq_tail + 1) % REMOTE_Q;
        s_r_frames = 1; /* este quadro + 1 */
        return s_r_mask;
    }
    return 0;
}

int pad_init(void)
{
    padInit(0);
    if (padPortOpen(0, 0, s_pad_buf) == 0) {
        log_error("padPortOpen falhou");
        s_ready = 0;
    } else {
        s_ready = 1;
        log_info("Pad porta 0 aberto");
    }

    usb_pad_mgr_init();
    return s_ready ? 0 : -1;
}

/* Logo apos padPortOpen o controle ainda esta em negociacao (padGetState != STABLE por varios
 * quadros) e padRead nao devolve botoes. Espera ficar pronto (ate max_ms) antes de ler o
 * atalho de boot (SELECT). Sem controle conectado, desiste apos max_ms. */
void pad_wait_ready(int max_ms)
{
    if (!s_ready)
        return;
    for (int waited = 0; waited < max_ms; waited += 20) {
        int state = padGetState(0, 0);
        if (state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1)
            break;
        usleep(20000);
    }
}

void pad_shutdown(void)
{
    usb_pad_mgr_shutdown();
    if (s_ready) {
        padPortClose(0, 0);
        padEnd();
        s_ready = 0;
        log_info("Pad porta 0 desinicializado com sucesso");
    }
}

void pad_poll(void)
{
    struct padButtonStatus btn;
    uint32_t raw = 0;
    int state;
    int n;

    s_pressed = 0;
    if (s_ready) {
        state = padGetState(0, 0);
        if (state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) {
            n = padRead(0, 0, &btn);
            if (n != 0) {
                raw = 0xffffu ^ btn.btns;
            }
        }
    }

    uint32_t usb_raw = 0;
    usb_pad_mgr_poll(&usb_raw);

    raw |= usb_raw;
    raw |= remote_poll();

    s_pressed = raw & ~s_held;
    s_held = raw;
}

int pad_pressed(uint32_t mask)
{
    return (s_pressed & mask) != 0;
}

int pad_held(uint32_t mask)
{
    return (s_held & mask) != 0;
}
