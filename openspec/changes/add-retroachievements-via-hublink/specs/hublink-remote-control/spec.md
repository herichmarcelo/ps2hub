# Spec Delta

## Purpose

Deixar o celular pareado mexer nos menus do PS2 HUB e abrir jogos pela rede local, sem o usuário pegar o controle.

## ADDED Requirements

### Requirement: Servidor ligado fora da tela HUB Link
O HUB SHALL oferecer uma opção "HUB Link sempre ligado", desligada por padrão. Ligada, o servidor do HUB Link continua
atendendo enquanto o usuário anda pelos menus. Desligada, o comportamento de hoje continua: o servidor só roda na
tela HUB Link.

#### Scenario: Opção desligada
- **WHEN** a opção está desligada e o usuário sai da tela HUB Link
- **THEN** o servidor fecha as portas 47989 e 47990, como hoje

#### Scenario: Opção ligada
- **WHEN** a opção está ligada e o usuário está no menu Jogos
- **THEN** o celular pareado continua recebendo resposta de `GET /api/info`

### Requirement: Servidor desligado antes de abrir um jogo
O HUB MUST fechar o servidor do HUB Link e desligar a própria rede antes de abrir qualquer jogo ou programa.

#### Scenario: Jogo aberto com o servidor ligado
- **WHEN** o usuário abre um jogo com "HUB Link sempre ligado"
- **THEN** o `launcher.log` mostra o servidor parado e a rede desligada antes da linha que abre o Neutrino

### Requirement: Botões pela rede
O servidor SHALL aceitar, de um celular pareado, botões do controle (setas, X, O, triângulo, quadrado, START,
SELECT, L1, L2, R1, R2). O HUB MUST tratá-los como se viessem do controle 1. Pedido sem token é recusado.

#### Scenario: Seta para baixo pelo celular
- **WHEN** o celular pareado manda "baixo" no menu Jogos
- **THEN** a seleção desce um jogo, igual ao controle

#### Scenario: Sem token
- **WHEN** chega um botão sem `X-Hub-Token` válido
- **THEN** o servidor responde 401 e o menu não muda

### Requirement: Estado da tela para o celular
O servidor SHALL informar qual tela do HUB está aberta e, no menu Jogos, qual jogo está selecionado.

#### Scenario: Jogo selecionado
- **WHEN** o celular pede o estado com o menu Jogos aberto
- **THEN** a resposta traz o nome da tela e o ID do jogo selecionado

### Requirement: Abrir jogo pelo celular
O servidor SHALL abrir um jogo pelo ID quando o celular pareado pedir, pelo mesmo caminho do menu (mesmas opções do
jogo e mesmo motor).

#### Scenario: Jogar pelo app
- **WHEN** o usuário toca "Jogar" num jogo no app
- **THEN** o PS2 abre esse jogo e o app mostra "Jogo aberto no PS2"

#### Scenario: Jogo não existe
- **WHEN** o ID pedido não está na lista de jogos
- **THEN** o servidor responde erro em português e nada é aberto

### Requirement: Controle virtual no app
O app SHALL ter uma tela de controle com os botões acima, que funciona com a tela do celular deitada ou em pé e
mostra se o PS2 respondeu.

#### Scenario: PS2 fora do ar
- **WHEN** o usuário aperta um botão e o PS2 não responde dentro do tempo limite (valor definido após medir a
  resposta no console, tarefa 2.6)
- **THEN** o app mostra "PS2 não respondeu" e um botão para tentar de novo
