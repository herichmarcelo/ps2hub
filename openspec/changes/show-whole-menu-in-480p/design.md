# Design

## Context

Os motivos estão em `proposal.md` ("Why"). Como o desenho funciona hoje (`src/gfx/gfx.c`):

- Todas as telas usam `gfx_w()` e `gfx_h()` e desenham em pontos. Todo vértice passa por `xyz16_snap`.
- As letras são um atlas de 512 de largura em um único espaço de 512x384 na memória de vídeo, trocado conforme o modo
  (`upload_active_font_atlas`). Letras e ícones são desenhados 1:1, sem filtro.
- Com menos de 600 linhas as telas usam a arrumação compacta; com 880 colunas ou mais, mostram o painel da direita.
- O modo 1080i já usa 960x540. Nas fotos da 1.0.87 nele, as abas cabem e os painéis aparecem.

## Goals / Non-Goals

**Goals:**
- Menu inteiro em 480p, com letra nítida.
- 720p igual ao de hoje.
- O usuário decide na TV dele, sem precisar de outra versão.

**Non-Goals:**
- Igualar a quantidade de linhas do 720p. Para isso a letra teria 4,5 pixels, que já foi reprovada.
- Mudar o sinal de vídeo do 480p.

## Decisions

### 1. Área de 960x540 desenhada em 720x480
- **Conta:** 720/960 = 0,75 e 480/540 = 0,889. A letra de dados tem 8 pontos de largura e fica com 6 pixels exatos.
- **Proporção:** 960x540 é 16:9, a mesma de 1280x720. Numa TV 16:9 as formas ficam como no 720p.
- **Alternativas recusadas:**

| Área | Letra de dados | Motivo |
|---|---|---|
| 1280x720 | 4,5 pixels | reprovada na 1.0.66 à 1.0.70 |
| 1024x576 | 5,6 pixels | não dá pixel inteiro, e sobra pouco a mais que em 960x540 |
| 720x480 rearrumado tela por tela | 9 pixels | não cabe o painel da direita; mexe em todas as telas |

### 2. Letras no tamanho de saída
- Terceiro atlas, gerado por `tools/font_480p.py` a partir das mesmas fontes (Archivo e IBM Plex Mono, licença SIL
  OFL 1.1).
- A largura vem do próprio desenho da fonte: a Archivo tem um eixo de largura. A IBM Plex Mono não tem; o FreeType
  reduz a largura dela na hora de desenhar (`tools/font_480p.py`).

| Letra | Tamanho | Largura média de A a Z e de a a z |
|---|---|---|
| títulos | 24 pixels | 15,69 pixels |
| interface | 16 pixels | 7,92 pixels |
| dados | 13 pixels, traço médio | 6 pixels, sempre |

- **Como foi escolhida:** comparação do mesmo trecho de tela em 720p, 480p atual e 480p novo, ampliado para 1920x1080.
  A comparação é do computador; a prova é na TV (tarefa 6.1).
- O texto é posicionado em pixels de saída, 1 ponto acima do pedido: assim o meio das maiúsculas fica na mesma altura
  que com a letra do 720p, e as caixas desenhadas para ela servem para as duas. `gfx_text_width` devolve pontos, arredondando para cima, para que
  centralizar e alinhar à direita continuem certos.

### 3. Caixas e linhas presas ao pixel
- Retângulos e degradês retos têm as bordas arredondadas para o pixel, com no mínimo 1 pixel. Duas caixas encostadas
  continuam encostadas, porque a borda comum dá o mesmo pixel.
- Sem isso, 1 em cada 4 linhas verticais de 1 ponto sumiria (0,75 pixel).

### 4. Ícones, capas e cantos com filtro
- São imagens prontas em tamanho fixo. Passam a ser desenhadas reduzidas, com filtro suave.
- Fundos de tema são gerados já em 720x480, para não perder o pontilhado que evita faixas de cor.

### 5. Escolha do usuário
- Chave `menu_480p` no `launcher.ini`: 1 = inteiro (padrão), 0 = letra grande.
- **Por quê:** a letra fica menor. Se ela é confortável na TV do usuário, só ele pode dizer.

### 6. Correção das telas
- Cada tela é corrigida pela conta do espaço que tem, não por uma exceção para o 480p. Assim o 1080i e os modos de
  480 linhas também melhoram.
- A cada correção, foto em 480p "Inteiro", 480p "Letra grande", 480i e 720p.

## Risks / Trade-offs

- **Letra pequena na TV:** em 480p cada letra de dados tem 6 pixels de largura, contra 8 no 720p. Por isso existe a
  opção "Letra grande".
- **Mudar o 720p sem querer:** as contas novas só valem com a área de 960x540 ligada. Prova: fotos do 720p comparadas
  com as da 1.0.87, ponto a ponto. Cada diferença tem de ser uma correção listada no CHANGELOG.
- **TV em 4:3:** o menu fica estreito. Com a TV em 16:9 fica na proporção certa.
