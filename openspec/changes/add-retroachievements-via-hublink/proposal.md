# Proposal

## Why

Pedido do usuário (2026-12-16): conquistas do RetroAchievements (RA) nos jogos de PS2 abertos pelo HUB, usando o
celular (app HUB Link) no lugar do PC, e o HUB Link capaz de navegar nos menus do HUB depois de conectado. O app hoje
só gerencia jogos, capas e arquivos, e só funciona dentro da tela HUB Link.

Fatos que tornam isso viável agora:

- O pacote do HUB já leva o Neutrino do NULD v1.2.14 com o agente de conquistas: `raagent.irx` com o mesmo SHA-256 do
  NULD (`bb1244ac...948d`, `Release/1.0.91-teste/SYS-LOAD/neutrino/modules/raagent.irx`), e o `neutrino.elf` aceita
  `-ra=` (texto `ORBIT ra: %s read, %d bytes` no binário).
- O NULD já fez o caminho inteiro com o cliente xeRAbora no PC: hash do jogo, pedido da lista de endereços, agente
  dentro do jogo mandando a memória por UDP (`ref_nuld/docs/phase16-results.md`, `ref_nuld/docs/phase16b-results.md`,
  `ref_nuld/launcher.c:1395-1427`).
- O xeRAbora tem cliente para Android, o mesmo código C do PC compilado com NDK, "no PC needed"
  (https://github.com/hacan359/xerabora/blob/main/android/README.md). Então o celular cabe no papel do PC.

Sem prova (suspeitas):

- Se o leitor de memória do `ee_core.elf` do HUB funciona num jogo. Pela análise do arquivo (tarefa 1.1, feita) o
  código está intacto e sem choque com o trecho da volta ao HUB (`docs/sources.md`, "Conquistas"); falta o teste.
- Se a versão atual do xeRAbora (2.6.0) ainda fala com o agente do NULD v1.2.14. A 2.0.0 "breaks backward
  compatibility" (página de releases). O RiptOPL diz usar o agente do NULD com o xeRAbora 2.2.0, sem teste em console
  (`ref_OPLarg/NathanNeurotic-RiptOPL/docs/RETROACHIEVEMENTS.md:13,151-185`).

## What Changes

Três fases, nesta ordem. Cada uma termina com um teste no console.

- **Fase A, HUB Link melhor e controle remoto**: o servidor do HUB pode ficar ligado fora da tela HUB Link (opção,
  desligada por padrão). O app ganha um controle virtual (setas, X, O, triângulo, quadrado, START, SELECT, L/R) que
  mexe nos menus do HUB, e um botão "Jogar" que abre o jogo escolhido. Visual do app revisto com a identidade do HUB.
- **Fase B, ponte RA no celular**: o app vira o cliente do RA na rede de casa. Login na conta RA (guarda só o token),
  responde ao PS2 no protocolo do xeRAbora (UDP 18194), entrega a lista de endereços do jogo, recebe a memória durante
  o jogo, decide as conquistas e manda o desbloqueio ao site do RA. Mostra a lista de conquistas e o progresso.
- **Fase C, lado do PS2**: o HUB calcula o hash do jogo (como o rcheevos), pergunta ao celular se o jogo tem
  conquistas, mostra o número no menu, grava a lista de endereços e abre o Neutrino com `-cfg=ra -ra=<lista>`.
  Desliga a própria rede antes de abrir o jogo.

Fica fora desta mudança:

- Modo hardcore. O RA não aprovou o par cliente/agente do xeRAbora; todo desbloqueio conta como softcore
  (https://github.com/hacan359/xerabora/blob/main/docs/HARDCORE.md).
- Jogos abertos pelo OPL (RiptOPL), jogos de PS1 (POPStarter) e jogos vindos da rede (SMB, UDPFS). O RiptOPL diz que
  jogo da rede com conquistas para de carregar em cerca de um minuto (`RETROACHIEVEMENTS.md`, seção "network share").
- Placares (leaderboards) e Rich Presence: só se vierem prontos do código do cliente; não são meta.
- Leitura de memória por ponteiro (cadeias) no agente do NULD: ele lê só endereços diretos, então conquistas que
  dependem de ponteiro não desbloqueiam (`ref_nuld/third_party/neutrino-igr/ra.c:8`).
- Qualquer arquivo da Sony, e mudança no OpenGate.

## Capabilities

### New Capabilities

- `hublink-remote-control`: o celular controla os menus do HUB e abre jogos pela rede, com o servidor do HUB ligado
  fora da tela HUB Link.
- `retroachievements-phone-client`: o app Android faz o papel do cliente do RA: conta, protocolo com o PS2, avaliação
  das conquistas e desbloqueio no site.
- `retroachievements-console`: o HUB identifica o jogo, pergunta ao cliente, mostra as conquistas e abre o jogo com o
  agente de leitura de memória.

### Modified Capabilities

(nenhuma: `openspec/specs/` ainda não tem capacidades)

## Impact

- **HUB (C, ps2sdk)**: `src/net/hublink_server.c/.h` (rotas novas, modo em segundo plano), `src/app.c:91-93` (hoje
  desliga o servidor ao sair da tela), `src/input/pad.c` (botões vindos da rede), código novo de RA em `src/games/`
  (hash, cliente UDP, lista), `src/games/neutrino.c` (argumentos `-cfg=ra -ra=`), `src/ui/games.c` (número de
  conquistas e painel), `src/ui/settings.c` (opções).
- **Pacote**: `SYS-LOAD/neutrino/config/ra.toml` gerado a cada partida; pasta `<casa>/RA/` com listas e hashes.
  Pode precisar de um `ee_core.elf` novo se a tarefa 1 achar choque.
- **App (`C:\Projects\HUB APK`, Kotlin)**: telas novas (controle, conquistas, conta RA), serviço em primeiro plano
  para o UDP 18194, código nativo (NDK) com rcheevos e, se for a escolha, o núcleo do cliente xeRAbora (MIT).
- **Rede**: tráfego novo com a internet (só para retroachievements.org, pelo celular); o PS2 continua só na rede local.
- **Licenças**: rcheevos e cliente xeRAbora MIT; agente e Neutrino AFL-3.0 (já no pacote).
