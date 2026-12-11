# Design

## Context

As provas estão em `docs/sources.md`, "Jogo em muitos pedaços", e em `docs/testes_1.0.87.md`, testes 23 a 25.

## Decisions

### 1. Contar antes de abrir, com o mesmo pedido que o Neutrino usa
- **Escolha:** o HUB pede ao driver a lista de pedaços do arquivo, como o Neutrino faz, e compara com 64.
- **Por quê:** a conta sai igual à dele (teste 23).
- **Memory card virtual:** os pedaços dele somam com os do jogo. A regra está no `README.md` do Neutrino (linhas 59-62).

### 2. Recusar, em vez de avisar e tentar
- **Por quê:** acima de 64 o Neutrino desiste e o console cai no menu do PS2, sem dizer o motivo na tela (teste 32).

## Risks / Trade-offs

- **[A contagem falha]** → o HUB abre o jogo como antes, sem recusar.
