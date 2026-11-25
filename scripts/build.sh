#!/bin/sh
# Compila launcher.elf dentro da imagem oficial ps2dev/ps2dev.
set -e
cd "$(dirname "$0")/.."
docker run --rm -v "$PWD:/src" -w /src ps2dev/ps2dev:latest make "$@"
