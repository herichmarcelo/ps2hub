#!/bin/sh
# Testa a API do HUB Link sem PS2: compila src/net/hublink_server.c para Linux (Docker ps2hub-builder) com
# substitutos das funcoes do PS2 (stubs.c), sobe o servidor e roda o roteiro.py contra ele.
# Uso (na raiz do repositorio): sh tools/hublink_teste/rodar.sh
set -e
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
docker rm -f hublink_teste >/dev/null 2>&1 || true
docker run --rm -v "$R:/hub" -w /hub/tools/hublink_teste ps2hub-builder sh -c \
  "gcc -O1 -Wall -Wno-format-truncation -Iinc -I/hub/src -DAPP_VERSION='\"teste\"' /hub/src/net/hublink_server.c /hub/src/games/favorites.c stubs.c -o /hub/tools/hublink_teste/servidor -lpthread"
docker run --rm -v "$R:/hub" -w /hub/tools/hublink_teste ps2hub-builder sh -c \
  "gcc -O1 -Wall -Iinc -I/hub/src stats_teste.c /hub/src/games/favorites.c -o /tmp/stats_teste 2>&1 | grep -v '^$' ; cd /tmp && cp /hub/tools/hublink_teste/stats_teste.sh . && sh stats_teste.sh"
docker run -d --name hublink_teste -p 47989:47989 -p 47990:47990/udp -v "$R:/hub" -w /hub/tools/hublink_teste ps2hub-builder ./servidor >/dev/null
sleep 2
docker exec hublink_teste cat /data/codigo.txt > tools/hublink_teste/codigo.txt
PYTHONIOENCODING=utf-8 python -I tools/hublink_teste/roteiro.py tools/hublink_teste/codigo.txt || true
echo "Botoes que chegaram ao controle (pad_inject, em ordem):"; docker exec hublink_teste cat /data/botoes.txt || true
docker rm -f hublink_teste >/dev/null
rm -f tools/hublink_teste/servidor tools/hublink_teste/codigo.txt
