/*
  gsm_decode.h - NULD: the pure half of gsm_api.c's breakpoint handler: which access an instruction makes, and where a
  branch goes when the access sits in its delay slot. No hardware here: tools/menu/menutest.c runs it on the host
*/

#ifndef GSM_DECODE_H
#define GSM_DECODE_H

#include "ee_regs.h"

#define GPR(regs, r) (*(s64 *)&(regs)->gpr[r]) // the low 64 bits, signed: all that loads, stores and branches see

typedef struct
{
    u32 size, store, sign; // bytes; 1 = to memory; a load that extends the sign
} gsm_access_t;

// Integer loads and stores. 0: anything else (unaligned halves, FPU, VU0): the caller lets the CPU run it itself
static inline int gsm_access(u32 instr, gsm_access_t *a)
{
    u32 op = instr >> 26;
    a->sign = 0;
    if (op == 0x1e || op == 0x1f) // lq, sq
        a->size = 16, a->store = op & 1;
    else if (op == 0x37 || op == 0x3f) // ld, sd
        a->size = 8, a->store = op == 0x3f;
    else if (op >= 0x20 && op <= 0x2b && (op & 3) != 2) // lb lh lw lbu lhu lwu sb sh sw; not lwl lwr swl
        a->size = (op & 3) == 3 ? 4 : 1 << (op & 3), a->store = (op & 8) != 0, a->sign = !(op & 12);
    else
        return 0;
    return 1;
}

// The uncached address of a register. All 29 bits: without bit 28 a GS register (0x12000000) is no register at all, and
// the game's writes were lost: no video signal
static inline u32 gsm_kseg1(u32 addr) { return (addr & 0x1fffffff) | 0xa0000000; }

static inline u64 gsm_mask(u32 size) { return size >= 8 ? ~0ull : (1ull << size * 8) - 1; }

// The 64-bit register at addr & ~7 after a store of val. A GS register is 64 bits every 16 bytes: of a sq only the low
// half lands in one
static inline u64 gsm_merge(u64 old, u64 val, u32 addr, u32 size)
{
    u32 sh = size >= 8 ? 0 : (addr & 7) * 8;
    return (old & ~(gsm_mask(size) << sh)) | (val & gsm_mask(size)) << sh;
}

static inline s64 gsm_extract(u64 reg, u32 addr, const gsm_access_t *a) // what a load puts in its register
{
    u64 v = a->size >= 8 ? reg : (reg >> (addr & 7) * 8) & gsm_mask(a->size);
    u64 top = a->sign ? 1ull << (a->size * 8 - 1) : 0;
    return (v ^ top) - top;
}

// The branch b at pc, its delay slot being the access: *next is where it goes on, *link the register that takes pc + 8
// (0: none). Evaluate it before the access, which may load a register the branch tests. 0: not a branch handled here
static inline int gsm_branch(u32 pc, u32 b, const ee_registers_t *regs, u32 fcr31, u32 *next, u32 *link)
{
    u32 op = b >> 26, rt = (b >> 16) & 31, fn = b & 63;
    s64 s = GPR(regs, (b >> 21) & 31);
    int taken;
    *link = 0;
    if (op == 0 && (fn == 8 || fn == 9)) { // jr, jalr
        *next = s;
        if (fn == 9)
            *link = (b >> 11) & 31;
        return 1;
    }
    if (op == 2 || op == 3) { // j, jal
        *next = ((pc + 4) & 0xf0000000) | (b & 0x03ffffff) << 2;
        if (op == 3)
            *link = 31;
        return 1;
    }
    if (op == 1 && !(rt & 0x0c)) { // bltz bgez, + likely (2), + and link (16)
        taken = (s < 0) == !(rt & 1);
        if (rt & 16)
            *link = 31;
    } else if ((op & ~0x10) == 4 || (op & ~0x10) == 5) // beq bne, + likely (0x10)
        taken = (s == GPR(regs, rt)) == !(op & 1);
    else if ((op & ~0x10) == 6 || (op & ~0x10) == 7) // blez bgtz
        taken = (s <= 0) == !(op & 1);
    else if (op == 0x11 && ((b >> 21) & 31) == 8) // bc1f bc1t
        taken = ((fcr31 >> 23) & 1) == (rt & 1);
    else
        return 0;
    *next = taken ? pc + 4 + (s32)(s16)b * 4 : pc + 8;
    return 1;
}

#endif
