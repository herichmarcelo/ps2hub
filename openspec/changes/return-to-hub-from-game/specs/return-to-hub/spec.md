# Spec Delta

## Purpose

Define o que os seis botões fazem durante um jogo e o que o HUB prepara antes da partida.

## ADDED Requirements

### Requirement: Seis botões voltam ao HUB
Durante um jogo aberto pelo Neutrino, L1+L2+R1+R2+START+SELECT MUST encerrar o jogo e abrir o HUB de novo, sem desligar o
console.

#### Scenario: Volta de um jogo
- **WHEN** o usuário segura os seis botões durante o jogo, com memory card no slot 1
- **THEN** o HUB abre, e o log diz que ele veio do `BOOT.ELF`

#### Scenario: Botões segurados até o HUB abrir
- **WHEN** o vídeo está em 720p e o usuário segura os seis botões até o HUB aparecer
- **THEN** o HUB abre em 720p, e o `launcher.ini` não muda

#### Scenario: Sem memory card
- **WHEN** não há memory card no slot 1
- **THEN** o jogo abre normalmente, e os seis botões levam ao menu do PS2

### Requirement: O BOOT.ELF acompanha a versão do HUB
Antes de abrir um jogo, o HUB MUST conferir se o `BOOT.ELF` do memory card é o da versão em uso e gravar se não for. A
gravação MUST aparecer na tela e MUST acontecer só uma vez por versão.

#### Scenario: Primeira partida depois de atualizar
- **WHEN** o usuário troca o `launcher.elf` e abre um jogo
- **THEN** a tela avisa que está gravando no memory card, e o jogo abre em seguida

### Requirement: O IOP que não reinicia não prende o console
Se o IOP não reiniciar pelo pedido normal em 4 segundos, a volta MUST reiniciar o IOP à força e seguir para o HUB. Se nem isso
funcionar, a tela MUST mostrar em texto o que aconteceu, e depois de 60 segundos o PS2 MUST receber o comando de desligar.

#### Scenario: Programa do jogo preso no encerramento
- **WHEN** um programa do jogo no IOP não termina de encerrar
- **THEN** o passo de espera conta até 4 segundos, cada tentativa à força aparece na tela, o HUB abre, e o `launcher.log` diz
  em que programa o IOP estava parado

#### Scenario: Nenhuma tentativa funciona
- **WHEN** o IOP não reinicia nem à força
- **THEN** aparece uma tela de texto, que pede para ser fotografada e conta 60 segundos, e então o PS2 desliga

### Requirement: A saída mostra o passo em andamento
Do pedido de reinício até o IOP novo ficar pronto, a tela MUST mostrar cada passo da saída numa linha, com o tempo do passo
correndo ao lado.

#### Scenario: Saída parada num passo
- **WHEN** a saída do jogo para e o usuário fotografa a tela
- **THEN** a foto mostra os passos já feitos, o resultado de cada um, e há quanto tempo o último começou

### Requirement: O USB não segue ligado no reinício do IOP
Antes de pedir o reinício do IOP, a saída MUST esperar meio segundo e, se o controlador de USB estiver funcionando, MUST
desligá-lo.

#### Scenario: Jogo que não usa USB
- **WHEN** o HUB deixou o USB ligado e o jogo não o usa
- **THEN** o controlador é desligado antes do pedido, e o `launcher.log` diz `USB ligado, foi desligado`

### Requirement: O HUB mantém o ee_core.elf em dia
Antes de abrir um jogo, o HUB MUST trocar o `ee_core.elf` original ou de revisão anterior pelo que ele leva. Ele MUST gravar e
conferir uma cópia antes de apagar o antigo. Ele MUST NOT trocar um arquivo desconhecido ou de revisão maior.

#### Scenario: Só o launcher.elf foi copiado
- **WHEN** a pasta `SYS-LOAD/neutrino` é de uma versão anterior
- **THEN** a tela avisa que está atualizando, o jogo abre, e os seis botões voltam ao HUB

#### Scenario: Cartão cheio
- **WHEN** não há espaço para a cópia
- **THEN** o arquivo antigo fica como estava, o jogo abre, e os seis botões ficam desligados

#### Scenario: Arquivo desconhecido
- **WHEN** o `ee_core.elf` não é de nenhuma versão do pacote
- **THEN** ele não é trocado, a tela diz para copiar a pasta, e os seis botões não fazem nada
