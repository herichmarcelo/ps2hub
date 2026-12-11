/*
 * O ee_core.elf original, byte a byte, com tres instrucoes trocadas. Os enderecos valem so para o arquivo cujo
 * SHA-256 esta no Makefile desta pasta; com outro arquivo o Makefile nao gera nada.
 * O conteudo do segmento comeca no byte 0x80 do arquivo e vai para o endereco 0x84000.
 */
#define AT(addr) (0x80 + (addr) - 0x84000)

    .set noreorder
    .set noat
    .section .core, "awx", @progbits
    .incbin EE_CORE, AT(0x84000), 0x85a84 - 0x84000
    jal     ps2hub_before_reset /* SifIopReset: era jal SifStopDma (so a volta pelos seis botoes passa aqui) */
    .incbin EE_CORE, AT(0x85a88), 0x89e00 - 0x85a88
    jal     ps2hub_iop_sync     /* era jal SifIopSync */
    .incbin EE_CORE, AT(0x89e04), 0x89fa4 - 0x89e04
    jal     ps2hub_exit         /* era jal LoadExecPS2 */
    .incbin EE_CORE, AT(0x89fa8), 0x8d240 - 0x89fa8
