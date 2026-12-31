# De onde veio este módulo

`ee_core.elf` é a parte do Neutrino que fica na memória durante o jogo. É ela que vê os seis botões
(L1+L2+R1+R2+START+SELECT) e sai do jogo.

- **Arquivo original:** `SYS-LOAD/neutrino/modules/ee_core.elf` do pacote, versão `v1.8.0-61-g7be8de2`, 38112 bytes,
  SHA-256 `5b15a1bc8ce22a6bde0aa108580385ad25389e19d5e4ba85dae7a1cefc6d26e4`. É o Neutrino com a mudança do NULD que
  lê os botões (`ref_nuld/third_party/neutrino-igr`). Licença: AFL-3.0, a mesma dos dois projetos.
- **O que este módulo faz:** gera uma cópia desse arquivo com três instruções trocadas, o tratador do GSM novo e um
  trecho novo numa área livre. O original não é alterado. A cópia entra no pacote em `SYS-LOAD/neutrino/modules/ee_core.elf`.

| Endereço | Antes | Agora | Motivo |
|---|---|---|---|
| `0x85a84` | `jal SifStopDma` | `jal ps2hub_before_reset` | Desligar esse canal antes de reiniciar o IOP deixava o jogo travado na tela verde (na 1.0.89 aqui havia um `nop`). Desde a 1.0.90, no lugar dele, abre a tela de texto, dá 0,5 s ao IOP e desliga o USB, antes de o pedido sair |
| `0x89e00` | `jal SifIopSync` | `jal ps2hub_iop_sync` | O original esperava o IOP sem limite de tempo. Agora espera 4 s, e depois reinicia o IOP à força |
| `0x89fa4` | `jal LoadExecPS2` | `jal ps2hub_exit` | O carregador da BIOS não abre um programa do memory card |
| `0x88aa8` a `0x89160` | `el2_c_handler` (`gsm_api.c`) | `gsm_access.c` | Com vídeo forçado, o original só entendia `sd` e `ld`. Com outra instrução o jogo parava numa tela piscando |

O `gsm_access.c` vem do NULD 1.6 (`danielnuld/nuld-neutrino`, `7ab7cf8`: `ee/ee_core/src/gsm_api.c` e
`ee/ee_core/include/gsm_decode.h`, AFL-3.0). Diferença nossa: com uma instrução que nem ele entende, o GSM se desliga até a
próxima troca de modo de vídeo e o jogo continua, em vez de parar. Só roda com `-gsm=`. Teste: `tools/gsm_teste/rodar.sh`.

O trecho novo fica em `0x90ec0`, antes da pilha do ee_core:

- **`restart.c`** prepara o pedido de reinício (`ps2hub_before_reset`), espera o IOP e, se ele não reiniciar, faz isso à
  força (`ps2hub_iop_sync`). Anota o que aconteceu em `0x81000` (`src/games/igr_report.h`), e o HUB escreve essa anotação no
  `launcher.log`.
- **`screen.c`** é a tela de texto: os passos da saída, com o tempo de cada um, e, quando nem à força funciona, os dados da
  falha e o desligamento do PS2 depois de 60 s.
- **`hub.h`** tem o relógio e as funções comuns aos três arquivos.
- **`exit.c`** limpa o que o jogo deixou no kernel, carrega os drivers de memory card da BIOS, lê `mc0:/BOOT/BOOT.ELF` e
  abre. Se não conseguir, vai para o menu do PS2.

As provas e os testes estão em `docs/sources.md` ("Volta ao HUB durante o jogo"), `docs/testes_1.0.87.md` e
`docs/testes_1.0.89.md` e `docs/testes_1.0.90.md`.

## Se o Neutrino do pacote for trocado

Os endereços valem só para o arquivo acima. O `Makefile` confere o SHA-256 e para com erro se ele for outro. Nesse
caso é preciso achar de novo os endereços de `link.ld` e de `core.S`.

## Como o HUB troca o arquivo do cartão

O `launcher.elf` leva o `ee_core.elf` novo dentro dele. Antes de abrir um jogo, `src/games/igr.c` lê o arquivo do cartão e
procura o texto `PS2HUB-IGR1 rN`, em que N é a revisão:

- o original, um arquivo que falta ou está pela metade, e uma revisão igual ou menor com outro conteúdo são trocados;
- uma revisão maior e um arquivo desconhecido não são tocados. Com o desconhecido, os botões ficam desligados.

**Ao mudar este módulo, aumente o `rN` de `exit.c` (hoje `r5`).** O `PS2HUB-IGR1` não muda, porque o HUB 1.0.87 e o 1.0.88 procuram esse
texto.

## O que a tela mostra durante a volta (desde a 1.0.90)

Azul, magenta, verde, amarelo e branco são do código do NULD (`igr.c`, linhas 58 a 60). Cada cor apaga a imagem e pinta
só o fundo.

Depois do magenta abre a tela de texto, com o título `PS2 HUB  SAINDO DO JOGO  VOLTA R5`. Cada passo ganha uma linha, e ao
lado dela corre o tempo dele, enquanto o código do HUB estiver rodando. Na volta normal são cinco passos, e a tela dura
uns 0,6 s. O verde do NULD passa rápido demais para ser visto, e a tela de texto volta logo depois dele. No reinício à
força os números dos passos mudam, porque cada tentativa ganha uma linha; por isso a tabela usa os nomes.

| Tela parada em | Quer dizer |
|---|---|
| azul ou magenta | travou no código do NULD, antes do HUB |
| `PEDE O REINICIO DO IOP` sem `ENVIADO` | o pedido de reinício não saiu, e o NULD fica repetindo o envio. Nesse passo o tempo não corre |
| qualquer outro passo, com o tempo parado | o EE parou dentro desse passo. Nos outros passos o tempo só para se o próprio EE parar |
| um passo `ESPERA ...` com o tempo correndo | o HUB está esperando o IOP. Cada espera tem limite: 0,5 s antes do pedido, 4 s no pedido normal e 6 s depois da força |
| um passo `A FORCA ...` | a tentativa daquela linha está em andamento |
| verde | o `ee_core.elf` do cartão não é o desta versão, porque a tela de texto não abriu |

Se nada funcionar, aparece a tela com os dados da falha e uma contagem de 60 s. No fim o PS2 recebe o comando de desligar.
Se ele não desligar, a tela pede para desligar pelo botão.
