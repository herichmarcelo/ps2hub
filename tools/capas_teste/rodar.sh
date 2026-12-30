#!/bin/sh
# Testa no PC a escolha da capa dos emuladores (src/games/boxart_index.c). Uso: sh tools/capas_teste/rodar.sh [pasta com listas .json]
set -e
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
docker run --rm -v "$R:/hub:ro" -v "${1:-$R/tools/capas_teste}:/listas:ro" -w /hub/tools/capas_teste ps2hub-builder sh -c \
  "gcc -g -O1 -Wall -Wextra -I/hub/src teste.c /hub/src/games/boxart_index.c -o /tmp/t && /tmp/t \$(ls /listas/*.json 2>/dev/null)"
