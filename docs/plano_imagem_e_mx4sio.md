# Plano: imagem pelo adaptador HDMI e MX4SIO na volta do jogo (2026-12-29)

Console do usuário: SCPH-90001; sd2psXtd caseiro (Raspberry Pi Pico, tela e 2 botões) como memory card e MMCE, com 3
jogos; MX4SIO interno com cartão SD; controle Bluetooth por ESP32 soldado dentro; adaptador HDMI Bitfunx; TV de LED.
Relato: só 480i, tela distorcida, pisca às vezes; ao voltar de um jogo do MX4SIO, os jogos dele não aparecem.

## O que já se sabe
| Ponto | Fonte | Estado |
|---|---|---|
| O fabricante lista só 480i, 480p e 576i como entrada, e a saída acompanha a do PS2: o adaptador não converte | anúncios e manual da Bitfunx (lidos pelo resultado da busca; a página do manual recusou a leitura) | provável |
| Em 720p a imagem apagou em menos de 60 s, com o HUB vivo | `openspec/changes/fix-720p-signal-loss/design.md` | fato |
| O usuário já relatou o 480p como estável neste console | o mesmo design, D3 | relato |
| O 480i desenha 640x448 pontos: 31% da área do 720p. O 480p tem o menu inteiro (960x540 pontos) e letra própria | `src/gfx/gfx.c`, `s_gfx_modes` e `MENU480_MODE` | fato |
| SELECT apertado sozinho na abertura troca para 480i, grava a troca e pula o MX4SIO | `src/main.c` | fato |
| Na volta do jogo o SELECT ficou por último e causou os dois sintomas | falta o `launcher.log` | suspeita |
| Piscar em 480i vem do sinal entrelaçado convertido pela TV | combina com o 480i; não medido | suspeita |

## Passos
1. **Só teste:** pacote 1.0.91-teste de 18:37; no menu, segurar L2+R2+SELECT por 2 s (vai para 480p e grava). Chave do
   adaptador em YPbPr. TV em 16:9 e "Just Scan"/"Tela cheia". Trazer foto e `launcher.log`.
2. **Só teste:** voltar 3 vezes de um jogo do MX4SIO. Ver se a imagem continua em 480p e se os jogos aparecem.
3. **Código, se o 480p for aprovado:** 480p como modo recomendado e aviso no 720p/1080i ("muitos adaptadores HDMI não aceitam").
4. **Código:** 480i com o menu inteiro (os mesmos 960x540 pontos) e linhas finas mais grossas, para tremer menos.
5. **Código, se a imagem ficar esticada:** opção de proporção da TV, 16:9 ou 4:3.
6. **Se o 480p também piscar:** testar outro cabo HDMI e o mesmo jogo sem o HUB, para separar adaptador de programa.

## Capas distorcidas em 480i (2026-12-29, corrigido no código)
O usuário comparou com o OPL no mesmo adaptador: lá as capas saem bem. Causas no HUB:
- **Largura:** em 640x448 numa TV 16:9 cada ponto é 24% mais largo que alto, e as capas eram desenhadas como se fosse
  quadrado. `gfx_fit_image()` corrige capas, molduras e loja. Opção "Formato da TV" (`tv_wide`, padrão 16:9).
- **Redução:** o GS encolhia a capa pulando pontos (256 para uns 70 na grade). Agora `cover_shrink()` faz uma cópia no
  tamanho exato da saída, pela média de todos os pontos (até 2 por quadro, 32 guardadas).
- **Capas baixadas ou convertidas pelo HUB:** também eram reduzidas pulando pontos (`cover.c`). As já gravadas em
  `COVER/` continuam como estão até serem baixadas de novo.
- **Cores (16 bits no HUB, 24 no OPL):** na simulação quase não mudou a imagem; ficou como está.

Conferido no PCSX2 em 480i, 480p e 720p, com o pacote antigo ao lado em 480i. Falta a TV do usuário. Textos e painéis em
480i continuam esticados: isso é o passo 4.
