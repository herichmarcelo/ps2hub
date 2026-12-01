#!/usr/bin/env python3
"""
build_save_icons.py — Conversor PC de icones de save PS2 (icon.sys + .ico/.icn)
para o formato compacto .i3d + index.txt usado pelo PS2 HUB.

Uso:
    python tools/build_save_icons.py <pasta_saves> <pasta_saida>

Estrutura esperada de entrada:
    <pasta_saves>/
        SLUS_209.46/
            icon.sys
            <arquivo_icone>   (nome lido automaticamente de icon.sys)
        ...

Estrutura gerada (pronta para subir no GitHub em raw.githubusercontent.com):
    <pasta_saida>/
        index.txt
        icons/
            SLUS_209.46.i3d
            ...
"""
import struct
import sys
from pathlib import Path

MAGIC = b"I3D1"


def parse_icon_sys(data: bytes):
    if len(data) < 964 or data[:4] != b"PS2D":
        raise ValueError("icon.sys invalido (esperado magic PS2D e >= 964 bytes)")
    ldir = [list(struct.unpack_from("<3f", data, 0x50 + i * 16)) for i in range(3)]
    lcol = [list(struct.unpack_from("<3f", data, 0x80 + i * 16)) for i in range(3)]
    amb = list(struct.unpack_from("<3f", data, 0xB0))
    for l in ldir:
        m = (l[0] ** 2 + l[1] ** 2 + l[2] ** 2) ** 0.5
        if m > 1e-4:
            l[0] /= m
            l[1] /= m
            l[2] /= m
    name = data[0x104:0x144].split(b"\x00", 1)[0].decode("ascii", errors="ignore")
    if not name:
        raise ValueError("Nome do arquivo de icone ausente em icon.sys")
    return ldir, lcol, amb, name


def decode_rle(buf: bytes, off: int):
    size = struct.unpack_from("<I", buf, off)[0]
    off += 4
    end = off + size
    out = []
    while off < end:
        code = struct.unpack_from("<H", buf, off)[0]
        off += 2
        if code & 0x8000:
            cnt = 0x10000 - code
            out.extend(struct.unpack_from(f"<{cnt}H", buf, off))
            off += cnt * 2
        else:
            val = struct.unpack_from("<H", buf, off)[0]
            off += 2
            out.extend([val] * code)
    if len(out) != 128 * 128:
        raise ValueError(f"Textura RLE invalida ({len(out)} texels, esperado 16384)")
    return [px | 0x8000 for px in out]


def convert_save(save_dir: Path, out_file: Path):
    sys_data = (save_dir / "icon.sys").read_bytes()
    ldir, lcol, amb, icn_name = parse_icon_sys(sys_data)
    icn_path = save_dir / icn_name
    if not icn_path.exists():
        raise FileNotFoundError(f"Arquivo de icone '{icn_name}' nao encontrado em {save_dir}")
    icn_data = icn_path.read_bytes()

    magic, shapes, itype, _, nv = struct.unpack_from("<5I", icn_data, 0)
    if magic != 0x010000 or shapes < 1 or nv < 3 or nv % 3 != 0:
        raise ValueError(f"Header .ico/.icn invalido (magic={magic:#x}, shapes={shapes}, nv={nv})")

    off = 20
    verts = []
    xs, ys, zs = [], [], []
    for _ in range(nv):
        x, y, z, _ = struct.unpack_from("<4h", icn_data, off)
        off += 8 * shapes  # usa shape 0 para manter .i3d compacto
        nx, ny, nz, _ = struct.unpack_from("<4h", icn_data, off)
        off += 8
        u, v = struct.unpack_from("<2h", icn_data, off)
        off += 4
        r, g, b, a = struct.unpack_from("<4B", icn_data, off)
        off += 4
        verts.append((x, y, z, nx, ny, nz, u, v, r, g, b, a))
        xs.append(x / 4096.0)
        ys.append(y / 4096.0)
        zs.append(z / 4096.0)

    _, _, _, _, nf = struct.unpack_from("<2If2I", icn_data, off)
    off += 20
    for _ in range(nf):
        _, keys, _, _ = struct.unpack_from("<4I", icn_data, off)
        off += 16
        k = max(0, keys - 1)
        off += k * 8

    has_tex = 1 if (itype & 4) else 0
    tex = []
    if has_tex:
        if itype & 8:
            tex = decode_rle(icn_data, off)
        else:
            raw = struct.unpack_from("<16384H", icn_data, off)
            tex = [px | 0x8000 for px in raw]

    cx = (min(xs) + max(xs)) / 2.0
    cy = (min(ys) + max(ys)) / 2.0
    cz = (min(zs) + max(zs)) / 2.0
    xz = max(((x - cx) ** 2 + (z - cz) ** 2) ** 0.5 for x, z in zip(xs, zs))
    half = max(xz, (max(ys) - min(ys)) / 2.0, 0.01)

    with out_file.open("wb") as f:
        f.write(struct.pack("<4sHH4f", MAGIC, nv, has_tex, cx, cy, cz, half))
        for l in ldir:
            f.write(struct.pack("<3f", *l))
        for l in lcol:
            f.write(struct.pack("<3f", *l))
        f.write(struct.pack("<3f", *amb))
        if has_tex:
            f.write(struct.pack("<16384H", *tex))
        for v in verts:
            f.write(struct.pack("<8h4B", *v))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src_root, dst_root = Path(sys.argv[1]), Path(sys.argv[2])
    icons_dir = dst_root / "icons"
    icons_dir.mkdir(parents=True, exist_ok=True)
    ids = []
    for d in sorted(src_root.iterdir()):
        if d.is_dir() and (d / "icon.sys").exists():
            try:
                convert_save(d, icons_dir / f"{d.name}.i3d")
                ids.append(d.name)
                print(f"[OK] {d.name}")
            except Exception as e:
                print(f"[ERRO] {d.name}: {e}")
    (dst_root / "index.txt").write_text("\n".join(sorted(ids)) + ("\n" if ids else ""), encoding="utf-8")
    print(f"Concluido: {len(ids)} icones em {icons_dir} + index.txt")


if __name__ == "__main__":
    main()
