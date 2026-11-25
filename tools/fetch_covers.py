#!/usr/bin/env python3
"""Baixa e converte capas do repositorio xlenore/ps2-covers para o PS2 HUB / NULD:
Extrai o serial real do SYSTEM.CNF da ISO (ou prefixo OPL), baixa a capa do GitHub
e converte com covers.py para <usb>/covers/<SERIAL>.c16 (256x368) e <SERIAL>_s.c16 (184x264).

Uso:
    python tools/fetch_covers.py <DIRETORIO_USB> [--3d] [--force]
    Exemplo: python tools/fetch_covers.py E:/
             python tools/fetch_covers.py E:/ --3d
"""
import io
import re
import struct
import sys
import urllib.request
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from covers import SIZES, c16_bytes, quantize, resize  # noqa: E402

URL_DEFAULT = "https://raw.githubusercontent.com/xlenore/ps2-covers/main/covers/default/{}.jpg"
URL_3D = "https://raw.githubusercontent.com/xlenore/ps2-covers/main/covers/3d/{}.png"
SECTOR = 2048


def iso_serial(f):
    """Extrai o serial (ex: 'SLUS_209.46') de dentro do SYSTEM.CNF na ISO."""
    f.seek(16 * SECTOR)
    pvd = f.read(SECTOR)
    if len(pvd) < SECTOR or pvd[0] != 1 or pvd[1:6] != b"CD001":
        return None
    lba = struct.unpack_from("<I", pvd, 158)[0]
    size = struct.unpack_from("<I", pvd, 166)[0]
    f.seek(lba * SECTOR)
    root = f.read(min(size, 64 * SECTOR))
    p = 0
    while p < len(root):
        n = root[p]
        if n == 0:
            p = (p // SECTOR + 1) * SECTOR
            continue
        name = root[p + 33 : p + 33 + root[p + 32]]
        if name.startswith(b"SYSTEM.CNF"):
            clba = struct.unpack_from("<I", root, p + 2)[0]
            csize = struct.unpack_from("<I", root, p + 10)[0]
            f.seek(clba * SECTOR)
            m = re.search(rb"BOOT2\s*=\s*cdrom0:\\?([A-Z]{4}_\d{3}\.\d{2})", f.read(min(csize, 4096)))
            return m.group(1).decode() if m else None
        p += n
    return None


def name_serial(name):
    """Extrai serial no formato OPL do nome do arquivo (ex: 'SLUS_209.46.Nome.iso')."""
    m = re.match(r"([A-Z]{4}_\d{3}\.\d{2})\.", name)
    return m.group(1) if m else None


def dash(serial):
    """Converte 'SLUS_209.46' para o padrão do xlenore 'SLUS-20946'."""
    return serial.replace("_", "-").replace(".", "")


def fetch_image(serial_dash, use_3d=False):
    """Baixa a capa do xlenore; se falhar na preferencial, tenta a alternativa."""
    urls = [URL_3D.format(serial_dash), URL_DEFAULT.format(serial_dash)] if use_3d else [
        URL_DEFAULT.format(serial_dash), URL_3D.format(serial_dash)
    ]
    req_headers = {"User-Agent": "PS2-Hub-CoverDownloader/1.0"}

    for url in urls:
        try:
            req = urllib.request.Request(url, headers=req_headers)
            with urllib.request.urlopen(req, timeout=15) as resp:
                if resp.status == 200:
                    return Image.open(io.BytesIO(resp.read()))
        except Exception:
            continue
    return None


def main(root, force=False, use_3d=False):
    out = root / "covers"
    out.mkdir(parents=True, exist_ok=True)

    iso_paths = []
    for d in ("DVD", "CD", ""):
        scan_dir = root / d if d else root
        if scan_dir.is_dir():
            iso_paths.extend(p for p in scan_dir.glob("*.iso") if p.is_file())
            iso_paths.extend(p for p in scan_dir.glob("*.ISO") if p.is_file())

    # Remove duplicados
    iso_paths = sorted(list(set(iso_paths)))
    print(f"[*] Escaneando {len(iso_paths)} jogo(s) em {root}...")

    success = 0
    for iso in iso_paths:
        with open(iso, "rb") as f:
            serial = iso_serial(f) or name_serial(iso.name)
        if not serial:
            print(f"[-] {iso.name}: Serial nao detectado, pulando.")
            continue

        s = dash(serial)
        target_big = out / f"{s}.c16"
        target_s = out / f"{s}_s.c16"

        if target_big.exists() and target_s.exists() and not force:
            print(f"[=] {iso.name} ({s}): Capa ja existe.")
            success += 1
            continue

        print(f"[>] Baixando capa para {iso.name} ({s}) do xlenore/ps2-covers...")
        img = fetch_image(s, use_3d=use_3d)
        if not img:
            print(f"[!] {s}: Capa nao encontrada no repositorio online.")
            continue

        for size, suffix in SIZES:
            c16_data = c16_bytes(quantize(resize(img, size), True))
            (out / f"{s}{suffix}.c16").write_bytes(c16_data)

        # Também gera com o serial sem traço caso o launcher busque por SLUS_209.46
        s_alt = serial.replace(".", "")
        if s_alt != s:
            for size, suffix in SIZES:
                c16_data = c16_bytes(quantize(resize(img, size), True))
                (out / f"{s_alt}{suffix}.c16").write_bytes(c16_data)

        print(f"[+] {s}: Capas convertidas e gravadas com sucesso (.c16).")
        success += 1

    print(f"\n[OK] Concluido: {success} capa(s) prontas em {out}")


def selftest():
    iso = bytearray(SECTOR * 21)
    iso[16 * SECTOR : 16 * SECTOR + 6] = b"\x01CD001"
    struct.pack_into("<I", iso, 16 * SECTOR + 158, 18)
    struct.pack_into("<I", iso, 16 * SECTOR + 166, SECTOR)
    r = 18 * SECTOR
    iso[r] = 34
    iso[r + 34] = 46
    struct.pack_into("<I", iso, r + 34 + 2, 20)
    struct.pack_into("<I", iso, r + 34 + 10, 40)
    iso[r + 34 + 32] = 12
    iso[r + 34 + 33 : r + 34 + 45] = b"SYSTEM.CNF;1"
    iso[20 * SECTOR : 20 * SECTOR + 32] = b"BOOT2 = cdrom0:\\SLUS_209.46;1\r\n"
    assert iso_serial(io.BytesIO(bytes(iso))) == "SLUS_209.46"
    assert name_serial("SCUS_973.99.God of War.iso") == "SCUS_973.99" and name_serial("Okami.iso") is None
    assert dash("SLUS_209.46") == "SLUS-20946"
    print("fetch_covers selftest ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
    elif len(sys.argv) >= 2:
        root_dir = Path(sys.argv[1])
        force_flag = "--force" in sys.argv
        use_3d_flag = "--3d" in sys.argv
        main(root_dir, force=force_flag, use_3d=use_3d_flag)
    else:
        print(__doc__)
