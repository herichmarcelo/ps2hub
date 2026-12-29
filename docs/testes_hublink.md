# Testes do HUB Link (servidor no HUB + app Android)

## 2026-12-14: primeira versao

### O que foi feito

- **HUB**: `src/net/hublink_server.c/.h` (servidor) e `src/ui/hublink.c` (tela). Item novo em Configuracoes > Rede &
  SMB: "HUB Link (celular)". Ganchos pequenos em `app.c/app.h`, `screens.h`, `settings.c`, `Makefile` e quatro
  funcoes publicas em `covers_mgr.c/.h` (`covers_home_root`, `covers_game_file_id`, `covers_file_path`,
  `covers_reload_id`).
- **App**: projeto em `C:\Projects\HUB APK` (Kotlin, Compose). Compila com `.\build.ps1`.

### Provado

| Teste | Onde | Resultado |
|---|---|---|
| HUB compila e liga com o servidor (`make launcher.elf`) | Docker `ps2hub-builder` | OK, so avisos de texto truncado |
| APK compila (`assembleDebug`) | PC, Gradle 8.5 / AGP 8.2.2 | OK, `app-debug.apk` 16 MB |
| API inteira: 40 casos (descoberta UDP, pareamento, 401/403/429, info, jogos com aspas e acento, capa retrato e quadrada, capa incompleta, opcoes no `juegos.ini`, listar/baixar, VMC, envio em blocos com 409 e retomada, arquivo final igual ao enviado, sem `.parcial` sobrando, recusa de POPS.ELF, de 5 GB e do HD, renomear, apagar com e sem confirmacao) | o mesmo `hublink_server.c` compilado para Linux, com substitutos das funcoes do PS2 (`tools/hublink_teste/`) | 40 ok, 0 falha |

Para repetir: `sh tools/hublink_teste/rodar.sh` (precisa do Docker aberto).

### Ainda nao provado (fazer antes de chamar de pronto)

- **No PCSX2 com rede e no console (SCPH-90001)**: a tela abre, a porta abre, o celular acha o PS2, a capa enviada
  aparece no menu de jogos. O teste acima troca fileXio, lwIP e as threads do PS2 por versoes do Linux.
- **Velocidade real de envio** no console: suspeita de ser baixa (placa de rede do PS2 + USB 1.1). A tela mostra os
  KB/s medidos; anotar aqui o numero do console.
- **App num celular de verdade**: nenhuma tela foi aberta ainda (sem aparelho ligado ao PC).
- **Conversao de capa do app** (`C16.kt`): o formato segue o `c16_tool.py`, mas o teste da API usou capas geradas
  em Python, nao pelo app.
- **Envio para MMCE** (blocos de 2048 bytes, como no gerenciador de arquivos) e para memory card.
- **Thread derrubada** se um pedido nao termina em ~10 s ao sair da tela: nao testado.

### Diferencas em relacao ao prompt

- Envio usa `?inicio=N&total=T` na URL em vez do cabecalho `Content-Range` (mesma ideia, mais simples de ler no PS2).
- Espaco livre das unidades: o HUB nao tem uma leitura confiavel para todas, entao a API manda `livre_mb: null` e o app
  diz "nao informado".
- Recorte da capa: automatico no centro, na proporcao certa; nao ha recorte manual.
- `targetSdk 34` (e o SDK instalado no PC). O app pede tambem `FOREGROUND_SERVICE` e `FOREGROUND_SERVICE_DATA_SYNC`,
  que o Android exige para o envio continuar com a tela apagada.
- O app aceita HTTP sem criptografia (o PS2 nao tem HTTPS) e recusa, no codigo, qualquer IP fora da rede local.

## 2026-12-16: controle remoto e conquistas

### O que foi feito

- API: `POST /api/botao` (um toque no controle 1), `GET /api/estado` (tela aberta e jogo selecionado) e
  `POST /api/jogar?caminho=|id=` (abre Meus Jogos, seleciona e aperta X).
- Opcao "HUB Link sempre ligado" (Configuracoes, aba 1): o servidor continua nos menus. Ele para antes de abrir um
  jogo ou programa e volta depois.
- App 0.2.0: abas Controle e Conquistas, botao "Jogar no PS2". As conquistas estao em `docs/testes_conquistas.md`.

### Provado

- `sh tools/hublink_teste/rodar.sh`: 51 ok, 0 falha. Sao 11 casos novos:
  - estado sem jogo, e jogar por id com 404 para id que nao existe;
  - estado depois de jogar: tela "jogos" e o jogo certo;
  - botao em JSON e na URL (maiusculo vale), 400 para botao desconhecido e para pedido sem botao;
  - 429 com a fila cheia (o teste segura 4) e 401 sem token.
  Os botoes chegaram ao controle na ordem certa: X do jogar, baixo, R2, X.
- `make launcher.elf` e `.\build.ps1` sem erro.

### Ainda nao provado

- Tempo do toque no celular ate a tela do PS2 mudar, e memoria livre com a opcao ligada (tarefa 2.6).
- Telas novas do app num celular.
- O servidor usa `SO_RCVTIMEO`, que o lwIP do ps2sdk nao tem segundo o NULD (`phase16-results.md`). Isto e suspeita,
  porque o HUB Link ja respondeu no teste em Linux, mas nao no console.

## 2026-12-16 (noite): pareamento que sobrevive ao jogo

Pedido depois do primeiro teste no celular: ao abrir o jogo a conexao sumia e, na volta, o celular precisava do
codigo da TV de novo (o servidor criava codigo e token novos ao ligar).

### O que foi feito

- PS2 (`src/net/hublink_server.c`): codigo, token e nome do aparelho gravados em `<casa>/HUBLINK/pareamento.txt` ao
  parear e lidos ao ligar o servidor. `hublink_server_new_code()` gera codigo novo; a tela HUB Link chama isso pelo
  quadrado (`src/ui/hublink.c`). `SO_REUSEADDR` antes do `bind`.
- App: depois de "Jogar" ou quando o PS2 para de responder, uma faixa mostra "Jogando: <jogo>" ou "Sem resposta do
  PS2. Tentando de novo..." e o app pergunta a cada 4 s ate o HUB voltar (`HubViewModel.markAway`). A mensagem de
  erro de conexao agora traz o endereco e o motivo do Android.

### Provado

- `sh tools/hublink_teste/rodar.sh`: 62 ok, 0 falha. Casos novos: arquivo gravado com codigo, token e aparelho;
  servidor desligado e ligado de novo aceita o token antigo e mostra o mesmo codigo; codigo novo e diferente, o
  token antigo recebe 401 e o codigo antigo 403; parear com o codigo novo e religar de novo continua valendo.
- O teste achou um defeito: religar o servidor logo depois de conexoes fechadas falhava no `bind` (porta em
  TIME_WAIT, 60 s no Linux) e o servidor ficava calado. Com `SO_REUSEADDR` passou.
- `make launcher.elf`: exit 0, sem aviso novo. APK: BUILD SUCCESSFUL, 20.049.229 bytes.

### Ainda nao provado

- No console: jogo aberto e fechado sem parear de novo; o quadrado na tela HUB Link.
- Se o lwIP do PS2 foi compilado com `SO_REUSE` (sem isso o `setsockopt` falha e a porta pode demorar a voltar ao
  sair e entrar de novo na tela HUB Link sem "sempre ligado"). Suspeita.
- A faixa "Jogando" e a volta sozinha no celular.

## 2026-12-16 (noite): hash de todos os jogos pela API (parte 2 do cliente proprio)

### O que foi feito

- PS2: `GET /api/conquistas` (`route_achievements` em `src/net/hublink_server.c`). Devolve, para cada jogo de PS2
  em ISO no pendrive, MMCE ou MX4SIO, `caminho`, `id`, `serial`, `hash` e `estado` (`pronto`, `calculando`,
  `falhou`), mais `ligadas` (Configuracoes > Conquistas) e `calculando` (quantos faltam). SMB, HD, ZSO e outros
  consoles ficam de fora, pela mesma regra do selo.
- O que falta vai para uma fila em `src/games/ra_client.c` (`ra_client_hash_for`, 128 lugares). A tarefa de fundo
  das conquistas calcula um por vez quando a tela nao pediu nada e grava em `<casa>/RA/<serial>.txt`, o mesmo arquivo
  do selo. O servidor le a lista de jogos uma entrada por vez, sem segurar a lista enquanto le o disco.
- `start_worker` passou a marcar a tarefa sob o semaforo: a tela e o HUB Link podem pedir ao mesmo tempo.
- App: a aba Conquistas abre em "Meus jogos" (nome, serial, hash ou "calculando...") e pergunta de novo a cada 2 s
  enquanto o PS2 calcula; a pagina do xeRAbora fica no botao "Pagina do cliente".

### Provado

- `sh tools/hublink_teste/rodar.sh`: 65 ok, 0 falha (rota: primeiro "calculando", depois "pronto"; PS1 fora; 401
  sem token).
- `sh tools/ra_teste/rodar.sh`: 21 ok, 0 falha. Casos novos: jogo novo entra na fila; a tarefa de fundo calcula e o
  hash e igual ao `ra_hash_iso` (que e igual ao rcheevos nos 3 ISOs); grava `RA/SLUS_999.93.txt`; jogo com arquivo
  guardado responde na hora; SMB, ZSO e PS1 ficam de fora; arquivo que nao abre vira "falhou" e sai da fila.
- `make launcher.elf` exit 0 sem aviso novo; APK BUILD SUCCESSFUL (20.059.011 bytes).

### Ainda nao provado

- Tempo do hash no console com muitos jogos (cada um le o executavel, ate 64 MB) e se a tela continua lisa.
- A lista "Meus jogos" num celular.

## 2026-12-16 (noite): login e conquistas do RA no app (parte 3 do cliente proprio)

### O que foi feito (so no app, `C:\Projects\HUB APK`, versao 0.3.0)

- `net/RaClient.kt`: fala direto com `https://retroachievements.org/dorequest.php`, pelos mesmos pedidos que o
  rcheevos monta (POST com formulario): `login2`, `gameid` (hash -> jogo), `allprogress` com `c=21` (PS2),
  `patch` (conquistas do jogo, so `Flags` 3 = oficiais) e `unlocks` com `h=0` (as ganhas). Fontes: comentario no topo
  do arquivo, com as linhas de `rc_api_user.c`, `rc_api_runtime.c`, `rc_api_common.c` e `rc_consoles.h`.
- `RaCredentials`: o login fica em `<pasta do app>/.config/xerabora/credentials` (usuario e token), o arquivo que o
  cliente embutido le ao ligar (`client/src/config.c:28-64`, `platform.c:148-162`, HOME = filesDir). A senha nao e
  guardada. Se o cliente ja estava ligado, o app liga de novo para ele pegar o login.
- Aba Conquistas > Meus jogos: tela de entrar; depois, cada jogo com "RA", "x / y conquistas" e barra; jogos sem
  conjunto ficam no fim com "sem conquistas no RetroAchievements". O id de cada hash fica guardado no celular.
- Tocar no jogo abre as conquistas: icone do jogo, ganhas primeiro, selo (colorido ou apagado), pontos e descricao.
- User-Agent proprio: `HUBLink/<versao> (PS2 HUB; Android)`.

### Provado

- `.\gradlew.bat testDebugUnitTest --offline` (`app/src/test/.../RaClientTest.kt`, servidor RA falso): 7 ok, 0 falha.
  Confere POST, nomes dos campos, User-Agent, login errado -> "Usuario ou senha errados", hash desconhecido -> 0,
  `allprogress` com `c=21`, so conquistas oficiais, `unlocks` com `h=0`, URLs das imagens e o arquivo do login.
- APK 0.3.0: BUILD SUCCESSFUL.

### Ainda nao provado (suspeita)

- O RetroAchievements de verdade: o formato das respostas foi tirado do rcheevos, nao de uma conta real. O formato da
  resposta de senha errada (HTTP 401 com `Error`) e suposicao; o app trata as duas formas.
- Se o `allprogress` lista so os jogos que a pessoa ja abriu (o app mostra "toque para ver" nos outros).
- Se o RA aceita o User-Agent novo para leitura (o cliente embutido continua com o dele para desbloquear).
- As telas num celular.

## 2026-12-16 (noite): aba Ao vivo (parte 4 do cliente proprio)

### O que foi feito (app)

- `net/RaLive.kt`: le o `GET /state` do cliente embutido (127.0.0.1:18280), no formato do `build_state`
  (`xerabora/client/src/webui.c:449-716`). "Jogando" so quando o PS2 esta ligado ao cliente e o conjunto carregado e
  o do jogo rodando (serial preenchido); o selo no menu e o "follow" do site nao contam.
- Aba Conquistas > Ao vivo: jogo, tempo, presenca (o que acontece no jogo), conquistas e pontos com barra,
  "Em andamento" (progresso medido, ex.: 9/10, a mais perto do fim primeiro) e "Desbloqueadas agora".
  Le a cada 1 s na aba e a cada 5 s fora dela; quando um jogo comeca, a aba abre sozinha uma vez.
- O aviso de desbloqueio no celular nao foi refeito: o cliente embutido ja manda a notificacao
  (`StatusNotifier.onUnlock`, chamado por `EngineService.unlock`).

### Provado

- `.\gradlew.bat testDebugUnitTest --offline`: `RaLiveTest` 6 ok e `RaClientTest` 7 ok, 0 falha. Casos: jogo
  rodando (titulo com aspas e acento, presenca, pontos, em andamento ordenado, desbloqueios do mais novo), conjunto
  de outro jogo, PS2 desligado, jogo vindo do site, cliente sem login, cliente fora do ar.

### Ainda nao provado

- Tudo com PS2 e celular de verdade: o jogo aparecendo ao vivo, o progresso medido mexendo e a notificacao.

## 2026-12-16 (noite): app fechava ao tocar em Conquistas

Relato do usuario: ao tocar nos trofeus o app fecha. Sem o registro do Android (sem cabo/adb), a causa nao esta
provada. O manifesto do servico esta igual ao do xeRAbora original (`foregroundServiceType="connectedDevice"` e as
mesmas permissoes), entao a suspeita recai na tela nova.

Feito no app:
- `CrashLog.kt`: se o app fechar por erro, grava o motivo em `<filesDir>/erro_app.txt` e mostra na proxima abertura,
  com "Copiar e fechar". O erro do processo do cliente (`:engine`) nao entra aqui.
- Suspeitas tiradas: chaves repetidas nas listas (um caminho repetido derruba o LazyColumn), retornos no meio dos
  blocos do Compose (`return@Column`) e erros fora de `RaException` nas consultas ao RA (agora viram mensagem).
- Tela do jogo no visual do painel do PS2 (`src/ui/games.c`, "6c"): moldura dourada, trofeu, nome, "x / y",
  linhas com trofeu, titulo, descricao em letra de maquina e pontos; ganhas primeiro.

Provado: `testDebugUnitTest` 13 ok, 0 falha; `assembleDebug` BUILD SUCCESSFUL (20.171.249 bytes).
Nao provado: que o fechamento sumiu. Se fechar de novo, a mensagem da proxima abertura diz onde.
