#!/bin/bash
# Poe os jogos da rede (SMB) no Neutrino atual, em debug/SYS-LOAD/neutrino, sem trocar nenhum arquivo dele:
#   neutrino-smb.elf              o mesmo carregador (7be8de2 + ref_nuld/third_party/neutrino-igr) com o -dvd=smb:
#   modules/smb_ioman.irx, smb_fhi.irx, smap_smb.irx, ministack_smb.irx   da montagem do Neutrino novo (montar.sh)
# O config/bsd-smb.toml e gravado pelo HUB ao abrir o jogo.
# Uso (na raiz do repositorio), depois do montar.sh: bash modules/neutrino_hub/montar_rede.sh
# Precisa de ref_nuld_neutrino (clone de danielnuld/nuld-neutrino) e ref_nuld (copia de danielnuld/nuld).
set -e
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
N=debug/SYS-LOAD/neutrino16/modules
D=debug/SYS-LOAD/neutrino
T=$(mktemp -d ./.neutrino_rede.XXXX)
trap 'rm -rf "$T"' EXIT
G="git -C ref_nuld_neutrino"
$G archive 7be8de2 > "$T/src.tar"
$G show 211e032 -- ee/loader/src > "$T/smb.patch"
$G show bbeaa63:common/include/fhi_smb_config.h > "$T/fhi_smb_config.h"
docker run --rm -v "$R/ref_nuld/third_party/neutrino-igr:/f0:ro" -v "$R/${T#./}:/n" ps2hub-builder sh -c '
set -e
mkdir /w && tar xf /n/src.tar -C /w && cp -r /f0 /f
find /w /f -type f \( -name "*.[chS]" -o -name "*.py" -o -name "Makefile*" \) | xargs sed -i "s/\r$//"
cd /w
cp /f/igr.c /f/menu.c /f/ra.c ee/ee_core/src/
cp /f/igr.h /f/padpatterns.h ee/ee_core/include/
cp /f/raagent/ra_snap.h /f/raagent/ra_watch.h /n/fhi_smb_config.h common/include/
command -v python3 >/dev/null || apk add -q python3
python3 /f/patch_neutrino.py
sed "s/\r$//" /n/smb.patch | patch -p1 --no-backup-if-mismatch
make -C ee/loader neutrino_unpacked.elf > /tmp/l 2>&1 || { tail -20 /tmp/l; exit 1; }
cp ee/loader/neutrino_unpacked.elf /n/neutrino-smb.elf'
cp "$T/neutrino-smb.elf" "$D/"
for m in smb_ioman smb_fhi; do cp "$N/$m.irx" "$D/modules/"; done
for m in smap ministack; do cp "$N/$m.irx" "$D/modules/${m}_smb.irx"; done
echo "Pronto em $D"
