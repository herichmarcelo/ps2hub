# Spec Delta

## Purpose

Define como o menu do HUB cabe inteiro na saída 480p progressivo (720x480), com letra legível.

## ADDED Requirements

### Requirement: Menu montado em 960x540 no 480p
No modo 480p, com "Menu em 480p" em "Inteiro", o HUB MUST montar as telas numa área de 960x540 pontos e desenhá-las na
saída de 720x480. Com "Ajustar Tela", a área MUST diminuir na mesma proporção.

#### Scenario: Configurações
- **WHEN** o usuário abre Configurações em 480p
- **THEN** todas as abas aparecem inteiras, e o painel da direita mostra o item escolhido

#### Scenario: Outros modos
- **WHEN** o modo de vídeo não é 480p
- **THEN** a tela é desenhada exatamente como na 1.0.87, fora as telas corrigidas

### Requirement: Letra própria do 480p
Nesse modo, o texto MUST ser desenhado com letras geradas para a saída de 720x480, um pixel da letra para um pixel da
tela. O HUB MUST NOT encolher a letra de outro modo.

#### Scenario: Texto nítido
- **WHEN** um texto é desenhado em 480p
- **THEN** cada letra começa num pixel inteiro e não passa por filtro

### Requirement: Nada some ao encolher
Toda linha ou caixa com pelo menos 1 ponto de largura ou altura MUST aparecer com pelo menos 1 pixel.

#### Scenario: Borda de 1 ponto
- **WHEN** uma caixa tem borda de 1 ponto
- **THEN** os quatro lados aparecem, em qualquer posição da tela

### Requirement: Tudo dentro da tela
Em 480p com "Inteiro", nenhuma opção, aba, dica de botão ou valor do menu MAY ficar fora da tela ou por baixo de outro
elemento. Lista que não cabe inteira MUST rolar e mostrar que há mais itens.

#### Scenario: Opções do jogo
- **WHEN** o usuário abre as opções de um jogo de PS2
- **THEN** todas as opções, inclusive "Buscar Capa", são alcançadas e aparecem dentro da caixa

#### Scenario: VMC Manager
- **WHEN** o usuário abre o VMC Manager
- **THEN** as duas listas aparecem inteiras, acima do rodapé

#### Scenario: Início
- **WHEN** o usuário está no Início
- **THEN** as dicas dos botões aparecem no rodapé

### Requirement: Voltar para a letra grande
Configurações MUST ter a opção "Menu em 480p", com "Inteiro" e "Letra grande". A escolha MUST valer na hora, ser
gravada e continuar na próxima abertura. "Letra grande" MUST usar a letra e a área da 1.0.87.

#### Scenario: Letra pequena demais na TV
- **WHEN** o usuário escolhe "Letra grande" em 480p
- **THEN** o menu volta ao tamanho da 1.0.87 sem reiniciar
