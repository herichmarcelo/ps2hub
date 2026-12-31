# run(epc, cause, regs, out): entra no tratador do ee_core como a parada de depuracao do EE entraria.
# $8 = base, $9 = valor, $10 e $11 = operandos do desvio. A instrucao volta para retorno1 (segue) ou retorno2 (desviou).
    .set noreorder
    .set noat
    .text
    .globl run
    .ent run
run:
    addiu $sp, $sp, -160
    sq $ra, 0($sp)
    sq $s0, 16($sp)
    sq $s1, 32($sp)
    sq $gp, 48($sp)
    sq $fp, 64($sp)
    move $s0, $a3
    lq $8, 0($a2)
    lq $9, 16($a2)
    lq $10, 32($a2)
    lq $11, 48($a2)
    lq $ra, 64($a2)
    beqz $a1, 1f            # cause 0: a CPU executa de verdade
    nop
    mtc0 $a0, $30
    mtc0 $a1, $13
    sync.p
    mfc0 $v0, $12
    ori $v0, $v0, 4         # Status.ERL
    mtc0 $v0, $12
    sync.p
    lui $v0, 0x8008
    ori $v0, $v0, 0x4310    # el2_asm_handler
    jr $v0
    nop
1:  jr $a0
    nop
    .globl retorno1
retorno1:
    b 2f
    li $v0, 1
    .globl retorno2
retorno2:
    li $v0, 2
2:  sq $9, 0($s0)
    sq $ra, 16($s0)
    sq $8, 32($s0)
    lq $ra, 0($sp)
    lq $s0, 16($sp)
    lq $s1, 32($sp)
    lq $gp, 48($sp)
    lq $fp, 64($sp)
    jr $ra
    addiu $sp, $sp, 160
    .end run
