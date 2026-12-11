# Tasks

## 1. Código

- [x] 1.1 Driver do MX4SIO compilado no projeto (`modules/mx4sio_bd`) e embutido no `launcher.elf` e no `BOOT.ELF`. Prova: build
- [x] 1.2 Trava pela tabela 1.2 do `sio2man`. Prova: teste 26
- [x] 1.3 Carga automática, busca do cartão e proteção contra travamento (`src/games/mx4sio_auto.c`). Prova: testes 26 a 28 para a carga e a busca. Achar um cartão de verdade só no console
- [x] 1.4 Ordem contrária recusada, com o motivo na tela. Prova: teste 29
- [x] 1.5 Uma busca a cada 5 s depois de 15 sem cartão. Prova: teste 28

## 2. Teste no PC

- [x] 2.1 PCSX2: os dois drivers carregados, menus em uso, sem travar. Prova: teste 27
- [x] 2.2 PCSX2: abrir um jogo do pendrive e voltar com os dois drivers carregados. Prova: teste 30

## 3. Versão

- [x] 3.1 `make release` da 1.0.87, com o driver novo dentro do `launcher.elf`. Prova: os 12577 bytes do `mx4sio_bd.irx` (SHA-256 `06903233...`) estão no `launcher.elf` e no `BOOT.ELF`

## 4. Teste de aprovação no console (1.0.87)

- [ ] 4.1 HUB pelo MMCE: o log mostra `MX4SIO: cartao SD encontrado em massN:`, e a quantidade de jogos do cartão aparece em Meus Jogos
- [ ] 4.2 5 minutos usando Meus Jogos e Arquivos com os dois ligados, sem travar e sem perder botões
- [ ] 4.3 Abrir um jogo do cartão do MX4SIO
