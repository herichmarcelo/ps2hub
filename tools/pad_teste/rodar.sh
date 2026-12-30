#!/bin/sh
# Testa o Mapeador de Controles USB sem PS2: compila src/ui/usb_pad_wizard.c para Linux com um controle de mentira e
# faz os 20 passos em varias situacoes. Uso (na raiz, Docker aberto): sh tools/pad_teste/rodar.sh [outro_wizard.c]
cd "$(dirname "$0")/../.."
R="$(pwd -W 2>/dev/null || pwd)"
export MSYS_NO_PATHCONV=1
# As quatro partes nao dependem uma da outra: rodam juntas. PARTE=1, 2, 3 ou 4 roda so uma.
parte1() {
docker run --rm -v "$R:/hub:ro" -w /hub ps2hub-builder sh -c 'gcc -g -O1 -w -std=gnu99 -DWIZARD="\"/hub/'"${1:-src/ui/usb_pad_wizard.c}"'\"" \
  -Itools/pad_teste/inc -Itools/hublink_teste/inc -Isrc -Isrc/ui tools/pad_teste/teste.c tools/pad_teste/stubs.c src/input/padfile.c \
  -o /tmp/t -lm -no-pie -Wl,--unresolved-symbols=ignore-all && /tmp/t'
}
parte2() {
# Segunda parte: driver ds34usb inteiro + mapeador, com um dongle de mentira igual ao 20BC:5500 (0 = livre, 1 = trava se
# as outras interfaces nao forem lidas). DRV=outro_ds34usb.c troca o driver.
docker run --rm -v "$R:/hub:ro" -w /hub ps2hub-builder sh -c 'K=$PS2SDK/iop/include; mkdir -p /tmp/i; cp $K/usbd.h $K/usbd_macro.h /tmp/i/
W="-g -w -std=gnu99"; I="-Itools/pad_teste/inc_iop -I/tmp/i -Imodules/ds34usb/iop -Iinclude -I."
gcc $W -DWIZARD="\"/hub/src/ui/usb_pad_wizard.c\"" -Itools/pad_teste/inc -Itools/hublink_teste/inc -Isrc -Isrc/ui -c tools/pad_teste/teste_dongle.c -o /tmp/w.o &&
gcc $W -D_start=drv_start -DDRIVER="\"/hub/'"${DRV:-modules/ds34usb/iop/ds34usb.c}"'\"" $I -c tools/pad_teste/driver_falso.c -o /tmp/d.o &&
gcc $W $I -c modules/ds34usb/iop/padprofile.c -o /tmp/p.o &&
gcc $W -Isrc tools/pad_teste/stubs.c src/input/padfile.c /tmp/w.o /tmp/d.o /tmp/p.o -o /tmp/t -lm -no-pie -Wl,--unresolved-symbols=ignore-all -Wl,-z,muldefs || exit 2
echo "dongle 20BC:5500, livre:"; /tmp/t 0 || exit 1; echo "dongle 20BC:5500, trava:"; /tmp/t 1 || exit 1'
}
parte3() {
# Terceira parte: o modulo do jogo (modules/pademu) com o mesmo dongle. DRVJ=outro_ds34usb.c troca o driver do jogo.
docker run --rm -v "$R:/hub:ro" -w /hub ps2hub-builder sh -c 'K=$PS2SDK/iop/include; mkdir -p /tmp/i; cp $K/usbd.h $K/usbd_macro.h /tmp/i/
W="-g -w -std=gnu99 -DUSB -DJOGO -D_start=mod_start"; I="-Itools/pad_teste/inc_iop -I/tmp/i -Imodules/pademu -Iinclude -I."
gcc $W $I -c tools/pad_teste/teste_jogo.c -o /tmp/j.o &&
gcc $W -DDRIVER="\"/hub/'"${DRVJ:-modules/pademu/ds34usb.c}"'\"" $I -c tools/pad_teste/driver_falso.c -o /tmp/d.o &&
gcc $W -DPADPROFILE_NO_IMPORTS -include iop_falso.h $I -c modules/pademu/padprofile.c -o /tmp/p.o &&
gcc $W $I -Isrc src/input/padfile.c /tmp/j.o /tmp/d.o /tmp/p.o -o /tmp/t -no-pie -Wl,--unresolved-symbols=ignore-all -Wl,-z,muldefs || exit 2
F=0; for T in 0 1; do for D in 0 1; do echo "jogo: dongle trava=$T, duas portas juntas=$D"; timeout 40 /tmp/t $T $D tools/pad_teste/20BC_5500.pad || F=1; done; done; exit $F'
}
parte4() {
# Quarta parte: jogos da rede. O HUB grava os perfis no conf_network.cfg e o OPNPS2LD.ELF le: as funcoes sao recortadas
# dos dois fontes, da primeira a ultima linha indicada.
docker run --rm -v "$R:/hub:ro" -w /hub ps2hub-builder sh -c 'mkdir -p /tmp/r
tr -d "\r" < src/games/opl_smb.c | sed -n "/^static int is_ipv4_str/,/^\/\* Passa a rede e o SMB/p" | sed "\$d" > /tmp/hub_parte.c
M=sysload-opl-launcher/src/sysload/main.c
{ tr -d "\r" < $M | sed -n "/^    int eth_linkmode;/,/^} NetCfg;/p" | sed "1i typedef struct {"
  tr -d "\r" < $M | sed -n "/^static int parse_ipv4/,/^}/p"
  tr -d "\r" < $M | sed -n "/^static int load_net_config/,/^}/p"; } > /tmp/lanc_parte.c
gcc -g -w -std=gnu99 -fsanitize=undefined -fsanitize-undefined-trap-on-error -Itools/pad_teste/inc -Itools/hublink_teste/inc -Isrc tools/pad_teste/teste_rede.c src/input/padfile.c -o /tmp/t &&
echo "jogos da rede:" && /tmp/t tools/pad_teste/20BC_5500.pad'
}
if [ -n "$PARTE" ]; then parte$PARTE; exit $?; fi
T="$(mktemp -d)"
for p in 1 2 3 4; do (parte$p > "$T/$p" 2>&1; echo $? > "$T/rc$p") & done
wait
F=0
for p in 1 2 3 4; do cat "$T/$p"; [ "$(cat "$T/rc$p")" = 0 ] || { echo "PARTE $p FALHOU"; F=1; }; done
rm -r "$T"
exit $F
