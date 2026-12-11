# Proposal

## Why

Pedido do usuário na 1.0.86: L1+L2+R1+R2+START+SELECT durante o jogo não volta ao menu. O NULD tem essa função.

Fatos (`docs/sources.md`, "Volta ao HUB durante o jogo" e "USB ligado no reinício do IOP"):

- O pacote já tinha o `ee_core.elf` do NULD, que lê os seis botões, e o HUB já pedia a volta para `mc0:/BOOT/BOOT.ELF`.
- No PCSX2 esse `ee_core.elf` parou na tela verde em 5 de 6 tentativas: ele desliga um canal de comunicação antes de
  reiniciar o IOP, e o módulo do jogo fica esperando uma transferência que não termina.
- Depois disso ainda faltava um passo: ele abre o programa pela BIOS, que não lê memory card.
- O HUB que abria em seguida travava ao carregar os drivers, porque o USB continuava ligado desde o programa anterior.

Sem prova: por que nada aconteceu no console. O relato não diz o jogo nem o controle.

**1.0.89.** Depois das versões novas, os seis botões deixaram o console do usuário parado na tela verde. Fatos:

- A tela verde é a espera pelo IOP, sem limite de tempo. Nada mais pode parar ali.
- A correção da 1.0.87 fica no `ee_core.elf`, e não no `launcher.elf`. Com a 1.0.88 e o arquivo antigo no pendrive, o
  PCSX2 parou na tela verde 2 de 2 vezes: a saída para o menu do PS2, prevista para esse caso, também passa pela espera.

Sem prova: se o cartão do console tinha o arquivo antigo, ou se o novo também para nele. A 1.0.89 trata os dois casos.

## What Changes

- O `ee_core.elf` do pacote sai do jogo sem travar e abre o `BOOT.ELF` do memory card, que abre o HUB.
- Na primeira partida de cada versão o HUB atualiza o `BOOT.ELF` do memory card, com aviso na tela.
- Sem memory card, os botões levam ao menu do PS2.
- O HUB leva o `ee_core.elf` novo dentro dele e troca o antigo na primeira partida (1.0.89). Com um arquivo que ele não
  conhece, os botões ficam desligados, e a tela avisa.
- A espera pelo IOP tem limite de 4 s. Depois disso ele é reiniciado à força (1.0.89).
- O `launcher.log` diz como foi a volta (1.0.89).
- O HUB carrega o driver de USB antes dos outros.

## Capabilities

### New Capabilities
- `return-to-hub`: o que os seis botões fazem durante um jogo e o que o HUB prepara antes da partida.

### Modified Capabilities

Nenhuma.

## Impact

- **Código:** `modules/ee_core_igr/` (novo), `Makefile`, `src/boot/boot.c`, `src/fs/boot_installer.c`,
  `src/games/neutrino.c`, `src/games/igr.c` (novo na 1.0.89), `src/irx/irx_loader.c`, `src/main.c` e `src/app.c`.
- **Arquivos do usuário:** o HUB grava `mc0:/BOOT/BOOT.ELF`, `mc0:/BOOT/PS2HUB.TXT` e, desde a 1.0.89,
  `SYS-LOAD/neutrino/modules/ee_core.elf`. Basta copiar o `launcher.elf`.
- **Fora desta mudança:** a volta pelos jogos abertos com OPL, POPStarter, Ember e emuladores; a tela azul de pausa do
  próprio jogo.
