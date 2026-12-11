# Testes da 1.0.88 no PC

Feitos em 2026-12-10 e 11, no PCSX2 v2.9.192, com o BIOS SCPH-39001 e o HUB aberto de uma imagem de pendrive FAT32. As
fotos são a imagem exata que o HUB manda para o vídeo (720x480 em 480p). Os trechos abaixo são linhas do log do HUB.

**O que estes testes não provam.** O PCSX2 não emula o MMCE nem o MX4SIO, e a imagem dele não passa por uma TV. O que
depende disso está em "Só o console prova".

## Pastas ao lado do HUB: THEMES, PADS e juegos.ini

Para imitar "instalado em outro lugar", o HUB ficou em `mass0:/PS2HUB`, com `THEMES` e `PADS` só nessa pasta.

| Nº | Teste | Resultado |
|---|---|---|
| 1 | HUB em `mass0:/PS2HUB`, com o tema `slycooper` escolhido no `launcher.ini` | 1.0.87: 13 temas, ativo `NULD`, porque ela não acha a pasta. 1.0.88: `4 tema(s) em 'mass0:/PS2HUB/THEMES' (38 ms)`, 16 temas, ativo `Sly Cooper - Master Thief` |
| 2 | HUB na raiz do pendrive, como antes | `4 tema(s) em 'mass0:/THEMES' (37 ms)`, 16 temas, nenhum repetido. São os 13 do programa e 3 novos; o quarto, `aurora`, troca um que já existe |
| 3 | `PADS` em `mass0:/PS2HUB/PADS`, com um perfil | `USB PAD: Carregando perfis de mass0:/PS2HUB/PADS...`, `[046D:C216] 046D_C216.pad carregado` |
| 4 | HUB em `/PS2HUB`, sem `juegos.ini`: mudar uma opção de um jogo, fechar e abrir de novo | Criou `mass0:/PS2HUB/juegos.ini`. Na abertura seguinte a opção estava lá: `GameConfig [SLUS_206.24]: ... gc='0'` |
| 5 | O mesmo com o HUB na raiz | Criou `mass0:/juegos.ini` e leu de novo: `gc='2'` |
| 6 | Os testes 3 e 4 numa cópia do HUB que trata o pendrive como se fosse o MMCE: cada leitura passa pela mesma trava que o HUB usa para o MMCE | O mesmo resultado, sem travar |
| 7 | Nessa cópia, 48 trocas de tema seguidas com as capas carregando | Não travou. O maior fundo (`dragonballz/fondo.png`, 2,8 MB) leva 3,3 s: 1,4 s de leitura e 1,9 s para montar a imagem. A memória em uso parou em 2704 KB e não cresceu |
| 8 | `PS2HUB.TXT` do memory card aponta para a raiz, mas o HUB está em `/PS2HUB` | O `BOOT.ELF` acha sozinho: `iniciado de 'mass0:/PS2HUB/launcher.elf' (MMCE=0) por BOOT.ELF:2440ms` |

O teste 6 imita a trava, e não o MMCE: a velocidade e as respostas do cartão de verdade só aparecem no console.

## O travamento com "•", "—" e "…"

| Nº | Teste | Resultado |
|---|---|---|
| 9 | 1.0.87: Utilidades → HMS Media | Tela parada. O log termina em `HMS: Engine inicializada (libmad + id3tag + vorbis + libmpeg)`, sem nada do vigia. Em quatro retratos a CPU estava no mesmo lugar, `0x0011ad70` |
| 10 | 1.0.87: tema Sly Cooper em 720p, Meus Jogos | Tela parada. O log termina em `Jogos: selecionado 'SLUS 206.24.The Simpsons Hit & Run'` |
| 11 | 1.0.88: os testes 9 e 10 | As duas telas abrem, a música toca e o log continua |
| 12 | 1.0.87: pasta do pendrive com 5 nomes de arquivo com esses caracteres | Não trava. O driver do pendrive entrega nomes curtos, como `RATCHE~1.TXT` |

## Menu em 480p e as outras resoluções

Um passeio passa por 32 telas e tira uma foto de cada uma: Início, Meus Jogos (3 vistas e opções), Emuladores, Arquivos,
Editor de Texto, Loja, Utilidades, HMS Media, Configurações e Assistente. Na 1.0.87 são 29, porque o HMS Media trava.

| Nº | Teste | Resultado |
|---|---|---|
| 13 | 1.0.87 em 480p | Selos embaixo das capas e das listas; janela de opções sem as últimas linhas; nomes sobre os códigos; teclado do editor e VMC Manager fora da tela; descrições sobre os valores; Início sem dicas |
| 14 | 1.0.88 em 480p "Inteiro" | Nas 32 telas, nada cortado, coberto ou fora da tela. As mesmas abas, painéis e dicas do 720p |
| 15 | 1.0.88 em 480p "Letra grande", 480i e 1080i | 32 telas em cada. Nenhuma pior que na 1.0.87. Em 1080i o PCSX2 só mostra a metade de cima |
| 16 | 720p: as 29 fotos das duas versões comparadas ponto a ponto | 9 iguais, fora o relógio e o fundo animado. Nas outras 20, cada diferença é uma correção listada no CHANGELOG |
| 17 | 12 trocas seguidas de modo (480i, 480p, 1080i, 720p) e 10 trocas de "Menu em 480p" | `modo de video N gravado` as 12 vezes, `menu em 480p = ...` as 10, sem travar |
| 18 | START nos teclados de Configurações e do HDD | Confirma o texto e fica na tela: `launcher.ini salvo em mass0:/launcher.ini`. [O] volta ao início |
| 19 | 1.0.88 com os temas da pasta `THEMES`: `slycooper` e `dragonballz` em 480p e em 720p, `ocaso` e `aurora` em 480p | Nada cortado nem fora da tela. Dois defeitos antigos achados e corrigidos: os nomes e os códigos da lista sumiam nas partes claras do fundo (Sly Cooper, Ocaso e Aurora), e a faixa dourada do Sly Cooper passava por cima do código do jogo |
| 20 | 480p com o desenho por software do emulador, ligado com o HUB já aberto | 32 telas, sem travar. Na parte da tela que sai inteira, é a mesma imagem. Uma faixa de 256 pontos à esquerda sai embaralhada, e sai igual na 1.0.87; por que, não foi investigado |

## Regressão com os arquivos da release

Feita em 2026-12-11 com o `launcher.elf` e o `BOOT.ELF` de `Release/1.0.88`, comparados byte a byte com os que estavam na
imagem do pendrive e no memory card do emulador. O teste 27 é a exceção: foi feito com a geração anterior do pacote, que só
difere numa condição da lista de jogos, usada pelo tema Aurora.

| Nº | Teste | Resultado |
|---|---|---|
| 21 | Pacote | `SHA256SUMS.txt` confere. O zip tem os mesmos 124 arquivos da pasta. Da 1.0.87 para cá só mudaram `launcher.elf`, `CHANGELOG.md` e as somas |
| 22 | Jogo real pelo Neutrino (Battle Stadium D.O.N.), sair com os seis botões, 3 vezes | Voltou 3 de 3, em 8, 6 e 8 segundos: `iniciado de 'mass0:/launcher.elf' (MMCE=0) por BOOT.ELF:696ms` (695 ms na segunda) |
| 23 | Copiar um arquivo de 3.528.044 bytes do pendrive para o memory card, e um de 5.225.836 bytes do memory card para o pendrive | Iguais aos originais, byte a byte |
| 24 | Mover um arquivo de 10.800 bytes nos dois sentidos | Igual ao original, byte a byte, e saiu de onde estava |
| 25 | O teste 4 (opção de um jogo), o 7 (48 trocas de tema, agora em 720p) e o 17 (trocas de modo) | Os mesmos resultados |
| 26 | O passeio de 32 telas em 720p, 480p e 480p "Letra grande", e com o tema Aurora em 720p. Em 480p com o Aurora, 27 telas, com o HUB em `/PS2HUB` | 155 fotos, nenhuma linha do vigia. No tema NULD, em 720p e 480p "Inteiro", só mudam o relógio e a animação da música em relação ao teste 27 |
| 27 | O mesmo passeio em 720p, 480p, 480i e 1080i, e em 720p com o tema Sly Cooper | 160 fotos, nenhuma linha do vigia. Em relação às fotos dos testes 14 a 16, só mudam o relógio, a versão e as telas corrigidas depois delas |

## Só o console prova

1. **Temas lidos do MMCE.** Com o HUB no MMCE e a pasta `THEMES` ao lado do `launcher.elf`, o `launcher.log` deve mostrar
   `tema(s) em 'mmce0:/THEMES'`, com o número de temas e o tempo. O mesmo para `PADS` e `juegos.ini`.
2. **A letra do 480p na TV.** Em Configurações → Geral e Idioma, "Menu em 480p" troca entre "Inteiro" e "Letra grande".
3. **Os dois travamentos dos testes 9 e 10**, em 720p: abrir o HMS Media, e abrir Meus Jogos com o tema Sly Cooper.
4. **O que já faltava na 1.0.87:** MMCE e MX4SIO juntos, os seis botões com o BIOS 2.30, Copiar e Mover com o MMCE e o
   MX4SIO, e um jogo de PS1 pelo POPStarter.

Para conferir depois: `launcher.log`, `launcher_prev.log` e `vigia.txt`. Só as duas últimas aberturas ficam guardadas.
