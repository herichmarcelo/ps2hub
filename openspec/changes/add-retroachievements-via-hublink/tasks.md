# Tasks

Ordem: 1 (conferir o agente) e 3 (prova com o app do xeRAbora, só como ferramenta de teste) vêm antes de escrever a
ponte dentro do HUB Link (grupo 4, decidido pelo usuário em 2026-12-16). A fase A (grupo 2) não depende das outras e
pode andar junto.

## 1. Conferir o agente que já está no pacote (suspeita S1)

- [x] 1.1 Comparar o `ee_core.elf` do pacote com o do NULD v1.2.14 (`C:\Projects\NULD-v1.2.14\NULD-v1.2.14\neutrino\modules\ee_core.elf`): SHA-256, tamanho e a desmontagem da função do VBLANK (`RA_OnVblank`) e da área `0x90ec0`-`0x94000`. Prova: tabela em `docs/sources.md`, seção nova "Conquistas (RetroAchievements)", dizendo se o código RA está intacto. Resultado (2026-12-16): intacto. O HUB troca só 3 instruções; o código das conquistas (`0x8afb0`-`0x8b084`) é igual byte a byte; o trecho do HUB (`0x90ec0`-`0x93880`) não encosta no código nem na pilha (`0x94000`)
- [x] 1.2 Se 1.1 achar choque, mudar o trecho do HUB de lugar. Prova: não foi preciso, 1.1 não achou choque (`docs/sources.md`, "Conquistas")
- [x] 1.3 Registrar em `docs/sources.md` os fatos F1-F20 do `design.md` com link e trecho. Prova: seção escrita, cada linha com fonte

## 2. Fase A: HUB Link melhor e controle remoto

- [ ] 2.1 Opção "HUB Link sempre ligado" (desligada por padrão) e servidor que continua nos menus; `app_goto` só desliga o servidor com a opção desligada. Prova: `make launcher.elf` no Docker e, no PCSX2, a porta aberta no menu Jogos (log). Situação (2026-12-16): código feito (`ini`, Configurações aba 1 item 14, `app.c`, `hublink.c`) e `make launcher.elf` compila; falta o log do PCSX2
- [ ] 2.2 Parar o servidor e desligar a rede antes de abrir jogo ou programa. Prova: `launcher.log` do PCSX2 com as duas linhas antes da linha do Neutrino. Situação: `launch_stop_tasks` para o servidor e as conquistas primeiro (`src/games/launch.c`); falta o log
- [x] 2.3 Rotas `POST /api/botao`, `GET /api/estado`, `POST /api/jogar?id=` e fila de botões lida no `pad_poll()`. Prova: casos novos em `tools/hublink_teste/` (botão sem token = 401, jogo inexistente = erro, estado com ID do jogo) passando no `rodar.sh`. Resultado (2026-12-16): `sh tools/hublink_teste/rodar.sh` 51 ok, 0 falha (11 casos novos: estado, jogar por id, 404, botões JSON e na URL, 400, fila cheia 429, sem token 401; os botões chegam na ordem 4000 0040 0200 4000). A rota aceita `?caminho=` e `?id=`
- [ ] 2.4 App: tela Controle (botões, deitado e em pé, aviso "PS2 não respondeu") e botão "Jogar" na tela do jogo, em `HubApi.kt` e `Screens.kt`. Prova: `.\build.ps1` sem erro e captura de tela do app. Situação: aba Controle (`RemoteScreen.kt`) e botão "Jogar no PS2" feitos; `.\build.ps1` sem erro; falta a captura de tela (nenhum aparelho Android ligado ao PC)
- [ ] 2.5 App: revisão visual com a identidade do HUB (cores `#0C0E12`, `#C8FF2E`, `#7CF5D6`, `#FFB454`), navegação por abas e tela inicial com o estado do PS2. Prova: capturas de tela de cada aba em `docs/testes_hublink.md`
- [ ] 2.6 Teste de aprovação no console (SCPH-90001): com o celular, andar 20 jogos para baixo, abrir as Configurações e voltar, e abrir um jogo pelo "Jogar". Anotar o tempo do toque até a tela mudar (média de 10 toques) e a memória livre do HUB com a opção ligada e desligada. Prova: números em `docs/testes_hublink.md`

## 3. Prova da ideia com o app do próprio xeRAbora (antes da ponte própria)

- [x] 3.1 HUB lado PS2 mínimo para o teste: hash (método do NULD, F3), RAP1/RAQ1/RAG1 sem bloqueio, gravação de `<casa>/RA/<serial>.wl` e `ra.toml`, Neutrino com `-cfg=ra -ra=`, atrás da opção "Conquistas" desligada por padrão. Prova: `make launcher.elf` sem aviso novo e teste no PC do hash contra o rcheevos com uma ISO (mesmo valor). Resultado (2026-12-16): `sh tools/ra_teste/rodar.sh`: o hash do HUB é igual ao do rcheevos (commit 1433173) nas 3 ISOs geradas (executável na raiz, numa pasta, tamanho quebrado) e 15 casos da conversa com um cliente falso passam. Diferença: a lista vai para `<pasta do neutrino>/config/ra.wl`, ao lado do `ra.toml`, e o hash fica em `<casa>/RA/<serial>.txt`
- [ ] 3.2 Pedir ao usuário para instalar no celular o APK do xeRAbora 2.2.0 (download só com confirmação do usuário) e entrar na conta RA nele. Prova: foto da tela do app logado
- [ ] 3.3 Teste no console: um jogo do pendrive com conjunto (o Black, SLUS-21376, foi o do NULD). Anotar: tempo do hash, número de conquistas no menu, retratos recebidos e perdidos em 5 minutos (tela LIVE do xeRAbora), e se uma conquista do começo do jogo desbloqueia no perfil. Prova: `launcher.log`, fotos e números em `docs/testes_conquistas.md`
- [ ] 3.4 Se 3.3 falhar por versão, repetir com outra versão do xeRAbora (a do NULD era 0.1.0-alpha.9) e anotar qual funciona. Prova: tabela versão x resultado em `docs/testes_conquistas.md`
- [ ] 3.5 Fixar a versão do núcleo do xeRAbora que será embutida (a que passou em 3.3 ou 3.4; decisão de embutir já tomada pelo usuário, `design.md` D2). Prova: versão, commit e SHA-256 do código-fonte escritos no `design.md`, D3. Situação: o app já embute a v2.2.0 (commit 9eace3f, `HUB APK/xerabora/VERSAO.txt`), a mesma que o RiptOPL usa com o agente do NULD v1.2.14; continua valendo só depois da 3.3

## 4. Fase B: ponte RA dentro do HUB Link

- [x] 4.1 Trazer o núcleo C do cliente xeRAbora (MIT, versão de 3.3) e o rcheevos para `app/src/main/cpp` com CMake, com o LICENSE de cada um. Prova: `.\build.ps1` gera o APK com a biblioteca nativa (`lib/arm64-v8a/*.so` dentro do APK). Resultado (2026-12-16): `.\build.ps1` BUILD SUCCESSFUL; o APK (19.871.026 bytes) tem `lib/arm64-v8a/libxerabora.so` (1.187.120), `armeabi-v7a` e `x86_64`. Código em `HUB APK/xerabora` (client, protocol, rcheevos com LICENSE) e `app/src/main/cpp` (cola Android do xeRAbora, só o caminho ROOT e a separação de palavras mudados por causa do espaço em "HUB APK")
- [ ] 4.2 Ponte Kotlin <-> núcleo: iniciar, parar, login, estado e eventos (desbloqueio, jogo aberto). Prova: teste de unidade com um pacote RAP1 gravado respondendo RAO1. Situação: o serviço e as classes Java do xeRAbora (EngineService, Native, StatusNotifier, HttpBridge, SoundBridge) vão como estão, só com os imports de R/BuildConfig/MainActivity do HUB Link; aba Conquistas liga e desliga e mostra a página 18280 numa WebView. Falta o teste de unidade
- [ ] 4.3 Tela Conta RA: entrar, sair, nome da conta; guarda só o token (DataStore). Prova: depois do login, nenhum arquivo do app contém a senha (conferir com `adb` no aparelho do usuário ou no emulador Android). Situação: o login é o da própria página do xeRAbora (ele guarda o token em `files/`); falta conferir com adb
- [ ] 4.4 Serviço em primeiro plano "Conquistas ligadas" com a porta UDP 18194, só IPs da rede local, e tela pedindo para tirar o app da economia de bateria. Prova: com a tela apagada por 5 minutos durante o jogo, retratos continuam chegando (contador no app)
- [ ] 4.5 Fila de desbloqueios sem internet, reenviada quando a internet volta. Prova: teste com o modo avião ligado no desbloqueio e desligado depois; a conquista aparece no perfil
- [ ] 4.5b `GET /game?id=` na porta 18280, com o JSON que o `ra_parse_game` do NULD lê, aceitando o id do RA ou o hash (`design.md` D8). Prova: teste no PC com o `make test RA_GAME=<arquivo>` do NULD lendo uma resposta salva do app. Mudança (2026-12-16): o `/game?id=` do xeRAbora só aceita o número do jogo no RA (`client/src/webui.c:1460`, `strtoul`). O HUB lê `GET /state`, que traz o hash do conjunto carregado e a lista (`webui.c:573-634`); se o celular estiver com outro jogo, pergunta RAQ1 de novo. Provado só com o cliente falso (`tools/ra_teste`)
- [ ] 4.6 Tela Conquistas por jogo (título, descrição, pontos, ganhas, "não desbloqueia neste console" para as de ponteiro) e notificação de desbloqueio. Prova: captura de tela com o Black
- [ ] 4.7 Teste de aprovação no console, só com o HUB Link (sem o app do xeRAbora): o mesmo roteiro da 3.3. Anotar retratos recebidos e perdidos em 5 minutos e o tempo entre a conquista e a notificação. Prova: números em `docs/testes_conquistas.md`

## 5. Fase C: lado do PS2 completo

- [ ] 5.1 Número de conquistas no menu Jogos sem travar o menu (pergunta numa thread, como o NULD). Prova: no PCSX2 sem rede, aviso "celular não encontrado" uma vez; `launcher.log` sem quadro perdido enquanto pergunta. Situação: selo "CONQUISTAS n" no cabeçalho, pedido 0,5 s depois de a seleção parar, numa thread (`ra_client.c`); aviso "celular nao encontrado" uma vez. Falta o PCSX2
- [ ] 5.2 Painel de conquistas no botão O do jogo selecionado, como o "Logros" do NULD (`ref_nuld/launcher.c:2110`, 2711-2716): ganhas primeiro, "ganhas / total · pontos", lista pedida ao celular por `GET /game?id=` na 18280 (`design.md` D8). Prova: foto do painel no console com o Black. Situação: o O já é "voltar" no HUB, então o painel abre no R2 (dica R2 no rodapé). Ganhas primeiro, "ganhas / total - pontos". Falta a foto
- [ ] 5.3 Recusar conquistas para SMB, UDPFS, OPL e PS1 com aviso uma vez. Prova: `launcher.log` sem `-ra=` ao abrir um jogo de SMB com a opção ligada. Situação: só ISO (não ZSO) em pendrive, MMCE ou MX4SIO; o teste no PC prova que SMB e ZSO não perguntam e não ganham `-ra=`. Falta o log do console
- [ ] 5.4 Títulos das conquistas para o aviso dentro do jogo (bloco `RATL` do NULD, `ref_nuld/launcher.c:1369-1393`), se o agente do pacote mostrar o aviso. Prova: foto do aviso na TV num desbloqueio, ou anotação de que o agente não mostra. Situação: o bloco RATL é gravado (teste no PC: 2 títulos, maiúsculas sem acento). Falta a foto
- [ ] 5.5 Mudanças anotadas no `CHANGELOG.md` e no guia do usuário (como ligar, o que funciona, só softcore, só jogos locais pelo Neutrino). Prova: textos revisados pelo usuário
- [ ] 5.6 Teste de aprovação no console com a release de teste: 3 jogos (um com conjunto e ponteiros, um com conjunto sem ponteiros, um sem conjunto), 30 minutos cada sem travar. Anotar minutos jogados, conquistas desbloqueadas, retratos perdidos e se a volta ao HUB (seis botões) ainda funciona. Prova: `launcher.log`, fotos e números em `docs/testes_conquistas.md`

## 6. Cliente próprio: central de conquistas no HUB Link (`design.md` D9, decidido em 2026-12-16)

- [x] 6.1 Pareamento salvo em `<casa>/HUBLINK/pareamento.txt` (código e token), lido ao ligar o servidor; código novo só pelo botão na tela HUB Link. Prova: caso novo em `tools/hublink_teste` (servidor parado e ligado de novo aceita o token antigo; depois do código novo, 401)
- [ ] 6.2 App: depois de "Jogar", a falta de resposta vira "Jogando: <jogo>" e o app tenta de novo sozinho até o HUB voltar. Prova: `.\build.ps1` e teste no celular (jogo aberto e fechado sem parear de novo). Status 2026-12-16: código feito e APK compilado; falta o celular
- [x] 6.3 `GET /api/conquistas`: hash de cada jogo ISO local, calculado em segundo plano e guardado em `<casa>/RA/`. Prova: casos em `tools/hublink_teste` e o hash igual ao do `tools/ra_teste`. Status 2026-12-16: feito; `tools/hublink_teste` 65/0 e `tools/ra_teste` 21/0. A lista no app (6.4) já mostra os jogos e o hash; falta o RA
- [x] 6.4 App: login próprio (token no arquivo do cliente), lista de Meus Jogos com selo e tela do jogo com as conquistas. Prova: captura de tela no celular com um jogo com conjunto. Status 2026-12-16: código feito; `RaClientTest` 7/0 contra um RA falso e APK 0.3.0 compilado. Falta: captura no celular e conferir o RA de verdade (só os nomes dos campos foram provados, pelo rcheevos)
- [ ] 6.5 App: tela "ao vivo" durante o jogo, com progresso e desbloqueios do cliente embutido. Prova: foto no console e captura no celular num desbloqueio. Status 2026-12-16: aba Ao vivo feita (lê o /state do cliente a cada 1 s); `RaLiveTest` 6/0; o aviso de desbloqueio já vem do cliente embutido (StatusNotifier.onUnlock). Falta a foto no console e a captura no celular

- [x] 6.6 Documentação: guia completo em `docs/conquistas.md` (uso, funcionamento, portas, arquivos, código, testes, pendências e problemas conhecidos), fontes novas em `docs/sources.md`, README do app e do HUB ligados ao guia. Status 2026-12-16
- [ ] 6.7 App fechando ao tocar em Conquistas (relato de 2026-12-16): suspeitos tirados e `CrashLog.kt` mostra o erro na próxima abertura. Prova: o texto do erro, ou o app aberto sem fechar no celular

## Workflow follow-up

- Arquivar a mudança depois do teste 5.6 aprovado pelo usuário.
- Não commitar nem publicar sem o usuário pedir. O zip continua sem arquivos da Sony.
