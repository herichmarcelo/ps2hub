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

# SMB: o Windows 11 24H2 exige que cada pedido venha assinado, e o usmb2 nao assina. smb2auth.c/.h vem do RiptOPL
# (modules/iopcore/cdvdman, AFL-3.0). Oferece SMB 2.1 primeiro (HMAC-SHA256, mais leve no IOP) e 3.0 se o servidor recusar.
for f in ('smb2auth.c', 'smb2auth.h'):
    shutil.copy(os.path.join(here, f), os.path.join(root, 'iop/smb/src', f))
U = 'iop/smb/usmb2/usmb2.c'
edit('iop/smb/Makefile', 'IOP_OBJS_COMMON = smb_conn.o', 'IOP_CFLAGS += -DSMB2AUTH_SYSCLIB -Isrc\n\nIOP_OBJS_COMMON = smb_conn.o smb2auth.o')
edit('iop/smb/usmb2/usmb2.h', '        uint32_t tree_id;\n        uint8_t buf[USMB2_SIZE];',
     '        uint32_t tree_id;\n        uint32_t signing, pad; /* PS2 HUB: 1 = HMAC-SHA256, 2 = AES-CMAC */\n'
     '        uint8_t session_key[16];\n        uint8_t buf[USMB2_SIZE];')
edit('iop/smb/usmb2/usmb2.h', 'struct usmb2_context *usmb2_init_context(',
     'extern int usmb2_smb3; /* PS2 HUB: offer SMB 3.0, not 2.1 */\nextern int usmb2_refused; /* PS2 HUB: the login was refused */\nstruct usmb2_context *usmb2_init_context(')
edit(U, '#include "usmb2.h"\n', '#include "usmb2.h"\n#include "smb2auth.h"\n')
edit(U, '/* Sends the request in buf, which must start out zeroed',
     """int usmb2_smb3, usmb2_refused;

/* PS2 HUB: signs the request. Static, for the small stacks: one request at a time */
static void sign_request(struct usmb2_context *usmb2, uint8_t *hdr, int len, uint8_t *data, int datalen)
{
        static smb2auth_sign_t s;

        hdr[16] |= 0x08; /* SMB2_FLAGS_SIGNED */
        smb2auth_sign_init(&s, usmb2->signing == 2, usmb2->session_key);
        smb2auth_sign_update(&s, hdr, len);
        smb2auth_sign_update(&s, data, datalen);
        smb2auth_sign_final(&s, &hdr[48]);
}

/* Sends the request in buf, which must start out zeroed""")
edit(U, '        /*\n         * Write the request and the payload data to the socket\n',
     '        if (usmb2->signing && command > CMD_SESSION_SETUP) {\n'
     '                sign_request(usmb2, hdr, 64 + commandoutcount, outdata, outdatacount);\n        }\n\n'
     '        /*\n         * Write the request and the payload data to the socket\n')
edit(U, '        /* dialects 3.00 */\n        ptr[37] = 0x03;\n',
     '        /* security mode: signing enabled */\n        ptr[4] = 0x01;\n        /* dialect 3.00 or 2.1 */\n'
     '        ptr[36] = usmb2_smb3 ? 0x00 : 0x10;\n        ptr[37] = usmb2_smb3 ? 0x03 : 0x02;\n        usmb2->signing = 0;\n')
edit(U, '                                CMD_NEGOTIATE_PROTOCOL, 40, 64,\n                                NULL, 0, NULL, 0)) {\n                   return -1;\n        }\n',
     '                                CMD_NEGOTIATE_PROTOCOL, 40, 64,\n                                NULL, 0, NULL, 0)) {\n                   return -1;\n        }\n'
     '        /* the server requires signing */\n        usmb2->signing = (usmb2->buf[2] & 0x02) ? 1 + usmb2_smb3 : 0;\n')
edit(U, '        ptr[0] = 0x19;\n', '        ptr[0] = 0x19;\n        /* security mode: signing enabled */\n        ptr[3] = 0x01;\n')
edit(U, '                cmd = 3;\n                goto again;\n        }\n        if (status) {\n                   return -1;\n        }\n',
     '                cmd = 3;\n                goto again;\n        }\n        if (status) {\n'
     '                   usmb2_refused = 1; /* PS2 HUB: wrong user or password */\n                   return -1;\n        }\n'
     '        /* guest and anonymous sessions have no key to sign with */\n        if (usmb2->buf[2] & 0x03) {\n                usmb2->signing = 0;\n        }\n'
     '        if (usmb2->signing == 2) {\n                smb2auth_smb3_signing_key(usmb2->session_key);\n        }\n')
edit('iop/smb/usmb2/ntlm.c', '                 (unsigned char *)NTOWFv2, 16, resp);\n',
     '                 (unsigned char *)NTOWFv2, 16, resp);\n\n        /* PS2 HUB: the session key, which signs the requests */\n'
     '        hmac_md5((struct MD5Context *)&buf[0],\n                 NULL,\n                 resp, 16,\n                 NULL, 0,\n'
     '                 (unsigned char *)NTOWFv2, 16, usmb2->session_key);\n')
C = 'iop/smb/src/smb_conn.c'
edit(C, 'static uint32_t ip, mask = 0xffffff00, gw, srv;\n', 'static uint32_t ip, mask = 0xffffff00, gw, srv, port = 445; // PS2 HUB: port\n')
edit(C, '        { "srv=",   0, &srv },\n', '        { "srv=",   0, &srv },\n        { "port=",  0, &port },\n')
edit(C, 'htons(445)', 'htons(port)')
edit(C, 'int smb_connect(void)\n', 'static int connect_once(void)\n')
edit(C, '                printf("smb: no connection to %s\\n", unc);\n                return -1;\n', '                printf("smb: no connection to %s\\n", unc);\n                return -2;\n')
edit(C, 'uint8_t *smb_open(const char *path, int mode)\n',
     """/* PS2 HUB: SMB 2.1, then 3.0 for a server that refuses it. A refused login is not tried again: Windows locks the
 * account after a few */
int smb_connect(void)
{
        int rc = -1;

        for (usmb2_smb3 = 0; usmb2_smb3 < 2 && rc == -1 && !usmb2_refused; usmb2_smb3++) {
                rc = connect_once();
        }
        return rc;
}

uint8_t *smb_open(const char *path, int mode)
""")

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
