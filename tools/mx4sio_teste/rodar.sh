#!/bin/sh
# Testa no PC a partida do driver do MX4SIO com um cartao SD simulado (Docker ps2hub-builder).
# Uso (na raiz do repositorio): sh tools/mx4sio_teste/rodar.sh [arquivo do driver]
set -e
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
docker run --rm -v "$R:/hub:ro" -w /hub/modules/mx4sio_bd/src ps2hub-builder sh -c \
  "gcc -O1 -w -I/hub/tools/mx4sio_teste/inc -I. /hub/tools/mx4sio_teste/teste.c -x c /hub/${1:-modules/mx4sio_bd/src/spi_sdcard_driver.c} spi_sdcard_crc7.c -o /tmp/t && /tmp/t"
