/* RIPPS2 MMCE return. PIO transport adapted from ps2-mmce/mmceman
 * de28936fdf45fe445554cfa0b8f058b05fa8212f, MIT, Copyright 2024 MMCE Authors.
 * See LICENSE. Register definitions retain their PS2SDK AFL-2.0 notice. */
#ifndef MMCE_IGR_HOST_TEST
#include <tamtypes.h>
#include <irx.h>
#include <loadcore.h>
#include "sio2regs.h"
static inline void delay_us(int us)
{
    for (int i = 0; i < us; i++) {
        for (int j = 0; j < 36; j++) {
            asm volatile("nop");
        }
    }
}

static int mmce_sio2_tx_rx_pio(int port, u8 tx_size, u8 rx_size, u8 *tx_buf, u8 *rx_buf)
{
    //Reset SIO2 + FIFO pointers, disable interrupts
    inl_sio2_ctrl_set(0xBC);

    //Add transfer to queue
    inl_sio2_regN_set(0,
                        TR_CTRL_PORT_NR(port)       |
                        TR_CTRL_PAUSE(0)            |
                        TR_CTRL_TX_MODE_PIO_DMA(0)  |
                        TR_CTRL_RX_MODE_PIO_DMA(0)  |
                        TR_CTRL_NORMAL_TR(1)        |
                        TR_CTRL_SPECIAL_TR(0)       |
                        TR_CTRL_BAUD_DIV(0)         |
                        TR_CTRL_WAIT_ACK_FOREVER(0) |
                        TR_CTRL_TX_DATA_SZ(tx_size) |
                        TR_CTRL_RX_DATA_SZ(rx_size));

    inl_sio2_regN_set(1, 0);

    //Copy data to TX FIFO
    for (int i = 0; i < tx_size; i++) {
        inl_sio2_data_out(tx_buf[i]);
    }

    //Start transfer
    inl_sio2_ctrl_set(0xB1);

    // A missing/stuck card must not hang IGR indefinitely.
    int polls = 200000;
    while ((inl_sio2_stat6c_get() & (1 << 12)) == 0) {
        if (--polls == 0)
            return -1;
        //Polling stat6c too frequently on FATs can cause the SIO2 freeze
        delay_us(5);
    }

    //Timeout detected
    if ((inl_sio2_stat6c_get() & 0x8000) != 0)
        return -1;

    //Copy data out of RX FIFO
    for (int i = 0; i < rx_size; i++) {
        rx_buf[i] = inl_sio2_data_in();
    }

    return 0;
}

#endif

static int command(int port, u8 *tx, int txlen, u8 *rx, int rxlen)
{
    return mmce_sio2_tx_rx_pio(port, txlen, rxlen, tx, rx) < 0 || rx[1] != 0xaa ? -1 : 0;
}

// Wait at least two seconds for a deferred switch to start; then require
// a full second of valid idle replies. Errors never count as "not busy".
static int settle(int port)
{
    u8 tx[3] = {0x8b, 2, 0xff}, rx[6];
    int i, idle = 0;
    for (i = 0; i < 120; i++) {
        delay_us(500000);
        if (command(port, tx, sizeof(tx), rx, sizeof(rx)) == 0 && rx[3] == 0 && !(rx[4] & 1)) {
            if (++idle >= 2 && i >= 3)
                return 0;
        } else
            idle = 0;
    }
    return -1;
}

static int hex4(const char *p)
{
    int n = 0, i, digit;
    for (i = 0; i < 4; i++) {
        digit = p[i] >= '0' && p[i] <= '9' ? p[i] - '0' :
                p[i] >= 'a' && p[i] <= 'f' ? p[i] - 'a' + 10 : -1;
        if (digit < 0)
            return -1;
        n = (n << 4) | digit;
    }
    return n;
}

static int restore(int port, const char *record)
{
    int card = hex4(record + 1), channel = hex4(record + 5);
    u8 rx[2];
    u8 tx[8] = {0x8b, 4, 0xff, 0, 0, 0, 0, 0xff};
    u8 ch[7] = {0x8b, 6, 0xff, 0, 0, 0, 0xff};
    if (record[0] == '0')
        return 0;
    if (card < 0 || channel < 0 || (record[0] != '1' && record[0] != '2'))
        return -1;
    if (record[0] == '2' && (card == 0 || card == 0xffff || channel == 0))
        return -1;
    tx[3] = record[0] == '1';
    tx[5] = card >> 8;
    tx[6] = card;
    if (command(port, tx, sizeof(tx), rx, sizeof(rx)) < 0 || settle(port) < 0)
        return -1;
    if (record[0] == '1')
        return 0; // boot card chooses its own channel
    // Use baseline 0x4 + 0x6, not the optional newer combined 0xA command.
    // SET_CARD resets the channel, so it must settle BEFORE SET_CHANNEL.
    ch[4] = channel >> 8;
    ch[5] = channel;
    return command(port, ch, sizeof(ch), rx, sizeof(rx)) < 0 ? -1 : settle(port);
}

#ifndef MMCE_IGR_HOST_TEST
int _start(int argc, char *argv[])
{
    u32 state, ctrl1, ctrl2;
    int i;
    if (argc < 2 || argv[1] == 0)
        return MODULE_NO_RESIDENT_END;
    // Validate the whole fixed-size string before indexing either record.
    for (i = 0; i < 19 && argv[1][i]; i++) {}
    if (i != 19 || argv[1][19] != 0 || argv[1][0] != 'R')
        return MODULE_NO_RESIDENT_END;
    state = inl_sio2_ctrl_get();
    for (i = 0; i < 2; i++) {
        if (argv[1][1 + i * 9] == '0')
            continue;
        ctrl1 = inl_sio2_portN_ctrl1_get(i + 2);
        ctrl2 = inl_sio2_portN_ctrl2_get(i + 2);
        inl_sio2_portN_ctrl1_set(i + 2, PCTRL0_ATT_LOW_PER(5) | PCTRL0_BAUD0_DIV(2) | PCTRL0_BAUD1_DIV(0xff));
        inl_sio2_portN_ctrl2_set(i + 2, PCTRL1_ACK_TIMEOUT_AFTER(0xffff) | PCTRL1_WAIT_CYCLES_AFTER_ACK_LOW(5));
        restore(i + 2, argv[1] + 1 + i * 9);
        inl_sio2_portN_ctrl1_set(i + 2, ctrl1);
        inl_sio2_portN_ctrl2_set(i + 2, ctrl2);
    }
    inl_sio2_ctrl_set(state | 0xc);
    return MODULE_NO_RESIDENT_END;
}
#endif
