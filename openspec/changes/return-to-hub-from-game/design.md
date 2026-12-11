# Design

## Context

As provas estão em `docs/sources.md`, "Volta ao HUB durante o jogo", em `docs/testes_1.0.87.md`, testes 1 a 6, e em
`docs/testes_1.0.89.md` e `docs/testes_1.0.90.md`. Os endereços trocados e o motivo de cada um estão em `modules/ee_core_igr/ORIGIN.md`.

## Goals / Non-Goals

**Goals:**
- Voltar do jogo para o HUB sem desligar o console.
- Se algo falhar, parar no menu do PS2 ou numa tela que diga o passo, nunca sem pista.

**Non-Goals:**
- Compilar o Neutrino. O projeto usa o binário do pacote.

## Decisions

### 1. Trocar três instruções do `ee_core.elf` pronto
- **Escolha:** uma cópia do arquivo com três chamadas trocadas e um trecho novo (`exit.c`) numa área livre.
- **Por quê:** o código do Neutrino usado no pacote não está no projeto. O `Makefile` confere o SHA-256 do original.
- **Alternativa descartada: trocar o Neutrino inteiro.** Mudaria a parte que já abre os jogos do usuário.

### 2. Abrir o `BOOT.ELF`, e não o `launcher.elf`
- **Por quê:** o trecho novo só tem os drivers de memory card da BIOS, e o HUB do usuário fica no MMCE. O `BOOT.ELF`
  carrega os drivers de MMCE, USB e MX4SIO e procura o HUB.

### 3. Atualizar o `BOOT.ELF` sozinho
- **Por quê:** o `BOOT.ELF` antigo pode não achar o HUB novo. A gravação levou 1,8 s no PCSX2 e só acontece uma vez por
  versão. Nas outras partidas a conferência levou 4 ms (testes 4 e 36). No console falta medir.
- **Na tela:** a porcentagem gravada e depois "CONFERINDO". No console pode demorar mais, e uma tela parada convida a
  desligar no meio da gravação.
- **Direto, sem arquivo provisório:** no memory card não se renomeia (`docs/sources.md`, "Copiar e gravar arquivos"),
  então o `BOOT.TMP` só gravava tudo duas vezes.

### 4. Trocar o `ee_core.elf` antigo sozinho (1.0.89)
- **Por quê:** até a 1.0.88 o HUB só avisava, e a saída para o menu do PS2 também parava na tela verde. Quem copia só o
  `launcher.elf` ficava sem a correção.
- **Escolha:** o `launcher.elf` leva o arquivo novo (45 KB). Antes de abrir um jogo, o HUB lê o do cartão e troca o
  original, o que falta, o que está pela metade e as revisões até a dele. Uma revisão maior não é tocada.
- **Arquivo desconhecido:** não é trocado, e os botões não são ligados. Sem a correção, apertar os botões trava o console.
- **Cuidado com o cartão:** sem o `ee_core.elf` nenhum jogo abre, e no MMCE não dá para renomear. O HUB grava e confere uma
  cópia ao lado e só depois apaga o antigo. Se a gravação final falhar, põe o antigo de volta (testes 14 e 15 da 1.0.89).

### 5. Botões ainda segurados quando o HUB abre
- **Fato:** os seis botões contêm SELECT (modo seguro no boot) e L2+R2+SELECT (atalho de vídeo). Segurados por 22 s, eles
  trocaram o 720p por 480p, gravaram isso e pularam o MX4SIO (teste 34).
- **Escolha:** com START, L1 ou R1 junto, SELECT não conta como modo seguro nem como atalho (`src/main.c`, `src/app.c`).
- **O que sobra:** quem soltar START, L1 e R1 antes do HUB abrir e continuar com SELECT pede o modo seguro.

### 6. Reiniciar o IOP à força (1.0.89)
- **Por quê:** o reinício normal chama a rotina de encerramento de cada programa que o jogo carregou no IOP, sem limite de
  tempo. Consertar uma trava conhecida não garante que outro jogo, ou o console real, não tenha outra.
- **Escolha:** se em 4 s o IOP novo não deu sinal, o EE copia um trecho pequeno para a memória do IOP e desvia as
  interrupções dele para lá. Esse trecho faz o mesmo que o MODLOAD da Sony faz no fim do reinício, sem chamar os programas
  do jogo. Há mais duas tentativas, para o IOP parado com as interrupções desligadas.
- **4 segundos:** no PCSX2 o reinício normal leva 97 ms. O driver que lê o jogo do MMCE tem esperas de até 2 s.
- **Se nada funcionar:** uma tela de texto com os dados, porque o que deu errado se perde ao desligar o console.
- **Alternativa descartada: só desligar a espera.** O `BOOT.ELF` precisa do IOP funcionando para abrir.

### 7. Anotar a volta no `launcher.log` (1.0.89)
- **Por quê:** o console só mostra uma cor. O `ee_core.elf` deixa uma anotação na memória em `0x81000`, e o HUB a escreve no
  log ao abrir: quanto tempo levou, qual tentativa funcionou e em que programa do jogo o IOP estava parado.

### 8. Mostrar os passos em texto na tela (1.0.90)
- **Por quê:** na 1.0.89 o console parou no verde, com um jogo do MMCE. A cor não diz se o código do HUB estava rodando nem
  há quanto tempo. O verde é do NULD e vem logo depois do pedido de reinício; a primeira cor do HUB só vinha depois dos 4 s
  de espera e da cópia de 2 MB da memória do IOP.
- **Escolha:** a tela de texto abre antes do pedido de reinício (`ps2hub_before_reset`, no lugar do `jal SifStopDma` de
  `SifIopReset`) e fica até o IOP novo ficar pronto. Cada passo tem uma linha, com o tempo correndo. O título mostra a
  revisão do arquivo (`VOLTA R3`), e uma tela verde passa a querer dizer que o arquivo do cartão não é o novo.
- **Alternativa descartada: mais cores.** Uma cor não diz se o tempo está correndo nem o que cada tentativa respondeu.

### 9. Meio segundo e USB desligado antes do pedido (1.0.90)
- **Por quê:** duas suspeitas sem prova para o verde: o IOP no meio de uma leitura do MMCE quando o pedido chega, e o
  controlador de USB que o HUB deixa ligado durante um jogo do MMCE (`docs/sources.md`, "USB ligado no reinício do IOP").
- **Escolha:** com o jogo parado, o HUB espera 0,5 s. Depois, se o controlador estiver funcionando, desliga como o RiptOPL
  faz no fim do jogo, mas pelo EE (`docs/sources.md`, "A saída passo a passo"). O resultado sai no passo 2 e no log.
- **Limite:** são precauções. Se o console voltar com elas, ainda não se sabe qual resolveu.

### 10. Força antes da cópia da memória (1.0.90)
- **Por quê:** a 1.0.89 copiava os 2 MB da memória do IOP antes da primeira tentativa, e a velocidade dessa cópia no
  console não foi medida.
- **Escolha:** a primeira tentativa vem logo depois dos 4 s. A cópia vem depois dela, antes de apagar a memória, com limite
  de 3 s.

### 11. Desligar o PS2 quando nada funciona (1.0.90)
- **Por quê:** parado numa tela, o console fica ligado até alguém ver. Aprovado pelo usuário em 2026-12-11.
- **Escolha:** a tela de dados conta 60 s, para a foto, e manda o comando `0x0F` do CDVD, como o NULD. Se o PS2 não desligar
  em 5 s, a tela pede para desligar pelo botão.

## Risks / Trade-offs

- **[O IOP do SCPH-90001 é feito por outro processador]** O reinício à força não foi testado nele. → Se não funcionar,
  aparece a tela de texto.

- **[BIOS 2.30 do console não foi lido]** Os testes usaram o BIOS de outro modelo. → Se parar, a tela de texto diz o passo.
- **[Desligar o USB no meio de uma leitura do pendrive]** → O HUB espera 0,5 s antes, e o `BOOT.ELF` liga o USB de novo. No
  PCSX2 o HUB voltou pelo pendrive em todas as voltas (testes 2, 5 e 7 da 1.0.90).
- **[O PS2 desliga e leva junto o que deu errado]** → A contagem de 60 s é para a foto. O `launcher.log` não recebe nada,
  porque o HUB não chega a abrir.
- **[Jogo que usa a área de memória escolhida]** → A área fica dentro do espaço do próprio `ee_core`. Dois jogos foram
  testados, em 8 voltas.
