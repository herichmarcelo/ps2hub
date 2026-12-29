# Spec Delta

## Purpose

Fazer o app HUB Link, no celular, cumprir o papel do cliente do RetroAchievements que hoje roda num PC: conta,
conversa com o PS2 na rede local, avaliação das conquistas e desbloqueio no site.

## ADDED Requirements

### Requirement: Conta RetroAchievements no app
O app SHALL entrar na conta RA com usuário e senha digitados pelo próprio usuário e MUST guardar só o token de
sessão, nunca a senha. Sair da conta apaga o token.

#### Scenario: Entrar
- **WHEN** o usuário digita usuário e senha certos e toca "Entrar"
- **THEN** o app mostra o nome da conta e a senha não fica gravada no aparelho

#### Scenario: Senha errada
- **WHEN** o site do RA recusa o login
- **THEN** o app mostra a mensagem do site em português e não guarda nada

### Requirement: Protocolo do xeRAbora com o PS2
O app SHALL responder ao PS2 no protocolo do xeRAbora, porta UDP 18194, na versão que o agente do pacote do HUB fala.
A versão escolhida MUST ficar escrita em `docs/` com a prova do teste.

#### Scenario: PS2 procura o cliente
- **WHEN** o PS2 manda o pedido de descoberta por broadcast na rede
- **THEN** o celular responde com seu IP e a versão do protocolo

#### Scenario: Jogo com conquistas
- **WHEN** o PS2 pergunta por um hash que o RA conhece
- **THEN** o celular responde com o número de conquistas, o título do jogo e entrega a lista de endereços

#### Scenario: Jogo sem conquistas
- **WHEN** o PS2 pergunta por um hash que o RA não conhece
- **THEN** o celular responde "sem conjunto" e o PS2 abre o jogo sem conquistas

### Requirement: Avaliação e desbloqueio
Durante o jogo o app SHALL receber os retratos de memória do PS2, avaliar as conquistas com o rcheevos e mandar cada
desbloqueio ao site do RA como softcore.

#### Scenario: Conquista alcançada
- **WHEN** os valores recebidos cumprem a condição de uma conquista
- **THEN** o app registra o desbloqueio no site, mostra uma notificação no celular e avisa o PS2

#### Scenario: Sem internet no celular
- **WHEN** o desbloqueio não chega ao site
- **THEN** o app guarda o desbloqueio e tenta de novo quando a internet voltar, sem perder nenhum

### Requirement: Funciona com a tela do celular apagada
O app MUST continuar atendendo o PS2 com a tela apagada, por um serviço com notificação fixa ("Conquistas ligadas").

#### Scenario: Tela apagada no meio do jogo
- **WHEN** a tela do celular apaga durante o jogo
- **THEN** os retratos continuam chegando e um desbloqueio ainda é registrado

### Requirement: Lista de conquistas e progresso
O app SHALL mostrar, para cada jogo com conjunto, as conquistas (título, descrição, pontos) e quais o usuário já tem.

#### Scenario: Abrir conquistas de um jogo
- **WHEN** o usuário abre um jogo com conjunto no app
- **THEN** vê o total, os pontos e cada conquista marcada como ganha ou não

### Requirement: Lista de conquistas para a tela do PS2
O app SHALL responder `GET /state` na porta 18280 (a página do cliente xeRAbora) com o hash do conjunto carregado e a
lista dele (título, descrição, pontos, ganha ou não). A pergunta RAQ1 do PS2 carrega o conjunto do jogo perguntado.

#### Scenario: PS2 pede a lista do jogo que acabou de perguntar
- **WHEN** o PS2 pergunta RAQ1 por um jogo com conjunto e depois pede `GET /state`
- **THEN** a resposta traz o hash desse jogo e todas as conquistas, com as que o usuário já tem marcadas

#### Scenario: Celular com outro jogo carregado
- **WHEN** o hash no `/state` não é o do jogo selecionado no PS2
- **THEN** o PS2 pergunta RAQ1 de novo por esse jogo e pede o `/state` mais uma vez

### Requirement: Só rede local para o PS2
O app MUST aceitar pedidos UDP do protocolo só de IPs da rede local e MUST falar com a internet só com o site do RA.

#### Scenario: Pedido de fora da rede local
- **WHEN** chega um pacote de um IP fora da rede local
- **THEN** o app descarta o pacote
