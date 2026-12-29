"""Gera ISOs pequenas de PS2 (ISO 9660) para conferir o hash do HUB contra o rcheevos.
Uso: python -I gera_iso.py <pasta de saida>
teste1.iso: BOOT2 = cdrom0:\\SLUS_209.46;1, executavel de 200001 bytes (mais de um bloco de 64 KB, tamanho quebrado)
teste2.iso: BOOT2 = cdrom0:\\DATA\\MAIN.ELF;1 (executavel numa pasta), com espacos e tab no SYSTEM.CNF
teste3.iso: BOOT2 com ';' sem espaco antes e linha VER antes do BOOT2, executavel de 2048 bytes exatos
PS1 (pasta ps1): o mesmo disco em .VCD (POPStarter: 1 MiB de cabecalho e setores de 2352 bytes, dados 24 bytes
dentro) e em .bin/.cue (MODE2/2352), para o rcheevos ler o .cue e o HUB ler o .VCD:
ps1a: BOOT = cdrom:\\SLUS_000.01;1, PS-X EXE cujo cabecalho diz menos bytes que o diretorio
ps1b: sem SYSTEM.CNF, so PSX.EXE (o rcheevos e a BIOS usam esse nome)
ps1c: BOOT = cdrom:SCES_123.45;1 (sem barra), executavel sem o marcador PS-X EXE"""
import os, random, struct, sys

S = 2048


def both16(v): return struct.pack("<H", v) + struct.pack(">H", v)
def both32(v): return struct.pack("<I", v) + struct.pack(">I", v)


def rec(name, lba, size, is_dir):
    n = name.encode()
    r = bytes([0, 0]) + both32(lba) + both32(size) + bytes(7) + bytes([2 if is_dir else 0, 0, 0]) + both16(1) + bytes([len(n)]) + n
    if len(r) % 2: r += b"\0"
    return bytes([len(r)]) + r[1:]


def build(path, cnf, exe_name, exe, in_dir):
    blocks = (len(exe) + S - 1) // S
    root, sub, cnf_lba, exe_lba = 19, 20, 21, 22
    total = exe_lba + blocks
    sec = [bytes(S)] * total
    def dirsec(self_lba, parent_lba, entries):
        d = rec("\0", self_lba, S, True) + rec("\1", parent_lba, S, True) + b"".join(entries)
        return d + bytes(S - len(d))
    exe_rec = rec(exe_name + ";1", exe_lba, len(exe), False)
    root_entries = [rec("SYSTEM.CNF;1", cnf_lba, len(cnf), False)] if cnf is not None else []
    if in_dir:
        root_entries.insert(0, rec("DATA", sub, S, True))
        sec[sub] = dirsec(sub, root, [exe_rec])
    else:
        root_entries.append(exe_rec)
    sec[root] = dirsec(root, root, root_entries)
    pvd = bytearray(S)
    pvd[0:8] = b"\x01CD001\x01\x00"
    pvd[8:40] = b"PLAYSTATION".ljust(32)
    pvd[40:72] = b"TESTE_HUB".ljust(32)
    pvd[80:88] = both32(total)
    pvd[120:124] = both16(1)
    pvd[124:128] = both16(1)
    pvd[128:132] = both16(S)
    pvd[132:140] = both32(10)
    pvd[140:144] = struct.pack("<I", 18)
    pvd[148:152] = struct.pack(">I", 18)
    pvd[156:190] = rec("\0", root, S, True)
    pvd[881] = 1
    sec[16] = bytes(pvd)
    sec[17] = b"\xffCD001\x01" + bytes(S - 7)
    sec[18] = bytes([1, 0]) + struct.pack("<I", root) + struct.pack("<H", 1) + b"\0\0" + bytes(S - 10)
    if cnf is not None:
        sec[cnf_lba] = cnf + bytes(S - len(cnf))
    for i in range(blocks):
        chunk = exe[i * S:(i + 1) * S]
        sec[exe_lba + i] = chunk + bytes(S - len(chunk))
    with open(path, "wb") as f:
        f.write(b"".join(sec))
    return sec


def raw(sec):
    """Setor de 2048 em 2352 (MODE2 form 1): sincronia, cabecalho, subcabecalho, dados, EDC/ECC zerados."""
    out = []
    for i, d in enumerate(sec):
        a = i + 150
        msf = bytes(int(str(v), 16) for v in (a // 4500, a // 75 % 60, a % 75))
        out.append(b"\x00" + b"\xff" * 10 + b"\x00" + msf + b"\x02" + bytes(8) + d + bytes(280))
    return out


def ps1(base, cnf, exe_name, exe, dir_size=None):
    iso = base + ".iso"
    sec = build(iso, cnf, exe_name, exe, False)
    os.remove(iso)
    r = raw(sec)
    with open(base + ".VCD", "wb") as f:
        f.write(bytes(0x100000) + b"".join(r))
    with open(base + ".bin", "wb") as f:
        f.write(b"".join(r))
    with open(base + ".cue", "w") as f:
        f.write('FILE "%s.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n' % os.path.basename(base))


out = sys.argv[1]
os.makedirs(out, exist_ok=True)
rnd = random.Random(2026)
build(os.path.join(out, "teste1.iso"), b"BOOT2 = cdrom0:\\SLUS_209.46;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n",
      "SLUS_209.46", bytes(rnd.getrandbits(8) for _ in range(200001)), False)
build(os.path.join(out, "teste2.iso"), b"BOOT2 =\tcdrom0:\\DATA\\MAIN.ELF;1  \nVER = 1.01\n",
      "MAIN.ELF", bytes(rnd.getrandbits(8) for _ in range(70000)), True)
build(os.path.join(out, "teste3.iso"), b"VER = 1.00\r\nBOOT2 = cdrom0:\\SLES_551.66;1\r\n",
      "SLES_551.66", bytes(rnd.getrandbits(8) for _ in range(2048)), False)
p1 = os.path.join(out, "ps1")
os.makedirs(p1, exist_ok=True)
def psx(n):
    body = bytes(rnd.getrandbits(8) for _ in range(n))
    return b"PS-X EXE" + bytes(20) + struct.pack("<I", n) + bytes(2048 - 32) + body
ps1(os.path.join(p1, "ps1a"), b"BOOT = cdrom:\\SLUS_000.01;1\r\nTCB = 4\r\n", "SLUS_000.01", psx(150000) + bytes(30000))
ps1(os.path.join(p1, "ps1b"), None, "PSX.EXE", psx(4000))
ps1(os.path.join(p1, "ps1c"), b"BOOT=cdrom:SCES_123.45;1\n", "SCES_123.45", bytes(rnd.getrandbits(8) for _ in range(9000)))
print("ISOs em", out)
