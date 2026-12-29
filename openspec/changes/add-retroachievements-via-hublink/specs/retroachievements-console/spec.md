# Spec Delta

## Purpose

Fazer o PS2 HUB identificar cada jogo de PS2 do jeito do RetroAchievements, perguntar ao cliente da rede (o celular)
se ele tem conquistas e abrir o jogo com o agente que manda a memória para esse cliente.

## ADDED Requirements

### Requirement: Opção de conquistas
O HUB SHALL ter a opção "Conquistas (RetroAchievements)", desligada por padrão. Desligada, o HUB não calcula hash, não
pergunta nada na rede e abre os jogos como hoje.

#### Scenario: Opção desligada
- **WHEN** a opção está desligada e o usuário abre um jogo
- **THEN** a linha do Neutrino no `launcher.log` não tem `-cfg=ra` nem `-ra=`

### Requirement: Hash do jogo igual ao do rcheevos
O HUB SHALL calcular o hash de cada ISO de PS2 pelo mesmo método do rcheevos para PS2 e MUST guardar o resultado em
`<casa>/RA/` para não ler o executável de novo.

#### Scenario: Mesmo hash do PC
- **WHEN** o HUB calcula o hash de uma ISO
- **THEN** o valor é igual ao que o rcheevos dá no PC para a mesma ISO

#### Scenario: Segunda vez
- **WHEN** o mesmo jogo é escolhido de novo
- **THEN** o `launcher.log` não tem nova linha de cálculo de hash para ele

### Requirement: Número de conquistas no menu
Com a opção ligada, o menu Jogos SHALL mostrar, no jogo selecionado, se ele tem conquistas e quantas, sem travar o
menu enquanto pergunta.

#### Scenario: Cliente achado
- **WHEN** o celular com o app está na rede e o jogo tem conjunto
- **THEN** o menu mostra o número de conquistas do jogo

#### Scenario: Cliente ausente
- **WHEN** nenhum cliente responde
- **THEN** o menu mostra uma vez "Conquistas: celular não encontrado" e o jogo abre normalmente

### Requirement: Painel de conquistas no menu
Com a opção ligada, o botão R2 num jogo com conjunto SHALL abrir (o O já é "voltar" no HUB) um painel com as conquistas pedidas ao celular:
ganhas primeiro, com "ganhas / total" e os pontos. O PS2 MUST NOT falar com a internet para isso.

#### Scenario: Abrir o painel
- **WHEN** o usuário aperta R2 num jogo com conjunto e o celular está na rede
- **THEN** o painel lista as conquistas, com as ganhas primeiro

#### Scenario: Celular saiu da rede
- **WHEN** o usuário aperta R2 e o celular não responde
- **THEN** o painel mostra "O celular não mandou a lista" e fecha com O ou R2

### Requirement: Jogo aberto com o agente
Para um jogo com conjunto, o HUB SHALL gravar a lista de endereços em `<pasta do neutrino>/config/ra.wl`, gerar o
`ra.toml` do Neutrino na mesma pasta com o IP do PS2 e do cliente e abrir o Neutrino com `-cfg=ra -ra=<lista>`.

#### Scenario: Jogo do pendrive com conquistas
- **WHEN** o usuário abre pelo Neutrino um jogo do pendrive que tem conjunto
- **THEN** o cliente no celular passa a receber retratos de memória do jogo

#### Scenario: Falha ao gravar a lista
- **WHEN** a lista ou o `ra.toml` não podem ser gravados
- **THEN** o jogo abre sem conquistas e o `launcher.log` diz o motivo

### Requirement: Origens sem conquistas
O HUB MUST abrir sem conquistas, e avisar uma vez, jogos vindos da rede (SMB, UDPFS), jogos abertos pelo OPL e jogos
de PS1.

#### Scenario: Jogo da rede
- **WHEN** o usuário abre um jogo de SMB com a opção ligada
- **THEN** o jogo abre sem `-ra=` e o aviso diz que conquistas só valem para jogos em unidade local

### Requirement: Aviso de conquista no jogo
Quando o cliente avisar um desbloqueio, o jogo SHALL mostrar o aviso do agente do NULD, se o agente do pacote fizer
isso. Sem esse aviso, o desbloqueio só aparece no celular.

#### Scenario: Desbloqueio durante o jogo
- **WHEN** o celular registra uma conquista
- **THEN** o PS2 mostra o aviso na tela ou, se não mostrar, o celular mostra a notificação
