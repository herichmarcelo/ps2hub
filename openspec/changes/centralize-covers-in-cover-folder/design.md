# Design

## Context

Os motivos estão em `proposal.md` ("Why"). Estado do código antes desta mudança. As linhas `covers_mgr.c:N` desta
seção e da proposal são do arquivo da 1.0.84; a 1.0.85 mudou o arquivo.

- **Display:** o carregador da tela pede `try_load_cached_c16`, que testa até 4 nomes × 2 raízes.
  - Sem achar, chama `covers_find_file`: até 47 nomes × 6 extensões em cada pasta existente, de até 5 raízes no
    boot pelo MMCE, mais a leitura da lista inteira das pastas (`docs/sources.md`, "Capas no PS2 HUB até a 1.0.84").
- **Conferência:** `covers_dl_thread`, prioridade 0x48, chama `covers_has_cover` sem a trava do SIO2
  (`covers_mgr.c:2272-2275`). Essa função faz a busca de imagens antes do `.c16` (`covers_mgr.c:976-987`).
- **Gravação:** o download já grava em `get_active_root()/COVER` (`covers_mgr.c:2463-2466`). No console do usuário
  isso dá `mmce0:/COVER` (`docs/sources.md`, "Console de teste").
- **Travas:**
  - `sio2_lock` não é recursivo (`src/irx/irx_loader.c:59-80`), então nenhuma função pode pegá-lo com ele já preso.
  - O fileXio serializa todo acesso a arquivo do EE (`docs/sources.md`, "Travas e tarefas").
- **Chave da capa:** a tela monta a chave `"ID|NOME"` em `get_game_cover_key` (`src/ui/games.c:805-840`), num buffer
  de 64 bytes. Para jogo sem serial, o NOME pode chegar cortado.

## Goals / Non-Goals

**Goals:**
- A tela abre 1 arquivo por capa de jogo PS2.
- A conferência abre 1 arquivo por jogo, com a trava do SIO2.
- Imagem existente é convertida uma vez só.
- Todo acesso a arquivo de capa da tarefa de fundo é feito com a trava do SIO2 quando o arquivo fica no SIO2.
- O tempo da conferência fica medido no log.

**Non-Goals:**
- Mudar o modo emulador: ele continua com `covers_find_file` e `try_load_cached_c16`.
- Mudar o formato `.c16`.
- Mudar o SaveIcon ou o vigia.
- Converter capas que estão em outro dispositivo para a casa. Isso seria a busca antiga, que esta mudança tira.

## Decisions

### 1. Casa das capas = `get_active_root()`, com guarda para memory card
- **O que é:** `covers_home()` devolve a pasta de onde o `launcher.elf` foi carregado. Quando ela é `mc0:`/`mc1:`
  ou vazia, devolve `mass0:`.
- **Origem:** decisão do usuário e padrão do NULD (`docs/sources.md`, "Decisões").
- **Alternativa recusada:** a raiz do dispositivo (`mmce0:` mesmo com o HUB em `mmce1:/PS2HUB/`). O resto do HUB
  (SYS-CONF, SYS-LOAD) e o download atual já usam `get_active_root()`. Mudar de lugar perderia as capas de quem
  instalou numa subpasta.
- **No console do usuário:** as duas dão `mmce0:`.

### 2. Nome da capa vem da mesma chave da tela
- **O que muda:** `get_game_cover_key` vira `games_cover_key` (pública), com o tamanho em `GAMES_COVER_KEY_LEN`
  (64, o mesmo de hoje).
- **Como a tarefa usa:** ela monta a chave com essa função e tira o nome com `covers_key_to_id`:
  - parte "ID" com serial válido → serial no formato `SLUS-20624`;
  - sem serial → a parte "NOME" (ou o que houver), com `\ / : * ? " < > |` trocados por `_`.
- **Por quê:** a tela usa a mesma função, então os dois chegam ao mesmo arquivo até quando o nome é cortado em 63
  caracteres.
- **Alternativa recusada:** montar o nome a partir do `GameItem` na tarefa. Com nomes longos ele sairia diferente do
  da tela.

### 3. Conferência = 1 `fopen` do `_s.c16`, checando o tamanho no cabeçalho
- **O que é:** `covers_c16_exists(id, quadrada)` abre `<casa>/COVER/<id>_s.c16` e confere "C16\0", largura e altura.
  O NULD confere a altura do mesmo jeito (`ref_nuld/launcher.c:1137-1145`).
- **Por que o `_s`:** `covers_save_c16` passa a gravar o `_s` só depois que o grande foi gravado, como no NULD.
  Assim o `_s` existindo quer dizer que o par existe.
- **Por que checar o tamanho:** se a tela checasse e a conferência não, um arquivo de tamanho errado deixaria o card
  genérico para sempre.

### 4. A tela lê só o `.c16` dos jogos PS2
- **O que muda:** cada pedido de capa guarda se veio do modo emulador (`is_emu`, novo campo do card no cache).
  - Pedido do modo normal lê só `<casa>/COVER/<id>[_s].c16`, com a trava do SIO2 se a casa estiver no SIO2.
  - Pedido do modo emulador segue no caminho antigo.
- **Log:** a leitura que dá certo não vai mais para o log; as 3 primeiras capas continuam registradas. Hoje cada
  `.c16` lido gera uma linha de log no pendrive (`covers_mgr.c:1330`).

### 5. Conversão única, no máximo 8 aberturas por jogo sem capa
- **Lugares lidos:** os 4 lugares da spec, cada um como `.png` e `.jpg`. Por que só essas duas extensões:
  `docs/sources.md`, "Decisões", linha **E** sobre FAT.
- **Trava:** a leitura da imagem usa a trava do SIO2 do dispositivo da imagem. A decodificação (`cover_from_image`)
  roda sem trava. A gravação do par usa a trava da casa.
- **Arquivo grande:** o limite de 6 MB por imagem é o que o código já usava em `covers_load_c16_dim`
  (`covers_mgr.c:1674` na 1.0.85; era `:1358` na 1.0.84).
- **Imagem que não decodifica:** fica como está e entra no log. Ela é tentada de novo no próximo boot.
- **Uma tentativa por boot:** a tarefa roda de novo a cada entrada em Meus Jogos. O jogo em que nenhuma imagem foi
  convertida entra numa lista da sessão (até 512 jogos) e não repete as 8 aberturas. A busca manual (menu do jogo)
  tenta de novo. Fonte: `docs/sources.md`, "Decisões", linha **D** da lista da sessão.
- **Alternativa recusada:** converter na hora de mostrar. Seria decodificar JPEG na tarefa da tela e repetir a busca
  de imagens, que é o que esta mudança tira.

### 6. Uma tarefa só, prioridade 0x4C, rodando também com o download desligado
- **Sequência:** `covers_dl_thread` faz conferir → converter → baixar.
- **Prioridade:** era 0x48, igual à do carregador da tela. Passa a 0x4C, abaixo do carregador (0x48) e acima do
  SaveIcon (0x50). Assim, quando a tela pede uma capa, o carregador passa na frente de uma decodificação longa da
  tarefa de fundo. Isso se apoia na linha **E** de `docs/sources.md` (prioridades iguais não se revezam). Falta
  medir no console: hoje não há medida do atraso da tela durante uma conversão.
- **Quando a tarefa é agendada:** a mesma regra dos 60 s de hoje (`covers_mgr.c:2528-2532`).
  - Agora também em `covers_mgr_init` (boot) e ao entrar em Meus Jogos (`app_goto`, depois do teste do L1), mesmo
    com o download desligado. Na 1.0.85 `games_enter_normal` também pedia, e a conferência rodava duas vezes
    (`docs/sources.md`, "Medidas da 1.0.85 no console").
  - Quando a rede conecta (`covers_network_ready`), a tarefa que está conferindo ou esperando a rede segue sozinha
    para o download: ela já espera a rede por até 12 s. Parada, recomeça. No meio dos downloads, confere de novo,
    porque as capas pedidas enquanto a rede estava fora foram puladas.
  - Só a parte de rede depende de `cover_download`.
  - No modo emulador com o download desligado, a tarefa não faz nada.
- **Migração de PNGs de emulador:** sai de `covers_mgr_init` (tarefa principal, no boot) e roda uma vez por boot no
  começo da tarefa. Ela lê `get_active_root()` e, fora do boot pelo MMCE, `mass0:` (`covers_migrate_emu_pngs`),
  então a trava do SIO2 é pega se qualquer uma dessas raízes estiver no SIO2.
- **Contagem de `.c16` antigos:** deixa de ser chamada. Ela só gravava um número no log.

### 7. Download e SMB gravam só o `.c16`
- **Função:** `covers_save_image_as_c16(id, img, len, quadrada)` devolve 1 (gravou), 0 (falha ao gravar) ou
  -1 (não decodificou). Só o -1 vai para o cache de falhas, com o motivo `DECODE_FAIL`. Falha de gravação não bloqueia
  um download futuro.
- **SMB:** a importação lê o arquivo do compartilhamento direto para a memória (`smb_manager_stream_*`, as mesmas
  funções que o HMS Player usa em `src/media/hms_engine.c:54`) e grava só o par `.c16`. Os nomes testados são os de
  antes.
- **Por que não `smb_manager_download_file`:** essa função abre o arquivo local antes de procurar no servidor
  (`src/net/smb_manager.c:400` contra `:423`). Cada nome que não existe no SMB criava e apagava um arquivo em
  `<casa>/COVER` e gravava um erro no log. Isso dava até 48 tentativas por jogo sem capa (2 seriais × 3 pastas ×
  4 extensões × com/sem `_COV`).
- **Falta testar:** a leitura por stream nunca foi testada no console para capas.

### 8. Recarregar só o card do jogo
- **O que muda:** `covers_refresh_slots(id)` esvazia só os cards cujo nome de capa é `id`.
- **Por quê:** os caminhos novos param de incrementar `s_covers_rev`. Antes, `covers_save_c16` incrementava a cada
  capa gravada (`covers_mgr.c:1113-1116`), e todo card visível relia seu arquivo no quadro seguinte
  (`covers_mgr.c:1561-1574`).
- **Modo emulador:** continua usando `s_covers_rev`.

### 9. Busca manual do jogo PS2
- **Nova função:** `covers_manual_search_game(const GameItem *, ...)` faz conferir → converter → baixar xlenore
  (`.jpg` e depois `.png`) → gravar `.c16`. Ela roda na tarefa principal, como a busca de hoje.
- **Menu de PS1 (modo emulador):** continua com `covers_manual_search`, que passa a usar a conferência antiga
  (`covers_has_cover_search`) para não mudar o modo emulador.

## Risks / Trade-offs

- **Capas em outro dispositivo:** deixam de aparecer até serem copiadas ou baixadas de novo. Isso é o objetivo
  ("um único local"), mas muda o que alguém via antes. Vai no CHANGELOG.
- **Primeira entrada depois da atualização:** a conversão de imagens só roda aos 60 s, então nesse intervalo jogos
  que só tinham imagem mostram capa genérica. Depois da conversão, o `.c16` fica.
- **Imagem que não decodifica:** é tentada de novo a cada boot, com no máximo 2 aberturas por lugar.
- **Card sendo lido na hora da conversão:** se o carregador estiver lendo o card de um jogo no exato momento em que
  a conversão grava o `.c16` dele, o card pode ficar genérico até sair e voltar à tela. O código atual tem a mesma
  janela.
- **Causa do travamento:** esta mudança tira a maior parte do acesso a disco da conferência e coloca a trava do SIO2
  nela, mas não prova a causa. A prova continua sendo a tarefa 7.5 (foto do vigia).
