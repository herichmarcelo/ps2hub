# Spec Delta

## Purpose

Define quando o driver do MX4SIO entra, como ele divide o barramento com o MMCE, e o que a tela mostra.

## ADDED Requirements

### Requirement: MX4SIO junto com o MMCE
Com o HUB aberto pelo MMCE, o HUB MUST carregar o driver do MX4SIO depois do boot e mostrar o cartão em Arquivos e os
jogos em Meus Jogos. O MMCE MUST continuar respondendo.

#### Scenario: Cartão com jogos no slot 2
- **WHEN** o HUB abre pelo MMCE e há um cartão com jogos no MX4SIO
- **THEN** o log mostra em que unidade o cartão foi achado, e os jogos aparecem com a etiqueta MX4SIO
- **AND** os arquivos do MMCE continuam abrindo

### Requirement: Um driver por vez no barramento
O driver do MX4SIO MUST usar a mesma trava do MMCE, dos controles e dos memory cards. Quando isso não for possível, o
segundo driver MUST NOT ser carregado, e a tela MUST dizer o motivo.

#### Scenario: HUB aberto pelo pendrive
- **WHEN** o MX4SIO já está carregado e o usuário abre a aba MMC em Arquivos
- **THEN** o MMCE não é carregado, e a tela diz para abrir o HUB pelo MMCE

### Requirement: Um travamento não prende o console
O HUB MUST registrar a tentativa antes de tocar no slot 2. Depois de duas tentativas seguidas sem resultado, ele MUST NOT
carregar o driver sozinho. SELECT segurado no boot MUST pular a carga.

#### Scenario: Travou duas vezes
- **WHEN** o console trava na carga do MX4SIO em dois boots seguidos
- **THEN** o terceiro boot não carrega o driver, e o resto do HUB funciona

### Requirement: Memory card no slot 2 é preservado
Se há um memory card no slot 2, o driver do MX4SIO MUST NOT ser carregado.

#### Scenario: Memory card de verdade no slot 2
- **WHEN** há um memory card no slot 2
- **THEN** `mc1:` continua abrindo, e a aba MX4SIO diz para retirar o memory card
