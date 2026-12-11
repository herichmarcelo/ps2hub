# Proposal

## Why

Relato do usuário na 1.0.86: o cartão do MX4SIO (slot 2, exFAT, com jogos) não aparece, nem os jogos dele, nem em
Arquivos. O MMCE fica no slot 1.

Fatos (`docs/sources.md`, "MX4SIO e MMCE no mesmo console"):

- Com o MMCE ativo, o próprio HUB recusava o driver do MX4SIO. No console do usuário isso acontecia sempre.
- Mesmo sem MMCE o cartão não apareceria: o driver olha o cartão 1 s depois de carregado, e o HUB desistia em 0,8 s e não
  olhava de novo.
- Os slots não brigam: o MMCE usa a porta 2 e o MX4SIO a porta 3. O chip SIO2 atende uma porta de cada vez, e para isso os
  drivers precisam da mesma trava.
- O driver original do MX4SIO e o do MMCE usam travas diferentes. Juntos, os dois mandariam no chip ao mesmo tempo.

Sem prova: que os dois funcionam juntos no console com um cartão de verdade. O PCSX2 não emula o MX4SIO.

## What Changes

- O driver do MX4SIO passa a ser compilado no projeto e usa a mesma trava do MMCE.
- O HUB carrega o MX4SIO sozinho depois do boot, com o MMCE ativo, procura o cartão e mostra os jogos quando ele aparece.
- Com o MX4SIO carregado primeiro (HUB aberto pelo pendrive), o MMCE não é carregado, e a tela diz o motivo.
- Com um memory card no slot 2, o driver do MX4SIO não entra.
- Se o console travar duas vezes seguidas nessa hora, o HUB para de carregar o driver sozinho. SELECT no boot também pula.

## Capabilities

### New Capabilities
- `mx4sio-storage`: quando o driver do MX4SIO entra, como ele divide o barramento com o MMCE, e o que a tela mostra.

### Modified Capabilities

Nenhuma.

## Impact

- **Código:** `modules/mx4sio_bd/`, `src/irx/irx_loader.c`, `src/games/mx4sio_auto.c` (novo), `src/util/ini.c` (chave
  `mx4sio_auto`), `scan.c`, `filer.c`, `filemanager.c`, `boot_installer.c` e `neutrino.c`.
- **Fora desta mudança:** capas e memory card virtual guardados no cartão do MX4SIO; velocidade de leitura; usar MMCE e
  MX4SIO juntos com o HUB aberto pelo pendrive.
