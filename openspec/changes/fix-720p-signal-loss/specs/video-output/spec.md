# Spec Delta

## Purpose

Define como o usuário recupera a imagem quando o modo de vídeo escolhido deixa de aparecer na TV, e o que o launcher registra no log para diagnosticar problemas de vídeo.

## ADDED Requirements

### Requirement: Atalho de emergência de vídeo
O launcher SHALL oferecer uma combinação de botões que, segurada por cerca de 2 segundos em qualquer tela, troca o vídeo para 480p e grava esse modo no `launcher.ini`. A combinação SHALL ser L2+R2+SELECT, sem START, L1 nem R1: com eles junto são os botões que voltam do jogo.

#### Scenario: Tela apagou em 720p
- **WHEN** o usuário segura L2+R2+SELECT por 2 segundos com a TV sem imagem
- **THEN** o vídeo muda para 480p, o modo fica salvo, e o próximo boot também começa em 480p

#### Scenario: Toque rápido
- **WHEN** o usuário aperta L2+R2+SELECT por menos de 2 segundos
- **THEN** o modo de vídeo não muda

### Requirement: O modo confirmado não se perde
O launcher SHALL guardar o último modo de vídeo que o usuário confirmou com START. Escolher, testar ou recusar outro modo SHALL NOT alterar o modo guardado. Sem confirmação, o launcher SHALL voltar para ele.

#### Scenario: Reiniciar depois de confirmar
- **WHEN** o usuário aplica 720p com [X], confirma com START e reinicia o console
- **THEN** o launcher abre em 720p, sem perguntar de novo

#### Scenario: Passar por outro modo na lista
- **WHEN** o 720p está confirmado e o usuário aplica 1080i, mas não confirma
- **THEN** o launcher volta para 720p, e o próximo boot também abre em 720p

### Requirement: Registro do posicionamento no log
A cada troca de modo de vídeo, o launcher SHALL gravar no log o modo aplicado e a posição e o tamanho do quadro no sinal (DX, DY, largura, altura).

#### Scenario: Troca para 720p
- **WHEN** o modo 720p é aplicado
- **THEN** o `launcher.log` tem uma linha com o modo e os valores de DX, DY, largura e altura usados

### Requirement: Pulso de vida no log
Enquanto o launcher estiver rodando, ele SHALL gravar no log, a cada 10 segundos, uma linha com o tempo desde o boot, a tela atual, o número de quadros desenhados e o modo de vídeo.

#### Scenario: Tela apagada com o programa vivo
- **WHEN** a TV perde a imagem, mas o programa continua rodando
- **THEN** o `launcher.log` continua recebendo uma linha de pulso de vida a cada 10 segundos

#### Scenario: Programa travado
- **WHEN** o programa trava
- **THEN** as linhas de pulso de vida param de aparecer no log
