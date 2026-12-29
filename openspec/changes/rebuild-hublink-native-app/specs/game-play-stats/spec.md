# Spec: estatísticas por jogo

## Purpose

Guardar no PS2, para cada jogo, quantas vezes ele foi aberto, quanto tempo foi jogado e a nota do usuário, sem depender
do celular.

## ADDED Requirements

### Requirement: Arquivo no PS2 é a verdade
O HUB SHALL guardar as estatísticas num arquivo de texto (`estatisticas.txt`), nos mesmos lugares e com a mesma ordem
de busca do `favoritos.txt` (pasta do HUB, depois o pendrive, `src/games/favorites.c:25-34`). A chave do jogo MUST ser
a mesma dos favoritos (`favs_key`, `src/games/favorites.c:121-136`). O app SHALL só ler o arquivo e mudar a nota,
pelo HUB.

#### Scenario: Sem celular
- **WHEN** o usuário joga sem o app
- **THEN** a contagem e o tempo são gravados do mesmo jeito

### Requirement: Contagem de partidas
O HUB SHALL somar 1 ao jogo cada vez que o abre, no mesmo momento em que hoje põe o jogo nos últimos jogados.

#### Scenario: Jogo aberto duas vezes
- **WHEN** o usuário abre o mesmo jogo duas vezes
- **THEN** o app mostra "jogado 2 vezes"

### Requirement: Tempo jogado só com a volta pelo atalho
O HUB SHALL somar o tempo de uma partida só quando o jogo volta ao HUB pelo atalho (IGR) e o aviso da volta é válido
(`IgrReport`, `src/games/igr.c:157`). Se o PS2 foi desligado ou reiniciado no botão, a partida MUST contar só na
contagem, sem tempo. O app SHALL dizer "tempo só das partidas que voltaram ao HUB".

#### Scenario: Volta pelo atalho
- **WHEN** o usuário joga e volta ao HUB pelo atalho
- **THEN** o tempo dessa partida entra no total do jogo

#### Scenario: PS2 desligado no meio
- **WHEN** o PS2 é desligado durante o jogo
- **THEN** a contagem já foi somada e o tempo da partida fica de fora

#### Scenario: Relógio do PS2 inválido
- **WHEN** o fim da partida dá antes do início, ou a diferença passa do limite combinado no design
- **THEN** o HUB descarta esse tempo e escreve no log

### Requirement: Nota em estrelas
O usuário SHALL dar de 1 a 5 estrelas a um jogo, no app ou no HUB, e SHALL poder tirar a nota (0 = sem nota).

#### Scenario: Nota pelo app
- **WHEN** o usuário marca 4 estrelas no app
- **THEN** o HUB grava 4 no `estatisticas.txt` e a TV mostra a nota nova
