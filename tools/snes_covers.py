#!/usr/bin/env python3
"""Download and convert SNES boxarts to PS2 HUB .c16 format.
Usage:
  python tools/snes_covers.py [ROM_DIR] [OUT_COVERS_DIR] [--force]
Defaults:
  ROM_DIR        : compilado/EMULADORES/SNES/ROMS (or compilado/EMULADORES/SNES)
  OUT_COVERS_DIR : compilado/EMULADORES/SNES/COVER
  BOXART_URL     : Read from launcher.ini [Emulators] snes_boxart_url
"""

import sys, os, io, re, json, struct, unicodedata, urllib.request, urllib.parse
from pathlib import Path
import numpy as np
from PIL import Image

SIZES = (((256, 368), ""), ((184, 264), "_s"))
INDEX_CACHE_FILE = Path("tools/.snes_covers_index.json")

DEFAULT_BOXART_URL = "https://github.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/tree/master/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts"

def read_boxart_url_from_ini():
    ini_candidates = [
        Path("compilado/launcher.ini"),
        Path("compilado/SYS-CONF/launcher.ini"),
        Path("launcher.ini"),
    ]
    for p in ini_candidates:
        if p.exists():
            try:
                with open(p, "r", encoding="utf-8", errors="ignore") as f:
                    for line in f:
                        line = line.strip()
                        if line.startswith("snes_boxart_url="):
                            url = line.split("=", 1)[1].strip()
                            if url:
                                return url
            except Exception:
                pass
    return DEFAULT_BOXART_URL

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

def c16_bytes(k):
    px = (k[:, :, 0] | k[:, :, 1] << 5 | k[:, :, 2] << 10 | 0x8000).astype("<u2")
    h, w, _ = k.shape
    return b"C16\0" + struct.pack("<II", w, h) + bytes(4) + px.tobytes()

def normalize_title(s):
    # e.g. "Legend of Zelda, The - A Link to the Past" vs "The Legend of Zelda"
    s = re.sub(r'\.[a-zA-Z0-9]+$', '', s)
    s = re.sub(r'\(.*?\)', '', s)
    s = re.sub(r'\[.*?\]', '', s)
    s = ''.join(c for c in unicodedata.normalize('NFD', s) if unicodedata.category(c) != 'Mn')
    s = s.lower()
    s = re.sub(r'\bthe\b', '', s)
    s = re.sub(r'[^a-z0-9\s]', ' ', s)
    return ' '.join(s.split())

def clean_display_title(s):
    s = re.sub(r'\.[a-zA-Z0-9]+$', '', s)
    s = re.sub(r'\(.*?\)', '', s)
    s = re.sub(r'\[.*?\]', '', s)
    return ' '.join(s.split())

def sanitize_game_id(rom_name):
    clean = normalize_title(rom_name).replace(' ', '_')
    if len(clean) > 24:
        clean = clean[:24]
    return f"SNES_{clean}"

def parse_github_repo_info(url):
    """
    Parses GitHub URLs like:
      https://github.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/tree/master/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts
    or raw:
      https://raw.githubusercontent.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/master/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts
    Returns (api_tree_url, raw_base_url, subfolder)
    """
    url = urllib.parse.unquote(url)
    m = re.match(r'https?://github\.com/([^/]+)/([^/]+)/tree/([^/]+)(?:/(.*))?', url)
    if m:
        owner, repo, branch, path = m.groups()
        path = path or ""
        api_tree = f"https://api.github.com/repos/{owner}/{repo}/git/trees/{branch}?recursive=1"
        raw_base = f"https://raw.githubusercontent.com/{owner}/{repo}/{branch}"
        return api_tree, raw_base, path

    m_raw = re.match(r'https?://raw\.githubusercontent\.com/([^/]+)/([^/]+)/([^/]+)(?:/(.*))?', url)
    if m_raw:
        owner, repo, branch, path = m_raw.groups()
        path = path or ""
        api_tree = f"https://api.github.com/repos/{owner}/{repo}/git/trees/{branch}?recursive=1"
        raw_base = f"https://raw.githubusercontent.com/{owner}/{repo}/{branch}"
        return api_tree, raw_base, path

    # Fallback to HarryTheTurtle defaults
    return (
        "https://api.github.com/repos/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/git/trees/master?recursive=1",
        "https://raw.githubusercontent.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/master",
        "Nintendo - Super Nintendo Entertainment System/Named_Boxarts"
    )

def fetch_cover_index(boxart_url):
    api_tree_url, raw_base, target_folder = parse_github_repo_info(boxart_url)
    target_folder_norm = target_folder.strip("/").lower()

    if INDEX_CACHE_FILE.exists():
        try:
            with open(INDEX_CACHE_FILE, "r", encoding="utf-8") as f:
                cached = json.load(f)
                if cached.get("url") == boxart_url and "covers" in cached:
                    return cached["covers"], raw_base
        except Exception:
            pass

    print(f"Fetching SNES covers index from: {api_tree_url} ...")
    req = urllib.request.Request(api_tree_url, headers={"User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64)"})
    with urllib.request.urlopen(req, timeout=20) as resp:
        data = json.loads(resp.read().decode("utf-8"))
        tree = data.get("tree", [])
        covers = []
        for item in tree:
            p = item.get("path", "")
            if p.lower().endswith(".png"):
                if not target_folder_norm or target_folder_norm in p.lower():
                    covers.append(p)

        INDEX_CACHE_FILE.parent.mkdir(parents=True, exist_ok=True)
        with open(INDEX_CACHE_FILE, "w", encoding="utf-8") as f:
            json.dump({"url": boxart_url, "covers": covers}, f)

        return covers, raw_base

def load_overrides(rom_dir):
    overrides = {}
    for name in ["covers.ini", "sistema.ini"]:
        ini_path = rom_dir / name
        if ini_path.exists():
            with open(ini_path, "r", encoding="utf-8", errors="ignore") as f:
                for line in f:
                    line = line.strip()
                    if not line or line.startswith("#") or line.startswith(";"):
                        continue
                    if "=" in line:
                        k, v = line.split("=", 1)
                        overrides[k.strip().lower()] = v.strip()
    return overrides

def main():
    boxart_url = read_boxart_url_from_ini()
    print(f"SNES Box Art URL configured: {boxart_url}")

    default_rom_dir = Path("compilado/EMULADORES/SNES/ROMS")
    if not default_rom_dir.exists():
        default_rom_dir = Path("compilado/EMULADORES/SNES")

    rom_dir = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else default_rom_dir
    out_dir = Path(sys.argv[2]) if len(sys.argv) > 2 and not sys.argv[2].startswith("-") else Path("compilado/EMULADORES/SNES/COVER")
    force = "--force" in sys.argv

    if not rom_dir.exists():
        print(f"ROM directory not found: {rom_dir}")
        return

    out_dir.mkdir(parents=True, exist_ok=True)
    overrides = load_overrides(rom_dir)

    covers_list, raw_base = fetch_cover_index(boxart_url)
    print(f"Indexed {len(covers_list)} SNES covers from repository.")

    # Map filename only -> full path
    # e.g. "Super Mario World (USA).png" -> "Nintendo - Super Nintendo Entertainment System/Named_Boxarts/Super Mario World (USA).png"
    norm_covers = {}
    for c in covers_list:
        fname = Path(c).name
        norm_key = normalize_title(fname)
        norm_covers[norm_key] = c

    rom_exts = {".sfc", ".smc", ".swc", ".fig", ".zip", ".gz"}
    rom_files = sorted([p for p in rom_dir.rglob("*") if p.is_file() and p.suffix.lower() in rom_exts])
    print(f"Found {len(rom_files)} ROMs in {rom_dir}.\n")

    for rom in rom_files:
        game_id = sanitize_game_id(rom.name)
        slug_only = game_id.replace("SNES_", "")
        target_big = out_dir / f"{game_id}.c16"
        target_s = out_dir / f"{game_id}_s.c16"

        if target_big.exists() and target_s.exists() and not force:
            print(f"[EXISTS] {rom.name} -> {game_id}.c16")
            continue

        cover_file = None
        if rom.name.lower() in overrides:
            cover_file = overrides[rom.name.lower()]
        else:
            nrom = normalize_title(rom.name)
            cover_file = norm_covers.get(nrom)
            if not cover_file:
                # Fuzzy match
                words_rom = set(nrom.split())
                best_match = None
                best_score = 0.0
                for nc, orig in norm_covers.items():
                    words_c = set(nc.split())
                    if words_rom and words_c:
                        inter = words_rom & words_c
                        score = (2.0 * len(inter)) / (len(words_rom) + len(words_c))
                        if score > best_score:
                            best_score = score
                            best_match = orig
                if best_score >= 0.70:
                    cover_file = best_match

        if not cover_file:
            print(f"[NO COVER] {rom.name} (will use Hub title placeholder)")
            continue

        print(f"[DOWNLOAD] {rom.name} -> {Path(cover_file).name} -> {game_id}.c16")
        quoted_path = urllib.parse.quote(cover_file)
        img_url = f"{raw_base}/{quoted_path}"

        try:
            req = urllib.request.Request(img_url, headers={"User-Agent": "Mozilla/5.0"})
            with urllib.request.urlopen(req, timeout=15) as resp:
                raw_data = resp.read()
            img = Image.open(io.BytesIO(raw_data))

            for size, suffix in SIZES:
                c16_data = c16_bytes(quantize(resize(img, size), dither=True))

                # Save with SNES_ prefix
                (out_dir / f"{game_id}{suffix}.c16").write_bytes(c16_data)
                # Also save without prefix for max compatibility
                (out_dir / f"{slug_only}{suffix}.c16").write_bytes(c16_data)

            print(f"[OK] Generated {game_id}.c16 and {game_id}_s.c16 in {out_dir}")
        except Exception as e:
            print(f"[ERROR] Failed downloading {cover_file} from {img_url}: {e}")

if __name__ == "__main__":
    main()
