# Design

## Contexto

- Telas desenham em pontos (1280x720 em 720p, 960x540 em 1080i e no 480p inteiro, 640..720 de largura em SD) e o
  `gfx` converte para pixels (`src/gfx/gfx.h:19-24`, `xyz16` em `src/gfx/gfx.c:787`).
- Primitivas com ponto em fração: `gfx_vmesh` (triângulos cheios + contorno com borda suave, `src/gfx/gfx.c:886-904`),
  `gfx_stroke`, `gfx_line`. O "Ø" de hoje usa `gfx_stroke` (`src/gfx/splash.c:58-70`).
- Cores do tema: `FG` = texto, `ACID` = destaque (`src/gfx/theme.h:51,55`), lidas de `g_theme_pal` a cada quadro.
  Temas de pasta definem `texto` e `acento` no `theme.ini` (ex.: `debug/THEMES/slycooper/theme.ini`).
- A thread principal roda com prioridade 1 (`src/util/watchdog.c:260`, log da 1.0.81). As outras threads do HUB
  ficam entre 0x48 e 0x50 (`src/games/covers_mgr.c:1866`, `src/games/save_icon.c:805`).
- O `gfx` não aceita duas threads desenhando ao mesmo tempo (`src/gfx/splash.h:4`).
- A API do gsKit não é chamada pelas telas: tudo passa pelo `gfx.c` do HUB. Por isso o código de referência do
  Gemini (com `gsKit_prim_*`) não é usado direto; só as proporções.

## Metas / Fora das metas

Metas: trocar o logo num lugar só; logo em vetor que segue o tema; intro com contagem ao vivo sem custo de boot.
Fora: mudar a ordem do boot, carregar HD/SMB no boot, apagar `splash_draw()` e a fonte `gfx_font_logo`.

## Decisões

### D1. Logo desenhado por código, dentro de `splash_mark()`
Escolha: trocar o corpo de `splash_mark(cx, cy, r)` e manter o nome e os argumentos. As 9 chamadas
(proposal.md) passam a mostrar o H sem mudar nenhuma delas.
Por que não um ícone no atlas: o atlas do Hub é de 64x64 (`src/gfx/hub_icons_data.h:5-7`); o logo aparece com
~35 pontos no cabeçalho compacto, ~55 no normal e ~220 na intro. Um ícone de 64 ficaria borrado em 220 e em
1080i, e teria duas cores fixas (o atlas tem uma cor de modulação por desenho, `gfx_hub_icon(..., rgb)`), o que
obriga dois ícones para seguir o tema. Em vetor, cada parte usa `FG` ou `ACID` e a escala é a da tela.
Como: cada peça é um polígono convexo (H: 2 hastes + 2 pedaços da barra; octógono interno: 8 trapézios; octógono
externo: 4 pedaços de 3 trapézios; miras e cantoneiras: retângulos) desenhado com `gfx_vmesh` (triângulos +
contorno com borda suave). As coordenadas vão em 1/8 de ponto num `short`.

Medidas (fração do lado `S` do logo, centro no meio; conferidas na imagem de referência de 576 px):
- H: hastes 0,11 de largura e 0,44 de altura, vão de 0,22 entre elas; barra de 0,11 de altura cortada por uma
  diagonal "/" com folga de 0,04 (dois trapézios, simétricos pelo centro).
- Octógono interno: borda de fora com lados retos em ±0,37 que vão até ±0,22 (vértices (0,37; 0,22) e
  (0,22; 0,37)), espessura 0,018 para dentro.
- Octógono externo: borda de fora com lados em ±0,46 e quina de (0,46; 0,22) a (0,22; 0,46); cada canto é um pedaço
  que vai de 0,12 no lado, passa pela diagonal e chega a 0,12 no outro lado; espessura 0,045 para dentro.
- Miras: de 0,33 a 0,48 do centro, espessura 0,012.
- Cantoneiras: quina em ±0,46, braços de 0,09, espessura 0,008.
- Espessuras finas com mínimo de 1 ponto.
O Gemini dava 0,42 para o octógono externo e cantoneiras a 0,08 do canto com 0,12 de braço. Medido na imagem de
576 px: a borda branca de fora fica em x≈22 (0,46) e as cantoneiras em x≈25: ficou a imagem. Com 0,42 o octógono
externo encostava no interno. Prova: desenho de conferência em Python com a mesma geometria (`logo576.png` no
scratchpad da sessão de 2026-12-17), comparado com a imagem de referência.
Tamanho: `S = 2,2 * r` (o anel antigo tinha diâmetro `2r`; o logo novo encosta as cantoneiras um pouco fora).

### D2. Sly Cooper fica com a máscara
`splash_mark` já desvia para `theme_draw_sly_mask` nesse tema (`src/gfx/splash.c:60-63`). Continua.

### D3. Intro numa thread de prioridade baixa, ligada só durante a varredura
Escolha: `intro_start()` antes de `games_init()` e `intro_stop()` logo depois de `emulators_init()`
(`src/app.c:59-62`). A thread da intro tem prioridade 0x70, abaixo de todas: só desenha quando a principal dorme
esperando o disco (RPC do fileXio/USB). Assim a varredura nunca espera um quadro. Sem tempo mínimo na tela.
Alternativa do NULD (`ref_nuld/launcher.c:2588-2592`): a tela na thread de cima e o carregamento embaixo. Não
serve aqui: a varredura do HUB roda na thread principal e trocar isso mexe no boot inteiro.
Limite do gfx: entre o start e o stop só a intro desenha. `theme_init`, `hub_init` e `save_icon_init` (que podem
mandar textura) rodam antes; `filemanager_init` em diante roda depois do stop.
Medida de desempenho (PCSX2, 2026-12-17, 14 jogos no pendrive, tasks 2.4): varredura de jogos 246/246 ms sem a
intro e 245/245/245 ms com ela; emuladores 103 ms nos dois casos; `intro_stop` espera o último quadro por 2 a 8 ms.
O log do PCSX2 confirma a prioridade 1 da thread principal ("thread principal tid=1 prioridade=1"). No console
falta medir (tasks 2.5).

### D4. Contadores na varredura
`add_game()` (`src/games/scan.c:86-126`) soma 1 em `s_dev_count[dev]` depois de preencher o item; `games_scan_quick`
zera. `emu_manager_init` soma as ROMs de cada console num total. A intro só lê esses números (int alinhado: leitura
sem trava não rasga).
HD e SMB não são varridos no boot (`src/app.c:324-360`): a linha mostra "depois" se a configuração liga
(`hdd_mode == HDD_MODE_AUTO`; `smb_server` e `smb_share` preenchidos) e "desligado" se não.

## Riscos / Trocas

- [A intro desenha enquanto outra coisa usa o gfx] → janela curta e conhecida (D3); nada entre `games_init` e
  `emulators_init` desenha (grep de `gfx_` em `scan.c`, `emu_manager.c`, `covers_mgr.c`: nenhum desenho).
- [Boot rápido: a tela pisca por meio segundo] → aceito; o pedido é não atrasar.
- [Disputa de barramento entre o DMA da tela e o do SIF] → suspeita, sem medida; o tempo no log mostra.
- [Logo fino demais em SD] → espessura mínima de 1 ponto (D1).

## Plano de volta

Tudo fica em `splash.c`, `intro.c` e duas linhas em `app.c`: para voltar, tirar as duas chamadas da intro e
restaurar o corpo antigo de `splash_mark` (está no git, commit 42e1d2b).
