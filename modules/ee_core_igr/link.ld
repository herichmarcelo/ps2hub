/* Enderecos das funcoes que ja existem no ee_core.elf do pacote (confirmados comparando os bytes com a libkernel
 * do PS2SDK; services_start, services_exit e ee_core_load_module pelo disassembly). */
SifLoadElf            = 0x857e8;
SifIopSync            = 0x85b88;
SifGetReg             = 0x84a40;
sceSifGetReg          = 0x84a40;
SifStopDma            = 0x849e0;
sceSifStopDma         = 0x849e0;
SifSetDma             = 0x84a20;
sceSifSetDma          = 0x84a20;
SifDmaStat            = 0x84a00;
sceSifDmaStat         = 0x84a00;
sceSifGetOtherData    = 0x85208;
SyncDCache            = 0x85d38;
FlushCache            = 0x849d0;
ExecPS2               = 0x840d8;
LoadExecPS2           = 0x868e0;
memcpy                = 0x84cc0;
services_start        = 0x86c88;
services_exit         = 0x86cac;
ee_core_load_module   = 0x8766c;

/* gsm_api.c: a mesma conta de tela do original */
gsm_disable_bpc       = 0x88444;
gsm_mod_DISPLAY       = 0x88464;
gsm_update_scaling    = 0x886e0;

ENTRY(_ee_core_start)
_ee_core_start        = 0x841f8;

PHDRS
{
    core PT_LOAD FLAGS(7);
    hub  PT_LOAD FLAGS(7);
}

SECTIONS
{
    .core 0x84000 : {
        *(.core)
        ASSERT(ABSOLUTE(.) == 0x88aa8, "tratador do GSM fora do lugar");
        *gsm_access.o(.text.ps2hub_gsm_access)
        ASSERT(ABSOLUTE(.) <= 0x89160, "gsm_access.c nao cabe no lugar do tratador antigo");
        . = 0x89160 - 0x84000;
        *(.core2)
    } :core
    .core_bss 0x8d240 (NOLOAD) : { . += 0x90e88 - 0x8d240; } :core

    /* Area livre do ee_core: vai ate a pilha, em 0x94000 */
    .hub 0x90ec0 : {
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.data .data.* .sdata .sdata.*)
        *(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(64);
    } :hub
    ps2hub_end = .;
    ASSERT(ps2hub_end <= 0x93c00, "nao cabe na area livre do ee_core")

    /DISCARD/ : { *(.reginfo .MIPS.* .mdebug* .comment .gnu.* .pdr .eh_frame) }
}
