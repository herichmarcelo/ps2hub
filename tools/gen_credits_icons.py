#!/usr/bin/env python3
"""
Gera o atlas de icones da Aba 4 (Creditos) do PS2 HUB:
  - 6 emblemas 42x42 empacotados em um atlas 256x64 GS_PSM_8 (8bpp) + CLUT 32-bit (256 cores ABGR, alpha GS 0..0x80)
  - Saida: src/ui/credits_icons_data.h e src/ui/credits_icons_data.c
"""

from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
OUT_H = ROOT / "src" / "ui" / "credits_icons_data.h"
OUT_C = ROOT / "src" / "ui" / "credits_icons_data.c"

ATLAS_W = 256
ATLAS_H = 64
ICON_SIZE = 42
SS = 4  # 4x supersampling -> 168x168 -> 42x42 LANCZOS


def new_canvas():
    s = ICON_SIZE * SS
    return Image.new("RGBA", (s, s), (0, 0, 0, 0))


def draw_ps2homebrew():
    """Caneca azul/ciano com vapor e simbolo </>."""
    img = new_canvas()
    d = ImageDraw.Draw(img)
    s = ICON_SIZE * SS

    # Brilho de fundo sutil
    d.ellipse([18, 22, s - 18, s - 14], fill=(15, 75, 160, 75))

    # Alca da caneca (direita)
    d.arc([104, 68, 138, 118], start=270, end=90, fill=(45, 195, 255, 255), width=11)

    # Corpo da caneca
    d.rounded_rectangle([38, 60, 114, 136], radius=16, fill=(14, 90, 175, 255), outline=(65, 210, 255, 255), width=6)
    # Borda superior da caneca
    d.rounded_rectangle([35, 55, 117, 71], radius=8, fill=(55, 200, 255, 255))

    # Simbolo </> dentro da caneca
    d.line([(60, 88), (49, 98), (60, 108)], fill=(220, 248, 255, 255), width=6, joint="curve")
    d.line([(92, 88), (103, 98), (92, 108)], fill=(220, 248, 255, 255), width=6, joint="curve")
    d.line([(81, 84), (71, 112)], fill=(120, 235, 255, 255), width=6)

    # Vapor
    for vx in (58, 76, 94):
        d.line([(vx, 45), (vx - 5, 34), (vx + 5, 22)], fill=(110, 225, 255, 215), width=5, joint="curve")

    return img.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def draw_ps2max32():
    """Logo geometrico M em azul/ciano vibrante."""
    img = new_canvas()
    d = ImageDraw.Draw(img)
    s = ICON_SIZE * SS

    d.ellipse([20, 20, s - 20, s - 20], fill=(10, 85, 195, 70))

    # M externo (ciano brilhante)
    poly_outer = [
        (24, 136), (24, 34), (54, 34), (84, 84),
        (114, 34), (144, 34), (144, 136), (118, 136),
        (118, 74), (92, 116), (76, 116), (50, 74), (50, 136)
    ]
    d.polygon(poly_outer, fill=(25, 175, 255, 255))

    # Highlight superior esquerdo
    poly_hi = [
        (28, 38), (52, 38), (84, 90), (116, 38), (140, 38),
        (140, 52), (114, 52), (84, 102), (54, 52), (28, 52)
    ]
    d.polygon(poly_hi, fill=(145, 235, 255, 210))

    return img.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def draw_danielnuld():
    """Avatar estilizado com capuz escuro e contorno ciano/prata."""
    img = new_canvas()
    d = ImageDraw.Draw(img)
    s = ICON_SIZE * SS

    # Circulo escuro de retrato
    d.ellipse([16, 16, s - 16, s - 16], fill=(16, 24, 38, 255), outline=(65, 145, 225, 230), width=5)

    # Ombros / jaqueta
    d.pieslice([28, 100, 140, 176], start=180, end=360, fill=(38, 48, 66, 255), outline=(95, 165, 235, 200), width=4)

    # Capuz
    d.ellipse([44, 32, 124, 114], fill=(34, 42, 58, 255), outline=(110, 185, 255, 220), width=4)
    # Rosto sombreado
    d.ellipse([58, 48, 110, 104], fill=(14, 18, 26, 255))
    # Visor/olhos sutis
    d.rounded_rectangle([65, 68, 80, 75], radius=3, fill=(85, 215, 255, 230))
    d.rounded_rectangle([88, 68, 103, 75], radius=3, fill=(85, 215, 255, 230))

    return img.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def draw_ffgriever():
    """F pixelado/retro branco sobre emblema escuro."""
    img = new_canvas()
    d = ImageDraw.Draw(img)
    s = ICON_SIZE * SS

    d.rounded_rectangle([18, 18, s - 18, s - 18], radius=22, fill=(16, 22, 34, 245), outline=(90, 145, 220, 200), width=4)

    # Grade pixelada 5x7 para o F
    grid = [
        "11111",
        "11111",
        "11000",
        "11110",
        "11000",
        "11000",
        "11000",
    ]
    ox, oy = 46, 36
    cell = 15
    for r, row in enumerate(grid):
        for c, ch in enumerate(row):
            if ch == "1":
                x0 = ox + c * cell
                y0 = oy + r * cell
                col = (245, 248, 255, 255) if (r + c) % 2 == 0 else (205, 222, 245, 255)
                d.rectangle([x0, y0, x0 + cell - 2, y0 + cell - 2], fill=col)

    return img.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def draw_hardlevel():
    """Controle estilo DualShock 2 em prata/branco."""
    img = new_canvas()
    d = ImageDraw.Draw(img)

    # Pegadores esquerdo e direito
    d.rounded_rectangle([22, 62, 54, 126], radius=16, fill=(215, 224, 238, 255), outline=(120, 140, 170, 255), width=4)
    d.rounded_rectangle([114, 62, 146, 126], radius=16, fill=(215, 224, 238, 255), outline=(120, 140, 170, 255), width=4)

    # Corpo central
    d.rounded_rectangle([32, 52, 136, 102], radius=20, fill=(232, 238, 248, 255), outline=(130, 150, 180, 255), width=4)

    # D-Pad (esquerda)
    d.rectangle([48, 66, 56, 86], fill=(45, 58, 82, 255))
    d.rectangle([42, 72, 62, 80], fill=(45, 58, 82, 255))

    # Botoes de acao (direita)
    d.ellipse([112, 61, 120, 69], fill=(70, 210, 140, 255))   # Triangulo
    d.ellipse([120, 70, 128, 78], fill=(235, 95, 110, 255))   # Circulo
    d.ellipse([112, 79, 120, 87], fill=(80, 170, 255, 255))   # Cruz
    d.ellipse([104, 70, 112, 78], fill=(225, 140, 220, 255))  # Quadrado

    # Analogicos
    d.ellipse([54, 86, 74, 106], fill=(35, 44, 60, 255), outline=(95, 115, 145, 255), width=3)
    d.ellipse([94, 86, 114, 106], fill=(35, 44, 60, 255), outline=(95, 115, 145, 255), width=3)

    return img.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def draw_xlenore():
    """Emblema CHEATS com estrela dourada/ciano."""
    img = new_canvas()
    d = ImageDraw.Draw(img)
    s = ICON_SIZE * SS

    d.rounded_rectangle([14, 22, s - 14, s - 22], radius=20, fill=(14, 28, 52, 245), outline=(70, 185, 255, 230), width=4)

    # Estrela no topo
    cx, cy = s // 2, 58
    pts = [
        (cx, cy - 22), (cx + 7, cy - 7), (cx + 22, cy - 7),
        (cx + 10, cy + 4), (cx + 14, cy + 19), (cx, cy + 10),
        (cx - 14, cy + 19), (cx - 10, cy + 4), (cx - 22, cy - 7),
        (cx - 7, cy - 7),
    ]
    d.polygon(pts, fill=(255, 215, 80, 255))

    # Faixa "CHEATS"
    d.rounded_rectangle([26, 90, s - 26, 124], radius=8, fill=(28, 120, 220, 255))
    try:
        font = ImageFont.truetype("arialbd.ttf", 22)
    except Exception:
        font = ImageFont.load_default()
    bbox = d.textbbox((0, 0), "CHEATS", font=font)
    tw = bbox[2] - bbox[0]
    th = bbox[3] - bbox[1]
    d.text(((s - tw) // 2, 107 - th // 2 - 2), "CHEATS", font=font, fill=(245, 250, 255, 255))

    return img.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def quantize_to_gs_psm8(atlas: Image.Image):
    """Quantiza RGBA para 256 entradas (indice 0 = transparente) com alpha GS 0..0x80."""
    # Quantiza RGB+A via Pillow FASTOCTREE preservando transparencia
    q = atlas.quantize(colors=255, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    pal_raw = q.getpalette("RGBA")  # 256 * 4 bytes (R, G, B, A)
    src_px = list(q.getdata())
    rgba_px = list(atlas.getdata())

    # Garante indice 0 = totalmente transparente (0x00000000) e remapeia pixels alpha==0 para 0
    clut = [0] * 256
    for i in range(255):
        r = pal_raw[i * 4 + 0]
        g = pal_raw[i * 4 + 1]
        b = pal_raw[i * 4 + 2]
        a = pal_raw[i * 4 + 3]
        gs_a = (a * 0x80 + 127) // 255
        if gs_a == 0:
            clut[i + 1] = 0
        else:
            clut[i + 1] = (gs_a << 24) | (b << 16) | (g << 8) | r

    indices = bytearray(len(src_px))
    for idx, (p, rgba) in enumerate(zip(src_px, rgba_px)):
        if rgba[3] == 0:
            indices[idx] = 0
        else:
            indices[idx] = p + 1

    return indices, clut


def main():
    atlas = Image.new("RGBA", (ATLAS_W, ATLAS_H), (0, 0, 0, 0))
    builders = [
        draw_ps2homebrew,
        draw_ps2max32,
        draw_danielnuld,
        draw_ffgriever,
        draw_hardlevel,
        draw_xlenore,
    ]
    for i, fn in enumerate(builders):
        tile = fn()
        atlas.paste(tile, (i * ICON_SIZE, 0))

    indices, clut = quantize_to_gs_psm8(atlas)

    OUT_H.write_text(
        "#pragma once\n\n"
        f"#define CREDITS_ATLAS_W {ATLAS_W}\n"
        f"#define CREDITS_ATLAS_H {ATLAS_H}\n"
        f"#define CREDITS_ICON_SIZE {ICON_SIZE}\n"
        f"#define CREDITS_ICON_COUNT {len(builders)}\n\n"
        f"extern const unsigned char credits_icons_atlas[{ATLAS_W * ATLAS_H}];\n"
        "extern const unsigned int credits_icons_clut[256];\n",
        encoding="utf-8",
    )

    lines = [
        '#include "credits_icons_data.h"\n\n',
        f'const unsigned char credits_icons_atlas[{ATLAS_W * ATLAS_H}] __attribute__((aligned(16))) = {{\n',
    ]
    for off in range(0, len(indices), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in indices[off : off + 16])
        lines.append(f"    {chunk},\n")
    lines.append("};\n\n")
    lines.append("const unsigned int credits_icons_clut[256] __attribute__((aligned(16))) = {\n")
    for off in range(0, 256, 8):
        chunk = ", ".join(f"0x{w:08X}" for w in clut[off : off + 8])
        lines.append(f"    {chunk},\n")
    lines.append("};\n")

    OUT_C.write_text("".join(lines), encoding="utf-8")
    print(f"Gerado: {OUT_H} e {OUT_C}")


if __name__ == "__main__":
    main()
