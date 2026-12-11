# Proposal

## Why

Fatos, lidos no código da 1.0.86 e na biblioteca do SDK (`docs/sources.md`, "Abertura de jogos e programas"):

- O HUB passa o controle para outro programa por sete caminhos. Só `neutrino_launch` para as tarefas de capas e de
  ícones antes. Os outros seis não: OPL, OPL pela rede, emuladores, Ember, POPStarter e programas `.ELF`.
- OPL, OPL pela rede, POPStarter e `.ELF` abrem com `LoadELFFromFile`, que reinicia o IOP. Com uma tarefa viva, esse
  reinício pode acontecer no meio de um pedido de arquivo.
- `smb_manager_shutdown` destrói a conexão SMB sem esperar quem a usa: a tarefa de capas, que lê capas do
  compartilhamento, e a própria tarefa do SMB, que pode estar conectando. Vale para os seis caminhos que o chamam,
  inclusive o Neutrino.
- A fila da tela Downloads tem um pedido de parada, mas nenhum lugar do código o liga. Abrir um jogo durante um
  download corta a tarefa com o arquivo aberto, em qualquer caminho.

Fatos achados ao testar os sete caminhos no PCSX2 (`docs/testes_1.0.87.md`):

- O OPL travava sempre, desde a v1.0.0-beta: o HUB desligava a comunicação com o IOP (`sceSifExitRpc`) e em seguida
  pedia ao IOP o arquivo do OPL (teste 8).
- O POPStarter recebia o nome do jogo em `argv[1]`. Ele lê `argv[0]`, então entrava no modo HDD e desistia (teste 16).
- Um `.ELF` inválido voltava para o HUB sem dizer nada (teste 14).

Suspeita, sem prova: abrir um jogo por um desses caminhos com as capas carregando pode travar. Nenhum log do console
mostra isso.

## What Changes

- Os sete caminhos param as tarefas do mesmo jeito que o Neutrino já fazia, por uma função só. A parada vem antes de
  desligar SMB, rede, HDD, som e tela.
- Essa função para também a fila de Downloads. O download fica em pausa, com o arquivo parcial guardado.
- A conexão SMB não é mais destruída enquanto a tarefa do SMB está conectando.
- A mensagem de início aparece antes da espera em todos os caminhos. O OPL gravava os arquivos dele com a tela antiga
  parada, e Ember e `.ELF` não tinham mensagem.
- Se um `.ELF` não abrir e o HUB continuar, a tela avisa e as tarefas voltam a rodar.
- O OPL abre: sai a chamada que travava. O POPStarter recebe o nome do jogo em `argv[0]`.
- O Ember passa a desligar SMB e rede, e o POPStarter a desligar o vigia, como os outros caminhos.

## Capabilities

### New Capabilities
- `game-launch`: o que o HUB para e desliga, e em que ordem, antes de passar o controle para um jogo ou programa.

### Modified Capabilities

Nenhuma.

## Impact

- **Código:** `src/games/launch.c` e `launch.h` (novos), os sete caminhos (`neutrino.c`, `opl_smb.c`, `emu_manager.c`,
  `ember.c`, `popstarter.c`, `src/fs/filer.c`), `covers_mgr.c`, `save_icon.c`, `src/ui/downloads.c`,
  `src/net/smb_manager.c` e `src/util/watchdog.c`.
- **Fora desta mudança:**
  - download que perde a conexão no meio é dado como concluído (`src/net/http_client.c:1092-1112`);
  - o som e a rede não voltam quando um `.ELF` não abre;
  - o tempo que cada programa leva para abrir;
  - onde o POPStarter procura os arquivos: ele só olha `mass:/POPS/` (e `POPS0` a `POPS9` para os jogos), e o HUB os
    guarda em outras pastas.
