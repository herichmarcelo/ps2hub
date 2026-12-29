#!/bin/sh
# Roda dentro do container (rodar.sh). Cada passo e um boot do HUB.
set -u
ok=0; fail=0
T=./stats_teste; F=/data/st/estatisticas.txt
chk() { if [ "$2" = "$3" ]; then echo "OK    $1"; ok=$((ok+1)); else echo "FALHA $1 (esperado '$3', veio '$2')"; fail=$((fail+1)); fi; }
campo() { grep "^$1|" $F | awk -F'|' -v n="$2" '{print $(NF-4+n)}'; }  # 1=vezes 2=segundos 3=estrelas 4=ultima
rm -rf /data/st /data/igr_volta; mkdir -p /data/st
$T jogar 'PS2|SLUS_213.76' >/dev/null
chk "jogar: 1 vez" "$(campo 'PS2|SLUS_213.76' 1)" 1
chk "jogar: partida aberta gravada" "$(grep -c '^!partida|' $F)" 1
$T boot >/dev/null
chk "boot sem a volta: partida fechada" "$(grep -c '^!partida|' $F)" 0
chk "boot sem a volta: tempo 0" "$(campo 'PS2|SLUS_213.76' 2)" 0
$T jogar 'PS2|SLUS_213.76' >/dev/null; echo 120 > /data/igr_volta; $T boot >/dev/null; rm -f /data/igr_volta
chk "volta pelo atalho: 2 vezes" "$(campo 'PS2|SLUS_213.76' 1)" 2
chk "volta pelo atalho: 120 s" "$(campo 'PS2|SLUS_213.76' 2)" 120
$T jogar 'PS2|SLUS_213.76' >/dev/null; echo 86401 > /data/igr_volta; $T boot >/dev/null; rm -f /data/igr_volta
chk "partida acima de 24 h descartada" "$(campo 'PS2|SLUS_213.76' 2)" 120
$T jogar 'PS2|SLUS_213.76' >/dev/null; echo -5 > /data/igr_volta; $T boot >/dev/null; rm -f /data/igr_volta
chk "fim antes do inicio descartado" "$(campo 'PS2|SLUS_213.76' 2)" 120
chk "4 vezes no total" "$(campo 'PS2|SLUS_213.76' 1)" 4
chk "nota 4 gravada" "$($T nota 'PS2|SLUS_213.76' 4 | grep -o 'nota=1')" "nota=1"
chk "nota 4 no arquivo" "$(campo 'PS2|SLUS_213.76' 3)" 4
chk "nota 7 recusada" "$($T nota 'PS2|SLUS_213.76' 7 | grep -o 'nota=0')" "nota=0"
$T jogar 'EMU|SNES|Aladdin (USA).sfc' >/dev/null
chk "chave de emulador com | dentro" "$(campo 'EMU|SNES|Aladdin (USA).sfc' 1)" 1
chk "nota e tempo continuam depois de outro jogo" "$(campo 'PS2|SLUS_213.76' 2)/$(campo 'PS2|SLUS_213.76' 3)" "120/4"
$T encher 260 >/dev/null
chk "limite de 256 jogos" "$($T boot | grep -o 'jogos=[0-9]*')" "jogos=256"
chk "jogo com nota fica no limite" "$(campo 'PS2|SLUS_213.76' 3)" 4
chk "o mais antigo sem nota saiu" "$(grep -c '^EMU|SNES|Aladdin' $F)" 0
echo "estatisticas: $ok ok, $fail falha(s)"
