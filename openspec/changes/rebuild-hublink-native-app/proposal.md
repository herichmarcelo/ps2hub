# Proposta: HUB Link como app nativo, sem o xeRAbora

## Why

O app HUB Link 0.3.0 ainda roda o programa do xeRAbora dentro dele (`libxerabora.so`) e abre a página dele na aba
Conquistas. O usuário relatou a página quebrada e o app fechando ao tocar nos troféus (relato de 2026-12-16; a causa do
fechamento não está provada). Ele decidiu, em 2026-12-17, ter um app só nosso, sem nome nem visual do xeRAbora, com o
tema atual do app, e o celular como apoio do PS2, nunca como peça obrigatória.

## What Changes

- **Motor de conquistas nosso no app.** Ele substitui o programa e a página do xeRAbora.
  - O motor fala com o agente do PS2 (`raagent.irx`) no mesmo protocolo UDP da porta 18194 (RAP1, RAQ1, RAG1, RAU1 e
    os outros de `HUB APK/xerabora/protocol/PROTOCOL.md`), então o lado do PS2 não muda.
  - O app usa a biblioteca rcheevos (MIT) para avaliar as conquistas e a API web do RetroAchievements para login,
    lista e desbloqueio.
  - **BREAKING (só no app):** saem `libxerabora.so`, a página da porta 18280 e a aba "Página do cliente".
  - O crédito do xeRAbora (MIT) e do rcheevos (MIT) fica numa tela "Licenças".
- **Biblioteca completa no app:** jogos de PS2, de PS1 (POPS e Ember) e de todos os emuladores do HUB
  (`src/games/emu_manager.c`), com capas.
- **Jogos por mídia:** no app, os jogos de cada mídia do PS2 (MMCE, MX4SIO, USB e, se houver, HD e SMB), separados
  por onde estão, com nome, ID, tamanho e capa. A última lista vista fica guardada no celular e aparece com o PS2
  desligado, marcada "visto em <data>".
- **Estatísticas por jogo:**
  - quantas vezes jogou;
  - tempo jogado, só quando o jogo volta ao HUB pelo atalho (IGR);
  - nota de 1 a 5 estrelas, dada pelo usuário.
  O arquivo de verdade fica no PS2, ao lado do `favoritos.txt`. O app só lê e edita a nota.
- **Configurações pelo celular:** tema, idioma e resolução do HUB. Uma resolução nova passa pela mesma confirmação
  "manter este modo?" da TV, com a volta automática do HUB (`video_ok`).
- **Conquistas de PS1 e dos emuladores:** na primeira versão, só a lista para consulta. Desbloquear fica como pesquisa.
- O visual continua o tema próprio do app de hoje.

Fica fora desta mudança:
- o celular como servidor de jogos (change `add-phone-game-server-udpfs`);
- mudar o agente do PS2 ou o Neutrino;
- desbloquear conquistas de PS1 e dos emuladores.

## Capabilities

### New Capabilities
- `hublink-achievements-engine`: motor de conquistas do app que fala com o agente do PS2 e com o RetroAchievements,
  sem programa de terceiros embutido.
- `hublink-library`: lista dos jogos do HUB no app (PS2, PS1 e emuladores), com capas e conquistas para consulta.
- `game-play-stats`: contagem, tempo jogado e nota de cada jogo, guardados pelo HUB no PS2.
- `hublink-remote-settings`: tema, idioma e resolução do HUB mudados pelo celular, com volta automática da resolução.

### Modified Capabilities
- (nenhuma em `openspec/specs/`). O requisito "Protocolo do xeRAbora com o PS2" do change
  `add-retroachievements-via-hublink` (ainda não arquivado) passa a ser cumprido pelo motor novo. Veja design.md, D1.

## Impact

- App `C:\Projects\HUB APK`: saem `xerabora/`, `XeraboraService` e o `libxerabora.so` do APK. Entram um módulo JNI
  com o rcheevos, o servidor UDP em Kotlin, a tela de licenças, a biblioteca e as configurações.
- HUB (`src/net/hublink_server.c`): rotas novas para os jogos de PS1 e dos emuladores e para as configurações.
- HUB: `src/games/favorites.c` (arquivo novo `estatisticas.txt`), a abertura dos jogos e a volta do jogo (`src/games/igr.c`).
- Docs: `docs/conquistas.md`, `docs/sources.md` e o README do app.
- Fatos e suspeitas:
  - Fato: o xeRAbora e o rcheevos são MIT (`docs/conquistas.md`, seção 9; `xerabora/third_party/rcheevos/LICENSE`).
  - Suspeita: a causa do app fechando. Ela não entra como motivo técnico desta mudança.
