# Proposta

## Por que

O PS2 HUB ainda mostra o logo do NULD (o círculo cortado "Ø") no cabeçalho de todas as telas. O usuário quer
identidade própria: o logo "H" do HUB (imagem de referência enviada em 2026-12-17). Também quer uma tela de entrada
como a do NULD, que mostra o carregamento dos jogos e quantos achou em cada dispositivo.

Fatos (com prova):
- O "Ø" é desenhado por código numa função só, `splash_mark()` em `src/gfx/splash.c:58-70` (um anel com a cor de
  texto do tema e um corte com a cor de destaque). Ela é chamada em 9 telas: `src/ui/hub.c:409/411`,
  `games.c:1399`, `emulators.c:544`, `settings.c:1904`, `store.c:1493/1538`, `downloads.c:400`, `hms.c:659`,
  `hublink.c:92`.
- Não há logo do NULD em imagem: nenhum arquivo `*logo*` fora das pastas `ref_*`; os atlas `hub_icons_data` e
  `ui_data` não têm o logo (`src/gfx/hub_icons_data.h:10-16`).
- `splash_draw()`/`splash_start()` (as variantes "NULD", "$ nulld", "NULD//") e a fonte `gfx_font_logo` existem no
  código mas nenhuma tela do HUB as chama (grep em `src/`).
- Hoje o boot não mostra nada enquanto procura jogos: `app_init()` (`src/app.c:43-83`) roda a varredura
  (`games_init` → `games_scan_quick`, `src/games/scan.c:236`) e a dos emuladores (`emu_manager_init`,
  `src/games/emu_manager.c:453`) antes do primeiro quadro do laço principal (`src/main.c:124-131`).
- O NULD desenha a tela de entrada numa thread enquanto outra carrega (`ref_nuld/launcher.c:2578-2611`) e mostra
  "Cargando juegos NN / NN" com uma barra (`ref_nuld/launcher.c:1556-1580`).

## O que muda

- `splash_mark()` passa a desenhar o logo H do HUB por código: H estilo stencil, octógono interno, octógono externo
  em 4 pedaços, quatro miras e quatro cantoneiras. As partes "brancas" usam a cor de texto do tema e as "amarelas" a
  cor de destaque, então o logo segue cada tema sem mexer nos `theme.ini`.
- Nova tela de entrada no boot, com o logo H, a contagem de jogos por dispositivo (USB, MX4SIO, MMCE, HD, SMB, PC)
  e de ROMs dos emuladores, atualizada enquanto a varredura roda.
- A varredura passa a contar jogos por dispositivo e o log ganha o tempo da varredura e da tela de entrada.

## Capacidades

### Capacidades novas
- `hub-logo`: o símbolo do HUB nas telas e como ele segue as cores do tema.
- `boot-intro`: a tela de entrada do boot, com a contagem por dispositivo e o limite de não atrasar o boot.

### Capacidades modificadas
- nenhuma (`openspec/specs/` está vazio).

## Fora desta mudança

- O tema Sly Cooper continua com a máscara do Sly (`theme_draw_sly_mask`, `src/gfx/splash.c:60-63`): é o emblema
  do tema, não o logo do NULD.
- O selo de texto "NULD & wLE" no cabeçalho (`src/ui/hub.c:415`), os créditos ao NULD em Configurações e o nome do
  tema "NULD" ficam como estão: são créditos e nomes, não o logo.
- O código morto de `splash_draw()` e a fonte `gfx_font_logo` não são apagados nesta mudança.
- Ícone de memory card (icon.sys), site e README não mudam.
- HD e SMB continuam carregando depois do boot (modo Lazy, `src/app.c:52-53`); a intro só diz isso.

## Impacto

- Código: `src/gfx/splash.c`/`.h` (logo), novo `src/ui/intro.c`/`.h`, `src/app.c` (liga e desliga a intro),
  `src/games/scan.c`/`.h` e `src/games/emu_manager.c`/`.h` (contadores), `src/util/i18n.c` (textos), `Makefile`.
- Sem dependência nova. Sem arquivo novo no pacote.
