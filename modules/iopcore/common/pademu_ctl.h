#ifndef PADEMU_CTL_H
#define PADEMU_CTL_H

/* RIPPS2 build 165 (the user, 11/11: "in game menu gains Controllers submenu to map on the fly/test"): the in-game menu's
   CONTROLLERS page and PADEMU. ee_core calls CDVDFSV's in-game RPC server (0x80000598) with PADEMU_CTL_RPC_FNO and this
   block; CDVDFSV finds PADEMU's export table by name at that moment (PADEMU loads after it, so it cannot import it) and
   calls export PADEMU_CTL_EXPORT, pademu_control(block). No PADEMU (the game runs without the pad emulator): ok stays 0.
   Plain C types: built for the EE, the IOP and the PC (host tests). 48 bytes, a multiple of 16 for the SIF. */

#define PADEMU_CTL_RPC_FNO 0x165
#define PADEMU_CTL_EXPORT  5 // after _start, _retonly, _exit, _retonly, pademu_hookSio2man

#define PADEMU_CTL_GET 1 // fill the block: the ports, the map
#define PADEMU_CTL_SET 2 // take map[] and mapOn (0: the map off, the pads as they are)

#define PADEMU_CTL_MAGIC 0x50 // 'P'
#define PADEMU_CTL_BUTTONS 16 // PAD_B_COUNT: DS2 bit order (0 select ... 15 square)
#define PADEMU_CTL_ITSELF  0xFF
#define PADEMU_CTL_NOTHING 0xFE

// what is on a port, as PADEMU sees it
enum { PCTL_NONE = 0, PCTL_DS3, PCTL_DS4, PCTL_GUITAR_GH, PCTL_GUITAR_RB, PCTL_SHANWAN, PCTL_GENERIC, PCTL_BT };

typedef struct
{
    unsigned char kind;  // PCTL_*
    unsigned char ready; // 1: connected and running
    unsigned short vid, pid;
    unsigned short rsv;
} pademu_ctl_port_t; // 8 bytes

typedef struct
{
    unsigned char magic; // PADEMU_CTL_MAGIC
    unsigned char op;    // PADEMU_CTL_GET / _SET
    unsigned char ok;    // out: 1 when PADEMU answered
    unsigned char mapOn; // the game map applies
    unsigned char ports; // in the answer: bit 0 port 1, bit 1 port 2: ports PADEMU emulates
    unsigned char rsv[3];
    unsigned char map[PADEMU_CTL_BUTTONS]; // for DS2 button n, the one the game gets (ITSELF, NOTHING, or 0-15)
    pademu_ctl_port_t port[2];
    unsigned char pad[8];
} __attribute__((aligned(16))) pademu_ctl_t;

#endif
