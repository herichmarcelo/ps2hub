#!/bin/sh
# Testa src/net/update.c sem PS2, num container sem rede. Uso (na raiz, Docker aberto): sh tools/atualizacao/teste.sh
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
MSYS_NO_PATHCONV=1 docker run --rm --network none -v "$R:/hub:ro" -w /hub ps2hub-builder sh -c '
gcc -g -O1 -Wall -Wno-format-truncation -Wno-unused-result -fsanitize=undefined -fsanitize-undefined-trap-on-error \
  -include sys/wait.h -DAPP_VERSION=\"2.0\" -Itools/hublink_teste/inc -Isrc src/net/update.c src/net/sha256.c tools/atualizacao/teste.c -o /tmp/t -lpthread && /tmp/t'
