#include "input/pad.h"
#include "util/log.h"

#include <kernel.h>
#include <libpad.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <string.h>

static char s_pad_buf[256] __attribute__((aligned(64)));
static uint32_t s_held;
static uint32_t s_pressed;
static int s_ready;

int pad_init(void)
{
    padInit(0);
    if (padPortOpen(0, 0, s_pad_buf) == 0) {
        log_error("padPortOpen falhou");
        s_ready = 0;
        return -1;
    }

    s_ready = 1;
    log_info("Pad porta 0 aberto");
    return 0;
}

void pad_shutdown(void)
{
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
    uint32_t raw;
    int state;
    int n;

    s_pressed = 0;
    if (!s_ready)
        return;

    state = padGetState(0, 0);
    if (state != PAD_STATE_STABLE && state != PAD_STATE_FINDCTP1)
        return;

    n = padRead(0, 0, &btn);
    if (n == 0)
        return;

    raw = 0xffffu ^ btn.btns;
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
