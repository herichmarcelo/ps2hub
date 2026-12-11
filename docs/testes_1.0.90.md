# Testes da 1.0.90 no PC

Feitos em 2026-12-11, no mesmo PCSX2 e com o mesmo BIOS dos testes da 1.0.89 (SCPH-39001; o log do HUB diz
`ROMVER='0160AC20020207'`). O HUB abre de uma imagem de pendrive FAT32, e o jogo é o Battle Stadium D.O.N., aberto pelo
Neutrino. Os trechos abaixo são linhas do log do HUB, salvo quando a linha diz que é do emulador.

Parte dos testes usou uma compilação de teste, igual à entrega a não ser por alguns textos da tela. Os testes 1, 4, 5,
7 e 9 usaram o `launcher.elf` e o `BOOT.ELF` da entrega, `Release/1.0.90/`.

**O que estes testes não provam.** O PCSX2 não emula o MMCE, e o IOP dele não é o do SCPH-90001. O controlador de USB do
PCSX2 também não age como o do console: no teste 3 ele parou sozinho quando o jogo abriu. O que depende disso está em
"Só o console prova".

## Volta normal

| Nº | Teste | Resultado |
|---|---|---|
| 1 | HUB da entrega com o `ee_core.elf` da 1.0.89 no pendrive | O HUB trocou o arquivo antes do jogo: `'mass:/SYS-LOAD/neutrino/modules/ee_core.elf' atualizado (tinha 45224 bytes, versao 2) (374 ms)`. Nas partidas seguintes: `em dia (tinha 48616 bytes, versao 3) (47 ms)` |
| 2 | Voltas normais com o jogo do pendrive | 14 de 14: 10 com a compilação de teste e 4 com a entrega, em 6,2 a 7,8 s. Em todas: `Volta do jogo: antes do pedido de reinicio, pausa de 501 ms; USB ligado, foi desligado (HcControl=000000bf, quadro 7990 e 7993)`, sempre com 3 quadros de diferença, e `Volta do jogo: o IOP reiniciou pelo pedido normal em 84 ms`. Depois de cada volta o `BOOT.ELF` leu o HUB do pendrive: `BOOT: iniciado de 'mass0:/launcher.elf'` |
| 3 | Jogo lido do HD virtual, numa compilação só para teste: o Neutrino abre sem driver de USB, como num jogo do MMCE, e o USB fica ligado pelo HUB | 2 de 2, em 6,9 e 7,2 s. `USB ligado, foi desligado (HcControl=000000bf, quadro 20566 e 20566)`: os dois números iguais. O emulador já tinha escrito `ohci_die: DMA error` quando o jogo abriu |
| 4 | Fotos da tela com os seis botões ainda apertados | A tela de texto aparece. Na foto de 0,43 s: `1 ESPERA O IOP TERMINAR O QUE FAZIA  0.3 S`. Na de 0,64 s a tela é amarela, a cor do NULD depois que o IOP reiniciou, e na de 0,83 s é preta até o `BOOT.ELF` escrever |

No teste 4, as fotos foram tiradas antes de soltar os botões. Nas outras voltas a primeira foto só saía depois de soltar,
a 0,75 s, e a tela de texto já tinha acabado: ela dura uns 0,6 s na volta normal.

## Reinício do IOP à força

Cada teste usa uma cópia do `ee_core.elf` estragada de propósito, com a revisão `r9`, que o HUB não troca. O jogo é o mesmo.

| Nº | O que foi estragado | Resultado |
|---|---|---|
| 5 | A trava do `ee_core.elf` original: canal SIF0 desligado antes do reinício | Voltou 2 de 2 vezes. Com a entrega, em 10,2 s; na outra o tempo exato não foi guardado (entre 8 e 12 s, pelas fotos). `A forca: desvio na interrupcao, pronto em 31 ms` e `copia da memoria do IOP: 2048 KB em 16 ms`. A foto de 3 s mostra os passos 1 a 4, com 2,5 s correndo no passo 4 |
| 6 | Um programa do jogo preso no encerramento, com as interrupções desligadas | Voltou 1 de 1, em 10,6 s: `A forca: memoria do IOP apagada, pronto em 31 ms`. A foto de 4,7 s mostra os passos 1 a 8, cada um com o tempo e o resultado |
| 7 | O mesmo, com as interrupções desligadas no controlador e sem a segunda tentativa | Voltou 2 de 2 vezes. Com a entrega, em 10,8 s; na outra, entre 9 e 12 s. `A forca: interrupcoes religadas, pronto em 31 ms` |
| 8 | Nenhuma tentativa pode funcionar | Não voltou, como esperado. A tela de dados apareceu entre 4,8 e 6 s, com os números, a pilha e os 41 programas do IOP. Na foto de 30 s a segunda linha dizia `O PS2 DESLIGA SOZINHO EM 36 S`. No fim da contagem o emulador escreveu `sceCdPowerOff called. Shutting down VM.` (linha do emulador) e fechou sozinho |

No teste 8, a tela foi desenhada pela placa de vídeo e saiu legível em todas as fotos. Na 1.0.89 ela saía embaralhada
nesse modo em 5 de 6 vezes. A causa da diferença não foi procurada.

## Entrega

| Nº | Teste | Resultado |
|---|---|---|
| 9 | `make release` da 1.0.90 | `Release/1.0.90/launcher.elf` com 5387468 bytes, SHA-256 `783af805e116e539...`. O `BOOT/BOOT.ELF` é igual ao da 1.0.89. O `SYS-LOAD/neutrino/modules/ee_core.elf` tem 48616 bytes e o texto `PS2HUB-IGR1 r3`, e é igual ao que o `launcher.elf` leva dentro |
| 10 | Espaço do trecho novo no `ee_core.elf` | Vai de `0x90ec0` a `0x93900`. O limite é `0x93c00`: sobram 768 bytes |

## Só o console prova

- A tela de texto na TV com o adaptador HDMI.
- Se o USB está ligado durante um jogo do MMCE. O passo 2 da tela e a linha `Volta do jogo` do log vão dizer: dois números
  de quadro diferentes querem dizer que o controlador estava funcionando.
- Quanto tempo leva copiar a memória do IOP. No PCSX2 foram 2 MB em 16 ms; no console há o limite de 3 s.
- O reinício à força no SCPH-90001.
- Se o comando de desligar funciona no SCPH-90001. O NULD provou o mesmo comando num SCPH-75001.
