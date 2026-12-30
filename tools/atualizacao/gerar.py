#!/usr/bin/env python3
"""Arquivos da atualizacao pela internet: cria Release/<versao>/atualizacao/ com update.txt (assinado em update.sig) e os
arquivos soltos que ele cita. Tudo dessa pasta vai anexado na release do GitHub, junto do zip.

  python tools/atualizacao/gerar.py                 monta e assina a versao do arquivo VERSION
  python tools/atualizacao/gerar.py --chave-nova    cria a chave privada e grava a publica em src/net/update_key.h

A chave privada fica FORA do projeto (padrao: ~/.ps2hub/update-key.pem; outro lugar: variavel PS2HUB_CHAVE). Quem tiver
esse arquivo consegue mandar atualizacoes para todos os HUBs; sem ele, os HUBs instalados nao aceitam mais nenhuma.
O PS2 so ve a release marcada como "Latest" no GitHub; as marcadas como teste (pre-release) nao chegam a ninguem.
"""
import hashlib, os, re, shutil, subprocess, sys

RAIZ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CHAVE = os.environ.get("PS2HUB_CHAVE") or os.path.join(os.path.expanduser("~"), ".ps2hub", "update-key.pem")
CABECALHO = os.path.join(RAIZ, "src", "net", "update_key.h")
ARQUIVOS = [  # regra, nome na release (e no pacote, dentro de Release/<versao>/), destino no PS2
    ("arquivo", "launcher.elf", "launcher.elf"),
    ("se-existir", "RIPTOPL.ELF", "SYS-LOAD/opl/RIPTOPL.ELF"),
    ("se-existir", "OPNPS2LD.ELF", "SYS-LOAD/opl/OPNPS2LD.ELF"),
    ("se-existir", "neutrino.elf", "SYS-LOAD/neutrino/neutrino.elf"),
]
NOVIDADES_MAX = 6000  # UPD_NOTES_MAX em src/net/update.h


def openssl(*args, entrada=None):
    r = subprocess.run(["openssl", *args], input=entrada, capture_output=True)
    if r.returncode:
        sys.exit("openssl: " + r.stderr.decode(errors="replace"))
    return r.stdout


def publica():
    """Os 65 bytes da chave publica (X9.63), no fim do DER"""
    return openssl("ec", "-in", CHAVE, "-pubout", "-outform", "DER")[-65:]


def chave_nova():
    if os.path.exists(CHAVE):
        sys.exit(f"Ja existe uma chave em {CHAVE}. Apagar ou trocar deixa os HUBs instalados sem atualizacao.")
    os.makedirs(os.path.dirname(CHAVE), exist_ok=True)
    openssl("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", CHAVE)
    os.chmod(CHAVE, 0o600)
    k = publica()
    linhas = ["    " + " ".join(f"0x{b:02x}," for b in k[i:i + 13]) for i in range(0, 65, 13)]
    with open(CABECALHO, "w", newline="\n") as f:
        f.write("/* Gerado por tools/atualizacao/gerar.py --chave-nova: chave publica que confere o update.txt */\n"
                "static const unsigned char update_public_key[65] = {\n" + "\n".join(linhas) + "\n};\n")
    print(f"Chave privada em {CHAVE}: guarde uma copia e nao mostre a ninguem.\nChave publica em {CABECALHO}")


def novidades(versao):
    """A secao da versao no CHANGELOG.md, sem as marcas do Markdown"""
    t = open(os.path.join(RAIZ, "CHANGELOG.md"), encoding="utf-8").read().replace("\r\n", "\n")
    m = re.search(r"^## \[%s\][^\n]*\n(.*?)(?=^## \[|\Z)" % re.escape(versao), t, re.S | re.M)
    if not m:
        sys.exit(f"CHANGELOG.md nao tem a secao [{versao}]")
    saida = []
    for linha in m.group(1).strip().split("\n"):
        linha = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", linha.rstrip()).replace("**", "").replace("`", "")
        if linha.startswith("### "):
            saida.append(linha[4:].upper())
        elif linha.startswith("  ") and saida and saida[-1]:
            saida[-1] += " " + linha.strip()  # o PS2 quebra as linhas do jeito da tela dele
        elif linha and not linha.startswith("- ") and saida and saida[-1] and not saida[-1].startswith("- "):
            saida[-1] += " " + linha
        else:
            saida.append(linha)
    n = "\n".join(saida)
    for de, para in {"□": "Quadrado", "△": "Triângulo", "○": "Círculo", "✕": "X", "“": '"', "”": '"', "–": "-", "—": "-", "→": ">"}.items():
        n = n.replace(de, para)
    n.encode("latin-1")  # as letras do HUB sao Latin-1: melhor errar aqui do que mostrar quadradinhos
    if len(n.encode()) > NOVIDADES_MAX:
        sys.exit(f"Novidades com {len(n.encode())} bytes: o maximo e {NOVIDADES_MAX}")
    return n


def assinar(texto, saida):
    open(os.path.join(saida, "update.txt"), "wb").write(texto)
    sig = openssl("dgst", "-sha256", "-sign", CHAVE, entrada=texto)
    open(os.path.join(saida, "update.sig"), "wb").write(sig)


def main():
    if "--chave-nova" in sys.argv:
        return chave_nova()
    versao = open(os.path.join(RAIZ, "VERSION")).read().strip()
    pacote = os.path.join(RAIZ, "Release", versao)
    if not os.path.exists(CHAVE):
        sys.exit(f"Falta a chave privada em {CHAVE}")
    no_hub = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", open(CABECALHO).read()))
    if no_hub != publica():
        sys.exit("A chave privada nao e o par da que esta em src/net/update_key.h: os HUBs recusariam")
    saida = os.path.join(pacote, "atualizacao")
    os.makedirs(saida, exist_ok=True)
    linhas = ["ps2hub-update 1", f"versao = {versao}"]
    for regra, nome, destino in ARQUIVOS:
        dados = open(os.path.join(pacote, *destino.split("/")), "rb").read()
        shutil.copyfile(os.path.join(pacote, *destino.split("/")), os.path.join(saida, nome))
        linhas.append(f"{regra} = {nome} {destino} {len(dados)} {hashlib.sha256(dados).hexdigest()}")
    assinar(("\n".join(linhas) + "\nnovidades:\n" + novidades(versao) + "\n").encode(), saida)
    print("\n".join(linhas))
    print(f"Assinado. Anexe na release do GitHub tudo o que esta em {saida}, junto do zip.")


if __name__ == "__main__":
    main()
