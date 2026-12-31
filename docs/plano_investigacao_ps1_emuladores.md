# Plano de investigação: PS1, Mega Drive e WonderSwan no console

Criado em 2026-12-30, a partir do que o usuário viu no PS2. **Nada foi corrigido ainda.**

- **Fato:** visto no código, num arquivo ou num teste, com o lugar indicado.
- **Suspeita:** ainda sem prova. Cada uma diz o que a provaria.

## O que foi visto

| Item | PCSX2 | Console |
|---|---|---|
| PS1 pelo Ember | já abriu (planilha de 2026-12-12) | trava |
| PS1 pelo POPSTARTER | tela preta (planilha) | o VCD não abre |
| Mega Drive (executável do RetroArch) | sem registro | o jogo não abre direto pelo HUB |
| WonderSwan (executável do RetroArch) | abriu, segundo o usuário | para na tela "Load Core" |

## Pista principal: de onde o jogo é lido

O HUB procura `EMULADORES/` primeiro no cartão do MMCE e só depois no pendrive (`docs/guia_emuladores.md:16`). O PCSX2 não
tem MMCE, então lá tudo vem do pendrive. Isso combina com "funciona no PCSX2 e não no console".

- **Fato:** o RetroArch reinicia o IOP ao abrir e carrega só memory card, USB, MX4SIO, CD e HD. Não há MMCE na lista
  (`frontend/drivers/platform_ps2.c`, `reset_IOP` e `init_drivers`, lido em 2026-12-30).
- **Fato:** o POPSTARTER só procura o jogo em `mass:/POPS/` e `mass:/POPS0/` a `POPS9/` (`docs/sources.md:113`).
- **Fato:** o usuário tem jogos nos quatro lugares: MMCE, MX4SIO, pendrive e rede (SMB) (resposta de 2026-12-30).

- **Pedido do usuário (2026-12-30):** hoje os jogos dele estão no MMCE, mas o HUB deve funcionar com eles em qualquer
  unidade, inclusive no HD interno do PS2 Fat.

### Feito na 2.1.2-teste

A lista das cinco unidades e a abertura do núcleo do RetroArch de qualquer uma (itens 1 e 2 da proposta abaixo).
No PCSX2, com um programa que segue a mesma ordem de drivers do RetroArch, o jogo abriu do pendrive, da rede, do HD com o
executável no pendrive e do HD com o executável no HD. A cópia a partir do MMCE foi imitada com um arquivo do pendrive.
**Falta:** um núcleo de verdade no console, o MMCE e o MX4SIO reais.

### O que o HUB procurava até a 2.1.1-teste (lido no código)

- **Fato:** se existe `EMULADORES/` com algum console no MMCE, o HUB para ali e **ignora o pendrive**
  (`src/games/emu_manager.c`, `emu_manager_init`, `r == 0`). O executável do emulador também vem primeiro do MMCE
  (`resolve_motor_elf`).
- **Fato:** `EMULADORES/` não é procurada no MX4SIO, a não ser que o cartão seja a unidade `mass0:`, nem na rede.
- **Fato:** os arquivos do POPSTARTER não são procurados no MMCE (`src/games/popstarter.c`,
  `find_file_in_candidate_paths`).

Com isso, um jogo que está no MMCE e no pendrive abre sempre pelo MMCE. No RetroArch, é o lugar que não funciona.

### Quem consegue ler de onde

| Motor | Pendrive | MX4SIO | MMCE | Rede (SMB) |
|---|---|---|---|---|
| RetroArch (Mega Drive, WonderSwan) | sim | tem o driver; falta testar pelo HUB | **não** | **não** |
| POPSTARTER | só em `mass:/POPS/` | sem prova | sem prova; o HUB nem procura | tem modo próprio de rede? conferir |
| Ember | sim | o `.cfg` dele cita; falta testar pelo HUB | o `.cfg` dele cita; tela preta na planilha | não aparece no `.cfg` |

### Proposta

1. **Listar os quatro lugares** e mostrar em cada jogo de onde ele vem.
2. **RetroArch, jogo no MMCE ou na rede:** copiar o jogo e o executável para uma pasta temporária no pendrive ou no MX4SIO
   e abrir de lá. São arquivos pequenos. Sem pendrive nem MX4SIO, avisar na tela em vez de abrir o menu do RetroArch.
3. **POPSTARTER:** só oferecer onde ele funciona. Um VCD tem centenas de MB, então não dá para copiar a cada partida.
4. **PS1 em outros lugares:** Ember, depois de resolver a trava dele.

## Fase 0: juntar provas no console (vem antes de tudo)

Primeiro teste, sem mexer no HUB: renomear a pasta `EMULADORES` do cartão MMCE para `EMULADORES_`, e `SYS-LOAD/wonderswan` e
`SYS-LOAD/pgen` do mesmo jeito. Com jogo e executável no pendrive, abrir o WonderSwan. Se abrir direto, a causa está
provada. Depois é só voltar os nomes.

Em seguida, com os nomes de volta, abrir um jogo de cada, um por vez. Depois de cada tentativa, desligar, ligar, entrar no HUB e copiar do pendrive o
`launcher_prev.log`. Uma foto da tela onde parou ajuda.

| Ordem | Jogo | Linhas que interessam |
|---|---|---|
| 1 | WonderSwan | `Emu: Executando ... com argv[1]=...` |
| 2 | Mega Drive | a mesma |
| 3 | PS1 pelo POPSTARTER | bloco `[POPSTARTER DIAGNOSTICO]` |
| 4 | PS1 pelo Ember | bloco `[EMBER LAUNCH DIAGNOSTICO]` |

Anotar também: se o pendrive é FAT32 ou exFAT, e o nome exato do executável em `SYS-LOAD/pgen` e `SYS-LOAD/wonderswan`.

## Fase 1: WonderSwan e Mega Drive (RetroArch)

O alvo é um só: escolher o jogo no HUB e ele abrir direto, sem o menu do RetroArch.

- **Fato:** o RetroArch usa `argv[1]` como o jogo a abrir (`frontend_ps2_get_env`), e o HUB já manda o caminho puro ali.
- **Fato:** no Mega Drive isso só acontece se o nome do executável tiver `_libretro` (`src/games/emu_manager.c:1063`). Com
  outro nome, o HUB manda `rom=<caminho>`, que o RetroArch não entende.

| Suspeita | Como provar | Correção, se for isso |
|---|---|---|
| Jogo ou executável no MMCE | o log mostra `mmce0:`; o mesmo jogo no pendrive abre | abrir a partir do pendrive, ou avisar na tela antes de abrir |
| Executável do Mega Drive renomeado | o log mostra `argv[1]=rom=...` | reconhecer o RetroArch pelo conteúdo do arquivo, não pelo nome |
| O executável é o RetroArch completo, sem núcleo dentro | o menu abre sem núcleo carregado | usar o executável do núcleo (`picodrive_libretro_ps2.elf`) |
| Pendrive demora a responder depois do reinício | repetir com outro pendrive | a definir |

Teste no PCSX2 antes do console: os dois núcleos, com o jogo no pendrive, com e sem `_libretro` no nome.

## Fase 2: POPSTARTER

- **Fato:** o HUB manda a pasta onde o VCD está, por exemplo `mass0:/EMULADORES/PS1/ROMS/XX.jogo.ELF`
  (`src/games/popstarter.c`, passos 3 e 4). O POPSTARTER não olha essa pasta.
- **Fato:** o HUB copia o `POPS_IOX.PAK` para `mass:/POPS/`, mas não o VCD (passo 6b).

| Suspeita | Como provar | Correção, se for isso |
|---|---|---|
| VCD fora de `mass:/POPS/` | o mesmo VCD em `mass:/POPS/` abre pelo HUB | listar e abrir de `mass:/POPS/`, e oferecer mover o VCD para lá |
| Pendrive em exFAT | o mesmo teste num pendrive FAT32 abre | avisar na tela |
| `POPS_IOX.PAK` errado ou ausente | bloco de diagnóstico do log | avisar qual arquivo falta |

Os arquivos da Sony (`POPS.ELF`, `POPS_IOX.PAK`, `IOPRP252.IMG`, BIOS) continuam fora do pacote.

## Fase 3: Ember

- **Fato:** o HUB troca bytes do `ember.elf` em cinco lugares para ele aceitar qualquer pasta (`src/games/ember.c`).
- **Fato:** o Ember abre com os drivers do HUB ainda ligados.
- **Fato:** se falta a `bios.bin`, o HUB anota o erro no log e abre mesmo assim.

| Suspeita | Como provar | Correção, se for isso |
|---|---|---|
| Os drivers do HUB atrapalham os do Ember no MMCE | o mesmo jogo no pendrive abre | abrir pelo `launcher.elf` do próprio Ember, ou reiniciar o IOP antes |
| As trocas de bytes não servem para a versão do arquivo | abrir o `ember.elf` original com o jogo em `games/` | só trocar bytes na versão conhecida |
| BIOS ausente ou recusada | linhas `Ember: bios.bin` do log | parar e avisar na tela |

## Achados de 2026-12-30 (logs do console e testes no PCSX2)

- **Mega Drive travado, provado no log:** a tela esperava a tarefa das capas, que segurava o cartão de 5 a 9 s por vez
  procurando capas que não existem. No PCSX2, dez buscas sem capa caíram de 1870 ms para 63 ms. Falta medir no console.
- **Mega Drive sem capas:** 93 de 211 jogos. As que foram conferidas existem no repositório de capas. **Suspeita:** a
  mesma trava atrapalhava o download.
- **Ember:** o console rodava uma versão antiga com bytes trocados, e o log termina na troca de programa. A causa da tela
  preta não foi provada. A 2.1.4-teste usa o Ember 0.81 original, do jeito que o autor documenta.
- **Top Gun (SLES, 50 Hz):** no PCSX2 abre pelo OPL da rede, com e sem 576p forçado. **Suspeita** no console: o adaptador
  não aceita 576i.
- **WonderSwan:** a causa não foi achada. O One Piece, de 8 MB, abre no PCSX2, com 32 MB de memória como no console, em
  três versões do núcleo: 1.22.2, 17/12/2026 e 29/12/2026. Também abre copiado para `hub_tmp`, como o HUB faz com o MMCE.
  Isso enfraquece a suspeita de falta de memória. O núcleo do console (1959668 bytes) é outra versão, que não está mais
  no site oficial e não foi testada. A tela ficou preta de 11 a 22 s antes da imagem no PCSX2; o tempo do console não
  foi medido. **Próximo teste:** trocar pelo núcleo de 29/12/2026 e esperar 1 minuto.
  **Resultado (30/12/2026):** com o núcleo de 29/12/2026, o jogo abriu no console. Detalhes no
  [guia de engenharia](ENGENHARIA_PS2_HUB.md), seção 5.6.
- **Abrir sem copiar:** o núcleo lê pendrive e MX4SIO. Para MMCE ou SMB seria preciso recompilar os núcleos do RetroArch
  com o driver `mmceman` ou o de rede.

## Ordem sugerida

1. Fase 0, no console: é o que separa as suspeitas.
2. Fase 1, com a lista dos quatro lugares: um só conserto pode resolver dois emuladores.
3. Fase 2: a causa mais provável já está no código.
4. Fase 3: é a mais incerta.

Cada correção é testada no PCSX2 e só conta como pronta depois do console.
