# Proposal

## Why

Em 480p (720x480) o menu aparece grande demais e incompleto. Em 720p (1280x720) aparece inteiro.

**Fatos (fotos da 1.0.87 no PCSX2, 2026-12-10, em 480p):**
- **Configurações:** 4 linhas por vez, abas cortadas em "Credi…", sem o painel da direita. O estado da rede (IP, SMB)
  não aparece em lugar nenhum.
- **Utilidades:** abas cortadas em "VMC Mana…", 4 de 5 ferramentas, sem o painel da direita.
- **VMC Manager:** a lista da direita fica fora da tela, e a da esquerda passa por cima do rodapé.
- **Meus Jogos:** na janela de opções, a linha "Corrigir buffer overrun" sai da caixa e "Buscar Capa" fica fora da
  tela. Os selos do jogo (ID, DVD, USB) ficam atrás da primeira linha.
- **Início:** as dicas dos botões não aparecem.
- **Loja:** o logotipo fica por cima do subtítulo.

**Por que acontece (código):**
- Desde a 1.0.71 o 480p usa letras próprias, desenhadas 1:1, numa área de 720x480 (`src/gfx/gfx.c`,
  `is_sd_font_mode`). A letra fica legível, mas a tela tem só 37% da área de
  1280x720.
- O painel da direita só existe com 880 pontos de largura ou mais (`src/ui/settings.c`, `src/ui/utilities.c`,
  `has_det`).
- Algumas telas usam posições fixas de 1280x720 (`src/ui/utilities.c`, VMC Manager e HDD; `src/ui/hub.c`, dicas em
  y=652).

**Por que não basta encolher a tela de 720p:** já foi assim da 1.0.66 à 1.0.70. A letra ficou com 4,5 pixels de
largura em 480p e ilegível (`RELATORIO-VIDEO-PS2.md`, `RELATORIO-LEGIBILIDADE.md`, `RELATORIO-FONTES-SD.md`).

**Pedido do usuário (2026-12-10):** o menu inteiro em 480p, como em 1280x720, sem ficar grande demais para a tela.

## What Changes

- **Área maior em 480p:** as telas passam a ser montadas em 960x540 pontos e desenhadas em 720x480 pixels. É a mesma
  arrumação que o 1080i já usa, e a mesma proporção do 720p. Cabem as abas todas, o painel da direita e mais linhas.
- **Letra nova para o 480p:** feita no tamanho exato de saída, estreita e nítida. Não é a letra do 720p encolhida.
- **Escolha em Configurações:** "Menu em 480p", com "Inteiro" (padrão) e "Letra grande" (como era até a 1.0.87). Vale
  na hora.
- **Telas que não cabiam nem em 960x540:** VMC Manager, HDD, janela de opções do jogo, selos do jogo, dicas do
  Início, logotipo da Loja.
- **720p:** a arrumação é a mesma. Só mudam as telas que tinham defeito, listadas no `CHANGELOG.md`.

**Fora desta mudança:**
- 480i, 576i, 576p e VGA continuam com a letra de hoje. As correções das telas valem para eles quando a tela é a
  mesma.
- O modo 1080i no PCSX2 mostra só a metade de cima da imagem. Não foi investigado.

## Capabilities

### New Capabilities
- `menu-480p`: como o menu cabe na tela de 720x480.

### Modified Capabilities
Nenhuma (`openspec/specs` ainda não tem specs).

## Impact

- `src/gfx/gfx.c` e `gfx.h`: área lógica, letra nova, recorte e cantos.
- `src/gfx/font_data_480p.c` (novo, gerado por `tools/font_480p.py`) e `Makefile`. O `launcher.elf` inteiro
  cresceu 106 KB, de 5.225.836 para 5.334.572 bytes, da 1.0.87 para a 1.0.88.
- `src/gfx/theme.c`: fundos desenhados no tamanho de saída.
- `src/ui/`: telas citadas acima. `src/util/ini.c`: chave `menu_480p`.
