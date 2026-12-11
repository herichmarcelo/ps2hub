# Design

## Context

Motivo e medidas: ver `proposal.md`. O que limita a solução:

- Todo acesso a arquivo do EE passa por uma trava única do fileXio (`docs/sources.md`, "Travas e tarefas no EE").
  No retrato do vigia em t=71 s, enquanto a tarefa principal gravava em `mc0:`, a tarefa da rede esperava essa trava
  para fechar o `mass0:/launcher.log`.
- A spec `games-screen-entry` proíbe tarefa de fundo de usar `mcN:` no slot do MMCE. No console de teste o MMCE fica
  no slot 1, o mesmo do `mc0:`.

## Goals / Non-Goals

**Goals:**
- Nenhum acesso a `conf_network.cfg` enquanto o usuário mexe nas Configurações.
- O arquivo que o OPL lê continua certo em toda partida pela rede.

**Non-Goals:**
- Deixar a gravação em `mc0:` mais rápida.
- Mudar o formato do arquivo: o conteúdo gerado é igual ao da 1.0.85.

## Decisions

### 1. Gravar só ao abrir o OPL, e não numa tarefa de fundo
- **Escolha:** `launch_opl_smb` é o único lugar que grava o arquivo. Ele já fazia isso em toda partida pela rede.
- **Alternativa descartada: tarefa de fundo.** A gravação lenta continuaria segurando a trava do fileXio, e a tela
  pararia do mesmo jeito no próximo acesso a arquivo. Também iria contra a regra do `mcN:` no slot do MMCE, e a
  partida de um jogo teria que esperar mais uma tarefa terminar.
- **Alternativa descartada: gravar ao sair da aba.** Só mudaria a hora da parada.

### 2. Comparar antes de gravar
- **Escolha:** o conteúdo novo é montado na memória, comparado com o atual e gravado só se for diferente.
- **Por quê:** quando nada mudou, a partida só lê o arquivo. O tempo no console ainda falta medir; o log passa a
  mostrar os milissegundos de cada arquivo.
- **Prova no PC (2026-12-09):** as funções da 1.0.85 e as novas receberam os mesmos 19.789 arquivos de teste (chaves do
  HUB, linhas de outros programas, espaços, fins de linha misturados, DHCP e IP fixo, IP e nome de host). O conteúdo
  saiu igual em todos, e a segunda chamada não gravou em nenhum.

### 3. Mensagem na tela antes da gravação
- **Escolha:** em `launch_opl_smb`, "INICIANDO VIA OPL (SMB)..." aparece antes de gravar, e a gravação vem antes de
  desligar a rede, porque usa o IP que o HUB recebeu.
- **Por quê:** depois de mudar a rede, a primeira partida ainda grava em `mc0:` e pode levar segundos.

### 4. Tempo medido em 64 bits
- `clock_t` tem 32 bits no ps2sdk (`docs/sources.md`). Sem 64 bits, a conta em milissegundos dá a volta a cada 4,29 s.

## Risks / Trade-offs

- **[Um OPL próprio em `mc0:/OPL` não recebe mais cada mudança das Configurações]** → ele é atualizado na próxima
  partida pela rede. Fica escrito no `CHANGELOG.md`.
- **[A partida pela rede não foi testada no console]** → o SMB não conecta hoje no console de teste. O teste 3.2 fica
  aberto até conectar.
