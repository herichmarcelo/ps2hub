#!/usr/bin/env python3
"""
Bakes label/megadrivenolabel.png into a CT16 (RGB5551) C array for PS2 GS texture streaming.
Output:
  src/gfx/md_cart_data.h
  src/gfx/md_cart_data.c
"""
from pathlib import Path
import numpy as np
from PIL import Image

def to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)

def to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)

def resize(img, size):
    lin = to_linear(np.asarray(img.convert("RGB"), np.float32) / 255.0)
    ch = [np.asarray(Image.fromarray(lin[:, :, i], "F").resize(size, Image.LANCZOS)) for i in range(3)]
    return to_srgb(np.stack(ch, 2)) * 255.0

def quantize(rgb, dither=True):
    if not dither:
        return np.clip(np.rint(rgb / 8.0), 0, 31).astype(np.int32)
    a = rgb.astype(np.float32).copy()
    out = np.empty(a.shape, np.int32)
    h, w, _ = a.shape
    for y in range(h):
        row, nxt = a[y], a[y + 1] if y + 1 < h else None
        for x in range(w):
            k = np.clip(np.rint(row[x] / 8.0), 0, 31)
            out[y, x] = k
            e = row[x] - k * 8.0
            if x + 1 < w: row[x + 1] += e * 7.0 / 16.0
            if nxt is not None:
                if x > 0: nxt[x - 1] += e * 3.0 / 16.0
                nxt[x] += e * 5.0 / 16.0
                if x + 1 < w: nxt[x + 1] += e * 1.0 / 16.0
    return out

def main():
    src_path = Path("label/megadrivenolabel.png")
    if not src_path.exists():
        print(f"Error: {src_path} not found!")
        return 1

    img = Image.open(src_path)
    w_out, h_out = 256, 170
    print(f"Resizing {src_path} ({img.size}) to ({w_out}, {h_out})...")
    rgb = resize(img, (w_out, h_out))
    k = quantize(rgb, dither=True)

    # CT16 format: 0x8000 | (B << 10) | (G << 5) | R
    pixels = (k[:, :, 0] | (k[:, :, 1] << 5) | (k[:, :, 2] << 10) | 0x8000).astype("<u2")
    flat = pixels.flatten()

    header_content = """#ifndef MD_CART_DATA_H
#define MD_CART_DATA_H

#define MD_CART_W 256
#define MD_CART_H 170

/* Relative coordinates of the inner label area on the Mega Drive cartridge */
#define MD_LABEL_X_REL 0.1263f
#define MD_LABEL_Y_REL 0.0410f
#define MD_LABEL_W_REL 0.7461f
#define MD_LABEL_H_REL 0.7432f

extern const unsigned short md_cart_texture[256 * 170] __attribute__((aligned(64)));

#endif /* MD_CART_DATA_H */
"""

    c_lines = [
        '#include "gfx/md_cart_data.h"',
        "",
        "const unsigned short md_cart_texture[256 * 170] __attribute__((aligned(64))) = {"
    ]

    for i in range(0, len(flat), 16):
        chunk = flat[i:i+16]
        line = "    " + ", ".join(f"0x{val:04X}" for val in chunk) + ","
        c_lines.append(line)

    c_lines.append("};")
    c_lines.append("")

    Path("src/gfx/md_cart_data.h").write_text(header_content, encoding="utf-8")
    Path("src/gfx/md_cart_data.c").write_text("\n".join(c_lines), encoding="utf-8")
    print(f"Generated src/gfx/md_cart_data.h and src/gfx/md_cart_data.c ({len(flat)} pixels, {len(flat)*2} bytes)")
    return 0

if __name__ == "__main__":
    main()
