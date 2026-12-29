# Design

## Context

Motivo: ver `proposal.md`. Aqui ficam o que já existe, como as peças conversam e as escolhas.

### Como o RetroAchievements funciona num console de verdade (modelo xeRAbora, usado pelo NULD e pelo RiptOPL)

```
 PS2: menu do HUB                       Cliente (hoje PC; aqui o celular)        Internet
 +-------------------+   UDP 18194       +-------------------------+   HTTPS    +--------------------+
 | 1. hash da ISO    | -- RAP1 -------->  | responde RAO1 (achado)  |            |                    |
 |    (rc_hash_ps2)  | -- RAQ1 hash ---> | pergunta o jogo ao RA   | ---------> | retroachievements  |
 |                   | <-- RAA1 OK n --- | monta a lista de        | <--------- |   .org             |
 | 2. lista .wl      | -- RAG1 -------->  | endereços (rcheevos)    |            |                    |
 |                   | <-- RAC1 pedaço - |                         |            |                    |
 +---------+---------+                   +------------+------------+            +--------------------+
           | abre Neutrino -cfg=ra -ra=<lista>.wl       ^        |
           v                                             |        | desbloqueio (softcore)
 +-------------------+                                   |        v
 | 3. jogo rodando   | -- retrato da memória (UDP) ------+   site do RA
 |  ee_core ra.c lê  |                                   |
 |  os endereços a   | <-- RAU1 (aviso de conquista) ----+
 |  cada quadro;     |
 |  raagent.irx manda|
 +-------------------+
```

Fatos (cada linha com a prova):

| # | Fato | Prova |
|---|---|---|
| F1 | O cliente faz tudo que fala com o RA (login, decidir o que desbloqueou); o PS2 só diz qual é o jogo e manda a memória | `ref_OPLarg/higorhgon-OPL/docs/RETROACHIEVEMENTS.md` (introdução) |
| F2 | Mensagens e porta: UDP 18194; RAP1/RAO1 descoberta, RAQ1/RAA1 jogo, RAG1/RAC1 lista, RAU1 aviso de desbloqueio, RAH1 sinal de vida | https://github.com/hacan359/xerabora/blob/main/protocol/PROTOCOL.md; `ref_nuld/achievements.h:13-28` |
| F3 | Hash = MD5 do nome do executável do `SYSTEM.CNF` e dos bytes dele; o do NULD bate com o rcheevos (Black, `8ee64a78...`) | `ref_nuld/achievements.h:4-5`; `ref_nuld/docs/phase16-results.md` ("Hash") |
| F4 | Hash no console: 2526 ms para o Black (3,37 MB de executável), depois fica em cache | `phase16-results.md` ("Console (2026-10-03)") |
| F5 | O agente lê a memória dentro do jogo no VBLANK (ee_core `ra.c`) e manda ao IOP; o `raagent.irx` manda por UDP; lista e caixa de correio ficam no armazenamento de módulos | `ref_nuld/third_party/neutrino-igr/ra.c:1-88` |
| F6 | O agente do NULD lê só endereços diretos e ignora as cadeias de ponteiro; conjunto com mais de 1216 bytes diretos não cabe | `ra.c:8`; `NathanNeurotic-RiptOPL/docs/RETROACHIEVEMENTS.md:177-182` |
| F7 | O pacote do HUB já tem o Neutrino do NULD v1.2.14 com o agente: `raagent.irx` com o mesmo SHA-256 (`bb1244ac...948d`), `neutrino.elf` com `-ra=` | `Release/1.0.91-teste/SYS-LOAD/neutrino/`, comparação feita nesta sessão |
| F8 | O `ee_core.elf` do HUB é o do NULD com três instruções trocadas e código novo em `0x90ec0` | `modules/ee_core_igr/ORIGIN.md` |
| F9 | O `ee_core` do NULD com `ra.c` termina em `0x93FC8`, 56 bytes antes do fim da área de 64 KB | `ref_nuld/docs/phase16b-results.md` ("Sizes") |
| F10 | O NULD gera, a cada partida, `ra.toml` com `smap.irx`, `ministack.irx ip=<PS2>` e `raagent.irx srv=<cliente> me=<PS2>`, `load_order = 30` | `ref_nuld/launcher.c:1408-1427` |
| F11 | A rede do menu precisa ser desligada antes de abrir o jogo (o netman continua mandando dados à memória do EE e o jogo não abria) | `phase16-results.md`, bug 3 |
| F12 | No lwIP do ps2sdk não há `SO_RCVTIMEO`; o NULD lê com `MSG_DONTWAIT` (0x08) | `phase16-results.md`, bug 2 |
| F13 | O xeRAbora tem app Android: o mesmo código C do cliente compilado com NDK; precisa ficar fora da economia de bateria | https://github.com/hacan359/xerabora/blob/main/android/README.md; `docs/DEVELOPMENT.md` |
| F14 | Licenças: cliente xeRAbora MIT, rcheevos MIT, agente OPL e Neutrino AFL-3.0 | README do xeRAbora (seção License); `ref_nuld/README.md:96-100` |
| F15 | O RA não aprovou o par cliente/agente do xeRAbora: o site marca "Unknown Emulator" e todo desbloqueio é softcore | https://github.com/hacan359/xerabora/blob/main/docs/HARDCORE.md |
| F16 | xeRAbora 2.0.0 quebrou a compatibilidade ("the list of addresses ... has a new format"); a última é 2.6.0 (15 dez) | https://github.com/hacan359/xerabora/releases |
| F17 | O RiptOPL manda usar o xeRAbora 2.2.0 e usa o Neutrino do NULD v1.2.14 com o agente dele; marcado "NOT TESTED on hardware" | `NathanNeurotic-RiptOPL/docs/RETROACHIEVEMENTS.md:13,161-185` |
| F18 | Jogo com conjunto vindo de compartilhamento de rede para de carregar em cerca de um minuto (relato do autor do xeRAbora) | `higorhgon-OPL/docs/RETROACHIEVEMENTS.md` ("Do not expect a game ... network share") |
| F19 | Hoje o servidor do HUB Link é desligado ao sair da tela | `src/app.c:91-93` |
| F20 | O nome do jogo que o agente manda precisa ser `SLUS_213.76` (com sublinhado e ponto), igual ao RAQ1 | `phase16b-results.md` ("Found on the way") |

Suspeitas (sem prova ainda):

- S1 (resolvida em 2026-12-16, tarefa 1.1): o código RA do `ee_core.elf` do HUB está intacto. O HUB troca só 3
  instruções do arquivo do NULD v1.2.14; o código da leitura (`0x8afb0`-`0x8b084`) é igual byte a byte, e o trecho
  do HUB (`0x90ec0`-`0x93880`) fica entre o fim do segmento do NULD (`0x90e88`) e a pilha (`0x94000`). F9 era de uma
  versão antiga do NULD (a fase 16b); a v1.2.14 é menor. Ainda falta ver funcionando num jogo (tarefa 3.3).
- S2: o agente do NULD v1.2.14 fala com o xeRAbora 2.2.0 (F17), mas não se sabe com 2.6.0. Como conferir: o teste da
  tarefa 3 com o app do próprio xeRAbora.
- S3: o Wi-Fi do celular dá conta dos retratos (um pacote por quadro, até 60 por segundo). O teto medido pelo
  xeRAbora para o PS2 mandar é 215 pacotes/s de 1472 bytes (comentário em `ra_watch.h`), mas o lado do celular nunca
  foi medido aqui.
- S4: deixar o servidor do HUB Link ligado nos menus custa memória e tempo de CPU. Não medido.

## Goals / Non-Goals

**Goals:**

- Provar primeiro, com o mínimo de código, que PS2 HUB + agente do pacote + cliente no celular desbloqueiam uma
  conquista no console (tarefa 3), antes de escrever a ponte própria.
- Reaproveitar o protocolo do xeRAbora como está. Nada de protocolo próprio para conquistas.
- Um app só para o usuário: o HUB Link.

**Non-Goals:**

- Hardcore, placares, Rich Presence (ver proposta).
- Ler cadeias de ponteiro no agente do Neutrino (exige mexer no `ra.c` do fork, AFL-3.0; fica para outra mudança).
- Conquistas em jogos do OPL, PS1 ou da rede.

## Decisions

### D1. O celular fala o protocolo do xeRAbora, na porta UDP 18194

O agente que já está no pacote (F7) só sabe esse protocolo. Inventar outro obrigaria a trocar o agente.
Alternativa descartada: o PS2 mandar a memória pela API HTTP do HUB Link. O agente roda no IOP durante o jogo, sem
o HUB; não há HTTP ali.

### D2. O núcleo do cliente no celular: código C do xeRAbora (MIT) dentro do HUB Link, pelo NDK

> **Substituída em 2026-12-17:** o usuário decidiu tirar o xeRAbora do app. O plano novo está no change
> `rebuild-hublink-native-app` (núcleo próprio com rcheevos pelo JNI, mesmo protocolo do agente).

**Decidido pelo usuário em 2026-12-16: opção b), embutir no HUB Link.** As opções que foram comparadas:

| Opção | Trabalho | Risco |
|---|---|---|
| a) Usuário instala o app do xeRAbora ao lado do HUB Link | quase nenhum no app | dois apps; versão do xeRAbora muda sem aviso (F16) |
| b) **Núcleo C do xeRAbora compilado dentro do HUB Link (NDK), numa versão fixa** | médio: separar o núcleo das telas dele, ligar ao Kotlin | manter a cópia em dia; o núcleo não foi feito para virar biblioteca (não há `.aar` ou API documentada) |
| c) Cliente próprio em Kotlin + rcheevos por JNI | alto: refazer a montagem da lista de endereços e o protocolo | mais erro, mais teste |

**Atualizado pelo usuário em 2026-12-16 (depois do primeiro teste no celular): o cliente passa a ser nosso.** O código
do xeRAbora (MIT) dentro do HUB Link vira um fork do HUB: pode mudar a página, o protocolo e o agente juntos, e o app
deixa de mostrar a página dele como tela principal. O motivo veio do teste: a aba que só mostrava a página do xeRAbora
não conhecia Meus Jogos e parecia quebrada no celular, e a conexão sumia ao abrir o jogo. O que não muda: o rcheevos e
a avaliação da memória continuam os do xeRAbora (a parte difícil, que já funciona). Fica fora: avaliar as conquistas
dentro do próprio PS2, sem celular (estudo separado; o IOP tem 2 MB e não faz HTTPS).

O app do xeRAbora (opção a) entra só como **ferramenta de teste** (tarefa 3): mostra se o agente do pacote conversa
com o cliente e escolhe a versão do núcleo a embutir, antes de gastar com a ponte. Ele não faz parte da entrega final.

### D3. Versão do protocolo fixada pelo agente do pacote

A versão do núcleo do xeRAbora usada no app é a que conversa com o agente do NULD v1.2.14 no teste (S2). A primeira
tentativa é a 2.2.0 (F17). Trocar o agente por um mais novo fica fora desta mudança.

### D4. O lado do PS2 copia a ideia do NULD, não o código inteiro

O `config.yaml` do projeto diz que o NULD é referência. Funções a escrever no HUB, com base no NULD
(`ref_nuld/achievements.c`, GPL-3.0 como o NULD; o HUB também é GPL-3.0, `LICENSE`, então trechos podem vir com
crédito):
hash (F3), descoberta e RAQ1 com leitura sem bloqueio (F12), RAG1/RAC1 para a lista, gravação de `.wl` e `ra.toml`
(F10), nome do jogo no formato de F20. Ficam num arquivo novo `src/games/ra_client.c`.

### D5. A rede do HUB desliga antes do jogo; o Neutrino sobe a dele

Segue F10 e F11. O HUB já tem `net_manager.c`; a tarefa garante a ordem: parar o HUB Link, desligar a rede, gravar
`ra.toml`, abrir o Neutrino. O IP do PS2 passado ao `ministack.irx` é o que o HUB tinha (DHCP ou fixo).

### D6. Controle remoto pela API que já existe

Rotas novas no `hublink_server.c`: `POST /api/botao`, `GET /api/estado`, `POST /api/jogar?id=`. Os botões entram
numa fila lida pelo `pad_poll()` (`src/input/pad.c:58`), que junta com o controle 1. "Jogar" chama o mesmo caminho
do menu. Sem o modo "sempre ligado" (F19 continua valendo por padrão).

### D7. Login só com token

A senha é digitada pelo usuário no app, vai uma vez ao site do RA e não fica gravada; o token fica no DataStore do
app. O endereço exato da API de login do RA vem do rcheevos (o núcleo da opção b) já faz isso); não está provado
aqui qual rota é, e isso não muda o plano.

### D8. Conquistas na tela do PS2: o celular serve a lista no formato que o NULD lê

No NULD as conquistas aparecem em três lugares (fatos, conferidos em `ref_nuld`):

1. Selo com o número de conquistas no jogo selecionado, vindo do RAQ1 (`ref_nuld/launcher.c:1343-1347`).
2. Painel "Logros" no botão O: ganhas primeiro, "ganhas / total · pontos". A lista vem do cliente por
   `GET /game?id=<id do RA>` na porta 18280 (`ref_nuld/achievements.c:169-178`), e o id do jogo vem do site do RA por
   HTTPS, feito pelo próprio PS2 com wolfSSL (`achievements.c:157-166`).
3. Aviso dentro do jogo, "LOGRO DESBLOQUEADO  5 PTS" e o título, por cerca de 2,5 s (`ref_nuld/docs/release-v1.2.5.md:5-8`).
   Os títulos vão anexados à lista de endereços na hora de abrir o jogo (`ref_nuld/launcher.c:1365-1393`).

Decisão: o app responde `GET /game?id=` na porta 18280, no mesmo JSON que o `ra_parse_game` do NULD lê, e aceita
também o hash no lugar do id (o app descobre o id). Motivos: o PS2 não precisa falar com a internet para isso (o HUB
até teria como, pois já liga o wolfSSL: `Makefile:142`, `src/net/http_client.c:26-27`, mas um pedido HTTPS a mais
depende do DNS e o tempo dele no menu não foi medido) e o código do painel do NULD pode ser aproveitado quase igual.
Alternativa descartada: uma rota nova na API do HUB Link (porta 47989). Quem guarda a lista é o celular, não o PS2,
então seria o PS2 perguntando a si mesmo.
Se o núcleo do xeRAbora no Android não servir essa página (a porta dele no Android não está documentada, F13), a
ponte Kotlin serve a rota.

Mudança em 2026-12-16, depois de ler o código da v2.2.0 (fato): o `/game?id=` do xeRAbora só entende o número do jogo
no RA (`client/src/webui.c:1460`, `strtoul`); com o hash ele leria "2be9..." como o jogo 2. Já o `GET /state` traz o
hash do conjunto que o cliente tem carregado e a lista (`webui.c:573-634`: `title`, `description`, `points` e `mode`,
diferente de 0 = ganha), e a pergunta RAQ1 do menu carrega o conjunto daquele jogo (comentário em `webui.c:563-566`).
Então o HUB lê o `/state`, confere o hash e, se o celular estiver com outro jogo, pergunta RAQ1 de novo e lê mais uma
vez. O código do xeRAbora continua sem mudança. O painel abre no R2, porque no HUB o O é "voltar".

### D9. Central de conquistas no HUB Link (cliente próprio)

Ordem de entrega, cada parte com teste no PC antes do console:

1. **Conexão que sobrevive ao jogo.** Durante o jogo o HUB não está na memória, então não há servidor (fato: o
   Neutrino troca o programa). Antes, cada volta ao HUB criava código e token novos (`hublink_server.c`, início do
   servidor) e o celular tinha de parear de novo. Agora o código e o token ficam em `<casa>/HUBLINK/pareamento.txt`
   e valem até o usuário pedir código novo na tela HUB Link. O app trata "sem resposta logo depois de Jogar" como
   "jogando", não como erro, e volta sozinho quando o HUB responde.
2. **Hash de todos os jogos pela API** (`GET /api/conquistas`), calculado em segundo plano no PS2 e guardado.
3. **Lista de Meus Jogos com selo e tela do jogo** no app, com o RA consultado pelo celular (hash -> jogo no RA,
   conquistas e o que a pessoa já tem). Login numa tela do app; o token vai para o arquivo que o cliente lê
   (`client/src/config.c:28-64`: duas linhas, usuário e token).
4. **Ao vivo durante o jogo**: o app lê o estado do cliente embutido e mostra progresso e desbloqueios.

## Risks / Trade-offs

- [S1: ee_core do HUB sem o agente funcionando] → tarefa 1 confere antes de qualquer outra fase de RA; se quebrou,
  gerar o `ee_core_hub.elf` a partir do `ee_core.elf` RA do NULD com o trecho em outro lugar, e repetir os testes da
  volta ao HUB.
- [S2: versões do xeRAbora incompatíveis com o agente] → fixar a versão (D3); o teste da tarefa 3 escolhe qual.
- [S3: Wi-Fi perde retratos] → o cliente já aceita buracos (`gaps` no `phase16b-results.md`); medir no console e
  anotar retratos recebidos e perdidos em 5 minutos.
- [Celular economiza bateria e mata o serviço (F13)] → serviço em primeiro plano e pedido ao usuário para tirar o app
  da economia de bateria, com tela explicando.
- [F6: conquistas por ponteiro não desbloqueiam] → o app mostra, por jogo, quantas conquistas podem desbloquear
  neste console e quantas não (o cliente do xeRAbora já conta isso: "0 cannot unlock here" no `phase16b-results.md`).
- [F18: jogo da rede trava] → HUB não liga conquistas para SMB/UDPFS (spec `retroachievements-console`).
- [Servidor sempre ligado pesa no menu (S4)] → opção desligada por padrão; medir memória livre e quadros perdidos com
  ela ligada.
- [O RA pode recusar um cliente não aprovado no futuro] → só softcore (F15); se o RA mudar a regra, a fase B para.

## Migration Plan

- Tudo novo fica atrás de opções desligadas por padrão. Quem não liga nada vê o HUB igual.
- Pacote: nenhum arquivo novo da Sony. Se a tarefa 1 trocar o `ee_core.elf`, segue o mesmo esquema da volta ao HUB
  (cópia gerada pelo `make release`, o original não é alterado).
- Voltar atrás: desligar as opções; o `ra.toml` só é usado quando o HUB passa `-cfg=ra`.

## Open Questions

- Nome final das opções na tela de Configurações e onde ficam (Rede ou aba nova). Não muda as tarefas.
- Se o app mostra também conquistas de jogos que não estão no PS2 (só lista do site). Não muda as tarefas.
