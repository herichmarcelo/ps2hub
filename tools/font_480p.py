#!/usr/bin/env python3
"""Gera src/gfx/font_data_480p.c: as letras do menu inteiro em 480p (960x540 pontos desenhados em 720x480 pixels).

uso: font_480p.py [pasta das fontes] [saida.c]
     padrao: ref_nuld/tools/fonts  src/gfx/font_data_480p.c

As fontes sao as mesmas do resto do HUB (Archivo e IBM Plex Mono, licenca SIL OFL 1.1). Cada letra e desenhada no
tamanho exato em que aparece, um pixel dela para um pixel da saida. O pixel do 480p e mais largo que alto em relacao
ao ponto do menu (0,75 na largura e 0,889 na altura), entao a letra sai estreita: a Archivo tem um eixo de largura
para isso; a IBM Plex Mono nao tem e e reduzida so na largura pelo FreeType, com 6 pixels de avanco exatos.

Mesmo formato das outras letras: atlas PSMT4 de 512 de largura, pixel par no nibble baixo; a letra i < 95 e o ASCII
32 + i, e i >= 95 e a letra acentuada i - 95 na ordem de font_extras, lida de src/gfx/font_data.c.
Precisa de Pillow e freetype-py.
"""
import re
import sys
from pathlib import Path

import freetype as ft
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
FONTS = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "ref_nuld" / "tools" / "fonts"
OUT = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "src" / "gfx" / "font_data_480p.c"

ASCII = "".join(chr(c) for c in range(32, 127))
EXTRAS = "".join(chr(int(c)) for c in re.search(
    r"font_extras\[GFX_EXTRAS\] = \{([^}]*)\}", (ROOT / "src/gfx/font_data.c").read_text(encoding="utf-8")).group(1).split(","))
assert len(set(EXTRAS)) == 72  # GFX_EXTRAS

# nome, arquivo, altura em pixels, reducao na largura, eixos (peso, largura), avanco fixo
SPECS = (
    ("title", "Archivo.ttf", 24, 1.0, (700, 105), None),
    ("ui", "Archivo.ttf", 16, 1.0, (560, 78), None),
    ("mono", "IBMPlexMono-Medium.ttf", 13, 6 / (13 * 0.6), None, 6),
)
AW, PAD, MAX_H = 512, 2, 384  # o espaco na memoria de video e o do atlas de 720p: 512x384


def render(file, px, sx, axes, adv):
    f = ft.Face(str(FONTS / file))
    if axes:
        f.set_var_design_coords(axes)
    f.set_char_size(round(px * sx * 64), px * 64, 72, 72)
    asc, desc = round(f.size.ascender / 64), round(-f.size.descender / 64)
    glyphs = []
    for ch in ASCII + EXTRAS:
        assert f.get_char_index(ch), f"{file} nao tem {ch!r}"
        f.load_char(ch, ft.FT_LOAD_RENDER | ft.FT_LOAD_TARGET_NORMAL)
        b = f.glyph.bitmap
        img = None
        if b.width and b.rows:
            img = Image.frombytes("L", (b.width, b.rows), b"".join(
                bytes(b.buffer[r * b.pitch:r * b.pitch + b.width]) for r in range(b.rows)))
        glyphs.append(dict(img=img, xo=f.glyph.bitmap_left, yo=asc - f.glyph.bitmap_top,
                           adv=adv or round(f.glyph.linearHoriAdvance / 65536)))
    return glyphs, asc + desc, asc


def pack(items):  # prateleiras, da letra mais alta para a mais baixa, com PAD pixels vazios entre elas
    x = y = shelf = 0
    for g in sorted(items, key=lambda g: -g["img"].height):
        w, h = g["img"].size
        if x + w + PAD > AW:
            x, y, shelf = 0, y + shelf + PAD, 0
        g["u"], g["v"] = x, y
        x, shelf = x + w + PAD, max(shelf, h)
    return y + shelf


def main():
    fonts = [(name, *render(*spec)) for name, *spec in SPECS]
    items = [g for _, gl, _, _ in fonts for g in gl if g["img"]]
    used = pack(items)
    h = (used + 127) // 128 * 128  # paginas PSMT4 de 128x128
    assert h <= MAX_H, f"atlas com {used} linhas nao cabe em {MAX_H}"
    atlas = Image.new("L", (AW, h))
    for g in items:
        atlas.paste(g["img"], (g["u"], g["v"]))
    a = [round(v * 15 / 255) for v in atlas.tobytes()]
    nib = bytes(a[i] | a[i + 1] << 4 for i in range(0, len(a), 2))
    out = ["// Gerado por tools/font_480p.py a partir de Archivo e IBM Plex Mono (SIL OFL 1.1). Nao edite.",
           '#include "gfx.h"', f"const int font_480p_atlas_h = {h};",
           f"const unsigned char font_480p_atlas[{len(nib)}] __attribute__((aligned(64))) = {{"]
    out += ["\t" + ",".join(str(b) for b in nib[i:i + 32]) + "," for i in range(0, len(nib), 32)]
    out.append("};")
    letters = [c for c in range(95) if chr(32 + c).isalpha()]
    for name, gl, line_h, asc in fonts:
        out.append(f"static const gfx_glyph {name}_480p_glyphs[GFX_GLYPHS] = {{")
        for g in gl:
            w, gh = g["img"].size if g["img"] else (0, 0)
            assert w < 256 and gh < 256 and -128 <= g["xo"] < 128 and -128 <= g["yo"] < 128 and g["adv"] < 256
            out.append(f"\t{{{g.get('u', 0)}, {g.get('v', 0)}, {w}, {gh}, {g['xo']}, {g['yo']}, {g['adv']}}},")
        out.append("};")
        out.append(f"const gfx_font gfx_font_{name}_480p = {{ {name}_480p_glyphs, {line_h}, {asc} }};")
        print(f"{name}: linha {line_h}, subida {asc}, largura media das letras "
              f"{sum(gl[c]['adv'] for c in letters) / len(letters):.2f} pixels")
    OUT.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print(f"{OUT}: atlas {AW}x{h} ({used} linhas usadas), {len(nib)} bytes")


if __name__ == "__main__":
    main()
