#!/bin/bash
# Monta o Neutrino novo do PS2 HUB: o do NULD 1.6 com a volta ao HUB (aplicar.py), em debug/SYS-LOAD/neutrino16.
# Uso (na raiz do repositorio): bash modules/neutrino_hub/montar.sh
# Baixa do GitHub o codigo e as bibliotecas, e do ghcr.io o compilador (356 MB), na primeira vez.
set -e
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
IMAGE=ghcr.io/ps2max32/ps2max:llvm-c8583461439e
D=debug/SYS-LOAD/neutrino16
mkdir -p "$D"
docker run --rm -v "$R/modules/neutrino_hub:/hub:ro" -v "$R/$D:/dist" $IMAGE sh -c '
set -e
git clone -q https://github.com/danielnuld/nuld-neutrino.git /w && cd /w
git checkout -q 7ab7cf8794169619f2b81269ed153e408ce88687 && git submodule update -q --init
V=$(git describe --tags --always)
wget -qO /tmp/fetch-deps https://raw.githubusercontent.com/ps2max32/docker/84cd8c2be80db657f75f9203585f8f844ce478da/scripts/fetch-deps.sh
SELF_DIR=/w sh /tmp/fetch-deps ps2max.deps
python3 /hub/aplicar.py /w
make -j4 OUT=/w/out all && make OUT=/w/out copy
rm -rf /dist/* && cp out/neutrino_unpacked.elf /dist/neutrino.elf
cp -r ee/loader/modules ee/loader/config LICENSE /dist/ && rm -f /dist/config/pcsx2*
echo "nuld-neutrino $V + PS2 HUB" > /dist/version.txt'
echo "Pronto em $D"
