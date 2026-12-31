/* Prova o tratador do GSM que vai no ee_core.elf (modules/ee_core_igr/gsm_access.c): ver rodar.sh */
#include <kernel.h>
#include <stdio.h>
#include <string.h>
#include <tamtypes.h>

extern unsigned char core_novo[], core_velho[];
int run(u32 epc, u32 cause, u128 *regs, u128 *out);
extern char retorno1[], retorno2[];

static u32 code[16] __attribute__((aligned(64)));
static u64 mem[2][8] __attribute__((aligned(64)));
static u128 in[5] __attribute__((aligned(16)));
static u64 out[2][6] __attribute__((aligned(16)));
static int ok, bad;

#define DBG (3 << 16)
#define BD (1 << 30)
#define J(a) (0x08000000 | (((u32)(a) >> 2) & 0x3ffffff))
#define UNC(p) ((void *)((u32)(p) | 0x20000000))
#define STATE ((vu32 *)0xa008f950)
#define SAME(...) do { int r_ = (__VA_ARGS__); r_ ? ok++ : bad++; } while (0)

static void core(const unsigned char *elf)
{
    const u32 *eh = (const u32 *)elf;
    const u32 *ph = (const u32 *)(elf + eh[7]);
    int n = ((const u16 *)elf)[22];
    DIntr();
    ee_kmode_enter();
    for (int i = 0; i < n; i++, ph += 8) {
        volatile u8 *d = (volatile u8 *)(ph[2] | 0xa0000000);
        for (u32 k = 0; k < ph[5]; k++)
            d[k] = k < ph[4] ? elf[ph[1] + k] : 0;
    }
    ee_kmode_exit();
    EIntr();
    FlushCache(0);
    FlushCache(2);
}

static void set(int i, u64 lo, u64 hi) { ((u64 *)&in[i])[0] = lo; ((u64 *)&in[i])[1] = hi; }

static int go(int trap, int bd, u64 *o)
{
    int r;
    memset(o, 0, 48);
    FlushCache(0);
    FlushCache(2);
    DIntr();
    ee_kmode_enter();
    r = run((u32)code, trap ? DBG | (bd ? BD : 0) : 0, in, (u128 *)o);
    ee_kmode_exit();
    EIntr();
    return r;
}

/* A mesma instrucao pela CPU e pelo tratador, em duas copias da memoria: registros, memoria e destino iguais */
static void both(const char *name, u32 br, u32 access, int off)
{
    int r[2], n = 0;
    memset(code, 0, sizeof code);
    if (br) code[n++] = br;
    code[n++] = access | (8 << 21) | (9 << 16) | (off & 0xffff); /* base t0, valor t1 */
    code[n++] = J(retorno1);
    code[8] = J(retorno2);
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 8; i++)
            mem[k][i] = 0x8182838485868788ull * (i + 1) ^ 0xf00f;
        FlushCache(0);
        set(0, (s32)((u32)UNC(&mem[k][4])), 0);
        set(1, 0x91a2b3c4d5e6f708ull, 0x1122334455667788ull);
        r[k] = go(k, br != 0, out[k]);
        out[k][4] = 0;
        if (access >> 26 == 0x1e) /* lq e sq: um registro do GS so tem a metade de baixo (64 bits) */
            out[k][1] = 0;
        if (access >> 26 == 0x1f)
            ((vu64 *)UNC(&mem[k][4]))[off / 8 + 1] = 0;
    }
    int same = r[0] == r[1] && !memcmp(out[0], out[1], 32) && !memcmp(UNC(mem[0]), UNC(mem[1]), 64);
    SAME(same);
    printf("GSMT: %-22s off %3d %s (volta %d/%d, t1 %08x%08x / %08x%08x)\n", name, off, same ? "igual" : "DIFERENTE", r[0], r[1],
           (u32)(out[0][0] >> 32), (u32)out[0][0], (u32)(out[1][0] >> 32), (u32)out[1][0]);
}

static u64 gs(u32 a) { u64 v; DIntr(); ee_kmode_enter(); v = *(vu32 *)(a | 0xa0000000) | (u64)*(vu32 *)((a + 4) | 0xa0000000) << 32; ee_kmode_exit(); EIntr(); return v; }

static void state(void) /* jogo em 480i FIELD, GSM em 480p, como o hook_SetGsCrt deixa */
{
    DIntr();
    ee_kmode_enter();
    for (int i = 0; i < 26; i++) STATE[i] = 0;
    STATE[1] = 2;
    STATE[4] = 2 | 1 << 7;
    STATE[8] = 0x50 | 1 << 8;
    ee_kmode_exit();
    EIntr();
}

static void wr(u32 op, u32 addr, u64 v) /* uma escrita num registro do GS, pelo tratador */
{
    memset(code, 0, sizeof code);
    code[0] = op | (8 << 21) | (9 << 16);
    code[1] = J(retorno1);
    set(0, addr, 0);
    set(1, v, 0);
    go(1, 0, out[0]);
}

int main(void)
{
    static const struct { const char *n; u32 op; int size; } ac[] = {
        {"lb", 0x20, 1}, {"lh", 0x21, 2}, {"lw", 0x23, 4}, {"lbu", 0x24, 1}, {"lhu", 0x25, 2}, {"lwu", 0x27, 4},
        {"ld", 0x37, 8}, {"lq", 0x1e, 16}, {"sb", 0x28, 1}, {"sh", 0x29, 2}, {"sw", 0x2b, 4}, {"sd", 0x3f, 8}, {"sq", 0x1f, 16}};
    u32 rel = 7; /* de code[1] ate code[8] */
    const u64 d1 = 0x001df9ff0182427cull;
    u64 want1, want2;
    printf("GSMT: comeca\n");

    core(core_velho);
    state();
    wr(0x3fu << 26, 0x12000020, 1);
    wr(0x3fu << 26, 0x12000080, d1);
    want1 = gs(0x12000080);
    wr(0x3fu << 26, 0x120000a0, d1 + 0x100000);
    want2 = gs(0x120000a0);
    printf("GSMT: original com sd: %08x%08x\n", (u32)(want1 >> 32), (u32)want1);
#ifdef TRAVA
    printf("GSMT: original com sw\n");
    wr(0x2bu << 26, 0x12000080, d1);
    printf("GSMT: original voltou do sw\n");
#endif

    core(core_novo);
    state();
    wr(0x3fu << 26, 0x12000020, 1);
    wr(0x3fu << 26, 0x12000080, d1);
    SAME(gs(0x12000080) == want1);
    printf("GSMT: novo com sd: %s\n", gs(0x12000080) == want1 ? "igual" : "DIFERENTE");
    state();
    wr(0x2bu << 26, 0x12000020, 1);
    wr(0x2bu << 26, 0x12000080, (u32)d1);
    wr(0x2bu << 26, 0x12000084, d1 >> 32);
    SAME(gs(0x12000080) == want1);
    printf("GSMT: novo com dois sw: %s\n", gs(0x12000080) == want1 ? "igual" : "DIFERENTE");
    wr(0x1fu << 26, 0x120000a0, d1 + 0x100000);
    SAME(gs(0x120000a0) == want2);
    printf("GSMT: novo com sq: %s\n", gs(0x120000a0) == want2 ? "igual" : "DIFERENTE");

    state();
    DIntr(); ee_kmode_enter(); STATE[1] = 0; ee_kmode_exit(); EIntr();
    for (u32 i = 0; i < sizeof ac / sizeof *ac; i++)
        for (int off = -16; off < 16; off += 16 / (ac[i].size == 16 ? 1 : 2))
            both(ac[i].n, 0, ac[i].op << 26, off + (ac[i].size < 8 ? ac[i].size : 0));

    set(2, (u64)-5ll, 0x55); /* t2 negativo com lixo em cima, t3 = t2 nos 64 bits de baixo */
    set(3, (u64)-5ll, 0x77);
    set(4, 0, 0);
    const u32 t2 = 10 << 21, t3 = 11 << 16;
    const struct { const char *n; u32 b; } br[] = {
        {"beq", 0x10000000 | t2 | t3 | rel}, {"bne", 0x14000000 | t2 | t3 | rel}, {"beql", 0x50000000 | t2 | t3 | rel},
        {"blez", 0x18000000 | t2 | rel}, {"bgtz", 0x1c000000 | t2 | rel}, {"blezl", 0x58000000 | t2 | rel},
        {"bltz", 0x04000000 | t2 | rel}, {"bgez", 0x04010000 | t2 | rel}, {"bltzl", 0x04020000 | t2 | rel},
        {"bltzal", 0x04100000 | t2 | rel}, {"bgezal", 0x04110000 | t2 | rel}, {"j", J(&code[8])},
        {"jal", 0x0c000000 | (J(&code[8]) & 0x3ffffff)}, {"bc1f", 0x45000000 | rel}, {"bc1t", 0x45010000 | rel}};
    for (u32 i = 0; i < sizeof br / sizeof *br; i++) {
        both(br[i].n, br[i].b, 0x2bu << 26, 4);
        both(br[i].n, br[i].b, 0x37u << 26, 8);
    }
    set(2, (u32)&code[8], 0);
    both("jr", 0x00000008 | t2, 0x2bu << 26, 4);
    both("jalr", 0x0000f809 | t2, 0x3fu << 26, 0);
    printf("GSMT: FIM %d certos, %d errados\n", ok, bad);
    SleepThread();
    return 0;
}
