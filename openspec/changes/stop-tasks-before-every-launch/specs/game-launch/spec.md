# Spec Delta

## Purpose

Define o que o HUB para e desliga, e em que ordem, antes de passar o controle para um jogo ou programa, e o que
acontece se o programa não abrir.

## ADDED Requirements

### Requirement: Toda partida para as tarefas de fundo
Antes de passar o controle para um jogo ou programa, por qualquer caminho, o HUB MUST pedir que as tarefas de capas, de
ícones de save e de downloads parem, e esperar cada uma parar num ponto sem trava presa. Só depois ele MUST desligar
SMB, rede, HDD, som e tela. Uma tarefa que não pare no limite de espera MUST NOT ser derrubada, e o log MUST dizer qual
foi.

#### Scenario: Abrir com as capas carregando
- **WHEN** o usuário abre um jogo ou programa enquanto a tarefa de capas trabalha, por qualquer um dos sete caminhos
- **THEN** o log mostra as linhas `Partida:` das tarefas e `Partida (<caminho>):` com o tempo de espera
- **AND** o programa abre

#### Scenario: Abrir com um download em andamento
- **WHEN** o usuário abre um jogo enquanto a tela Downloads baixa um arquivo
- **THEN** o download para entre um bloco e outro, e o arquivo parcial é fechado e continua com a extensão `.part`

### Requirement: Mensagem antes da espera
A mensagem de início MUST aparecer na tela antes de o HUB esperar as tarefas ou gravar os arquivos de configuração do
programa.

#### Scenario: Jogo pelo OPL
- **WHEN** o usuário abre um jogo pelo OPL e a pasta `mc0:/OPL` existe
- **THEN** "INICIANDO COM OPL..." aparece antes da gravação dos arquivos do OPL

#### Scenario: Jogo de PS1 pelo Ember ou programa .ELF
- **WHEN** o usuário abre um jogo pelo Ember ou um `.ELF`
- **THEN** a tela mostra o nome e uma mensagem de início

### Requirement: O programa recebe o que precisa para abrir
O HUB MUST NOT desligar a comunicação com o IOP antes de usar uma função que ainda lê o programa por ele. O POPStarter
MUST receber o nome `XX.<jogo>.ELF` em `argv[0]`.

#### Scenario: Jogo pelo OPL
- **WHEN** o usuário escolhe o motor OPL e abre um jogo
- **THEN** o OPL abre e recebe o próprio caminho e os argumentos do jogo

#### Scenario: Jogo de PS1 pelo POPStarter
- **WHEN** o usuário abre um jogo de PS1 do pendrive pelo POPStarter
- **THEN** o POPStarter entra no modo USB e procura o jogo com o nome escolhido

### Requirement: A conexão SMB só é destruída sem uso
Ao desligar o SMB, o HUB MUST esperar a tarefa do SMB sair do "conectando" antes de destruir a conexão. Se ela não sair
no limite de espera, a conexão MUST NOT ser destruída.

#### Scenario: Abrir um jogo durante a conexão
- **WHEN** o usuário abre um jogo enquanto o HUB conecta ao compartilhamento
- **THEN** o HUB espera a tentativa terminar, e o jogo abre

### Requirement: O HUB continua inteiro se o programa não abrir
Se o programa não abrir e o controle voltar ao HUB, a tela MUST dizer isso. As tarefas de capas, de ícones, de downloads
e o vigia MUST voltar a rodar, e as capas interrompidas MUST ser lidas de novo.

#### Scenario: Arquivo .ELF inválido
- **WHEN** o usuário abre em Arquivos um `.ELF` que não é um programa válido
- **THEN** aparece "ESTE PROGRAMA NAO ABRIU" e o HUB volta para a tela
- **AND** Meus Jogos mostra as capas e os ícones de save
