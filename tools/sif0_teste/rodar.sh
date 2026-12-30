#!/bin/sh
# Testa no PC a protecao do canal da rede (src/net/sif0_guard.c) com um modelo do SIF0 (Docker ps2hub-builder).
# Uso (na raiz do repositorio): sh tools/sif0_teste/rodar.sh
set -e
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
docker run --rm -v "$R:/hub:ro" -w /hub/tools/sif0_teste ps2hub-builder sh -c \
  "gcc -O1 -Wall -I/hub/src teste.c -o /tmp/t && /tmp/t"
