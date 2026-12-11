# Proposal

## Why

Relato do usuário na 1.0.86: "The Simpsons Hit & Run", do pendrive, não roda.

Fatos (`docs/sources.md`, "Jogo em muitos pedaços"):

- Nos dispositivos USB e MX4SIO o Neutrino aceita no máximo 64 pedaços por jogo. No MMCE não há esse limite.
- O arquivo do usuário está em 190 pedaços no pendrive. A outra cópia, `(BR)`, está em 1.
- Um jogo que funciona, regravado em 190 pedaços, deu o mesmo defeito na 1.0.86: o Neutrino desistiu e o console caiu no
  menu do PS2 (teste 32).
- Outros 13 jogos do mesmo pendrive passam de 64.

## What Changes

- Antes de abrir um jogo do pendrive ou do MX4SIO, o HUB conta os pedaços. Acima do limite, não abre e explica na tela o
  que fazer.

## Capabilities

### New Capabilities
- `game-fragments`: o que o HUB faz com um jogo gravado em pedaços demais.

### Modified Capabilities

Nenhuma.

## Impact

- **Código:** `src/games/neutrino.c`, `src/games/neutrino.h` e `src/ui/games.c`.
- **Fora desta mudança:** juntar os pedaços pelo HUB. Isso se faz no PC, copiando o jogo de novo para o pendrive.
