# Conquistas (RetroAchievements) e HUB Link

Guia único das conquistas no PS2 HUB, com o app HUB Link no celular no lugar do PC. Explica como usar, como funciona,
onde fica cada arquivo, como testar e o que já foi provado. Estado em **2026-12-16**: tudo testado no PC, **nada
testado ainda no console nem num celular**.

Outros documentos:
- Diário dos testes: `docs/testes_hublink.md` (app e servidor) e `docs/testes_conquistas.md` (lado PS2).
- Plano e decisões: `openspec/changes/add-retroachievements-via-hublink/` (`design.md` D1 a D9, `tasks.md`).
- Fonte de cada número e regra: `docs/sources.md`, seção "Conquistas".
- Código do app: `C:\Projects\HUB APK` (pasta sem git), resumo no `README.md` dela.

---

## 1. Resumo

| Peça | Onde roda | O que faz |
|---|---|---|
| PS2 HUB | console | calcula o hash de cada jogo, mostra o selo **CONQUISTAS n**, abre o painel no **R2** e abre o jogo com o agente de memória |
| Agente (`raagent.irx`, do NULD) | console, durante o jogo | manda a memória do jogo pela rede (UDP 18194) |
| App HUB Link | celular | controla o HUB, entra no RetroAchievements, mostra seus jogos com conquistas, o progresso e o jogo ao vivo |
| Cliente embutido (xeRAbora 2.2.0, MIT) | celular, dentro do app | avalia a memória com o rcheevos e desbloqueia no site |

As conquistas contam como **softcore**. O RetroAchievements não aprovou este par PS2 + celular para hardcore, e o
agente pode escrever na memória do jogo (cheats). O xeRAbora também força softcore (`client/src/ra.c`).

---

## 2. Como usar

### 2.1 Uma vez só: parear o celular

1. PS2 e celular no **mesmo roteador**. O PCSX2 em rede interna (ex.: 10.5.x.x) não é alcançado pelo celular (seção 8).
2. No PS2: **Configurações > Rede e SMB > HUB Link (celular)**, botão X. A tela mostra o IP, a porta 47989 e o
   **código de pareamento** (6 dígitos).
3. No app: **Procurar** (ou digite o IP), digite o código em **Código da TV** e toque em **Conectar**.

O pareamento fica salvo no PS2 (`<casa>/HUBLINK/pareamento.txt`) e continua valendo depois de cada jogo. Para tirar o
acesso do celular, aperte **□ (Código novo)** na tela HUB Link: o código muda e o celular precisa parear de novo.

### 2.2 Uma vez só: ligar as conquistas

1. No PS2: **Configurações > Rede e SMB > Conquistas (RetroAchievements) = Ligado**.
2. Para usar o celular como controle e ter as conquistas nos menus: **HUB Link sempre ligado = Ligado**.
3. No app, aba **Conquistas**:
   - toque em **Ligar** (o cliente fica na notificação e continua com a tela apagada);
   - em **Conta RetroAchievements**, entre com **usuário e senha**. A senha vai só para o site; fica guardado o
     token (seção 5.2).
4. A lista de cada jogo fica na **página do jogo** (aba Jogos), numa seção abaixo das estatísticas: "x / y" com
   barra e pontos, ganhas primeiro e as que faltam apagadas. O card do jogo mostra o selo **RA x/y**.

### 2.3 No dia a dia

1. No menu Jogos do PS2, pare sobre um jogo por uns 2 segundos (30 quadros). Com conjunto no RA, aparece a etiqueta
   **CONQUISTAS 56** no cabeçalho.
2. **R2** abre o painel: troféu, nome, "x / y - p / q PTS", e as conquistas com título e descrição, ganhas primeiro.
   O e as setas fecham e rolam. (No NULD esse painel abre no O; no HUB o O é "voltar".)
3. Abra o jogo. O HUB grava a lista de endereços, abre o Neutrino com o agente e o celular passa a receber a memória.
4. No app, a aba **Conquistas**, parte **Ao vivo**, mostra o jogo assim que ele começa: tempo de jogo, o que está acontecendo
   (presença), pontos, conquistas em andamento (ex.: 9/10) e as desbloqueadas agora. Cada desbloqueio também vira
   notificação do celular, mandada pelo cliente embutido.
5. Durante o jogo o HUB não está na memória: o app mostra uma faixa "Jogando: <jogo>" e volta sozinho quando você sair
   do jogo, sem pedir o código de novo.

### 2.4 O que tem conquistas

- Só jogos de **PS2** em **ISO** no **pendrive, MMCE ou MX4SIO**.
- Ficam de fora:
  - **SMB (rede):** o jogo com conquistas para de carregar em cerca de um minuto, segundo o NULD (`docs/sources.md`).
  - **HD:** o NULD não testou.
  - **ZSO:** é comprimido, e o hash do rcheevos não vale para ele.
  - **PS1 e emuladores**, que só têm a lista para consulta (nada desbloqueia):
    - PS1 em `.VCD` no pendrive, MMCE ou MX4SIO: o PS2 calcula o hash (regra do rcheevos para PS1) e o app mostra a
      lista pelo botão "Conquistas (só consulta)" na página do jogo de PS1 e na aba Conquistas, marcado "PS1, só consulta";
    - SNES, Mega Drive e WonderSwan: o app baixa a ROM (até 32 MB, sem zip) e calcula o hash no celular.
- Conquistas que dependem de ponteiros não desbloqueiam: o agente do NULD v1.2.14 só lê endereços diretos.

---

## 3. Como funciona

```
 MENU DO HUB (PS2)                      CELULAR (app HUB Link)                    INTERNET
 +------------------------+             +-------------------------------+        +------------------+
 | jogo selecionado 30 q. |             | cliente embutido (xeRAbora)   |        | retroachievements|
 | hash rcheevos -> cache |--RAQ1 UDP-->| responde RAA1 OK bytes/conq.  |<------>| .org/dorequest   |
 | selo CONQUISTAS n      |  18194      | carrega o conjunto do hash    |  HTTPS | (login, conjunto,|
 | R2: painel             |--GET /state>| pagina 18280: lista do jogo   |        |  desbloqueios)   |
 | partida: RAG1 -> ra.wl |<--RAC1------| lista de enderecos em pedacos |        +------------------+
 | Neutrino -cfg=ra -ra=  |             |                               |                 ^
 +------------------------+             | telas do app (Kotlin):        |                 |
            |                           |  Jogos (selo e lista) <- /api/conquistas + RaClient
            v                           |  Ao vivo     <- GET 127.0.0.1:18281/state         |
 JOGO + agente raagent.irx --memoria--> |  Controle    -> /api/botao, /api/estado (PS2)     |
            (UDP 18194)                 +-------------------------------+
```

### 3.1 No menu (PS2, `src/games/ra_client.c`)

1. **Hash:** MD5 do nome do executável do `SYSTEM.CNF` mais o executável, até 64 MB. É o método do rcheevos para PS2
   (`rc_hash`). Fica guardado em `<casa>/RA/<serial>.txt`, então o executável só é lido na primeira vez.
2. **Pergunta ao celular:**
   - `RAP1` acha o cliente por broadcast, ou pelo IP em `ra_server` no `launcher.ini`.
   - `RAQ1 <hash> <serial> <ip> <porta>` recebe `RAA1 OK <bytes> <pedaços> <total> ...`, `RAA1 WAIT` ou `RAA1 NO`.
   - As respostas vêm em blocos de 64 bytes e às vezes duplicadas. O HUB esvazia a porta antes de cada pedido.
3. **Painel (R2):** `GET /state` na página do cliente (porta 18280). O HUB acha o jogo pelo hash carregado; se o
   cliente estiver com outro jogo, manda `RAQ1` de novo.
4. **Partida** (`ra_client_prepare_launch`, chamada pelo `src/games/neutrino.c`):
   - `RAG1` busca a lista de endereços em pedaços de 896 bytes.
   - Ela é gravada em `<pasta do neutrino>/config/ra.wl`, com o cabeçalho RAWL v1, sem a cauda RAN2/RAH1 e com o bloco
     RATL de títulos.
   - O HUB grava também o `ra.toml` (smap, ministack com o IP do PS2, raagent com o IP do celular, `load_order = 30`).
   - O Neutrino abre com `-cfg=ra -ra=<caminho>`, e a rede do HUB desliga antes do jogo.
5. **Tarefa de fundo:** uma thread de prioridade 0x4C faz o hash e as perguntas, sem travar a tela. Ela também
   calcula a fila de hashes pedidos pelo app (seção 3.2).

### 3.2 Com o app (`src/net/hublink_server.c`)

- `GET /api/conquistas` lista os jogos que podem ter conquistas, com `caminho`, `id`, `serial`, `hash` e `estado`
  (`pronto`, `calculando` ou `falhou`), mais `ligadas` e `calculando` (quantos faltam). O que falta vai para uma fila de
  128 lugares (`ra_client_hash_for`), e o app pergunta de novo a cada 2 s enquanto houver fila.
- O app pergunta ao RetroAchievements:
  - qual jogo é cada hash (`r=gameid`, guardado no celular);
  - o seu progresso em todos os jogos de PS2 (`r=allprogress&c=21`);
  - ao tocar num jogo, as conquistas oficiais (`r=patch`) e as que você já ganhou (`r=unlocks&h=0`).
- **Ao vivo:** o app lê `GET /state` do cliente embutido a cada 1 s (formato em `xerabora/client/src/webui.c:449`).
  "Jogando" só conta quando o PS2 está ligado ao cliente e o conjunto carregado é o do jogo rodando (serial preenchido).

---

## 4. Portas e protocolos

| Porta | Quem escuta | Para quê |
|---|---|---|
| TCP 47989 | PS2 (HUB Link) | API HTTP do app. Pedidos com `X-Hub-Token`; `/api/parear` troca o código pelo token; 5 códigos errados travam por 60 s |
| UDP 47990 | PS2 (HUB Link) | o app acha o PS2 (`HUBLINK?`) |
| UDP 18194 | celular (cliente) | protocolo do xeRAbora: RAP1/RAQ1/RAG1 do HUB e a memória do agente durante o jogo |
| TCP 18280 | celular (cliente) | página do xeRAbora e `GET /state` (só 127.0.0.1 no app; o HUB usa pela rede) |
| HTTPS 443 | retroachievements.org | `dorequest.php` (POST com formulário) e imagens em `media.retroachievements.org` |

Rotas da API do PS2: `/api/info`, `/api/jogos`, `/api/conquistas`, `/api/capa`, `/api/jogo`, `/api/jogo/opcoes`,
`/api/jogo/renomear`, `/api/arquivos`, `/api/arquivo`, `/api/envio`, `/api/vmc`, `/api/recarregar`, `/api/botao`,
`/api/estado`, `/api/jogar`, `/api/parear`.

---

## 5. Arquivos gravados

### 5.1 No pendrive / casa do HUB

| Arquivo | Quem grava | Conteúdo |
|---|---|---|
| `<casa>/RA/<serial>.txt` | HUB | hash do jogo (primeira linha), ex.: `RA/SLUS_213.76.txt` |
| `<casa>/HUBLINK/pareamento.txt` | HUB | código, token e nome do celular, uma linha cada |
| `<pasta do neutrino>/config/ra.wl` | HUB, na partida | lista de endereços para o agente |
| `<pasta do neutrino>/config/ra.toml` | HUB, na partida | módulos da rede e do agente para o Neutrino |
| `launcher.ini`, seção `[HubLink]` | HUB | `hublink_always`, `ra_enabled`, `ra_server` (IP do celular, opcional) |

### 5.2 No celular (pasta do app)

| Arquivo | Conteúdo |
|---|---|
| `files/.config/xerabora/credentials` | usuário e token do RA, duas linhas; só o app lê. É o arquivo que o cliente embutido lê ao ligar |
| preferências `ra_ids` | hash -> id do jogo no RA |
| `files/erro_app.txt` | motivo do último fechamento do app; aparece na próxima abertura com "Copiar e fechar" |

A senha do RetroAchievements nunca é guardada.

---

## 6. Código

### 6.1 PS2 HUB (`C:\Projects\PS2_HUB`)

| Arquivo | Papel |
|---|---|
| `src/games/ra_client.c/.h` | hash, conversa UDP, lista do painel, fila de hashes do app, `ra.wl`/`ra.toml` |
| `src/games/ra/ra_watch.h`, `ra_snap.h` | formatos do NULD (lista de endereços e retratos) |
| `src/games/iso9660.c` | `iso9660_boot2_exe`: acha o executável do `SYSTEM.CNF` dentro da ISO |
| `src/games/neutrino.c` | acrescenta `-cfg=ra -ra=` na partida |
| `src/ui/games.c` | selo CONQUISTAS, R2, painel "6c", dica no rodapé |
| `src/net/hublink_server.c/.h` | API do app, pareamento salvo, `/api/conquistas`, `SO_REUSEADDR` |
| `src/ui/hublink.c` | tela HUB Link (IP, código, □ código novo), servidor nos menus |
| `src/ui/settings.c`, `src/util/ini.c` | itens 13 a 15 da aba Rede e SMB e a seção `[HubLink]` |
| `src/input/pad.c` | `pad_inject`: botões vindos do celular |
| `src/games/launch.c` | para o servidor e a tarefa das conquistas antes do jogo |

### 6.2 App HUB Link (`C:\Projects\HUB APK`, versão 0.5.1)

| Arquivo | Papel |
|---|---|
| `net/HubApi.kt` | API do PS2 (inclui `raHashes()`, `state()`, `button()`, `play()`) |
| `net/RaClient.kt` | RetroAchievements direto (login, jogo pelo hash, progresso, conquistas) e `RaCredentials` |
| `net/RaLive.kt` | leitura do `/state` do cliente embutido para a aba Ao vivo |
| `ui/AchievementsScreen.kt` | aba Conquistas (conta, cliente no celular, ao vivo, recentes) e a seção de conquistas da página do jogo |
| `ui/PlatformIcons.kt` | ícones das plataformas, desenhados pelo app (não são logos de marca) |
| `ui/HubViewModel.kt` | estado do app, "Jogando"/volta sozinha, chamadas ao RA |
| `ui/RemoteScreen.kt` | aba Controle |
| `CrashLog.kt` | grava e mostra o erro quando o app fecha |
| `xerabora/`, `app/src/main/cpp`, `io/github/hacan359/xerabora/*.java` | cliente embutido (xeRAbora 2.2.0 + rcheevos 1433173) |

O app identifica-se ao RA como `HUBLink/<versão> (PS2 HUB; Android)`. O cliente embutido usa o nome dele
(`xerabora/<versão> rcheevos/<versão>`).

---

## 7. Testes

### 7.1 Como rodar (no PC, sem PS2 nem celular)

| O quê | Comando | Último resultado (2026-12-16) |
|---|---|---|
| API do HUB Link | `sh tools/hublink_teste/rodar.sh` | 65 ok, 0 falha |
| Hash e conversa com o cliente | `sh tools/ra_teste/rodar.sh` (precisa de `C:\Projects\terceiros\xerabora-src-v2.2.0`) | hash igual ao rcheevos em 3 de 3 ISOs; 21 ok, 0 falha |
| Cliente do RA e Ao vivo (app) | `.\gradlew.bat testDebugUnitTest --offline` em `C:\Projects\HUB APK` | `RaClientTest` 7 ok, `RaLiveTest` 6 ok |
| HUB compila | `docker run --rm -v "C:/Projects/PS2_HUB:/src" -w /src ps2hub-builder make launcher.elf` | exit 0, sem aviso novo |
| App compila | `& 'C:\Projects\HUB APK\build.ps1'` | BUILD SUCCESSFUL, 20.171.249 bytes |

### 7.2 Erros que os testes acharam e que já foram corrigidos

1. Acentos da lista do painel eram codificados duas vezes.
2. Uma resposta repetida de um pedido antigo era lida como a do jogo seguinte (o HUB agora esvazia a porta antes).
3. A página do cliente não aceita hash em `/game?id=`: o painel passou a usar `/state`.
4. Religar o servidor logo depois de usar falhava no `bind` (porta em TIME_WAIT) e o servidor ficava mudo: `SO_REUSEADDR`.
5. Cada volta do jogo criava código e token novos e o celular tinha de parear de novo: pareamento salvo.

### 7.3 Ainda não provado

- [ ] **Console** (SCPH-90001), Black (SLUS-21376) no pendrive: selo, painel no R2, memória chegando ao celular por
  5 minutos, um desbloqueio no perfil do RA e a volta ao HUB.
- [ ] **Celular**: telas novas, login de verdade no RA, Ao vivo e notificação com a tela apagada.
- [ ] **App fechando ao tocar em Conquistas** (relato de 2026-12-16): causa não provada. Os suspeitos da tela foram
  tirados e o app agora mostra o erro na próxima abertura (seção 8).
- [ ] Formato real das respostas do RA (os campos vieram do rcheevos, sem conta real) e se o `allprogress` lista só os
  jogos já abertos.
- [ ] Tempo do hash no console com muitos jogos e se o menu continua liso (no NULD, o Black levou 2526 ms).
- [ ] Se o lwIP do PS2 aceita `SO_REUSEADDR` (sem isso, sair e entrar na tela HUB Link rápido pode demorar a reabrir).
- [ ] Se o agente do NULD v1.2.14 conversa com o xeRAbora 2.2.0 (tarefa 3.4 do OpenSpec).

---

### 7.4 App 0.4.0 e HUB de 2026-12-17

**Rotas novas do HUB** (todas com token):

| Rota | O que faz |
|---|---|
| `GET /api/jogos` | Agora traz também `chave` (a mesma dos favoritos) e `midia` (MMCE, MX4SIO, USB, HD, SMB, PC) |
| `GET /api/estatisticas` | Vezes, segundos, estrelas e última vez de cada jogo (`estatisticas.txt`) |
| `POST /api/jogo/nota?chave=&estrelas=0..5` | Grava a nota; o HUB grava na tarefa principal |
| `GET /api/biblioteca` | Jogos de cada emulador (título, arquivo, caminho, capa, chave) |
| `GET /api/config`, `PUT /api/config` | Tema, idioma e resolução; a resolução usa a confirmação da TV (30 s) |
| `POST /api/jogar?console=SNES&caminho=` | Abre uma ROM pela tela do emulador |

**Limites conhecidos:**
- O tempo jogado só conta quando o jogo volta pelo atalho. Só o Neutrino com o atalho do HUB deixa o recado; OPL, POPS e
  emuladores contam só as vezes.
- ROM dentro de subpasta do emulador: corrigido em 2026-12-17. O `/api/biblioteca` manda a pasta real da ROM
  (`emu_for_each_rom_console_dir`) e, no PS1/POPS, também as ROMs das pastas do Ember, como a tela do emulador.
  Prova: `tools/hublink_teste` (94/0, caso "ROM numa subpasta").
- Conquistas de PS1 (só consulta): o hash do `.VCD` é calculado no PS2 (`ra_hash_vcd`). Prova:
  `tools/ra_teste/rodar.sh` monta 3 discos de PS1 em VCD e em bin/cue e compara com o próprio rcheevos lendo o .cue
  (3/3 iguais). O VCD de verdade (feito pelo cue2pops) ainda não passou pelo teste; o cabeçalho de 1 MiB vem do código
  do HUB (`iso9660.c`, já usado para o serial) e do OPL do xeRAbora (`src/rahash.c`, VCD_HEADER), não do cue2pops.
- O log do HUB mostra quanto a gravação do `estatisticas.txt` atrasa a abertura do jogo
  (`Estatisticas: gravadas em N ms antes de abrir ...`). O número no console ainda não foi lido.

### 7.5 Núcleo de conquistas próprio (app 0.5.0, em teste)

Desde a 0.5.1 o núcleo próprio (`libhubra.so`) é o padrão, e nenhuma tela do xeRAbora aparece. O xeRAbora fica como
reserva, sem tela, até o teste no console: aba Conquistas, toque longo no título, desligar "Núcleo próprio do app".
O núcleo ainda não foi testado no console.

| Parte | Onde |
|---|---|
| Lista de endereços e fotos (portados do xeRAbora, MIT, sem mudança) | `app/src/main/cpp/hubra/watchlist.c`, `snapshot.c` |
| Mensagens, busca do conjunto, fila de desbloqueios, estado | `app/src/main/cpp/hubra/hubra.c` |
| Socket UDP 18194, notificações, `127.0.0.1:18281/state` | `ra/HubRaService.kt` |
| rcheevos (mesmo commit do xeRAbora) | `third_party/rcheevos` |

**Teste no PC** (`sh tools/nucleo_teste/rodar.sh`, na pasta do app; Docker com `ps2hub-builder`): roda o programa do
xeRAbora e o núcleo novo contra o mesmo RetroAchievements e o mesmo PS2 de mentira e compara tudo. Resultado em
2026-12-17: 10/10, mais 5/5 da fila sem internet.

**Gravar uma partida real**: no mesmo painel, "Gravar a partida". Fica em `files/gravacoes/<data>/` do app
(`pacotes.bin` e `conjunto.json`; o token não é gravado). `sh tools/nucleo_teste/rodar.sh <pasta>` repete a gravação
nos dois clientes e compara os desbloqueios.

**Falta:** o teste no console (tarefa 1.6) e a gravação real (1.4). Só depois disso o xeRAbora sai do app.

## 8. Problemas conhecidos

| Sintoma | Causa | O que fazer |
|---|---|---|
| Celular não acha o PS2 do PCSX2 | o PCSX2 em modo interno fica numa rede só do PC (ex.: 10.5.8.253) | PS2 de verdade no roteador, ou PCSX2 em PCAP com cabo; o LDPlayer no mesmo PC alcança |
| Navegador do celular abre `http://<ps2>:47989/api/info`, mas o app diz "Sem resposta do PS2" | não provado; suspeita de firewall ou antivírus no celular bloqueando o app | a mensagem do app mostra o endereço e o motivo do Android; mandar esse texto |
| App pede o código depois do jogo | versões antes do pareamento salvo | atualizar HUB e app |
| Selo não aparece | conquistas desligadas, jogo fora das regras (2.4), cliente desligado ou celular sem login | ligar o cliente e entrar no RA; o aviso "celular nao encontrado" aparece no menu |
| Login no app não vale durante o jogo | o cliente lê o login só ao ligar | o app religa o cliente sozinho depois do login; se não, Desligar e Ligar |
| App fecha | não provado | abrir o app de novo, tocar em "Copiar e fechar" na mensagem e mandar o texto |

---

## 9. Licenças e créditos

- **xeRAbora** (hacan359), cliente e protocolo: MIT. Cópia em `HUB APK/xerabora`, com o LICENSE.
- **rcheevos** (RetroAchievements): MIT.
- **NULD** (agente, formatos RAWL e ideia do fluxo): o agente e o Neutrino são AFL-3.0 e já vêm no pacote; os trechos
  de `ref_nuld/achievements.c` são GPL-3.0, como o HUB.
- **RetroAchievements**: site, contas e conjuntos. O app só usa a API pública do cliente (`dorequest.php`).
