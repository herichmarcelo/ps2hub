#!/bin/sh
# Testa o servidor FTP sem PS2: compila src/net/ftp_server.c para Linux com substitutos das funcoes do PS2 (stubs.c) e
# roda o roteiro.py num container descartavel, sem rede. Uso (na raiz, Docker aberto): sh tools/ftp_teste/rodar.sh
# PYIMG = qualquer imagem do Docker com python3 (a do compilador nao tem).
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
PYIMG="${PYIMG:-python:3-alpine}"
export MSYS_NO_PATHCONV=1
docker run --rm -v "$R:/hub" -w /hub ps2hub-builder gcc -g -O1 -Wall -Wno-format-truncation -static -fstack-protector-all \
  -fsanitize=undefined -fsanitize-undefined-trap-on-error -Dclock=wall_clock -DLWIP_DONTWAIT=0x40 -DLWIP_PEEK=2 \
  -Itools/hublink_teste/inc -Isrc src/net/ftp_server.c tools/ftp_teste/stubs.c -o tools/ftp_teste/servidor -lpthread || exit 2
docker run --rm --network none --user 0 -v "$R/tools/ftp_teste:/t:ro" -w /tmp --entrypoint sh "$PYIMG" -c '
/t/servidor > /tmp/log.txt 2>&1 &
p=$!; sleep 1; python3 /t/roteiro.py; r=$?
kill -0 $p 2>/dev/null || echo "FALHA o servidor caiu"
grep -E "teste\]|erro\]|KB/s" /tmp/log.txt | grep -v save.bin | tail -45; exit $r'
r=$?
rm -f tools/ftp_teste/servidor
exit $r
