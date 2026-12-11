# Spec Delta

## Purpose

Define o que Copiar e Mover garantem na tela Arquivos.

## ADDED Requirements

### Requirement: Mover nunca perde o arquivo
Mover MUST apagar o original só depois de conferir que a cópia tem o mesmo tamanho dele no destino.

#### Scenario: Mover do pendrive para o memory card
- **WHEN** o usuário move um arquivo do pendrive para o memory card
- **THEN** o arquivo chega inteiro, e só então sai do pendrive

#### Scenario: A pasta não foi lida inteira
- **WHEN** o usuário move uma pasta e nem todos os arquivos dela foram copiados
- **THEN** nada é apagado da origem, e a tela avisa

#### Scenario: Não cabe no destino
- **WHEN** o arquivo é maior que o espaço livre do destino
- **THEN** o original continua no lugar, e nada fica gravado pela metade

### Requirement: Falha aparece na tela
Quando um item não é copiado ou movido, a tela MUST dizer quantos itens falharam.

#### Scenario: Cópia que falhou
- **WHEN** a cópia de um item não termina
- **THEN** a tela mostra quantos itens não foram copiados e o motivo

#### Scenario: Os dois lados na mesma pasta
- **WHEN** o usuário copia um arquivo com os dois lados na mesma pasta
- **THEN** o arquivo não muda, e a tela diz que o destino é a própria origem

#### Scenario: Nome comprido demais para o memory card
- **WHEN** o usuário copia para o memory card um arquivo com mais de 32 letras no nome
- **THEN** nada é gravado no cartão, e a tela diz o limite

### Requirement: A lista só mostra números medidos
A lista de Arquivos MUST deixar visível o tamanho de cada arquivo e MUST NOT mostrar um espaço livre que não foi medido.

#### Scenario: Nome comprido em 480 linhas
- **WHEN** o nome do arquivo não cabe no painel
- **THEN** o nome termina em "..." e o tamanho continua visível

#### Scenario: Aparelho sem medida de espaço
- **WHEN** o painel mostra o pendrive, um memory card, o MMCE ou o MX4SIO
- **THEN** o rodapé mostra só a quantidade de itens
