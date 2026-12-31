# Engenharia do PS2 HUB

Guia técnico para quem quer estudar, corrigir ou continuar o projeto. Descreve o estado da **2.1.5** (30/12/2026).
Quem vai mexer no código com uma IA deve ler também o [`AGENTS.md`](../AGENTS.md).

## 1. Como ler este guia

Toda afirmação de funcionamento traz o nível da prova. Eles não se equivalem:

| Nível | O que significa |
|---|---|
| **Console** | Funcionou em um PS2 de verdade, por relato do usuário ou por log trazido do aparelho |
| **PCSX2** | Funcionou no emulador, que **não simula** MMCE, MX4SIO nem as paradas de hardware do EE |
| **PC** | Passou em um teste que compila o código do HUB para Linux ou o exercita fora do PS2 |
| **Suspeita** | Explicação provável, sem prova |

O console de teste é **um só**: SCPH-90001 (BIOS 2.30), sem HD, com o HUB no MMCE, um pendrive e um MX4SIO.
"Console" aqui quer dizer esse aparelho, não todos os modelos.

## 2. O que funciona

| Recurso | Prova | Observação |
|---|---|---|
| Menu em 480i, com o console em RGB ou YPbPr | Console | 480p e 720p saem só em YPbPr |
| Pendrive, MMCE e MX4SIO ligados juntos | Console (log) | O MX4SIO foi achado em cerca de 1,6 s e listou 46 jogos, com o MMCE ativo. O log não prova a abertura de um jogo dele |
| Jogos de PS2 pelo Neutrino | Console | Um título conhecido, The Thing, não abriu |
| Volta ao HUB pelos seis botões | Console | A volta chegou ao HUB; os jogos do MX4SIO não reapareceram depois dela (seção 5.3) |
| Controle USB (dongle `20BC:5500`) | Console | No menu, no Metal Slug pelo OPL e em jogo da rede |
| Listar jogos da rede (SMB2) | Console (log) | Conectou e leu o código do jogo |
| Abrir jogo da rede pelo OPL | Console | Funcionou com o controle USB na 2.0.5-teste. O Top Gun (europeu) deu tela preta |
| Mega Drive, com o jogo no MMCE | Console | Aladdin e Alex Kidd, copiados antes para outra unidade |
| WonderSwan | Console, por relato | Com o núcleo oficial de 29/12/2026 (seção 5.6) |
| Atualização pela internet | Console | Da linha 2.0 para a 2.0.6 |
| Servidor FTP | Console (log) | Usado para trazer os logs do PS2 |
| HUB Link (app do celular) | Console | O pareamento funcionou; as demais telas ainda não foram conferidas |
| Jogo da rede pelo Neutrino | PCSX2 | SMB 2.1 com senha e assinatura |
| Neutrino com GSM corrigido | PCSX2 e PC | 83 casos de instrução, nenhum erro |
| Lista de ISOs guardada, para ligar mais rápido | PCSX2 | O ganho no console não foi medido |
| Ember 0.81 | PCSX2 | Com a versão antiga, deu tela preta no console |
| Capas dos emuladores | PCSX2 e PC | |
| Conquistas (RetroAchievements) | PC | Nunca provadas com um jogo real no PS2 |

O que ainda falha está na seção 8.

## 3. A máquina

Quase todo defeito difícil deste projeto nasceu de esquecer que o PS2 são dois computadores.

- **EE** (MIPS R5900, 32 MB): roda o HUB, a interface, a rede lwIP e os jogos.
- **IOP** (MIPS R3000, 2 MB): roda os drivers `.irx`: USB, memory card, SIO2, disco e placa de rede.
- **SIF**: liga os dois por DMA. O canal **SIF0** traz dados do IOP para o EE, e o **SIF1** leva do EE para o IOP. Os RPCs
  (`fileXio`, `libpad`, `audsrv`) andam por cima dele.
- **GS**: desenha e gera o sinal de vídeo. A maioria dos registradores é só de escrita: o log registra o que foi escrito.
- **SIO2**: barramento serial **compartilhado** por controles, memory cards, MMCE e MX4SIO.

Consequências práticas:

1. Reiniciar o IOP apaga todos os drivers. Quem abre outro programa precisa decidir se reinicia, e o programa aberto
   precisa trazer os próprios drivers.
2. Um RPC sem resposta trava a thread do EE para sempre. Por isso existe o vigia (`src/util/watchdog.c`).
3. O USB escreve na memória do IOP por conta própria (HCCA). Se o IOP reinicia com ele ligado, essa escrita cai em cima
   do que acabou de ser carregado.
4. `clock_t` tem 32 bits a 1 MHz: contas de tempo longas precisam de `long long`.

## 4. Arquitetura do HUB

```text
FMCB / PS2BBL / wLaunchELF
        |
        v
BOOT.ELF (mc0:)  ->  launcher.elf  --+-->  Neutrino  ->  ee_core (fica na memória com o jogo)
src/boot/            src/main.c      +-->  OPL: RIPTOPL.ELF (unidades) ou OPNPS2LD.ELF (rede)
                                     +-->  núcleo do RetroArch, SNESticle ou PGEN
                                     +-->  Ember ou POPStarter (PS1)
```

| Pasta | O que tem |
|---|---|
| `src/main.c`, `src/app.c` | Ordem de início e laço principal |
| `src/games/` | Lista de jogos, abertura por motor, capas, volta ao HUB, GSM, conquistas |
| `src/irx/` | Carga dos drivers do IOP e trava do SIO2 |
| `src/net/` | Rede, SMB, FTP, HTTP, atualização, HUB Link, proteção do SIF0 |
| `src/gfx/` | Modos de vídeo, desenho direto no GS, temas |
| `src/input/` | Controle original e controle USB |
| `src/media/` | Player HMS |
| `src/fs/` | HD, memory card virtual, instalação do `BOOT.ELF` |
| `src/ui/` | Telas |
| `src/util/` | `launcher.ini`, idiomas, log, vigia |
| `modules/` | Drivers do IOP e peças injetadas em outros programas |
| `tools/` | Testes de PC e ferramentas |

**Início** (`src/main.c`): SIF e `fileXio`, USB, log, `launcher.ini`, controle, vídeo, som, interface. O controle entra antes
do vídeo para que SELECT possa forçar 480i. O MX4SIO entra depois da interface, em segundo plano.

**Tarefas de fundo**: capas, ícones, SMB, FTP e HUB Link têm threads próprias. Antes de abrir qualquer jogo,
`launch_stop_tasks()` (`src/games/launch.c`) encerra todas. Nunca use `TerminateThread` em uma thread que possa estar
dentro do `fileXio`: ela leva a trava global embora e o acesso a arquivos para.

## 5. Implementações

### 5.1 Abrir outro programa

É onde mais se erra. O modo certo depende do que o programa espera receber:

| Caminho | Reinicia o IOP? | Uso |
|---|---|---|
| `run_loader()` (`src/loader.c`) | Não | Neutrino, Ember, POPStarter e emuladores |
| `LoadELFFromFile()` do PS2SDK | Sim | OPL, que carrega os próprios drivers |

- `run_loader` recebe em `argv[0]` o arquivo a carregar e em `argv[1]` em diante os argumentos do programa.
- As strings são copiadas para `0x8A000`, porque o carregador limpa a memória a partir de `0x100000`.
- Chamar `sceSifExitRpc()` antes de `LoadELFFromFile` trava.
- `LoadExecPS2` com caminho `mc0:` não abre: o `EELOAD` da ROM não carrega os drivers do memory card.

**O contrato de cada programa:**

| Programa | O que espera |
|---|---|
| Neutrino | `-bsd=`, `-dvd=`, `-gsm=`... Até 255 letras somadas e arquivo em até 64 pedaços |
| `OPNPS2LD.ELF` | `<iso> <código> <CD ou DVD> smb`; rede e senha no `conf_network.cfg`, nunca nos argumentos |
| Núcleo do RetroArch | `argv[1]` = caminho puro do jogo |
| SNESticle, PGEN | `argv[1]` = `rom=<caminho>`, mais um `autoload.txt` |
| Ember | `argv[0]` = caminho do `ember.elf`, que define a pasta-base; `argv[1]` = `<pasta>/<arquivo>` dentro de `games/` |
| POPStarter | O nome em `argv[0]` (`XX.<jogo>.ELF`); os jogos ficam em `mass:/POPS/` |

### 5.2 SIO2: MMCE e MX4SIO no mesmo console

- **Problema:** os dois drivers usam o mesmo barramento. Com travas diferentes, um interrompe o outro no meio de uma
  transferência.
- **Causa:** o `mmceman` troca as funções da tabela 1.2 do `sio2man`; o `mx4sio_bd` original usava as da 2.7.
- **Solução:** o driver do HUB (`modules/mx4sio_bd`) usa a trava 1.2, funções 46 e 50. O MMCE carrega primeiro.
- **No EE:** todo acesso a caminho do SIO2 passa por `sio2_lock()`. Ela **não é recursiva**: pegar duas vezes trava.
  Use `sio2_path_uses_bus()` para saber se o caminho precisa dela.
- **Prova:** console, por log: as três unidades abertas ao mesmo tempo.
- **Limite:** no OPL o MX4SIO e o controle USB não convivem; o HUB desliga o controle e avisa.

### 5.3 Volta ao HUB pelos seis botões

- **Problema:** com o Neutrino original a volta parava em uma tela verde (PCSX2, 5 a 6 em cada 6 vezes).
- **Causa:** `SifIopReset` desliga o SIF0 antes de pedir o reinício; um RPC pendente nunca termina. Depois disso, abrir
  o HUB por `mc0:` também falharia, pelo motivo da seção 5.1.
- **Solução:** `modules/ee_core_igr` acrescenta um segmento ao `ee_core.elf` e troca três chamadas (`0x85a84`,
  `0x89e00`, `0x89fa4`). Ele desliga o USB, reinicia o IOP com limite de tempo, tem um plano B à força e mostra o
  andamento na TV.
- **Entrega:** o `launcher.elf` leva a peça dentro dele e troca a do cartão se for antiga (`src/games/igr.c`, marca
  `PS2HUB-IGR1 rN`, hoje r5). Só mexe em arquivo que reconhece.
- **Diagnóstico:** o `ee_core` deixa um recado em `0x81000` (`src/games/igr_report.h`), e o HUB o escreve no log.
- **Limite:** depois da volta, o cartão do MX4SIO pode não reaparecer. Ele não perde a energia e pode ficar preso no
  meio de uma leitura. O driver agora manda `CMD12` (`tools/mx4sio_teste`: 0 de 1000 antes, 1000 de 1000 depois), mas
  **ninguém confirmou isso no console**.

### 5.4 GSM: forçar o modo de vídeo do jogo

O GSM não aumenta a resolução em que o jogo desenha. Ele muda como a imagem pronta sai para a TV.

- **Como funciona:** um breakpoint de hardware do EE (COP0 24, BPC) para o jogo quando ele escreve nos registradores de
  vídeo do GS. Um tratador de nível 2 lê a instrução que parou, troca o valor e deixa o jogo seguir.
- **Problema:** o tratador do Neutrino só conhecia `sd` e `ld`. Com qualquer outra, o jogo parava em uma tela piscando.
- **Solução** (ideia e base do NULD 1.6): `modules/ee_core_igr/gsm_access.c` e `gsm_decode.h` entendem todas as leituras e
  gravações de 8 a 128 bits e os desvios. Se aparecer algo desconhecido, desligam o breakpoint e o jogo segue sem GSM.
- **Alcance:** mora no `ee_core.elf`, e não no carregador, então vale para pendrive, MX4SIO, MMCE e rede.
- **No OPL:** `gsm_opl_mode()` traduz a mesma escolha para o número de modo dele. O OPL não descobre sozinho se o jogo é
  europeu: isso sai do código do disco.
- **Prova:** `tools/gsm_teste` roda no PCSX2: 83 certos, 0 errados; o código antigo travou no `sw`. O PCSX2 não simula
  o breakpoint, então **o caminho completo só o console prova**.

### 5.5 Jogos da rede

**Pelo OPL** (`src/games/opl_smb.c`): o HUB grava o `conf_network.cfg` e abre o `OPNPS2LD.ELF`. Detalhes em
[`OPL_SMB_LAUNCHER.md`](OPL_SMB_LAUNCHER.md).

**Pelo Neutrino** (`src/games/neutrino.c`): o Neutrino de sempre recebe um carregador ao lado, `neutrino-smb.elf`, e quatro
drivers do NULD. O HUB grava o `config/bsd-smb.toml`. O cliente fala SMB 2.1 com assinatura, exigida pelo Windows 11 24H2.
Vão para o OPL, com aviso: `.zso`, SMB1, servidor por nome, caminho longo e controle USB com perfil.

Regras que valem para os dois:

- Conferir se o PC responde **antes** de sair do HUB. Depois disso, qualquer falha é tela preta.
- **Não repetir um login recusado**: o Windows bloqueia a conta.
- As senhas ficam em texto nesses arquivos, porque os motores só leem assim. Elas nunca vão para o log.

O Neutrino novo do NULD 1.6 foi testado inteiro e **não abriu ISOs no console**. Saiu do pacote; ficaram só os drivers.

### 5.6 Emuladores pelos núcleos do RetroArch

Aqui o HUB é a tela, e o núcleo (`*_libretro_ps2.elf`) é só o motor. Mega Drive usa `picodrive`, e WonderSwan,
`mednafen_wswan`.

- **Problema:** no PCSX2 o jogo abria; no console, o núcleo caía no menu "Load Core".
- **Causa:** ao abrir, o RetroArch reinicia o IOP e carrega só memory card, USB, MX4SIO, CD e HD. Ele não tem o
  driver do **MMCE** nem rede. Os jogos do console de teste estavam no MMCE.
- **Solução** (`src/games/emu_manager.c`):
  1. `motor_can_read()` diz se aquele motor lê aquela unidade.
  2. Se não lê, `stage_rom()` copia o jogo para `SYS-LOAD/hub_tmp`, em um pendrive, MX4SIO ou HD. A pasta guarda um jogo
     por vez.
  3. `motor_home()` monta um `argv[0]` em uma unidade que o núcleo enxerga.
  4. O jogo vai puro em `argv[1]`, e o núcleo abre direto nele.
- **Mega Drive, console:** Aladdin e Alex Kidd abriram com o jogo no MMCE.
- **WonderSwan, console:** com o núcleo antigo, o HUB copiou o jogo e a tela ficou preta. Com o núcleo de 29/12/2026, o jogo
  abriu (relato do usuário em 30/12/2026).
- **WonderSwan, PCSX2:** One Piece (8 MB) abriu com três versões do núcleo, com 32 MB de memória, também a partir de
  `hub_tmp`. A imagem levou de **11 a 22 segundos** para aparecer: tela preta nesse tempo não é travamento.
- **Limite:** o jogo no MMCE ou na rede exige outra unidade com espaço livre. Ler direto do MMCE pede pôr o `mmceman`
  dentro do núcleo e recompilá-lo.

#### O que foi feito no núcleo do WonderSwan

**O núcleo não foi modificado nem recompilado.** Ele foi trocado pela compilação oficial mais nova do RetroArch para PS2.

| | Antigo (tela preta) | Novo (abriu) |
|---|---|---|
| Arquivo | `mednafen_wswan_libretro_ps2.elf` | o mesmo nome |
| Tamanho | 1.959.668 bytes | 2.652.644 bytes |
| Origem | desconhecida; não está mais no site oficial | [compilações diárias do RetroArch](https://buildbot.libretro.com/nightly/playstation/ps2/latest/), 29/12/2026 |
| SHA-256 | não foi guardado | `0be0bfd3647f09370113044f57d7d31ec01111444d8245ff54a798594fa9c804` |

Como se chegou à troca:

1. O log mostrou que o núcleo e o jogo estavam no MMCE, que o RetroArch não lê. O HUB passou a copiar o jogo e a entregar o
   caminho em `argv[1]`. Isso resolveu o Mega Drive, mas o WonderSwan ainda dava tela preta.
2. Suspeita de falta de memória: o One Piece, de 8 MB, abriu no PCSX2 com os mesmos 32 MB. A suspeita perdeu força.
3. Suspeita da cópia: o jogo também abriu no PCSX2 a partir de `hub_tmp`. O caminho do HUB estava certo.
4. Sobrou a versão do núcleo. Três versões oficiais abriram no PCSX2: 1.22.2, 17/12/2026 e 29/12/2026.
5. O usuário trocou o arquivo no console pelo de 29/12/2026, e o jogo abriu.

**O que isso prova:** a troca do núcleo foi a última mudança antes de funcionar, então o antigo é a causa provável. Não se sabe
qual era o defeito dele, porque ele não foi testado no PCSX2 nem comparado por dentro.

**Para repetir:** guarde uma cópia do arquivo antigo, copie o novo para `SYS-LOAD/wonderswan/` e confira o SHA-256. O site oficial
troca as compilações todo dia: uma mais nova terá outro SHA-256 e não é a que foi testada. O núcleo não vai no pacote do HUB.

### 5.7 SNES: como o SNESticle abre o jogo pelo argumento

O SNESticle original abre sempre na lista de arquivos. O do pacote tem código nosso (`mainloop_launch.cpp`) que recebe o
caminho do jogo e abre direto nele. O patch completo está em [`modules/snesticle_patches`](../modules/snesticle_patches/LEIAME.md).

```text
HUB        monta  argv[0] = mass0:/SYS-LOAD/snesticle/SNESticleRevive v1.1.1.elf
                  argv[1] = rom=mass0:/EMULADORES/SNES/jogo.sfc
           grava o mesmo caminho em autoload.txt (reserva)
           desliga rede, som e controle, e chama o loader
SNESticle  main()                   guarda o caminho; ainda não abre nada
           MainLoopInit()           liga o vídeo e os drivers
           MainLoopLaunchResolve()  liga a unidade do jogo e espera até 5 s
           abre o jogo; se falhar, mostra o motivo e volta para a lista
```

**No HUB** (`src/games/emu_manager.c`):

1. `mass:/` vira `mass0:/`, o nome que o SNESticle usa.
2. O SNESticle lê pendrive, MX4SIO e MMCE. Se o jogo está no HD ou na rede, o HUB copia antes para `SYS-LOAD/hub_tmp`.
3. O loader consome o primeiro argumento. Por isso o HUB manda três, e o SNESticle recebe dois.

**No SNESticle:**

1. Ele procura `rom=` em **todos** os argumentos, porque alguns programas não mandam o próprio nome em `argv[0]`. Um caminho
   sem `rom=` também serve, se tiver unidade (`mass0:`) e não terminar em `.elf`.
2. Sem argumento, ele lê a primeira linha do `autoload.txt` e apaga o arquivo. Se o argumento chegou, o `autoload.txt` não é
   lido e fica na pasta. Aberto depois sem argumento, o SNESticle ainda vai abrir aquele jogo uma vez.
3. O jogo só abre depois do vídeo e dos drivers. Abrir dentro de `main()` seria cedo demais: a unidade ainda não existe.
4. **MMCE:** vem desligado no SNESticle, e divide o barramento SIO2 com o MX4SIO. Para um jogo em `mmce0:`, ele liga o driver
   do MMCE e não liga o do MX4SIO. Vale só para aquela sessão.
5. **L2+R2+START+SELECT** salva e abre `mc0:/BOOT/BOOT.ELF`, que volta ao HUB. Sem esse arquivo, abre o menu do PS2.

| Motor | O que vai em `argv[1]` | Reserva |
|---|---|---|
| SNESticle | `rom=mass0:/pasta/jogo.sfc` | `autoload.txt` |
| Núcleo do RetroArch | `mass0:/pasta/jogo.wsc` | nenhuma |

**Prova:** no PCSX2, o jogo abre pelo HUB. No console, uma versão antiga abria o emulador sem o jogo quando ele estava no MMCE.
A correção está no pacote, mas **ainda falta confirmar no console**. Se falhar, a mensagem na tela e a linha
`Emu: Executando` do `launcher_prev.log` mostram o caminho usado.

### 5.8 PS1

- **Ember 0.81** vai no pacote sem mudança nenhuma, com a licença, que não permite versões modificadas. Os jogos ficam em
  `EMBER/games/<nome>/`, com `.cue` e `.bin`. Ele usa os drivers que o HUB já carregou, por isso o IOP não é reiniciado.
- **POPStarter** precisa dos arquivos da Sony, que o projeto não distribui, e só procura jogos em `mass:/POPS/`.
- **Nenhum dos dois foi confirmado no console.** Plano em
  [`plano_investigacao_ps1_emuladores.md`](plano_investigacao_ps1_emuladores.md).

### 5.9 Controle USB

- **Problema 1:** o dongle era reconhecido, mas o controle não respondia.
- **Causa provável:** ele se apresenta como três interfaces HID, e o driver lia só a primeira. No teste simulado, um
  dongle desses para de enviar quando ninguém lê as outras.
- **Solução:** ler todas (`usbextra.h`). Confirmado no console.
- **Problema 2:** não funcionava no jogo. Havia três causas: o OPL não lia o perfil `.pad`; uma função que devolve 1 em
  sucesso era comparada com 0; e o valor gravado ligava Bluetooth em vez de USB.
- **Solução:** o perfil vai em `CFG/<código>.pad` (unidades) ou em `hub_pad0..2` do `conf_network.cfg` (rede), e o
  `pademu` do OPL o lê.
- **Limite:** o Neutrino não tem essa peça. Dados em
  [`suporte_controles_usb_hid.md`](suporte_controles_usb_hid.md).

### 5.10 SIF0 com a rede ligada

- **Problema:** as respostas de arquivo e controle e os quadros da rede chegam pela mesma interrupção. A rotina de rede do
  PS2SDK religava o canal antes de a outra ler a resposta dela.
- **Solução** (ideia do NULD 1.6): `src/net/sif0_guard.c`, ligado com `--wrap` no `Makefile`. A rotina da rede vai para o fim
  da fila e só religa o canal se ele estiver parado.
- **Prova:** modelo no PC (`tools/sif0_teste`) e PCSX2, onde agiu 29 vezes durante 12 downloads de capa.

### 5.11 Vídeo e adaptadores HDMI

- O menu em 480p, 576p, 720p e 1080i sai em **YPbPr**. Em 480i e 576i segue a escolha do console.
- **Defeito corrigido:** depois de testar um modo HD, a volta para 480i continuava em YPbPr e deixava sem imagem quem usa
  RGB (`ensure_sync_for_mode()`, `src/gfx/gfx.c`).
- Uma opção de RGB em 480p foi testada e deu tela preta no adaptador do usuário. Foi retirada.
- Os dois adaptadores do usuário tremem em 480p, também no RiptOPL. Não é defeito do HUB.
- O modo HD não confirmado com START volta sozinho; ligar segurando SELECT força 480i.

### 5.12 Capas

- Formato próprio `.c16`: cabeçalho de 16 bytes e pixels prontos para o GS, sem descompactar no PS2.
  [`guia_capas_c16.md`](guia_capas_c16.md) tem o formato.
- Emuladores: `src/games/boxart_index.c` baixa a lista de arquivos da pasta do GitHub e casa pelo título, em vez de
  adivinhar o nome.
- Procurar arquivo por arquivo prendia o cartão por segundos. Agora a pasta é lida uma vez: 10 capas ausentes caíram de
  1870 ms para 63 ms no PCSX2.
- **Lição:** a rotina usava 35 KB de variáveis em uma pilha de 32 KB. Isso corrompia a memória vizinha e aparecia como
  queda da **rede**, longe da causa.

### 5.13 Tempo para ligar

No log do console, ligar levava **18 s**, com 78 ISOs no pendrive. Quase metade era abrir cada ISO para ler o código.

- `src/games/iso_cache.c` guarda nome, tamanho, data e código em `jogos_lidos.txt`. Só ISO nova ou trocada é aberta.
- Telas pesadas carregam na primeira vez que são abertas.
- O log traz uma linha `BOOT-TEMPO resumo` com o tempo de cada etapa. **O tempo novo ainda não foi medido no console.**

### 5.14 Atualização pela internet

- A release traz `update.txt`, com nomes, tamanhos e SHA-256, e `update.sig`, assinatura ECDSA P-256 dele.
- O HUB não confere o certificado HTTPS. Por isso nada é instalado sem a assinatura e os hashes conferirem.
- Tudo é baixado ao lado, conferido e só então trocado, com o `launcher.elf` por último. Se algo falha, o anterior volta.
- **Limites:** até 8 arquivos, de até 6 MB. Pastas novas não chegam por aqui: o jogo da rede pelo Neutrino e o Ember 0.81
  exigem o zip. O HUB compara só os números: quem está na `2.1.5-teste` **não** recebe aviso da `2.1.5`.

### 5.15 FTP e HUB Link

- FTP: porta 21, dados em 50000 a 50063, usuário `ps2` e senha sorteada na TV. Só funciona com a tela aberta.
- HUB Link: HTTP na 47989 e descoberta por UDP na 47990. Pareia com o código da TV e depois usa um token.
- Os dois ficam na rede local e não falam com nenhum servidor externo.

## 6. Compilar e testar

```sh
docker build -t ps2hub-builder .
sh scripts/build.sh debug      # ou release; no Windows, scripts/build.ps1
```

A pasta `debug/` não vai para o Git. Para montar um pacote completo, extraia nela o zip da última release: é de lá que o
`Makefile` tira o `ee_core.elf` original e os motores. Sem isso o HUB compila, mas sem a peça da volta do jogo.

| Teste | O que confere |
|---|---|
| `tools/atualizacao/teste.sh` | Assinatura, hashes, troca e volta |
| `tools/capas_teste/rodar.sh` | Casamento dos nomes das capas |
| `tools/ftp_teste/rodar.sh` | Servidor FTP |
| `tools/hublink_teste/rodar.sh` | API do HUB Link |
| `tools/mx4sio_teste/rodar.sh` | Início do cartão SD, inclusive preso |
| `tools/pad_teste/rodar.sh` | Controle USB no menu, no OPL e na rede |
| `tools/ra_teste/rodar.sh` | Conquistas |
| `tools/sif0_teste/rodar.sh` | Proteção do SIF0 |
| `tools/gsm_teste/rodar.sh <pasta>` | Gera um ELF que se testa no PCSX2 |
| `tools/smb_teste/servidor.py` | Servidor SMB com senha e assinatura |

**Diagnóstico no console.** `python tools/pegar_logs.py <IP do PS2>` baixa os logs pelo FTP, sem gravar nada no PS2.

| Arquivo | Para que serve |
|---|---|
| `launcher.log`, `launcher_prev.log` | Sessão atual e anterior |
| `partidas.txt` | O registro de cada jogo aberto; sobrevive a religar o console |
| `vigia.txt` | Retrato das threads quando o HUB para |

O log do HUB termina quando o outro programa assume. Tela preta **depois** dessa linha não é investigada pelo log do HUB.

## 7. Lições

1. **PCSX2 aprovado não é console aprovado.** O caso do MMCE passou em todos os testes do emulador, que nem tem MMCE.
2. **Descubra quem lê a unidade depois da troca de programa.** Foi a causa do Mega Drive e do WonderSwan.
3. **Mude uma coisa por vez e guarde o arquivo anterior.** Vale para núcleo, driver e adaptador de vídeo.
4. **Meça antes de acelerar.** Os 18 s só foram entendidos com o tempo de cada etapa no log.
5. **O sintoma aparece longe da causa.** Estouro de pilha parecia defeito de rede.
6. **Prefira falhar com aviso.** Uma mensagem antes de sair do HUB vale mais que uma tela preta.
7. **Leia o contrato do programa que vai abrir.** Quase todo "não abre" era argumento, pasta ou driver.

## 8. O que falta

**Falhou no console**

| Item | Situação |
|---|---|
| PS1 pelo POPStarter | Não abre os jogos no MMCE. Ele só procura no pendrive |
| Ember | Tela preta com a versão antiga; a 0.81 não foi testada. Causa sem prova |
| Top Gun europeu, pela rede | Tela preta no OPL. Suspeita: o adaptador não aceita o sinal PAL de 576i |
| The Thing pelo Neutrino | Pisca cores e não abre |
| MX4SIO depois da volta do jogo | Correção feita, falta conferir |

**Pronto no código, falta o console:** SNES abrindo direto no jogo, jogo da rede pelo Neutrino, GSM novo, início mais rápido, capas dos emuladores,
player com MMCE e rede, conquistas.

**Não existe ainda:** PS1 no HD e na rede, `.zso` e memory card virtual na rede pelo Neutrino, controle USB no Neutrino,
leitura direta do MMCE pelos núcleos do RetroArch, Bluetooth.

## 9. Licenças e créditos

O HUB é **GPL-3.0**. Partes de fora mantêm a licença delas: NULD (GPL-3.0), OPL e RiptOPL (AFL-3.0), SNESticle Revive (GPL-3.0), PS2SDK (AFL-2.0),
Neutrino e Ember (cada um com a própria, no pacote). O projeto não distribui BIOS, jogos nem arquivos da Sony.

Muito do que funciona veio de estudar o trabalho de outros: **danielnuld** (GSM, SIF0, drivers de rede do Neutrino),
**NathanNeurotic** e **higorhgon** (OPL), **Gageformer** (Ember) e a comunidade **ps2dev / ps2homebrew**.

## 10. Onde continuar lendo

- [`sources.md`](sources.md): a fonte de cada fato técnico.
- [`motores_neutrino_opl.md`](motores_neutrino_opl.md): Neutrino e OPL.
- [`guia_emuladores.md`](guia_emuladores.md): pastas e configuração dos emuladores.
- [`guia_gsm_icones3d_c16.md`](guia_gsm_icones3d_c16.md): opções do GSM.
- [`conquistas.md`](conquistas.md): RetroAchievements.
- [`modules/ee_core_igr/ORIGIN.md`](../modules/ee_core_igr/ORIGIN.md),
  [`modules/mx4sio_bd/ORIGIN.md`](../modules/mx4sio_bd/ORIGIN.md),
  [`modules/opl_patches/LEIAME.md`](../modules/opl_patches/LEIAME.md) e
  [`modules/snesticle_patches/LEIAME.md`](../modules/snesticle_patches/LEIAME.md): origem e mudanças de cada peça.
