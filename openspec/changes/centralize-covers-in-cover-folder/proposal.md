# Proposal

## Why

Meus Jogos travou com o download de capas ligado na 1.0.80, na 1.0.81 e na 1.0.83, sempre durante a conferência
de capas (`docs/sources.md`, "Travamentos observados"). A causa ainda não está provada. O que está provado é o tanto
de trabalho de disco que a conferência faz.

**Fatos:**
- Para cada jogo, `covers_has_cover` primeiro procura imagens, e só depois olha o `.c16` (`covers_mgr.c:976-987`).
  - Testa até 47 nomes × 6 extensões, em 11 pastas por raiz (`covers_mgr.c:646`, `:680`, `:664`, `:696-698`, `:819-832`).
  - No boot pelo MMCE, procura em até 5 raízes (`covers_mgr.c:108-142`).
  - Quando não acha pelo nome, lê a lista inteira de cada pasta (`covers_mgr.c:872-918`).
- A conferência roda sem a trava do SIO2 (`covers_mgr.c:2272-2275`). Ao mesmo tempo rodam o carregador de capas e
  a tarefa de ícones.
- Imagem achada em ART, COVER ou covers é decodificada de novo a cada exibição. Só capa baixada vira `.c16`
  (`covers_mgr.c:1338-1409`, `:1120-1140`).
- O NULD, de onde veio o Meus Jogos, faz assim (`ref_nuld/launcher.c:132`, `:1137-1145`, `:1189-1192`, `:2582`):
  - guarda as capas numa pasta só, no dispositivo de boot;
  - confere cada jogo com 1 abertura de arquivo;
  - converte a ART do OPL uma vez.

**Suspeita (não provada):** o volume de acessos ao MMCE durante a conferência causa o travamento. A prova virá da
foto da tela do vigia no próximo travamento (tarefa 7.5 de `fix-mmce-writes-and-games-freeze`).

**Pedido do usuário (2026-12-09):**
- a pasta se chama `COVER` (não `covers`);
- ela fica no dispositivo de onde o HUB iniciou: HUB no MMCE → capas no MMCE; HUB no pendrive → capas no pendrive.

## What Changes

- **Lugar único:** cada jogo PS2 de Meus Jogos tem um lugar só para a capa, `<casa>/COVER/<SERIAL>.c16` e
  `<SERIAL>_s.c16`.
  - Jogo sem serial usa o nome do arquivo do jogo, sem extensão.
  - `<casa>` é a pasta de onde o `launcher.elf` foi carregado. No console do usuário é `mmce0:`.
  - Memory card nunca guarda capas: nesse caso vale `mass0:`.
- **A tela só lê o `.c16`:** 1 arquivo por capa. Não procura mais imagens em outras pastas nem em outros
  dispositivos.
- **Conferência:** abre 1 arquivo por jogo (`<SERIAL>_s.c16`), com a trava do SIO2, e grava no log o tempo total.
- **Conversão única:** as imagens que o usuário já tem viram o par `.c16` em `<casa>/COVER`, uma vez só, com no
  máximo 8 tentativas por jogo sem capa. Os lugares lidos são:
  - `COVER/<SERIAL>.png|jpg`;
  - a pasta `ART` do OPL (`<SERIAL_OPL>_COV.png|jpg`) no dispositivo do HUB ou do jogo;
  - a pasta antiga `covers/`.
- **Uma tarefa só:** conferir, converter e baixar rodam em sequência, com prioridade abaixo do carregador da tela.
  Conferir e converter rodam mesmo com o download desligado. Só o download depende da opção.
- **Download e SMB:** o download (xlenore) e a importação do SMB gravam só o `.c16` em `<casa>/COVER`.
- **Recarga:** quando a capa de um jogo é gravada, só o card daquele jogo recarrega. Antes, cada capa gravada
  recarregava todas as capas da tela.
- **Partida do HUB:** a contagem de `.c16` sai da tarefa principal. A migração de PNGs de emulador passa para a
  tarefa de capas.
- **Buscar Capa:** a busca manual do menu do jogo PS2 usa o mesmo caminho (conferir, converter, baixar).

**Fora desta mudança:**
- capas do modo emulador, incluindo PS1/POPS, que continuam com a busca antiga;
- a busca manual do menu de PS1;
- ícones de save (SaveIcon) e o vigia;
- a pasta `covers/` que o release ainda leva (`Makefile:199`, uma capa de SNES).

## Capabilities

### New Capabilities
- `cover-storage`: onde ficam as capas dos jogos PS2 de Meus Jogos, como a tela as lê e como elas são conferidas,
  convertidas e baixadas.

### Modified Capabilities
Nenhuma (`openspec/specs` ainda não tem specs).

## Impact

- **Código das capas:** `src/games/covers_mgr.c` e `src/games/covers_mgr.h` (casa das capas, conferência,
  conversão, carregador, tarefa de download, busca manual).
- **Tela de jogos:** `src/ui/games.c` e `src/ui/games.h`.
  - A chave da capa vira função pública (`games_cover_key`), para a tarefa usar a mesma chave da tela.
  - O menu do jogo PS2 passa a chamar a busca manual nova.
- **Guia:** `docs/guia_capas_c16.md` passa a descrever a pasta única.
- **Compatibilidade:** quem tem capas em outro dispositivo deixa de vê-las até copiar a pasta `COVER` para o
  dispositivo do HUB ou baixar de novo. Exemplo: capas em `mass0:/COVER` com o HUB no MMCE. No console do usuário as
  capas já estão em `mmce0:/COVER` (`docs/sources.md`, "Console de teste").
- **Versão:** 1.0.85.
