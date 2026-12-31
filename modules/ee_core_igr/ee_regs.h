/* Registros que o el2_asm_handler do Neutrino guarda (ee/ee_core/include/ee_regs.h, 7be8de2) */
#ifndef EE_REGS_H
#define EE_REGS_H
#include <tamtypes.h>

typedef struct
{
    u128 gpr[32];
    u128 hi, lo;
} ee_registers_t;
#endif
