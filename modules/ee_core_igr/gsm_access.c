/*
 * GSM (video forcado): o que fazer quando o jogo mexe num registro de video.
 *
 * O tratador original do Neutrino so entendia "sd" e "ld". Com outra instrucao (sw, sq, lw...), o jogo parava numa tela
 * piscando. Este vem do NULD 1.6 (danielnuld/nuld-neutrino 7ab7cf8, ee/ee_core/src/gsm_api.c e gsm_decode.h, AFL-3.0) e
 * entra no lugar do original, em 0x88aa8. Com uma instrucao que nem ele entende, o jogo segue sem o GSM ate a proxima
 * troca de modo de video, em vez de parar.
 *
 * So roda com -gsm=. A pilha tem 256 bytes (el2_stack), e o codigo tem 1720 (link.ld).
 */
#include <tamtypes.h>
#include "gsm_decode.h"

struct video_mode
{
    u32 mode : 7, interlace : 1, ffmd : 1, vck : 3, reserved : 20;
    u16 FBHeight, DPHeight;
    int x_center_vck, y_center;
};

/* struct gsm_state do ee_core.elf do pacote (conferida no codigo de maquina: GSM_GetDisplay le 0x38 a 0x60) */
struct gsm_state
{
    void *org_SetGsCrt;
    u32 video, comp, flags;
    struct video_mode game, gsm;
    u32 VSINTCount : 4, VSINTPrev : 1, scale : 27;
    u64 last_display1, last_display2, last_dispfb1, last_dispfb2, last_pmode, last_smode2;
};
_Static_assert(__builtin_offsetof(struct gsm_state, last_display1) == 0x38, "struct gsm_state");
_Static_assert(__builtin_offsetof(struct gsm_state, last_smode2) == 0x60, "struct gsm_state");

#define STATE ((struct gsm_state *)0x8008f950) /* em kseg0, como o original */
#define GS(a) (*(volatile u64 *)(0xa0000000 | (a)))
#define PMODE 0x12000000
#define SMODE2 0x12000020
#define DISPFB1 0x12000070
#define DISPLAY1 0x12000080
#define DISPFB2 0x12000090
#define DISPLAY2 0x120000a0
#define CSR 0x12001000

/* Funcoes do proprio ee_core.elf (link.ld) */
u32 gsm_disable_bpc(void);
u64 gsm_mod_DISPLAY(struct gsm_state *s, u64 v);
void gsm_update_scaling(struct gsm_state *s);

static inline u32 cause(void) { u32 v; __asm__ volatile("mfc0 %0, $13" : "=r"(v)); return v; }
static inline u32 errorepc(void) { u32 v; __asm__ volatile("mfc0 %0, $30" : "=r"(v)); return v; }
static inline u32 fcr31(void) { u32 v; __asm__ volatile("cfc1 %0, $31" : "=r"(v)); return v; }

/* Fora do lugar do original, onde nao cabe: vai para a area livre, com exit.c */
static __attribute__((noinline)) int branch(u32 pc, u32 b, const ee_registers_t *regs, u32 *next, u32 *link)
{
    return gsm_branch(pc, b, regs, b >> 26 == 0x11 ? fcr31() : 0, next, link);
}

void ps2hub_gsm_access(ee_registers_t *regs)
{
    struct gsm_state *s = STATE;
    u32 c = cause(), epc = errorepc(), bd = (c >> 30) & 1;
    u32 bpc = gsm_disable_bpc();

    const u32 *code = (const u32 *)(epc & 0x80000000 ? epc : epc & 0x1fffffff);
    gsm_access_t a;
    u32 next = epc + 4, link = 0;
    if (((c >> 16) & 7) != 3 || !gsm_access(code[bd], &a) ||
        (bd && !branch(epc, code[0], regs, &next, &link)))
        return; /* nada mudou ainda: a CPU repete a instrucao, agora com o GSM parado */
    if (link)
        GPR(regs, link) = (s32)(epc + 8);

    u32 rt = (code[bd] >> 16) & 31;
    u32 addr = ((u32)GPR(regs, (code[bd] >> 21) & 31) + (s16)code[bd]) & 0x1fffffff & (a.size == 16 ? ~15 : ~0);
    u32 r = addr & ~7;
    volatile u64 *reg = (void *)gsm_kseg1(r);

    if (!a.store) {
        u64 v = *reg;
        if (r == CSR) { /* compatibilidade 1, 2 e 3: o campo que o jogo ve */
            u32 vsint = (v >> 3) & 1, field = (v >> 13) & 1;
            if (s->comp == 1) {
                if (vsint) {
                    s->VSINTCount++;
                    *reg = 1 << 3;
                }
                field = s->VSINTCount & 1;
            } else if (s->comp == 2) {
                if (vsint && !s->VSINTPrev)
                    s->VSINTCount++;
                field = s->VSINTCount & 1;
            }
            v = (v & ~(1ull << 13)) | field << 13;
            s->VSINTPrev = vsint;
        }
        if (rt) {
            GPR(regs, rt) = gsm_extract(v, addr, &a);
            if (a.size == 16)
                (&GPR(regs, rt))[1] = 0;
        }
    } else {
        u64 val = GPR(regs, rt), *last = 0;
        if (r == PMODE) last = &s->last_pmode;
        else if (r == SMODE2) last = &s->last_smode2;
        else if (r == DISPFB1) last = &s->last_dispfb1;
        else if (r == DISPFB2) last = &s->last_dispfb2;
        else if (r == DISPLAY1) last = &s->last_display1;
        else if (r == DISPLAY2) last = &s->last_display2;
        else if (r == CSR && (gsm_merge(0, val, addr, a.size) & (1 << 3))) s->VSINTPrev = 0;
        if (last)
            *last = gsm_merge(*last, val, addr, a.size);

        if (s->video && (r == DISPLAY1 || r == DISPLAY2)) {
            *reg = gsm_mod_DISPLAY(s, *last);
        } else if (s->video && r == SMODE2) {
            s->game.interlace = *last & 1;
            s->game.ffmd = (*last >> 1) & 1;
            if (s->game.interlace)
                s->gsm.ffmd = s->game.ffmd;
            gsm_update_scaling(s);
            if (s->last_display1)
                GS(DISPLAY1) = gsm_mod_DISPLAY(s, s->last_display1);
            if (s->last_display2)
                GS(DISPLAY2) = gsm_mod_DISPLAY(s, s->last_display2);
            *reg = s->gsm.interlace | s->gsm.ffmd << 1;
        } else if (a.size >= 8)
            *reg = val;
        else if (a.size == 4)
            *(volatile u32 *)gsm_kseg1(addr) = val;
        else if (a.size == 2)
            *(volatile u16 *)gsm_kseg1(addr) = val;
        else
            *(volatile u8 *)gsm_kseg1(addr) = val;
    }

    __asm__ volatile("mtbpc %0\n sync.p\n mtc0 %1, $30\n sync.p" ::"r"(bpc & ~7), "r"(next) : "memory");
}
