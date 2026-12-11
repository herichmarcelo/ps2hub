# Tasks

## 1. Código

- [x] 1.1 `modules/ee_core_igr`: cópia do `ee_core.elf` com a saída corrigida, gerada pelo `make release`. Prova: teste 1
- [x] 1.2 `BOOT.ELF` atualizado na primeira partida de cada versão, com a porcentagem na tela. Prova: testes 4 e 36
- [x] 1.3 Saída para o menu do PS2 sem memory card. Prova: teste 5. Com a pasta antiga a tela avisava (teste 6), mas a saída
  parava na tela verde (teste 1 da 1.0.89). Corrigido em 5.5
- [x] 1.4 Driver de USB carregado antes dos outros. Prova: `docs/sources.md`, "USB ligado no reinício do IOP"
- [x] 1.5 Botões da volta ainda segurados não contam como SELECT do modo seguro nem como atalho de vídeo. Prova: testes 34 e 35

## 2. Teste no PC

- [x] 2.1 PCSX2: 8 voltas em dois jogos. Prova: teste 1
- [x] 2.2 PCSX2: o `ee_core.elf` original, para comparar. Prova: teste 2

## 3. Versão

- [x] 3.1 `make release` da 1.0.87, com o `ee_core.elf` novo em `SYS-LOAD/neutrino/modules`. Prova: teste 33, com os arquivos da versão

## 4. Teste de aprovação no console (1.0.87)

- [ ] 4.1 Um jogo do MMCE: apertar os seis botões e anotar em quantos segundos o HUB voltou. Se parar, anotar a cor da tela
- [ ] 4.2 O mesmo com um jogo do pendrive
- [ ] 4.3 Na primeira partida, anotar o tempo da gravação do `BOOT.ELF` (linha `Volta ao HUB` do log)
- [ ] 4.4 Com 720p confirmado, segurar os seis botões até o HUB aparecer. Aprovado se ele abrir em 720p

Resultado no console (relato do usuário em 2026-12-11): os botões levaram à tela verde, e o console ficou parado nela. Não se
sabe o jogo, de onde ele foi aberto, nem se a pasta `SYS-LOAD/neutrino` foi copiada. As tarefas continuam abertas, agora com
a 1.0.89.

## 5. Tela verde parada (1.0.89)

- [x] 5.1 Achar quem pinta a tela de verde e o que pode parar ali. Prova: `docs/sources.md`, "Volta ao HUB durante o jogo"
- [x] 5.2 Repetir o problema no PC. Prova: teste 1 da 1.0.89
- [x] 5.3 Limite de 4 s na espera e reinício do IOP à força, com três tentativas. Prova: testes 4 a 6 da 1.0.89
- [x] 5.4 Tela de texto quando nada funciona. Prova: teste 7 da 1.0.89
- [x] 5.5 O HUB troca o `ee_core.elf` antigo, com cópia de teste antes. Prova: testes 2 e 8 a 15 da 1.0.89
- [x] 5.6 O `launcher.log` diz como foi a volta. Prova: testes 3 e 4 da 1.0.89
- [x] 5.7 `make release` da 1.0.89. Prova: testes 16 a 18 da 1.0.89

## 6. Teste de aprovação no console (1.0.89)

- [ ] 6.1 Copiar só o `launcher.elf`, abrir um jogo do MMCE e apertar os seis botões. Aprovado se o HUB voltar
- [ ] 6.2 O mesmo com um jogo do pendrive
- [ ] 6.3 No `launcher.log`, ler as linhas `Volta ao HUB: '...ee_core.elf'` e `Volta do jogo: ...`. Elas dizem se o arquivo do
  cartão era o antigo e como o IOP reiniciou
- [ ] 6.4 Se parar: anotar a cor. Se aparecer a tela de texto, fotografar

Resultado no console (relato do usuário em 2026-12-11): parou no verde, com o `GTC Africa.iso` do MMCE. O log prova que o
`ee_core.elf` do cartão foi trocado antes do jogo (`launcher_prev.log:296`). As tarefas continuam abertas, agora com a 1.0.90.

## 7. Passos na tela (1.0.90)

- [x] 7.1 Tela de texto com os passos e o tempo de cada um, aberta antes do pedido de reinício. Prova: testes 4 a 8 da 1.0.90
- [x] 7.2 Meio segundo de espera e USB desligado antes do pedido. Prova: testes 2 e 3 da 1.0.90
- [x] 7.3 Primeira tentativa à força antes da cópia da memória, e cópia com limite de 3 s. Prova: testes 5 a 7 da 1.0.90
- [x] 7.4 O PS2 desliga sozinho 60 s depois da tela de dados. Prova: teste 8 da 1.0.90, no PCSX2
- [x] 7.5 O `launcher.log` diz a pausa, o estado do USB e a cópia. Prova: testes 2, 3 e 5 da 1.0.90
- [x] 7.6 O HUB troca o `ee_core.elf` da 1.0.89 pelo novo. Prova: teste 1 da 1.0.90
- [x] 7.7 `make release` da 1.0.90. Prova: testes 9 e 10 da 1.0.90

## 8. Teste de aprovação no console (1.0.90)

- [ ] 8.1 Copiar só o `launcher.elf`, abrir o `GTC Africa.iso` do MMCE e apertar os seis botões. Aprovado se o HUB voltar
- [ ] 8.2 Se parar: fotografar a tela. A foto diz o passo e o tempo. A tela de dados fica 60 s antes de o PS2 desligar
- [ ] 8.3 No `launcher.log`: `Volta ao HUB: '...ee_core.elf' atualizado (... versao 2)` na primeira partida e, depois da volta,
  `Volta do jogo: antes do pedido de reinicio...`. Os dois números do quadro dizem se o USB estava funcionando no jogo
- [ ] 8.4 O mesmo com um jogo do pendrive

## 9. Reboot em aberto (fazer na quarta-feira, 2026-12-16)

Resultado no console com a 1.0.90 (foto e relato do usuário em 2026-12-11):
- Jogo do MMCE (`GTC Africa.iso`): a saída parou no passo `4 ESPERA O IOP ENCERRAR O JOGO`, com `0.1 S` e sem resultado.
  Antes dele: `1 ... 0.5 S`, `2 DESLIGA O USB ... ESTAVA LIGADO 000000BF` e `3 PEDE O REINICIO DO IOP ... ENVIADO`.
- O PS2 não desligou sozinho depois de 1 minuto. Jogo do pendrive: "mesma tela". Não é o MMCE.
- Leitura: o EE parou uns 0,1 s depois do pedido de reinício, na hora em que o IOP reinicia (no PCSX2, 84 ms). O
  reinício à força nem chegou a rodar.
- Suspeita principal, sem prova: o laço de espera (`wait_flag`, `modules/ee_core_igr/restart.c`) religa e desliga o canal
  SIF0 justo nessa hora. O NULD original só lê o aviso `SMFLG`.

- [ ] 9.1 Discutir com o usuário antes de mudar o código
- [ ] 9.2 Versão de teste que troca a cor da borda (BGCOLOR, sem DMA) antes de cada ação do laço de espera, para a foto
  dizer a ação exata em que o EE parou
- [ ] 9.3 No console: foto da tela parada e outra 10 s depois; esperar 2 minutos antes de desligar
- [ ] 9.4 Corrigir a causa que a foto mostrar, testar no PCSX2 e gerar a versão
