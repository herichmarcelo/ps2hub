# Design: HUB Link como app nativo, sem o xeRAbora

## Context

Hoje (app 0.3.0, `C:\Projects\HUB APK`):
- O app embute o cliente do xeRAbora como executável (`libxerabora.so`, 3 ABIs), iniciado por um serviço.
- A aba Conquistas tem 3 abas: Meus jogos, Ao vivo e Página do cliente.
  - "Ao vivo" lê `127.0.0.1:18280/state` do xeRAbora (`net/RaLive.kt`).
  - "Página do cliente" abre a página dele.
- O login no RetroAchievements já é nosso (`net/RaClient.kt`, testado com servidor falso: 7/0). Ele grava o arquivo
  de credenciais que o xeRAbora lê ao iniciar.

O que o xeRAbora faz hoje, por tamanho de código em `HUB APK/xerabora/client/src` (contagem de linhas, fato):

| Parte | Arquivo | Linhas |
|---|---|---|
| Protocolo com o agente | `console.c` | 615 |
| Lista de endereços a partir do conjunto | `watchlist.c` | 1101 |
| Remontagem das fotos | `snapshot.c` | 232 |
| rcheevos e servidor RA | `ra.c`, `raweb.c` | 352 + 792 |
| Laço principal | `main.c` | 1329 |
| Página web (fica fora) | `webui.c`, `ui_page.c` | 1708 + 4029 |

Licenças (fato):
- xeRAbora: MIT (`docs/conquistas.md`, seção 9).
- rcheevos: MIT (`xerabora/third_party/rcheevos/LICENSE`).
- Portar trechos é permitido, com o aviso MIT na tela de licenças.

## Goals / Non-Goals

**Goals:**
- Um app só, com telas nossas, que cumpre o mesmo protocolo do `raagent.irx` do pacote.
- O PS2 continua funcionando sem o celular.

**Non-Goals:**
- Mudar o agente, o Neutrino ou o formato RAWL que o HUB grava.
- Hardcore.
- Desbloquear conquistas de PS1 e dos emuladores.

## Decisions

### D1. Núcleo em C pelo JNI, rede e telas em Kotlin
- **C (JNI):** o rcheevos (runtime e hash), a lista de endereços e a remontagem das fotos. É a parte em que o
  resultado precisa ser idêntico ao do PC.
- **Kotlin:**
  - o socket UDP 18194 (o tráfego é pequeno, fora as fotos). O texto das mensagens e o endereço de cada resposta
    ficam no C (`hubra.c`): assim o mesmo código roda no teste do PC e os bytes podem ser comparados com o
    xeRAbora (D3). Mudança feita na implementação, em 2026-12-17;
  - a API web do RetroAchievements (já existe em `RaClient.kt`);
  - as telas.
- **Alternativa rejeitada: portar tudo para Kotlin.** Seria reescrever a avaliação das conquistas, com risco de
  resultado diferente do RetroAchievements.
- **Alternativa rejeitada: manter o executável e esconder a página.** Continua sendo o programa do xeRAbora rodando,
  contra a decisão do usuário.

### D2. Portar do xeRAbora só o que o protocolo exige
Vêm do xeRAbora, com o aviso MIT:
- `watchlist.c`: a regra que tira os endereços do conjunto;
- `snapshot.c` e `console.c`: os formatos;
- `ra_snap.h` e `ra_watch.h`.

Tudo o mais é reescrito:
- a página;
- o laço principal;
- as mensagens;
- os nomes de arquivos e de telas.

### D3. Testes contra o comportamento atual antes de tirar o xeRAbora
Um teste no PC passa as mesmas entradas para o xeRAbora atual e para o núcleo novo e compara as saídas. As entradas
são o conjunto de um jogo (JSON do `r=patch`) e fotos de memória gravadas. Ele compara:
- a lista de endereços: os mesmos bytes;
- as conquistas que desbloqueiam: o mesmo id, na mesma foto.

O xeRAbora só sai do APK depois desse teste passar.

### D4. Rotas novas no HUB para biblioteca e configurações
O `hublink_server.c` já tem `/api/jogos` (só PS2), `/api/capa`, `/api/jogar` e `/api/botao`. As rotas novas são:
- `/api/biblioteca`: plataformas e jogos de PS1 e dos emuladores, tirados do `emu_manager`.
- `/api/config`: GET devolve tema, idioma e modo de vídeo; PUT muda um deles.
  - Uma resolução pedida pelo PUT abre na TV a mesma tela de confirmação do controle (`src/ui/settings.c:1371-1405`),
    com o mesmo tempo.
  - O botão "Manter" do app manda X por `/api/botao`, que já existe. Não há confirmação nova.

### D5. Conquistas de PS1 e dos emuladores: só leitura
O app pede o id do jogo ao RetroAchievements pelo hash e mostra a lista e o progresso. Os ids de console do rcheevos
são fato (`rc_consoles.h`):

| Console | Id |
|---|---|
| PlayStation | 12 |
| Super Nintendo | 3 |
| Mega Drive | 1 |
| WonderSwan | 53 |

Fato: o hash de PS1 existe no rcheevos (`rc_hash_psx`, `hash_disc.c:928`).

Falta provar: que ele aceita o VCD do POPS. Suspeita: não aceita sem converter, porque o VCD é uma imagem própria do
POPS.

### D6. Jogos por mídia e lista guardada no celular
- `/api/jogos` já manda para cada jogo `unidade`, `id`, `tamanho_mb` e `tem_capa` (`src/net/hublink_server.c:686-698`).
  O agrupamento por mídia é só no app; o HUB não muda.
- O app grava a última resposta, as capas já baixadas (o cache de imagens vira cache em disco) e a hora do celular em
  que a lista chegou. Com o PS2 fora, mostra essa cópia, só para leitura.
- **Alternativa rejeitada: guardar a lista no PS2.** O PS2 desligado não responde de qualquer jeito.

### D7. Estatísticas: arquivo no PS2, tempo pela volta do jogo
**O que o HUB já guarda (fato):**

| Arquivo | Conteúdo | Limite e fonte |
|---|---|---|
| `favoritos.txt` | uma chave por linha | até 256 (`favorites.c:9`) |
| `recentes.txt` | chaves do mais recente para o mais antigo | 40 (`favorites.c:10`) |
| `ptbr.txt` | jogos marcados como PT-BR | (`favorites.c:116`) |
| `juegos.ini` | opções por jogo (motor e modos), gravado também pelo app | (`hublink_server.c:908`) |

Nenhum deles tem contagem, tempo ou nota.

**Arquivo novo `estatisticas.txt`:**
- Fica nos mesmos lugares do `favoritos.txt`.
- Uma linha por jogo: `chave|vezes|segundos|estrelas|ultima_vez`. A chave é a de `favs_key` (por exemplo
  `PS2|SLUS_213.76`).
- Texto simples, para o usuário poder abrir e corrigir no PC.

**Contagem:** soma 1 junto do `favs_recent_push`, antes de o jogo abrir.

**Tempo:**
- Antes de abrir, o HUB grava no arquivo a hora de início (relógio do PS2, `time(NULL)`, que o HUB já usa em
  `src/ui/hub.c:419`) e a chave do jogo, como "partida aberta".
- Ao iniciar, se o aviso da volta do jogo for válido (`IgrReport`, `src/games/igr.c:157`), o HUB soma agora − início
  ao jogo da partida aberta e fecha a partida. Isso tem que ser lido antes de `igr_log_last_return` zerar o aviso
  (`igr.c:159`).
- Sem aviso válido, a partida é fechada sem tempo.

**Limites (fato ou estimativa marcada):**
- Só conta o tempo das partidas que voltam pelo atalho. Desligar ou dar reset no PS2 perde o tempo (fato: sem a volta
  não há `IgrReport`).
- O relógio do PS2 de teste está adiantado (memória `midias-do-console`). Para a diferença isso não pesa, a menos que
  alguém mude a hora no meio da partida.
- Diferença negativa ou acima de 24 h é descartada (decisão do usuário, seção "Decisões do usuário").
- O tempo inclui pausas e o tempo parado no menu do jogo, e a resolução é de segundos. É uma estimativa (E), suficiente
  para "tempo jogado".

**Nota:**
- Rota nova `POST /api/jogo/nota`, com token. O HUB grava e a TV mostra.
- Na TV, a nota pode aparecer no painel do jogo (a tela do HUB é tarefa separada, item 6.4).

**Alternativa considerada: o celular medir o tempo pelas fotos de memória das conquistas.** Ela só funciona com as
conquistas ligadas e com o celular junto, o que vai contra "o PS2 funciona sozinho". Pode servir no futuro como
segunda fonte.

## Risks / Trade-offs

- **[Risco] Resultado do núcleo novo diferente do xeRAbora.** → Teste D3 antes de remover.
- **[Risco] O Android para o serviço com a tela apagada.** → Serviço em primeiro plano, como hoje. Falta medir uma
  partida longa no celular do usuário.
- **[Risco] O hash de PS1 do VCD pode não bater.** → Sem conjunto, a primeira versão mostra "sem conquistas no
  RetroAchievements"; não é erro.
- **[Risco] Gravar `estatisticas.txt` no MMCE antes de abrir o jogo atrasa a abertura.** → Usar a mesma trava de
  barramento dos favoritos. Medir o tempo da gravação no log do console.
- **[Limite] Tempo só com a volta pelo atalho.** O app diz isso na tela.
- **[Troca] O APK perde a página do cliente**, que alguns usuários do xeRAbora conhecem. O usuário decidiu assim.

## Achados da implementação (2026-12-17)

- **O RAU1 do xeRAbora sai sem enchimento** (fato): `console_notify_unlock` usa um buffer de 64 bytes e o
  `pad_reply` só completa até 128 quando cabe no buffer (`xerabora/client/src/console.c:147-159, 579-589`). O teste D3
  achou a diferença; o núcleo novo manda igual (11 a 20 bytes), porque é o que o agente já recebe.
- **User-Agent próprio**: `HUBLink/<versão> rcheevos/<versão>`. Suspeita (S): o RetroAchievements pode marcar um
  cliente que ele não conhece. Conferir no teste do console (1.6) se o desbloqueio aparece na conta.
- **Gravação para o D3 com dados reais**: o app grava os pacotes do PS2 (`pacotes.bin`) e o conjunto
  (`conjunto.json`, a resposta do `r=achievementsets`, que não tem token). O pedido, que tem o token, não é gravado.

## Migration Plan

1. Núcleo novo ao lado do xeRAbora, ligado por uma opção escondida.
2. Teste D3 e teste no console com o núcleo novo.
3. Tirar o xeRAbora, a página e a aba. O arquivo de credenciais antigo é lido uma vez e apagado.

## Decisões do usuário (2026-12-17)

Primeiro o usuário mandou implementar sem responder às perguntas abertas, e foram usados padrões seguros. Depois ele
aprovou esses padrões ("os demais siga com boas práticas"):
- **Partida inválida:** acima de 24 h, ou com o fim antes do início. A partida é descartada e o log registra.
- **Nota em estrelas:** só no app. A TV mostra a nota e as vezes numa etiqueta do jogo selecionado (`5X  NOTA 4/5`).
  - Dar a nota no controle não foi feito. O painel de opções (△) é por jogo e grava no `juegos.ini`
    (`src/ui/games.c:1073-1085`); uma linha a mais mudaria o desenho dele.
- **Hardcore:** desligado. Só softcore.

## Correções do usuário depois do APK 0.5.0 (2026-12-17)

O usuário testou o 0.5.0 no celular (3 fotos) e pediu, com estas palavras resumidas:
1. "POPS está em Emuladores, compreensível, porém tem a aba PS1 lá de bonita": a aba PS1 sai; o PS1 fica só em
   Emuladores, como "PlayStation (POPS)". Se o HUB não mandar o POPS na biblioteca, os jogos de PS1 da lista do HUB
   entram nesse mesmo lugar. "Aqui não precisamos economizar em logo e efeitos, é um APK; limite de RAM só no PS2":
   - cada plataforma ganha um ícone desenhado pelo próprio app (disco, cartucho, portátil). Não são os logos das
     marcas: logos de console são marcas registradas, e baixar arquivos precisa do ok do usuário;
   - capas: a que já veio fica no disco do celular, para sempre, e aparece na hora. Uma vez por abertura do app ela é
     conferida com o PS2 em segundo plano e só é trocada se mudou.
2. "A tela do xeRAbora tá lá, não tem nossa identidade": nenhuma tela do xeRAbora fica à vista. A aba "Página do
   cliente" sai. O núcleo próprio passa a ser o padrão. O xeRAbora fica só como reserva na opção escondida, até o teste
   no console (tarefas 1.4 e 1.6), e mesmo ligado não mostra a página dele.
3. "A tela Meus jogos, misericórdia que coisa feia": a sub-aba Meus jogos sai. As conquistas vão para a biblioteca: selo
   "RA x/y" no card do jogo e a lista na página do jogo. A aba Conquistas fica com a conta do RA, o jogo ao vivo e os
   desbloqueios recentes.
4. Depois, vendo a página do jogo: "as conquistas ao invés da tela do xerabora poderia ficar aí, mano, muito melhor,
   sabe, junto ao game". A lista fica direto na página do jogo, numa seção logo abaixo do cartão de estatísticas e
   nota: "x / y" com barra e pontos, ícone, nome, descrição e pontos de cada uma, ganhas primeiro e as que faltam
   apagadas. Sem conjunto: uma linha "Sem conquistas no RetroAchievements". Não abre outra tela.

## Open Questions

- Os jogos de PS1 do Ember usam ISO ou BIN/CUE? Isso decide qual hash serve.
