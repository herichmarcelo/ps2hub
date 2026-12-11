# Design

## Context

Motivo e fatos: ver `proposal.md` e `docs/sources.md`, "Abertura de jogos e programas". O que limita a solução:

- A parada segura das tarefas de capas e de ícones existe desde a 1.0.84 (`covers_shutdown`, `save_icon_shutdown`) e já
  foi medida no console: 10 ms e 20 a 50 ms nas duas partidas pelo Neutrino (`docs/sources.md`, "Medidas da 1.0.85").
- `filer_launch_elf` é o único caminho que volta para o HUB depois de desligar tudo: `LoadELFFromFile` retorna quando o
  arquivo não abre ou não é um ELF válido, e o código refaz a tela e o controle (`src/fs/filer.c:1165-1172`).
- `loader.o` também entra no `BOOT.ELF`, que não tem tarefas de capas.

## Goals / Non-Goals

**Goals:**
- Os sete caminhos param as mesmas tarefas, na mesma ordem.
- No caso comum (sem download na tela Downloads e sem SMB conectando), o caminho do Neutrino faz exatamente as mesmas
  chamadas que já funcionaram no console.

**Non-Goals:**
- Juntar num lugar só o desligamento de SMB, rede, HDD, som e tela, que continua em cada caminho.
- Encurtar a espera de uma tarefa que está no meio de um pedido de rede.

## Decisions

### 1. Uma função só, chamada pelos sete caminhos
- **Escolha:** `launch_stop_tasks(caminho)`, em `src/games/launch.c`, chama `covers_shutdown`, `save_icon_shutdown` e
  `downloads_shutdown` e grava no log o tempo total e o caminho.
- **Por quê:** a lista do que parar existia só dentro de `neutrino_launch`, e os outros caminhos ficaram sem ela.
- **Alternativa descartada: parar dentro de `run_loader`.** Três caminhos não passam por ele na primeira tentativa, a
  tela e a rede já estariam desligadas, e ele também é usado pelo `BOOT.ELF`.

### 2. Ordem: mensagem, parada, arquivos, desligamento, programa
- **Mensagem primeiro:** a espera pode chegar ao limite de 10 s por tarefa, que já existe na 1.0.84. Sem mensagem,
  parece travamento. No OPL a mensagem vinha depois da gravação dos arquivos, que inclui `mc0:/OPL`. No console, uma
  gravação em `mc0:/OPL` parou a tela por 7 s (`docs/sources.md`).
- **Parada antes de gravar os arquivos do programa:** as tarefas disputam a mesma trava do fileXio.
- **Parada antes de desligar SMB e rede:** a tarefa de capas pode estar usando os dois.

### 3. Esperar o SMB só quando ele está conectando
- **Escolha:** `smb_manager_shutdown` espera o estado sair de "conectando", por no máximo 6 s: os 5 s de limite já
  dados à libsmb2 (`smb2_set_timeout`) mais 1 s da espera interna dela. Se não sair, não destrói a conexão.
- **Por quê:** fora desse estado a tarefa do SMB não está usando a conexão, e a partida não ganha espera nenhuma.

### 4. Religar as tarefas se o programa não abrir
- **Escolha:** `launch_resume_tasks()` no retorno de `filer_launch_elf`. Cada módulo recria a própria tarefa.
- A leitura de capa interrompida fica marcada como "sem capa". Por isso a volta muda a revisão das capas, e os cards
  leem de novo.
- `covers_start_downloader` passa a não criar a tarefa de capas se a anterior ainda não saiu: as duas usariam a mesma
  pilha.

### 5. Ember e POPStarter
- Ember: ganha a mensagem e passa a desligar SMB e rede. Ele usa `run_loader`, que mantém o IOP ligado, igual aos
  emuladores, que já desligavam os dois.
- POPStarter: passa a desligar o vigia e a abrir com `run_loader`. `LoadELFFromFile` põe o caminho do arquivo em
  `argv[0]` e empurra o nome do jogo para `argv[1]` (testes 10 e 16). O NULD abre do mesmo jeito
  (`ref_nuld/launcher.c:2488-2502`).

### 6. OPL sem `sceSifExitRpc`
- **Escolha:** tirar a chamada antes de `LoadELFFromFile` nos dois caminhos do OPL.
- **Por quê:** a função ainda lê o arquivo pelo IOP. Com a chamada, a 1.0.86 parou em "INICIANDO COM OPL..."; sem ela, o
  mesmo arquivo abriu (teste 8). O caminho `.ELF` nunca teve essa chamada e sempre abriu.

### 7. Aviso quando o programa não abre
- **Escolha:** "ESTE PROGRAMA NAO ABRIU" por 2,5 s, antes de refazer a tela. O tempo foi escolhido para dar para ler;
  não é medida.

## Risks / Trade-offs

- **[Seis caminhos mudam, e o usuário testa quase só o Neutrino]** → teste automático dos sete no PCSX2, com um programa
  sonda no lugar do jogo, antes da release.
- **[O PCSX2 não é o console]** → ele prova a ordem das chamadas, os argumentos e a volta ao HUB. Não prova os tempos
  nem o MMCE. O teste no console continua aberto.
- **[Abrir um jogo durante a conexão SMB pode esperar até 6 s]** → só na conexão, com a mensagem na tela.
