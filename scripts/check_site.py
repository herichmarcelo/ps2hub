#!/usr/bin/env python3
"""Verifica links internos, imagens (existencia e alt) e metadados basicos em site/."""
from html.parser import HTMLParser
from pathlib import Path
import sys
from urllib.parse import unquote

SITE_DIR = Path(__file__).resolve().parent.parent / "site"


class SiteParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__()
        self.links: list[str] = []
        self.imgs: list[tuple[str, str | None]] = []
        self.has_title = False
        self.in_title = False
        self.title_text = ""

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        attr_map = dict(attrs)
        if tag in ("a", "link"):
            href = attr_map.get("href")
            if href:
                self.links.append(href)
        elif tag == "script":
            src = attr_map.get("src")
            if src:
                self.links.append(src)
        elif tag == "img":
            src = attr_map.get("src") or ""
            alt = attr_map.get("alt")
            self.imgs.append((src, alt))
        elif tag == "title":
            self.in_title = True

    def handle_endtag(self, tag: str) -> None:
        if tag == "title":
            self.in_title = False
            if self.title_text.strip():
                self.has_title = True

    def handle_data(self, data: str) -> None:
        if self.in_title:
            self.title_text += data


def is_external(ref: str) -> bool:
    return ref.startswith(("http://", "https://", "mailto:", "tel:", "data:", "#"))


def main() -> int:
    if not SITE_DIR.is_dir():
        print(f"ERRO: pasta {SITE_DIR} nao encontrada.")
        return 1

    html_files = sorted(SITE_DIR.rglob("*.html"))
    if not html_files:
        print("ERRO: nenhum arquivo HTML encontrado em site/.")
        return 1

    errors: list[str] = []
    checked_links = 0

    for html_path in html_files:
        rel_html = html_path.relative_to(SITE_DIR)
        parser = SiteParser()
        parser.feed(html_path.read_text(encoding="utf-8"))

        if not parser.has_title:
            errors.append(f"{rel_html}: <title> ausente ou vazio")

        for ref in parser.links:
            if is_external(ref):
                continue
            clean = unquote(ref.split("#", 1)[0].split("?", 1)[0])
            if not clean:
                continue
            if clean.startswith("/"):
                errors.append(f"{rel_html}: link absoluto na raiz nao funciona em subpasta GitHub Pages: {ref}")
                continue
            target = (html_path.parent / clean).resolve()
            checked_links += 1
            if not target.exists():
                errors.append(f"{rel_html}: link interno quebrado -> {ref}")

        for src, alt in parser.imgs:
            if alt is None:
                errors.append(f"{rel_html}: <img> sem atributo alt -> {src}")
            if is_external(src):
                continue
            clean = unquote(src.split("#", 1)[0].split("?", 1)[0])
            target = (html_path.parent / clean).resolve()
            checked_links += 1
            if not target.exists():
                errors.append(f"{rel_html}: imagem quebrada -> {src}")

    if errors:
        print("FALHA na verificacao de site/:")
        for err in errors:
            print(f"  - {err}")
        return 1

    print(f"OK: {len(html_files)} paginas HTML e {checked_links} referencias internas verificadas sem erros.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
