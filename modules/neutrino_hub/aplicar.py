#!/usr/bin/env python3
"""Poe a volta ao PS2 HUB no codigo do Neutrino do NULD (nuld-neutrino 7ab7cf8).
Uso: python3 aplicar.py <pasta do nuld-neutrino>. Para com erro se o codigo for outro."""
import os, shutil, sys

root = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))

def edit(path, old, new):
    p = os.path.join(root, path)
    s = open(p, encoding='utf-8', newline='').read()
    if s.count(old) != 1:
        sys.exit(f'{path}: esperava 1 vez, achei {s.count(old)}: {old[:60]!r}')
    open(p, 'w', encoding='utf-8', newline='').write(s.replace(old, new))

for f, d in (('hub_exit.c', 'src'), ('hub_exit.h', 'include')):
    shutil.copy(os.path.join(here, f), os.path.join(root, 'ee/ee_core', d, f))

I = 'ee/ee_core/src/igr.c'
edit('ee/ee_core/Makefile', 'igr.o menu.o', 'igr.o hub_exit.o menu.o')
edit(I, '#include "igr.h"\n', '#include "igr.h"\n#include "hub_exit.h" // PS2 HUB\n')
edit(I, '    DisableDmac(DMAC_SIF0);\n    while (!SifIopReset("", 0))\n',
        '    hub_before_reset(); // PS2 HUB: SIF0 still runs, so what the IOP was doing can end\n'
        '    DisableDmac(DMAC_SIF0);\n    while (!SifIopReset("", 0))\n')
edit(I, '    if (!iop_answers()) { // once more', '    int forced = 0; // PS2 HUB\n    if (!iop_answers()) { // once more')
edit(I, '        STAGE(COLOR_TEAL);\n', '        STAGE(COLOR_TEAL);\n        forced = 1;\n')
edit(I, '    // Finish the SIF handshake with the new IOP', '    hub_after_reset(forced); // PS2 HUB\n    // Finish the SIF handshake with the new IOP')
edit(I, '    LoadExecPS2(eec.IgrExitPath, 0, NULL);\n', '    hub_exit(eec.IgrExitPath); // PS2 HUB: also a program on a memory card\n')

# Jogos com multitap_manager esperam para sempre no encerramento dos modulos (visto no PCSX2 com o Battle Stadium D.O.N.):
# o pedido normal leva menos de 100 ms quando da certo, entao 2 s bastam antes de forcar. Eram 5 s + 4 s de cor na tela.
edit(I, 'waited(start, 5000)', 'waited(start, 2000)')
edit(I, 'waited(start, 4000)', 'waited(start, 200)')

edit('ee/mini/include/sbv_patches.h', 'int sbv_patch_enable_lmb(void);\n',
     'int sbv_patch_enable_lmb(void);\n// PS2 HUB: MODLOAD loads a plain .elf from any device\nint sbv_patch_disable_prefix_check(void);\n')
p = os.path.join(root, 'ee/mini/src/sbv.c')
with open(p, 'a', encoding='utf-8', newline='') as f:
    f.write('''
// PS2 HUB: as ps2sdk's sbv_patch_disable_prefix_check: MODLOAD's export 15 (the check) returns 0
int sbv_patch_disable_prefix_check(void)
{
    u32 addr, check;

    for (addr = last_library(); addr != 0; addr = buf.lib.prev) {
        if (iop_read(addr, BUF_SIZE) < 0)
            return -1;
        if (same(buf.lib.name, "modload", 8))
            break;
    }
    if (addr == 0)
        return -1;
    for (int i = 0; i < 16; i++) {
        if (buf.lib.exports[i] == 0)
            return -1;
    }
    check = buf.lib.exports[15];
    // nothing is being loaded now, so it can be changed one word at a time
    if (iop_write_word(check + 4, 0x00001021) < 0) // addu $v0, $0, $0
        return -1;
    return iop_write_word(check, 0x03e00008); // jr $ra
}
''')
print('aplicado')
