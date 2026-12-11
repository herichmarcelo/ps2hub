# Testes da 1.0.89 no PC

Feitos em 2026-12-11, no PCSX2 v2.9.192, com o BIOS SCPH-39001, o HUB aberto de uma imagem de pendrive FAT32 e um jogo real
(Battle Stadium D.O.N.) aberto pelo Neutrino. Os trechos abaixo são linhas do log do HUB.

**O que estes testes não provam.** O PCSX2 não emula o MMCE, e o IOP dele não é o do SCPH-90001. O que depende disso está em
"Só o console prova".

## A tela verde

| Nº | Teste | Resultado |
|---|---|---|
| 1 | 1.0.88 com o `ee_core.elf` da 1.0.86, que é a situação de quem copia só o `launcher.elf` | Tela verde parada, 2 de 2 vezes, por 60 s, sem nenhum reinício do IOP. O HUB avisou antes: `ee_core.elf de outra versao em 'mass:/SYS-LOAD/neutrino/neutrino.elf'; os botoes podem travar o jogo` |
| 2 | 1.0.89 com o mesmo arquivo | O HUB trocou o arquivo e voltou 2 de 2 vezes: `era o original, trocado (tinha 38112 bytes, versao 0) (362 ms)` |
| 3 | Voltas normais com o arquivo novo, somando as compilações de teste e a entrega | 16 de 16 nos registros guardados. Foram 15 em 6,0 a 8,6 s, e uma em 14,1 s. Em todas as que têm a linha no log: `Volta do jogo: o IOP reiniciou pelo pedido normal em 97 ms` |

Na volta de 14,1 s, a demora foi dentro do `BOOT.ELF`, depois de o pendrive ser reconhecido. O relógio do próprio `BOOT.ELF`
marcou os mesmos 696 ms das outras. Não se repetiu, e a causa não foi achada.

## Reinício do IOP à força

Cada teste usa uma cópia do `ee_core.elf` estragada de propósito. O HUB e o jogo são os mesmos.

| Nº | O que foi estragado | Resultado |
|---|---|---|
| 4 | A trava original: canal SIF0 desligado antes do reinício | Voltou 6 de 6 vezes, em 11,0 a 12,5 s. Verde por 4 s, depois `A forca: desvio na interrupcao, pronto em 31 ms`. A pilha no log mostra `multitap_man`, que é o programa do jogo que ficou esperando |
| 5 | Um programa do jogo preso no encerramento, com as interrupções desligadas (3 variações) | Voltou 4 de 4 vezes, em 10,5 a 11,6 s: `A forca: memoria do IOP apagada, pronto em 31 ms` |
| 6 | O mesmo, com a segunda tentativa retirada do código | Voltou 3 de 3 vezes, em 10,5 a 12,1 s: `A forca: interrupcoes religadas, pronto em 31 ms` |
| 7 | Nenhuma tentativa pode funcionar | Não voltou, como esperado. Apareceu a tela de texto, com os dados e os 41 programas do IOP. Com o emulador desenhando por programa, ela saiu legível 6 de 6 vezes |

No teste 7, com o emulador desenhando pela placa de vídeo, a tela saiu embaralhada em 5 de 6 vezes, com as cores que dois pontos
brancos de 16 bits viram quando são lidos como um de 32. Nas quatro vezes em que o desenho foi trocado (F9) com a tela já
parada, ela ficou legível sem mudar mais nada. Então a memória de vídeo e os registradores estão certos, e o erro é do
emulador, que reaproveita a tela de 32 bits do jogo.

## Troca do ee_core.elf pelo HUB

Feita com o `launcher.elf` da entrega. Depois de cada teste, o arquivo foi tirado da imagem do pendrive e comparado byte a byte.

| Nº | Arquivo no pendrive | Resultado |
|---|---|---|
| 8 | O da 1.0.88 | Trocado: `atualizado (tinha 40616 bytes, versao 1) (357 ms)` |
| 9 | Da mesma revisão, com um byte diferente | Trocado: `atualizado (tinha 45224 bytes, versao 2) (362 ms)`. Depois o jogo voltou ao HUB em 6,1 s |
| 10 | Nenhum: o arquivo foi apagado | Gravado: `faltava, gravado (tinha -1 bytes, versao 0) (312 ms)` |
| 11 | Pela metade, com 10000 bytes | Trocado: `atualizado (tinha 10000 bytes, versao 0) (326 ms)` |
| 12 | Desconhecido: o original com um byte diferente | Não foi tocado. A tela avisa "Volta ao HUB desligada: copie a pasta SYS-LOAD/neutrino", e os seis botões não fazem nada no jogo |
| 13 | De uma revisão maior que a do HUB | Não foi tocado: `em dia (tinha 45160 bytes, versao 3)`. Os botões ficam ligados |
| 14 | O original, com o pendrive cheio | Não foi tocado: `NAO foi trocado: o cartao nao gravou a copia de teste`. O jogo abre com os botões desligados |
| 15 | O original, com espaço só para a cópia | A gravação final falhou, e o original voltou, igual byte a byte. O jogo abre com os botões desligados |

Em todos eles o jogo abriu, e não sobrou arquivo provisório na pasta.

## Conferência da entrega

| Nº | Teste | Resultado |
|---|---|---|
| 16 | Pacote | `SHA256SUMS.txt` confere. O zip tem os mesmos 124 arquivos da pasta. Da 1.0.88 para cá só mudaram `launcher.elf`, `SYS-LOAD/neutrino/modules/ee_core.elf`, `CHANGELOG.md` e as somas. O `BOOT.ELF` é o mesmo |
| 17 | Os arquivos do pacote são os testados | O pacote foi gerado duas vezes, porque uma frase do `CHANGELOG.md` mudou. `launcher.elf`, `BOOT.ELF` e `ee_core.elf` saíram iguais, byte a byte. Os testes 2 e 8 a 15 usaram esses arquivos, e o teste 4 também foi repetido com eles: voltou em 12,0 s |
| 18 | Passeio pelas telas, 1.0.88 comparada com a 1.0.89 | 22 fotos. Só mudaram o número da versão, o relógio, o tamanho do `launcher.elf` (5,09 para 5,13 MB) e o espaço livre do cartão de teste. Nenhum aviso do vigia e nenhum erro do processador nos logs |

## Só o console prova

- Se o cartão do console ainda tinha o `ee_core.elf` antigo quando a tela ficou verde. O `launcher.log` da 1.0.88 responde: com
  o arquivo antigo, ele traz `ee_core.elf de outra versao em`.
- A troca do arquivo num cartão do MMCE. Na tela aparece "ATUALIZANDO O NEUTRINO...", e o log traz `era o original, trocado`.
- O reinício do IOP à força no SCPH-90001. O log traz `Volta do jogo: o pedido normal de reinicio nao terminou em 4000 ms. A forca`.
- A volta com o BIOS 2.30 e com o `BOOT.ELF` no cartão virtual do MMCE.
- O que já esperava o console na 1.0.88: ver o fim de `docs/testes_1.0.88.md`.
