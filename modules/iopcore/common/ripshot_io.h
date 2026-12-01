/*
  ripshot_io.h RIPSHOT's roll I/O between ee_core and CDVDMAN (RIPPS2 build 108)

  While the game is paused under the in-game menu, ee_core cannot use SIF RPC: the game owns the SIF command
  table, so a reply would land in the game's handlers. So the roll is read and written over plain SIF DMA:

  - At every IOP reset ee_core still drives the SIF (iopmgr.c ResetIopSpecial), and there it calls the IGR RPC
    (0x80000598) once with RIPSHOT_RPC_FNO and the EE address of its rs_ack_t. CDVDMAN starts a small thread and
    answers with the IOP address of its rs_req_t.
  - In the menu, ee_core DMAs a request into that rs_req_t. The IOP buffer RS_OP_BEGIN returns is the staging
    area both ways, so the EE never needs more than a line of its own: it DMAs lines into the buffer and asks for
    a WRITE, or asks for a READ and then SENDs lines back out of it. The thread sees seq move, does it (a SEND
    DMAs to ee_data), then DMAs its rs_ack_t.
  - The same thread silences the SPU2 while the in-game menu is open (RS_OP_HUSH / RS_OP_WAKE), so ee_core links
    the mailbox for every game CDVDMAN serves with In-Game Menu on, not only for RIPSHOT.
  - seq is each struct's LAST word: a SIF DMA writes in address order, so a new seq means the rest has landed.

  WRITE and READ: offset and size in bytes of the roll, whole sectors of its drive, at most RIPSHOT_IOP_BUF.
  SEND: offset and size in the buffer, multiples of 16 (a SIF DMA moves quadwords).
*/

#ifndef RIPSHOT_IO_H
#define RIPSHOT_IO_H

#define RIPSHOT_RPC_FNO   2
#define CDSC_RIPSHOT_INIT 0xFFFFFFEE // param: the EE address of rs_ack_t; returns the IOP address of rs_req_t
#define RIPSHOT_IOP_BUF   8192

enum {
    RS_OP_BEGIN = 1, // take the IOP buffer (result: its address in iop_buf), poll quickly until END
    RS_OP_WRITE,     // the buffer's first size bytes to the roll at offset
    RS_OP_READ,      // size bytes of the roll at offset into the buffer
    RS_OP_SEND,      // size bytes of the buffer from offset to ee_data
    RS_OP_END,       // give the buffer back
    RS_OP_HUSH,      // the menu opened: the SPU2's master volumes to 0 and every voice held (pitch 0), all saved
    RS_OP_WAKE,      // RESUME: the voices' pitches back (where the game did not set a new one), then the volumes
};

typedef struct
{
    u32 op, offset, size, ee_data;
    u32 pad[3];
    u32 seq;
} __attribute__((aligned(16))) rs_req_t;

typedef struct
{
    u32 iop_buf;    // RS_OP_BEGIN's buffer, 0 when none
    u32 roll_bytes; // the roll's size, 0 when this launch has none
    s32 result;     // bytes moved, or < 0
    u32 seq;        // the request answered
} __attribute__((aligned(16))) rs_ack_t;

#endif
