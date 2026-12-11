# Proposal

## Why

Fatos, medidos na 1.0.85 no console de teste (`docs/sources.md`, "Medidas da 1.0.85 no console"):

- Salvar uma mudança na aba Rede das Configurações parou a tela por 7 s. Aos 3 s da parada, a tarefa principal
  esperava a gravação de `mc0:/OPL/conf_network.cfg`.
- Na mesma sessão, os outros 18 salvamentos do `launcher.ini` não geraram aviso do vigia, que avisa a partir de 3 s.
  Só o salvamento da aba Rede grava também os arquivos do OPL.
- Jogo pela rede só abre por `launch_opl_smb` (`src/ui/games.c:636`), que grava os mesmos arquivos logo antes de
  abrir o OPL. A gravação feita nas Configurações não é usada por esse caminho.

Suspeita, sem prova: gravar em `mc0:` é lento porque o slot 1 é o próprio MMCE. Esta mudança não depende disso.

## What Changes

- Mudar uma opção, um IP ou um texto na aba Rede salva só o `launcher.ini`. Não lê nem grava mais o
  `conf_network.cfg`.
- O `conf_network.cfg` é atualizado só ao abrir um jogo pela rede, com a mensagem "INICIANDO VIA OPL (SMB)..." já
  na tela.
- Antes de gravar, o HUB compara o conteúdo novo com o do arquivo. Se for igual, não grava.
- O log diz se gravou ou se já estava em dia, e em quantos milissegundos.

**Muda para quem usa um OPL próprio:** `mc0:/OPL/conf_network.cfg` não acompanha mais cada mudança feita nas
Configurações do HUB. Ele é atualizado quando um jogo é aberto pela rede no HUB.

## Capabilities

### New Capabilities
- `opl-network-config`: como o HUB passa a rede e o compartilhamento SMB para o OPL, sem parar a tela das Configurações.

### Modified Capabilities

Nenhuma.

## Impact

- **Código:** `src/games/opl_smb.c`, `src/games/opl_smb.h` e `src/ui/settings.c`.
- **Documentação:** `docs/OPL_SMB_LAUNCHER.md`.
- **Fora desta mudança:**
  - a lentidão do `mc0:` em si;
  - o salvamento do `launcher.ini`, que continua na hora;
  - a criação da VMC de um jogo novo, que também para a tela por mais de 10 s;
  - a conexão SMB, que hoje falha no console de teste (`STATUS_INVALID_PARAMETER`).
