# Tasks

## 1. Desenho em 960x540

- [x] 1.1 Área lógica no modo 480p: vértices, recorte (`gfx_scissor`), `gfx_w`/`gfx_h`, com "Ajustar Tela"
- [x] 1.2 Retângulos e degradês presos ao pixel, mínimo de 1 pixel
- [x] 1.3 Ícones, cantos e capas com filtro; fundos de tema no tamanho de saída

## 2. Letra do 480p

- [x] 2.1 `tools/font_480p.py` gera `src/gfx/font_data_480p.c`; larguras médias anotadas no `design.md`
- [x] 2.2 Texto posicionado em pixels de saída e `gfx_text_width` em pontos

## 3. Telas

- [x] 3.1 Início: dicas, selo da resolução e textos do cabeçalho
- [x] 3.2 Meus Jogos: selos, título comprido, lista e janela de opções
- [x] 3.3 Emuladores: subtítulo do cartão e lista de ROMs
- [x] 3.4 Utilidades: VMC Manager, HDD e janelas
- [x] 3.5 Loja, créditos, Multimídia, Editor de Texto e Assistente

## 4. Escolha do usuário

- [x] 4.1 "Menu em 480p" em Configurações, valendo na hora e gravada em `menu_480p`. Só em português, como as outras
  linhas dessa tela

## 5. Teste no PC

Resultados em `docs/testes_1.0.88.md`, pelo número do teste.

- [x] 5.1 Fotos de todas as telas em 480p "Inteiro": nada cortado, coberto ou fora da tela (testes 14 e 19)
- [x] 5.2 480p "Letra grande", 480i e 1080i: nenhuma tela pior que na 1.0.87 (teste 15)
- [x] 5.3 720p comparado ponto a ponto com o da 1.0.87: cada diferença é uma correção conhecida (teste 16)
- [x] 5.4 Trocar de modo e de escolha 10 vezes seguidas, sem travar (teste 17)

## 6. Teste de aprovação no console

- [ ] 6.1 Em 480p "Inteiro", de onde o usuário costuma sentar: ler o nome de um jogo, a descrição de uma opção e o IP
  em Configurações. Se não der para ler, trocar para "Letra grande" e contar qual texto ficou difícil
- [ ] 6.2 Passar por todas as telas do menu em 480p e mandar foto do que ainda ficar cortado

## 7. Defeitos antigos achados nos testes

Já existiam na 1.0.87. Foram corrigidos porque apareciam nas telas e nos temas desta mudança.

- [x] 7.1 Travamento com "•", "—" ou "…" na tela: laço sem fim em `next_glyph`, `src/gfx/gfx.c` (testes 9 a 12)
- [x] 7.2 START nos teclados voltava ao Início e perdia o texto (teste 18)
- [x] 7.3 O VMC Manager mostrava cada cartão virtual duas vezes
- [x] 7.4 O log dizia que o `launcher.ini` foi salvo sem conferir a gravação: `ini_save`, `src/util/ini.c`
- [x] 7.5 Temas Aurora, Sly Cooper e Ocaso: nomes e códigos ilegíveis na lista de jogos; faixa do Sly Cooper em cima do código (teste 19)
- [x] 7.6 720p: título das janelas em cima da borda, e texto da tela de teste em cima da moldura
- [ ] 7.7 No console, em 720p: abrir o HMS Media, e abrir Meus Jogos com o tema Sly Cooper. Eram os dois travamentos
