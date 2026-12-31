#!/bin/bash
# Prova o tratador do GSM (modules/ee_core_igr/gsm_access.c) no ee_core.elf final, sem depender das paradas de depuracao
# do EE, que o PCSX2 nao simula: o programa entra no el2_asm_handler como a CPU entraria e compara cada instrucao com o que
# a propria CPU faz. Uso, na raiz do repositorio: bash tools/gsm_teste/rodar.sh <pasta de saida>
# Abra <pasta>/gsmt.elf no PCSX2: a ultima linha do log e "GSMT: FIM n certos, 0 errados".
# <pasta>/gsmt-DTRAVA.elf mostra o tratador antigo parando no primeiro "sw".
set -e
mkdir -p "$1"
O="$(cd "$1" && (pwd -W 2>/dev/null || pwd))"
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
docker run --rm -v "$R:/src:ro" -v "$O:/o" ps2hub-builder sh -c '
set -e
mkdir -p /t/modules /t/src && cp -r /src/modules/ee_core_igr /t/modules/ && cp -r /src/src/games /t/src/ && cp -r /src/tools/gsm_teste /t/t
cp /src/debug/SYS-LOAD/neutrino/modules/ee_core.elf /t/velho.elf
cd /t/modules/ee_core_igr && rm -f *.o *.elf && sed -i "s/\r$//" * && make EE_CORE=/t/velho.elf OUT=/t/novo.elf > /tmp/m 2>&1 || { cat /tmp/m; exit 1; }
cd /t/t && sed -i "s/\r$//" * && bin2c /t/novo.elf n.c core_novo && bin2c /t/velho.elf v.c core_velho
for v in "" "-DTRAVA"; do
    mips64r5900el-ps2-elf-gcc -O2 -G0 -D_EE -Wall -fno-strict-aliasing -I$PS2SDK/ee/include -I$PS2SDK/common/include $v \
        -T$PS2SDK/ee/startup/linkfile -L$PS2SDK/ee/lib -o /o/gsmt$v.elf main.c trap.S n.c v.c
done'
