# Tarefas: HUB Link como app nativo

## 1. Núcleo de conquistas próprio (JNI)

- [x] 1.1 Módulo JNI com o rcheevos (o mesmo commit de `xerabora/third_party/rcheevos`) compilado para as 3 ABIs do
      APK — feito 2026-12-17: `libhubra.so` nas 3 ABIs (conferido no APK 0.5.0); rcheevos copiado para `HUB APK/third_party/rcheevos` (commit 1433173, `VERSAO.txt`)
- [x] 1.2 Portar a regra da lista de endereços e a remontagem das fotos (aviso MIT no topo dos arquivos portados) — feito: `app/src/main/cpp/hubra/watchlist.c` e `snapshot.c` sem mudança, com o aviso MIT e `LICENSE-xerabora`; `log.h` e `diag.h` próprios
- [x] 1.3 Servidor UDP 18194 em Kotlin com as mensagens de `PROTOCOL.md` — feito: socket em Kotlin (`ra/HubRaService.kt`), mensagens no C (`hubra.c`), ver design D1. Rodou só no PC (`tools/nucleo_teste/lado_hubra.c`); no celular, não
- [ ] 1.4 Teste no PC comparando o núcleo novo com o xeRAbora (design D3): mesmos bytes na lista e mesmos
      desbloqueios para um conjunto e fotos gravadas — em parte: `sh tools/nucleo_teste/rodar.sh` passa 10/10 com um conjunto sintético (6 conquistas, com ponteiro, delta, contagem de quadros, 16 bits e bit) e 80 fotos. O mesmo script repete uma gravação real (`rodar.sh <pasta>`; testado com uma gravação do console falso: 5 = 5). Falta a gravação de um jogo real, que sai do 1.6
- [x] 1.5 Fila de desbloqueios que guarda o que falhou sem internet e manda de novo — feito: `fila.txt` (sai só com a confirmação do servidor; o que sobrar vai no próximo login com o tempo desde o desbloqueio). Teste: sem internet 5 guardados, ao abrir de novo 5 enviados e a fila apagada (5/5 no `rodar.sh`)
- [ ] 1.6 Teste no console: jogo de PS2 com o núcleo novo; anotar quantos minutos jogou, quantas conquistas
      desbloquearam e se apareceram na conta
      Como: Conquistas > toque longo no título > ligar "Núcleo próprio" e "Gravar a partida". Depois copiar
      `files/gravacoes/<data>` do app e rodar `sh tools/nucleo_teste/rodar.sh <pasta>` (fecha o 1.4)

## 2. Tirar o xeRAbora do app

- [ ] 2.1 Depois do 1.4 e do 1.6 aprovados: sair `libxerabora.so`, a página 18280 e a aba "Página do cliente"
- [x] 2.2 Aba "Ao vivo" lendo do núcleo novo em vez de `/state` — feito: o núcleo serve `127.0.0.1:18281/state` no formato do `/state` do xeRAbora; `NucleoStateTest` lê o estado tirado do teste do PC
- [x] 2.3 Tela "Licenças" (rcheevos, xeRAbora, Neutrino/NULD, bibliotecas do Android) — feito: botão Licenças na aba PS2, com o texto do MIT do rcheevos e do xeRAbora (assets `licencas/`)
- [ ] 2.4 Teste no celular: APK novo sem `libxerabora.so` (conferido no APK) e aba Conquistas sem fechar ao tocar nos
      troféus (10 toques seguidos)

## 3. Biblioteca completa

- [x] 3.1 HUB: rota `/api/biblioteca` com PS1 e emuladores (testada em `tools/hublink_teste`) — feito 2026-12-17: `/api/biblioteca`, 3 casos no roteiro (87/0)
- [x] 3.2 App: biblioteca por plataforma, com capa — feito: abas PS2, PS1 e Emuladores no app 0.4.0 (`ui/Screens.kt`); emulador também abre pelo celular (`/api/jogar?console=`)
- [x] 3.3 App: conquistas de PS1 e dos emuladores só para consulta (design D5) — feito 2026-12-17: SNES, Mega Drive e WonderSwan no celular (`ra/RomHash.kt`, 5 testes). PS1 em .VCD: o PS2 calcula o hash (`ra_hash_vcd` em `src/games/ra_client.c`, regra do rcheevos `rc_hash_psx`, hash_disc.c:928-979) e manda em `/api/conquistas` com `"plataforma":"ps1"`; o app abre a lista pelo botão na página do jogo de PS1. Prova: `tools/ra_teste/rodar.sh` compara 3 discos PS1 em VCD contra o próprio rcheevos lendo o .cue do mesmo disco (3/3 iguais, 22 ok); `tools/hublink_teste` 94/0. O cabeçalho de 1 MiB do VCD é o mesmo que o HUB já usa para o serial (`iso9660.c` vcd_read) e o OPL do xeRAbora (`src/rahash.c` VCD_HEADER); não foi conferido no código do cue2pops (suspeita forte, não prova). Falta ver num VCD de verdade (tarefa de teste)
- [ ] 3.4 Teste no console: contagem de jogos por plataforma igual no app e na TV

## 4. Configurações pelo celular

- [x] 4.1 HUB: rota `/api/config` (tema, idioma, modo de vídeo) com token — feito: `GET/PUT /api/config`, 7 casos no roteiro
- [x] 4.2 HUB: resolução vinda do app abre a confirmação da TV com o mesmo tempo — feito: `app_video_change` (a mesma confirmação de 30 s, `src/app.c:177`); falta ver na TV
- [x] 4.3 App: tela de configurações e botão "Manter" — feito: Configurações do HUB na aba PS2 e o diálogo Manter / Voltar agora
- [ ] 4.4 Teste no console: trocar para um modo que a TV não mostra e anotar em quantos segundos voltou sozinho

## 5. Jogos por mídia

- [x] 5.1 App: biblioteca agrupada por mídia com nome, ID, tamanho e capa — feito: grupos por mídia com contagem e tamanho
- [x] 5.2 App: lista e capas guardadas no celular, com "visto em <data>" e ações desligadas — feito: `data/LibraryCache.kt` (2 testes); capas pequenas guardadas; Jogar, apagar e renomear desligados
- [ ] 5.3 Teste no celular: abrir a biblioteca com o PS2 desligado; conferir a contagem de jogos por mídia com a
      última lista da TV

## 6. Estatísticas por jogo

- [x] 6.1 HUB: `estatisticas.txt` (ler e gravar) com a chave de `favs_key`; contagem junto de `favs_recent_push` — feito: `src/games/favorites.c`, teste `stats_teste.sh` 17/0
- [x] 6.2 HUB: partida aberta antes do jogo e tempo somado na volta pelo atalho (antes de `igr_log_last_return`) — feito: `igr_came_back` em `src/games/igr.c`; `stats_boot` em `src/main.c` depois do ini
- [x] 6.3 HUB: rota `GET /api/estatisticas` e `POST /api/jogo/nota` (teste em `tools/hublink_teste`) — feito: 7 casos no roteiro (`/api/jogos` com `chave` e `midia` também)
- [x] 6.4 HUB: nota e vezes no painel do jogo na TV — feito: etiqueta `<n>X  NOTA n/5` no Meus Jogos (build ok; falta ver na TV)
- [x] 6.5 App: vezes, tempo (com o aviso do limite) e estrelas — feito: vezes, tempo com o aviso do atalho, última vez e estrelas na tela do jogo
- [ ] 6.6 Teste no console: abrir um jogo, jogar uns minutos medidos no relógio e voltar pelo atalho; anotar o tempo
      gravado e a diferença para o relógio; depois desligar no meio de outra partida e conferir que só a contagem
      subiu
- [ ] 6.7 Medir no log quantos ms a gravação do `estatisticas.txt` acrescenta antes de o jogo abrir (MMCE e pendrive) — preparado 2026-12-17: o log do HUB mostra `Estatisticas: gravadas em N ms antes de abrir <chave>` (`src/games/favorites.c`, stats_game_started). Falta ler esse número no console

## 7. Documentação

- [x] 7.1 Atualizar `docs/conquistas.md`, `docs/sources.md` e o README do app — feito 2026-12-17 (seções 2.4 e 7.4 do guia, 3 linhas novas em sources, README do app com só consulta e núcleo 0.5.0, CHANGELOG 1.0.91)

## 8. Correções do usuário depois do APK 0.5.0 (design "Correções do usuário")

- [x] 8.1 Tirar a aba PS1 da tela Jogos; PS1 só em Emuladores como "PlayStation (POPS)"
- [x] 8.2 Ícones próprios de cada plataforma nas abas e nos filtros
- [x] 8.3 Capas no disco do celular: aparecem na hora e são conferidas uma vez por abertura, trocadas só se mudaram
- [x] 8.4 Tirar a aba "Página do cliente" e toda tela do xeRAbora; núcleo próprio como padrão, xeRAbora só na opção escondida
- [x] 8.5 Tirar a sub-aba Meus jogos; selo "RA x/y" nos cards e lista de conquistas direto na página do jogo, abaixo das estatísticas (sem outra tela)
- [x] 8.6 Aba Conquistas nova: conta, núcleo, ao vivo e recentes
  - Feito 2026-12-17 (app 0.5.1): 8.1 `GamesScreen` (abas PS2 e Emuladores; PS1 entra como "PlayStation (POPS)" se o HUB não mandar o POPS); 8.2 `ui/PlatformIcons.kt` (desenhados com Canvas, sem logo de marca, nada baixado); 8.3 `LibraryCache` com capa pequena e grande no disco e conferência em segundo plano em `HubViewModel.cover` (no máximo 2 ao mesmo tempo); 8.4 sem WebView, sem a página 18280 na tela e sem a aba "Página do cliente"; núcleo próprio padrão (`RaEngine.ownCore`); 8.5 `raBadge` e `RaGameSection`; 8.6 aba com Conta, Cliente no celular, Ao vivo e Desbloqueios recentes. Prova: compila, `testDebugUnitTest` 21/0. Não visto num celular ainda
- [ ] 8.7 Teste no celular: abrir as abas, ver as capas aparecerem na segunda abertura e o selo RA nos jogos

