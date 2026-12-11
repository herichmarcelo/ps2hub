# Tasks

## 1. Regras de fatos

- [x] 1.1 `openspec/config.yaml` com o contexto do projeto e as regras de fatos (adaptadas do NULD, pasta `COVER`)
- [x] 1.2 `docs/sources.md` com o registro de provas (V/E/D/X) usado por esta mudança

## 2. Casa e nome da capa

- [x] 2.1 `covers_home()`: pasta de onde o `launcher.elf` foi carregado; `mass0:` quando for memory card ou vazia
- [x] 2.2 `games_cover_key()` pública em `ui/games.c` / `ui/games.h` (antes `get_game_cover_key`), com `GAMES_COVER_KEY_LEN`
- [x] 2.3 `covers_key_to_id()`: serial no formato `SLUS-20624` ou o nome do jogo com caracteres da FAT trocados por `_`

## 3. Tela e conferência (1 arquivo)

- [x] 3.1 `covers_c16_exists()`: 1 `fopen` do `_s.c16`, checando "C16\0", largura e altura
- [x] 3.2 `covers_save_c16` grava o `_s` só depois do grande e não incrementa mais `s_covers_rev`
- [x] 3.3 Carregador da tela: pedido do modo normal lê só `<casa>/COVER/<id>[_s].c16` com a trava do SIO2; o modo emulador segue no caminho antigo (`is_emu` no card)
- [x] 3.4 `covers_has_cover()` pública no modelo novo; a conferência antiga vira `covers_has_cover_search()` só para a busca manual de PS1

## 4. Conversão, download e tarefa única

- [x] 4.1 `covers_import_local()`: no máximo 8 aberturas por jogo sem capa (COVER, ART da casa, ART do dispositivo do jogo, covers antiga), imagem original intacta
- [x] 4.2 `covers_save_image_as_c16()`: decodifica sem trava, grava o par com a trava da casa; devolve 1 / 0 / -1
- [x] 4.3 `covers_dl_thread`: conferir → converter → baixar, com a trava do SIO2 em cada acesso, log da conferência com tempo em ms, e só a rede dependendo de `cover_download`
- [x] 4.4 Download xlenore e importação do SMB gravam só o `.c16`; imagem que não decodifica vai para o cache de falhas (`DECODE_FAIL`)
- [x] 4.5 `covers_refresh_slots(id)`: capa gravada recarrega só o card do jogo
- [x] 4.6 Tarefa agendada também em `covers_mgr_init` e `games_enter_normal`, prioridade 0x4C; migração de PNGs de emulador sai do boot e vai para a tarefa; contagem de `.c16` deixa de ser chamada
- [x] 4.7 `covers_manual_search_game()` no menu do jogo PS2 (Buscar Capa)
- [x] 4.8 Um pedido só de conferência por entrada na tela de jogos, em `app_goto`, depois do teste do L1
  - Defeito da 1.0.85: com o download ligado, `games_enter_normal` e `app_goto` pediam uma conferência cada (6145 ms + 1603 ms no log). Além disso, o pedido de `games_enter_normal` vinha antes do teste do L1, então o modo diagnóstico não impedia a tarefa de capas.
  - A leitura do código mostrou mais dois caminhos que repetiam a conferência: a rede conectar com a tarefa rodando (`src/app.c`, transição da rede) e abrir um console em Emuladores (`games_enter_emulator` pedia duas vezes e `app_goto` mais uma).
  - Agora a rede não recomeça a tarefa que está conferindo ou esperando a rede (`covers_network_ready`), e `games_enter_emulator` não pede mais. A conferência ainda recomeça quando entram jogos do HDD, quando o SMB conecta ou quando a rede volta no meio dos downloads, porque aí há capas novas para achar ou baixar.
  - Prova (2026-12-09): `Release/1.0.86/launcher.elf` (SHA256 `4b685af6...`). Na desmontagem, `games_enter_normal` e `games_enter_emulator` não chamam mais `covers_start_downloader`, e cada caminho de `app_goto` chega a uma chamada só. Na 1.0.85 as duas funções chamavam.
  - Falta o teste no console: 6.6.

## 5. Documentação e versão

- [x] 5.1 `docs/guia_capas_c16.md` descreve a pasta única no dispositivo do HUB e a conversão única
- [x] 5.2 `VERSION` 1.0.85 e entrada no `CHANGELOG.md`
- [x] 5.3 Build `make release` sem aviso novo nas linhas alteradas; conferir no `launcher.map` que as funções novas estão no ELF
  - Prova (2026-12-09): `Release/1.0.85` gerada sem erro; `launcher.elf` SHA256 `18b15284...`.
  - O primeiro build deu 2 avisos novos (variável `sq` sem uso na busca manual antiga e um `snprintf` em `covers_import_local`). Os dois foram corrigidos e o build refeito. Os avisos que restam estão em funções que esta mudança não mexeu (`covers_find_file`, `covers_migrate_emu_pngs`, `emu_session_failed_add`, `games_draw`) ou no corpo de `games_cover_key`, que só mudou de nome.
  - `Release/1.0.85-launcher.map`: `covers_has_cover`, `covers_manual_search_game`, `covers_start_downloader` e `games_cover_key` estão no ELF. O mapa não lista funções `static`. Para elas, a prova são os 10 textos de log novos achados no `launcher.elf` (ex.: `covers_dl: conferencia em %s/COVER: %d jogos em %d ms`, `%s/COVER/%s%s.c16`). Os textos da verificação antiga, como `covers_dl: verificar %d/%d %s inicio`, não estão mais lá.
  - Os textos `Partida:` da 1.0.84 continuam no ELF.

## 6. Teste de aprovação no console (1.0.85; a partir da 4.8, na 1.0.86)

Medidas e linhas de log: `docs/sources.md`, "Medidas da 1.0.85 no console (2026-12-09)".

- [x] 6.1 Boot por `mmce0:/launcher.elf`: o log mostra `covers_dl: conferencia em mmce0:/COVER: <N> jogos em <ms> ms`; anotar N e ms em `docs/sources.md` como **V**
  - 69 jogos em 1982 ms e 2375 ms fora de Meus Jogos; 5213 a 6593 ms ao entrar em Meus Jogos.
- [ ] 6.2 Uma imagem em `<casa>` vira o par `.c16` em `<casa>/COVER` e a capa aparece no jogo
  - Primeira tentativa (2026-12-09): 0 convertidas. A imagem `mmce0:/covers/SLES-55605.jpg`, que aparecia nos logs antigos, não foi achada; a capa desse jogo veio pelo download.
  - Novo teste, com imagem conhecida: na pasta `COVER` do MMCE, renomear `SLES-50472.c16` e `SLES-50472_s.c16` para `.bak` e copiar `tools/SLES-50472.png` (GTC Africa). O log tem que mostrar `SLES-50472 convertida uma vez`.
- [ ] 6.3 Meus Jogos por 5 min com "Download de Capas (xlenore)" ligado: sem travar; se travar, foto da tela do vigia (liga com a 7.5 de `fix-mmce-writes-and-games-freeze`)
  - Parcial (2026-12-09): 4 visitas sem travar, a mais longa entre 30 e 50 s. Os downloads aconteceram nas Configurações, não em Meus Jogos. O caso que travava antes (conferência dos 60 s começando com Meus Jogos aberto) ainda não foi testado.
- [ ] 6.4 Abrir 3 jogos seguidos logo depois do boot (antes e depois dos 60 s): todos iniciam pelo Neutrino (o log mostra `Partida:` da 1.0.84)
  - Parcial (2026-12-09): 2 partidas de Need for Speed Underground 2, as duas depois dos 60 s, chegaram ao `run_loader` com as tarefas paradas em até 50 ms. Nenhuma pegou a conferência rodando.
  - Faltam dois casos: abrir antes dos 60 s e abrir logo ao entrar em Meus Jogos, com a conferência rodando (ela leva de 5 a 7 s ali). Usar um jogo que já tem VMC, como o Need for Speed Underground 2: criar a VMC demora mais que a conferência. O log tem que mostrar `Partida: download de capas parou sozinho`.
- [ ] 6.5 Boot por `mass0:/launcher.elf`: capas lidas e gravadas em `mass0:/COVER`
- [ ] 6.6 (1.0.86) Entrar em Meus Jogos com o download ligado: o log mostra uma linha `covers_dl: conferencia em` por entrada, e não duas. Entrar segurando L1: nenhuma linha `covers_dl:` depois de `modo diagnostico (L1)`
