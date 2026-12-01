#!/usr/bin/env python3
"""
c16_tool.py — Conversor bidirecional PNG/JPG <-> .c16 (formato NULD GS CT16).
Requer apenas Pillow (sem numpy).

Uso:
    python tools/c16_tool.py                                  (equivale a batch na pasta do script)
    python tools/c16_tool.py batch [<pasta_in> <pasta_out>] [--square] [--no-dither]
    python tools/c16_tool.py to-c16 <entrada.png|jpg> <saida_base_sem_ext> [--square] [--no-dither]
    python tools/c16_tool.py to-png <entrada.c16> <saida.png>
"""
import array
import struct
import sys
from pathlib import Path
from PIL import Image

SIZES = (((256, 368), ""), ((184, 264), "_s"))
SQUARE = (((256, 256), ""), ((184, 184), "_s"))

_TO_LIN = [
    (c / 255.0) / 12.92 if (c / 255.0) <= 0.04045 else ((c / 255.0 + 0.055) / 1.055) ** 2.4
    for c in range(256)
]


def _to_srgb255(c: float) -> float:
    if c <= 0.0:
        return 0.0
    if c >= 1.0:
        return 255.0
    v = c * 12.92 if c <= 0.0031308 else 1.055 * (c ** (1.0 / 2.4)) - 0.055
    return v * 255.0


def c16_to_png(c16_path: Path, png_path: Path):
    data = c16_path.read_bytes()
    if len(data) < 16 or data[:4] != b"C16\x00":
        raise ValueError("Cabecalho C16 invalido")
    w, h, _ = struct.unpack("<III", data[4:16])
    if len(data) != 16 + w * h * 2:
        raise ValueError(f"Tamanho invalido: {len(data)} != {16 + w * h * 2}")

    px = array.array("H")
    px.frombytes(data[16:])
    if sys.byteorder != "little":
        px.byteswap()

    rgb = bytearray(w * h * 3)
    j = 0
    for v in px:
        rgb[j] = (v & 0x1F) * 8
        rgb[j + 1] = ((v >> 5) & 0x1F) * 8
        rgb[j + 2] = ((v >> 10) & 0x1F) * 8
        j += 3
    Image.frombytes("RGB", (w, h), bytes(rgb)).save(png_path)
    return w, h


def _resize_linear(img: Image.Image, size):
    w0, h0 = img.size
    raw = img.convert("RGB").tobytes()
    planes = [bytearray(w0 * h0), bytearray(w0 * h0), bytearray(w0 * h0)]
    # Converte para luz linear em float ('f') por canal e redimensiona com LANCZOS
    lin_ch = []
    w, h = size
    for ch in range(3):
        f_img = Image.new("F", (w0, h0))
        f_img.putdata([_TO_LIN[raw[i * 3 + ch]] for i in range(w0 * h0)])
        r_img = f_img.resize(size, Image.Resampling.LANCZOS if hasattr(Image, "Resampling") else Image.LANCZOS)
        lin_ch.append(struct.unpack(f"<{w * h}f", r_img.tobytes()))
    return w, h, [[_to_srgb255(lin_ch[0][i]), _to_srgb255(lin_ch[1][i]), _to_srgb255(lin_ch[2][i])] for i in range(w * h)]


def png_to_c16(img_path: Path, c16_path: Path, size=None, dither=True):
    img = Image.open(img_path).convert("RGB")
    if size:
        w, h, buf = _resize_linear(img, size)
    else:
        w, h = img.size
        raw = img.tobytes()
        buf = [[float(raw[i * 3]), float(raw[i * 3 + 1]), float(raw[i * 3 + 2])] for i in range(w * h)]

    px = array.array("H", [0]) * (w * h)
    for y in range(h):
        row_off = y * w
        nxt_off = (y + 1) * w if (y + 1 < h) else -1
        for x in range(w):
            p = buf[row_off + x]
            q0 = max(0, min(31, int(round(p[0] / 8.0))))
            q1 = max(0, min(31, int(round(p[1] / 8.0))))
            q2 = max(0, min(31, int(round(p[2] / 8.0))))
            px[row_off + x] = q0 | (q1 << 5) | (q2 << 10) | 0x8000
            if dither:
                e0 = p[0] - q0 * 8.0
                e1 = p[1] - q1 * 8.0
                e2 = p[2] - q2 * 8.0
                if x + 1 < w:
                    pr = buf[row_off + x + 1]
                    pr[0] += e0 * (7.0 / 16.0); pr[1] += e1 * (7.0 / 16.0); pr[2] += e2 * (7.0 / 16.0)
                if nxt_off >= 0:
                    if x > 0:
                        pl = buf[nxt_off + x - 1]
                        pl[0] += e0 * (3.0 / 16.0); pl[1] += e1 * (3.0 / 16.0); pl[2] += e2 * (3.0 / 16.0)
                    pm = buf[nxt_off + x]
                    pm[0] += e0 * (5.0 / 16.0); pm[1] += e1 * (5.0 / 16.0); pm[2] += e2 * (5.0 / 16.0)
                    if x + 1 < w:
                        pr2 = buf[nxt_off + x + 1]
                        pr2[0] += e0 * (1.0 / 16.0); pr2[1] += e1 * (1.0 / 16.0); pr2[2] += e2 * (1.0 / 16.0)

    if sys.byteorder != "little":
        px.byteswap()
    out = b"C16\x00" + struct.pack("<III", w, h, 0) + px.tobytes()
    c16_path.write_bytes(out)
    return w, h, len(out)


def main():
    args = sys.argv[1:]
    flags = {"--square", "--no-dither"}
    dither = "--no-dither" not in args
    presets = SQUARE if "--square" in args else SIZES
    non_flags = [a for a in args if a not in flags]

    cmd = non_flags[0] if non_flags else "batch"
    pos = non_flags[1:]

    if cmd == "batch":
        in_dir = Path(pos[0]) if len(pos) >= 1 else Path(__file__).resolve().parent
        out_dir = Path(pos[1]) if len(pos) >= 2 else (in_dir / "COVER")
        out_dir.mkdir(parents=True, exist_ok=True)
        imgs = sorted(p for p in in_dir.iterdir() if p.is_file() and p.suffix.lower() in (".png", ".jpg", ".jpeg"))
        if not imgs:
            print(f"Nenhuma imagem PNG/JPG encontrada em: {in_dir}")
            return
        ok = 0
        for src in imgs:
            for sz, sfx in presets:
                out_p = out_dir / f"{src.stem}{sfx}.c16"
                png_to_c16(src, out_p, size=sz, dither=dither)
            ok += 1
            print(f"[OK] {src.name} -> {src.stem}.c16 + {src.stem}_s.c16")
        print(f"Concluido: {ok} capa(s) convertida(s) em {out_dir}")
    elif cmd == "to-png" and len(pos) >= 2:
        w, h = c16_to_png(Path(pos[0]), Path(pos[1]))
        print(f"Convertido para PNG: {w}x{h} -> {pos[1]}")
    elif cmd == "to-c16" and len(pos) >= 2:
        src = Path(pos[0])
        base = Path(pos[1])
        base.parent.mkdir(parents=True, exist_ok=True)
        for sz, sfx in presets:
            out_p = Path(f"{base}{sfx}.c16")
            w, h, n = png_to_c16(src, out_p, size=sz, dither=dither)
            print(f"Gerado: {out_p} ({w}x{h}, {n} bytes)")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
