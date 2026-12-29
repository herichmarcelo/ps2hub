# Spec: servidor de jogos no celular

## Purpose

O app HUB Link serve ISOs guardadas no celular ao Neutrino do PS2 pelo protocolo UDPFS, para jogar sem copiar o jogo
para o PS2.

## ADDED Requirements

### Requirement: Compatível com o UDPFS do Neutrino do pacote
O app SHALL responder à descoberta do PS2 (DISCOVERY por difusão na porta UDP 0xF5F6, resposta INFORM) e às mensagens
de arquivo do UDPFS, como o `udpfs_server.py` do mesmo Neutrino (versão `v1.8.0-61-g7be8de2`, `version.txt` do
pacote). Os valores de janela e espera MUST ser os do `udpfs_server.py` (`SEND_WINDOW = 8`,
`WINDOW_ACK_TIMEOUT = 0.1`, `MAX_DATA_PAYLOAD = 1408`, linhas 95-107).

#### Scenario: PS2 procura o servidor
- **WHEN** o Neutrino abre com `-bsd=udpfs` e o servidor do app está ligado na mesma rede
- **THEN** o app responde INFORM e o Neutrino abre o arquivo pedido

#### Scenario: Pacote perdido
- **WHEN** o PS2 manda NACK de um pacote
- **THEN** o app manda de novo a partir do número pedido, como o servidor do PC

### Requirement: Só ISO
O app SHALL oferecer ao PS2 só arquivos `.iso` da pasta escolhida, sem conversão. Arquivos ZSO, CSO, CHD ou de outro
formato MUST NOT aparecer na lista.

#### Scenario: Pasta com ISO e ZSO
- **WHEN** a pasta tem `Black.iso` e `Jak.zso`
- **THEN** o HUB vê só `Black.iso`

### Requirement: Somente leitura e só a pasta escolhida
O app SHALL servir só os arquivos da pasta que o usuário escolheu e MUST recusar escrita e caminhos fora dela.

#### Scenario: Pedido de escrita
- **WHEN** chega um pedido de escrita ou um caminho com `..`
- **THEN** o app responde erro e não muda nenhum arquivo

### Requirement: Ligado com a tela apagada
O servidor SHALL continuar respondendo com a tela do celular apagada enquanto estiver ligado no app, e SHALL mostrar
uma notificação fixa enquanto estiver ligado.

#### Scenario: Partida longa
- **WHEN** a tela do celular apaga durante a partida
- **THEN** o jogo continua lendo do celular sem parar

### Requirement: O PS2 não depende do celular para o resto
Com o servidor desligado, o HUB e os jogos das outras origens MUST funcionar normalmente.

#### Scenario: Servidor desligado
- **WHEN** o app não responde à descoberta
- **THEN** os jogos do celular não aparecem no HUB e nada mais muda
