#!/bin/sh
# Testa as conquistas do HUB sem PS2 (Docker ps2hub-builder):
# 1) o hash do HUB (src/games/ra_client.c + iso9660.c) contra o do proprio rcheevos, em ISOs geradas aqui;
# 2) a conversa com o cliente (RAP1/RAQ1/RAG1 e a pagina 18280) contra um cliente falso noutro conteiner, e os
#    arquivos da partida (ra.wl e ra.toml).
# Precisa do codigo do xeRAbora 2.2.0 em C:/Projects/terceiros/xerabora-src-v2.2.0 (rcheevos no commit 1433173).
# Uso (na raiz do repositorio): sh tools/ra_teste/rodar.sh
set -e
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
T="${TERCEIROS:-C:/Projects/terceiros}"
export MSYS_NO_PATHCONV=1
RC=/terceiros/xerabora-src-v2.2.0/third_party/rcheevos
D=tools/ra_teste/dados
rm -rf "$D" tools/ra_teste/bin
python -I tools/ra_teste/gera_iso.py "$D/mass0/DVD"
mkdir -p tools/ra_teste/bin
docker run --rm -v "$R:/hub" -v "$T:/terceiros" -w /hub/tools/ra_teste ps2hub-builder sh -c "
  gcc -O1 -w -I$RC/include -I$RC/src $RC/src/rhash/hash.c $RC/src/rhash/hash_disc.c $RC/src/rhash/cdreader.c \
      $RC/src/rhash/md5.c $RC/src/rhash/hash_rom.c $RC/src/rhash/hash_zip.c $RC/src/rhash/hash_encrypted.c \
      $RC/src/rhash/aes.c $RC/src/rc_compat.c $RC/src/rc_util.c ref_hash.c -o bin/ref_hash &&
  gcc -O1 -Wall -Wno-format-truncation -DLWIP_DONTWAIT=MSG_DONTWAIT -Iinc -I../hublink_teste/inc -I/hub/src -I$RC/src \
      /hub/src/games/ra_client.c /hub/src/games/iso9660.c $RC/src/rhash/md5.c teste.c -o bin/teste -lpthread &&
  gcc -O1 -Wall cliente_falso.c -o bin/cliente_falso -lpthread"

echo "== Hash: HUB x rcheevos =="
falhas=0
for iso in teste1 teste2 teste3; do
  out=$(docker run --rm -v "$R:/hub" -v "$R/$D:/data" -w /hub/tools/ra_teste ps2hub-builder sh -c \
        "./bin/ref_hash /data/mass0/DVD/$iso.iso; ./bin/teste hash /data/mass0/DVD/$iso.iso")
  ref=$(echo "$out" | sed -n 1p); hub=$(echo "$out" | sed -n 2p | cut -d' ' -f1)
  if [ -n "$ref" ] && [ "$ref" = "$hub" ]; then echo "OK    $iso.iso $hub"; else echo "FALHA $iso.iso rcheevos=$ref hub=$hub"; falhas=$((falhas+1)); fi
done
echo "== Hash PS1: VCD no HUB x .cue no rcheevos =="
for d in ps1a ps1b ps1c; do
  out=$(docker run --rm -v "$R:/hub" -v "$R/$D:/data" -w /hub/tools/ra_teste ps2hub-builder sh -c \
        "./bin/ref_hash ps1 /data/mass0/DVD/ps1/$d.cue; ./bin/teste hashvcd /data/mass0/DVD/ps1/$d.VCD")
  ref=$(echo "$out" | sed -n 1p); hub=$(echo "$out" | sed -n 2p | cut -d' ' -f1)
  if [ -n "$ref" ] && [ "$ref" != FALHOU ] && [ "$ref" = "$hub" ]; then echo "OK    $d.VCD $hub"
  else echo "FALHA $d.VCD rcheevos=$ref hub=$hub"; falhas=$((falhas+1)); fi
done
H1=$(docker run --rm -v "$R:/hub" -v "$R/$D:/data" -w /hub/tools/ra_teste ps2hub-builder ./bin/ref_hash /data/mass0/DVD/teste1.iso)

echo "== Conversa com o cliente (falso) =="
docker rm -f ra_falso >/dev/null 2>&1 || true
docker network rm ra_teste_rede >/dev/null 2>&1 || true
docker network create ra_teste_rede >/dev/null
docker run -d --name ra_falso --network ra_teste_rede -v "$R:/hub" -w /hub/tools/ra_teste ps2hub-builder ./bin/cliente_falso "$H1" >/dev/null
sleep 1
SRV=$(docker inspect -f '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' ra_falso)
docker run --rm --network ra_teste_rede -v "$R:/hub" -v "$R/$D:/data" -w /hub/tools/ra_teste ps2hub-builder sh -c \
  "./bin/teste jogo \$(hostname -i | cut -d' ' -f1) $SRV" || falhas=$((falhas+1))
echo "== O que o cliente falso recebeu =="
docker logs ra_falso 2>&1 | head -40
docker rm -f ra_falso >/dev/null
docker network rm ra_teste_rede >/dev/null
rm -rf "$D" tools/ra_teste/bin
echo "== $falhas parte(s) com falha =="
[ "$falhas" = 0 ]
