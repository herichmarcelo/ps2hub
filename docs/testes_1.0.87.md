# Testes da 1.0.87 no PC

Feitos em 2026-12-10, no PCSX2 v2.9.192, com o BIOS SCPH-39001 (`ROMVER=0160AC20020207`), o HUB aberto de uma
imagem de pendrive FAT32 e um memory card virtual no slot 1. Os trechos abaixo são das linhas do log do emulador.

**O que estes testes não provam.** O PCSX2 não emula o MX4SIO e não respondeu como MMCE, e o BIOS é de outro modelo
(o console do usuário é um SCPH-90001, BIOS 2.30). O que depende disso está em "Só o console prova".

**Sonda** é um programa feito para o teste. Ele fica no lugar do programa verdadeiro, escreve os argumentos que
recebeu e confere se o IOP responde.

## Volta ao HUB pelos seis botões (L1+L2+R1+R2+START+SELECT)

| Nº | Teste | Resultado |
|---|---|---|
| 1 | Mega Man X8, 2 voltas seguidas; Battle Stadium D.O.N., 6 voltas seguidas. HUB → jogo → botões → HUB | 8 de 8 voltas, em 6,0 a 8,1 s. `BOOT: iniciado de 'mass0:/launcher.elf' (MMCE=0) por BOOT.ELF:696ms` |
| 2 | Battle Stadium D.O.N. com o `ee_core.elf` original (o da 1.0.86) | 5 de 6 tentativas pararam na tela verde |
| 3 | Primeira partida depois de trocar de versão | `mc0:/BOOT/BOOT.ELF atualizado, PS2HUB.TXT gravado=46 de 46 (mass:/launcher.elf) (1807 ms)` |
| 4 | Partidas seguintes | `mc0:/BOOT/BOOT.ELF e PS2HUB.TXT em dia (mass:/launcher.elf) (4 ms)` |
| 5 | Sem memory card no slot 1 | O jogo abre com `-igrexit=rom0:OSDSYS` e os botões levam ao menu do PS2 |
| 6 | Pasta `SYS-LOAD/neutrino` antiga no pendrive | O HUB avisa na tela: "Copie a pasta SYS-LOAD/neutrino para poder voltar ao HUB". `ee_core.elf de outra versao em '...'; os botoes podem travar o jogo` |
| 33 | Os arquivos da `Release/1.0.87` (conferidos byte a byte na imagem de teste): 3 voltas seguidas, Battle Stadium D.O.N. | 3 de 3 voltas, as duas últimas em 8,1 s. O `BOOT.ELF` gravado no memory card ficou igual ao do pacote |
| 34 | Em 720p, segurar os seis botões por 22 s, até depois de o HUB abrir | Antes da correção: `SELECT pressionado -> forcando modo seguro`, 480i, e 3 s depois `atalho de emergencia -> 480p`, gravado como confirmado. Depois: `botoes da volta do jogo ainda segurados`, o HUB fica em 720p, e o menu responde ao soltar |
| 35 | Depois da correção: só SELECT ao ligar; os seis por 4 s no menu; L2+R2+SELECT por 2,6 s | SELECT: 480i e MX4SIO pulado, como antes. Os seis: nada muda. L2+R2+SELECT: 480p, como antes |
| 36 | Primeira partida com o memory card sem o `BOOT.ELF`, e mais 2 voltas | A tela mostra de "GRAVANDO NO MEMORY CARD... 16%" a "96%", depois "CONFERINDO O MEMORY CARD..." e "INICIANDO COM NEUTRINO...". Levou 1,8 s. Antes eram 3,5 s, porque o arquivo era gravado duas vezes. 3 de 3 voltas, em 6,1 s |

## Os sete caminhos que abrem um jogo ou programa

Em todos, a tarefa de capas estava trabalhando na hora de abrir. Os tempos são dos arquivos da `Release/1.0.87`, menos o
do teste 9, que usou uma cópia só de teste.

| Nº | Caminho | Espera pelas tarefas | O que o programa recebeu |
|---|---|---|---|
| 7 | Neutrino (jogos de verdade, teste 1) | ver o log | o jogo abriu |
| 8 | OPL | 60 ms | `argv[0]` e `argv[1]` = `mass:/SYS-LOAD/opl/OPNPS2LD.ELF`. **Na 1.0.86 travou** na tela "INICIANDO COM OPL..." |
| 9 | OPL pela rede | 50 ms | `argv[1]=SLUS_201.07.Jogo numero 01.iso`, `argv[2]=SLUS_201.07`, `argv[3]=DVD`, `argv[4]=smb` |
| 10 | POPStarter | 40 ms | só `argv[0]=mass:/EMULADORES/PS1/ROMS/XX.Outro.ELF`. Na 1.0.86 esse nome ia em `argv[1]` |
| 11 | Ember | 40 ms | igual à 1.0.86: `argv[1]=mass:/EMULADORES/PS1/ROMS/Disco.cue` |
| 12 | Emulador de SNES | 40 ms | igual à 1.0.86: `argv[1]=rom=mass0:/EMULADORES/SNES/ROMS/Teste SNES.sfc` |
| 13 | `.ELF` pela tela Arquivos | 50 ms | `argv[0]` e `argv[1]` = `mass0:/SONDA.ELF` |

- O teste 9 não usou servidor SMB. Foi uma cópia de teste do HUB que entra nesse caminho com um jogo do pendrive: prova
  a abertura e os argumentos, não a rede.
- Teste 14, `.ELF` inválido: `falha ao carregar ELF 'mass0:/INVALIDO.ELF' (ret=-11)`, aviso na tela por 2,5 s,
  `o programa nao abriu; tarefas de fundo religadas`. Voltando a Meus Jogos, as capas carregaram de novo.
- Teste 15, o HUB aberto pela própria tela Arquivos: 3 de 3 na 1.0.86 e 3 de 3 na 1.0.87.
- Teste 16, POPStarter verdadeiro (MD5 `3871750564c984a816fb86f54fae905f`), sem jogo de PS1 instalado:
  - com o nome em `argv[1]` (como na 1.0.86), carregou o DEV9 (modo HDD) e desistiu;
  - com o nome em `argv[0]` (1.0.87), carregou o driver de USB, abriu `mass:/POPS/POPS_IOX.PAK`,
    `mass:/POPS/POPS.PAK`, `mass:/POPS/POPS.ELF` e procurou `Outro.VCD` em `mass:/POPS/` e em `mass:/POPS0/` até
    `mass:/POPS9/`. Não procurou em `EMULADORES/PS1/ROMS`.

## Modo de vídeo

| Nº | Teste | Resultado |
|---|---|---|
| 17 | `launcher.ini` antigo com 720p | Abre em 720p sem pergunta |
| 18 | Em 720p, escolher 480p e não responder | `modo de video 2 sem resposta -> voltando para o modo 0`, depois de 30 s. O arquivo não muda |
| 19 | Escolher 480p e apertar START | `modo de video 2 confirmado pelo usuario`. Ao reiniciar: `modo de video 2 ja confirmado` |
| 20 | Voltar para 720p com START e reiniciar 2 vezes | Abre em 720p as duas vezes, sem pergunta |
| 21 | Em 720p, escolher 1080i e apertar [O] | `modo de video 1 recusado -> voltando para o modo 0` |
| 22 | `launcher.ini` da 1.0.86 com 1080i sem confirmação | Volta para Auto (480i), como rede de segurança |
| 31 | Em 720p, L2+R2+SELECT por 0,8 s e depois por 2,6 s | O toque curto não muda nada. O longo: `atalho de emergencia -> 480p (modo anterior 0)`, e o boot seguinte abre em 480p sem pergunta |

## Jogo em muitos pedaços

| Nº | Teste | Resultado |
|---|---|---|
| 23 | ISO em 60 pedaços e VMC em 1 | O HUB conta 60, o Neutrino também (`file[0] fragments: start=0, count=60`), e o jogo roda |
| 24 | ISO em 65 pedaços, e outro em 190 | `jogo recusado, 65 pedacos (limite 64)` e `jogo recusado, 190 pedacos (limite 64)`, com aviso na tela |
| 25 | ISO em 60 e VMC em 5 pedaços | `jogo recusado, 60 + 5 pedacos (limite 64)`, com aviso na tela |
| 32 | Na 1.0.86, o Battle Stadium D.O.N. regravado em 190 pedaços (em 1 pedaço ele abre) | O Neutrino escreve `Too many fragments (190)`, desiste, e o console cai no menu do PS2 sem explicar |

## Copiar e Mover na tela Arquivos

"Igual" quer dizer comparado byte a byte com o original, fora do emulador.

| Nº | Teste | Resultado |
|---|---|---|
| 37 | Na 1.0.86, do pendrive para o memory card: copiar `TESTE.TXT` (10800 bytes) e mover `TESTE2.TXT` (13000 bytes) | Os dois chegaram com 0 byte, e nem a tela nem o log acusaram falha na cópia. O `TESTE2.TXT` sumiu do pendrive: **o arquivo se perdeu** |
| 38 | Na 1.0.87, o mesmo, com 5 arquivos de 11 KB a 5 MB | Todos iguais. Os movidos saíram do pendrive |
| 39 | Pasta de save com subpasta: do memory card para o pendrive, e de volta para o cartão | Igual nas duas vezes. A pasta movida saiu da origem |
| 40 | Entre dois pendrives (`mass0:` e `mass1:`): mover 2 arquivos, copiar e mover a pasta `SYS-LOAD` (72 arquivos em 3 pastas) | Iguais e no pendrive certo, mesmo com uma pasta de mesmo nome nos dois |
| 41 | Mover para um cartão em que o arquivo não cabe (60 MB, e depois 5 MB com a versão final) | `erro ao gravar dados no destino!`, e na tela "1 ITEM(NS) NAO MOVIDO(S). O ORIGINAL CONTINUA NO LUGAR." O pedaço gravado foi apagado, e o original ficou igual |
| 42 | Copiar com os dois lados na mesma pasta | Na 1.0.86, o `TESTE.TXT` passou de 10800 para 0 byte, sem aviso. Na 1.0.87: "O destino e a propria origem ou fica dentro dela.", e o arquivo não mudou |
| 43 | Copiar 5 MB, 15 s, com o `launcher.log` no pendrive | O vigia não acusou parada |
| 44 | Excluir 3 e 4 itens marcados no memory card | Saíram só os marcados |
| 46 | Cópia só de teste que trata o pendrive como se fosse o MMCE: gravar por cima de um arquivo maior, e copiar 5 MB | Iguais. Isto prova o código do HUB, e não o cartão MMCE |
| 47 | Nomes compridos para o memory card: 32 letras e 41 letras | Com 32, igual. Com 41, o cartão cortava o nome e ficavam arquivos soltos nele. Agora o HUB não grava e avisa "No memory card o nome vai ate 32 letras." Os originais ficaram |
| 48 | Duas cópias só de teste em que a leitura da pasta de origem para no 2º de 4 arquivos, sem dar erro | Sem a conferência da quantidade, Mover apagou os 4, e 2 se perderam. Com ela: "A pasta nao foi lida inteira", e os 4 ficaram |
| 49 | A tela Arquivos em 480 linhas, onde cabem 71 letras de largura | Os avisos de Copiar e Mover cabem inteiros. Um nome comprido termina em "..." antes do tamanho; antes ele cobria o tamanho e saía do painel |
| 50 | Mover um arquivo de 60 MB do pendrive para um cartão virtual de 64 MB quase vazio | Igual, em 170 s. O vigia não acusou parada |
| 51 | Os arquivos da `Release/1.0.87`: copiar 5 MB e mover um save de nome com 32 letras, do pendrive para o memory card | Iguais. O save movido saiu do pendrive |

## MMCE e MX4SIO juntos

Nenhum cartão foi lido aqui. Estes testes provam só que os dois drivers entram juntos, usam a mesma trava e não param
o menu. O HUB pula os dois no PCSX2 quando existe a pasta `host:`; com ela desligada no emulador, ele os carrega.

| Nº | Teste | Resultado |
|---|---|---|
| 26 | HUB sem modificação: aba MMC e depois aba MX4 em Arquivos. Leitura da memória do IOP | O driver do MX4SIO guardou `mmceman+0x25c` (pegar) e `mmceman+0x28c` (soltar). Na tabela 2.7, a que o driver original usa, continua a trava antiga (`sio2man+0x6dc`). Depois o driver parou esperando o chip, que o PCSX2 não emula; a 1.0.86 para no mesmo laço |
| 27 | Cópia em que só essa espera tem limite de voltas. Os dois drivers carregados, 50 s usando as abas de Arquivos | O controle respondeu, o memory card foi lido (5 itens) e o vigia não apontou travamento |
| 28 | A mesma cópia, sem cartão no MX4SIO | Cada busca ocupa 0,16 s a cada 1,15 s, e um toque de 0,12 s no direcional se perdeu. Depois de 15 buscas, uma a cada 5,15 s |
| 29 | MX4SIO carregado primeiro, depois a aba MMC | `MMCE: o MX4SIO entrou primeiro nesta sessao`, e na tela "Para usar o MMCE junto com o MX4SIO, abra o HUB pelo MMCE" |
| 30 | A cópia do teste 27: abrir o Battle Stadium D.O.N. do pendrive com os dois drivers carregados e voltar pelos seis botões | 3 de 3 voltas |
| 45 | HUB sem modificação e sem a pasta `host:`, ligado 5 vezes seguidas. O driver para sempre no PCSX2 (teste 26), então isto imita um console que trava na carga do MX4SIO | Travou nas duas primeiras, com a tela do vigia. Nas três seguintes: `duas tentativas seguidas sem resultado`, e o HUB abriu |

## Só o console prova

- MX4SIO e MMCE ligados juntos: achar o cartão SD, listar os jogos, abrir um jogo do MX4SIO, usar o menu por alguns
  minutos sem travar.
- A volta pelos seis botões com o BIOS 2.30, o memory card virtual do MMCE e o jogo carregado do MMCE.
- Copiar e Mover com o MMCE e com o MX4SIO.
- Um jogo de PS1 de verdade pelo POPStarter.
- A imagem em 720p no adaptador HDMI.
