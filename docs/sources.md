# Registro de fontes do PS2 HUB

Status: **V** verificado · **E** estimativa · **D** decisão nossa · **X** retirado.

Regra do projeto (`openspec/config.yaml`): proposta, design e tarefas só usam um fato citando uma linha daqui,
um `arquivo:linha` ou uma linha de log. Estimativa fica marcada com **E**. Quando um teste desmente uma linha,
ela não é apagada: vira **X** com o motivo e a data.

Abreviações:
- `logs do console` = `mass0:/launcher.log` e `mass0:/launcher_prev.log` trazidos pelo usuário (versões 1.0.78 a 1.0.86).
- `foto vigia 1.0.83` = foto da tela de texto do vigia em t=248 s, no travamento ao abrir jogo da 1.0.83.
- `NULD` = pasta `ref_nuld/` (só referência).
- Linhas de código do PS2 HUB citadas aqui são da árvore de 2026-12-09, antes da 1.0.85. As seções da 1.0.87 citam o
  nome da função, porque os números mudam.
- `teste N` = linha N das tabelas de `docs/testes_1.0.87.md` (PCSX2, 2026-12-10).
- `teste 88-N` = linha N das tabelas de `docs/testes_1.0.88.md` (PCSX2, 2026-12-10 e 11).
- `86a` e `86b` = `launcher_prev.log` e `launcher.log` da 1.0.86 no console, lidos em 2026-12-10.
- `RiptOPL` = repositório NathanNeurotic/RiptOPL, commit `bf43b04b5c30ed67f88faf475f826d6650081a4e` (só referência).

## Console de teste

| Fato | Fonte | St |
|---|---|---|
| SCPH-90001 com adaptador HDMI; MMCE (SD2PSX) no slot 1, MX4SIO interno no slot 2, pendrive USB em `mass0:` | relato do usuário | V |
| O HUB inicia de `mmce0:/launcher.elf` | logs do console | V |
| BIOS 2.30, `ROMVER=0230AC20080220` | 86b:24 | V |
| As capas do usuário ficam em `mmce0:/COVER/<SERIAL>.c16` e `_s.c16` (ex.: `SLES-50472`); há uma imagem antiga em `mmce0:/covers/SLES-55605.jpg` | logs do console (`.c16 carregado direto do cache ... mmce0:/COVER/SLES-50472_s.c16`; `Capa carregada com sucesso ... mmce0:/covers/SLES-55605.jpg`) | V |

## Travas e tarefas no EE

| Fato | Fonte | St |
|---|---|---|
| Todo `fileXioOpen` faz `WaitSema(trava)` → `WaitSema(conclusão)` → `sceSifCallRpc` → `SignalSema(trava)`: uma trava global serializa todo acesso a arquivo feito pelo EE | desmontagem do `launcher.elf` 1.0.83 (objdump) | V |
| Tarefa derrubada (`TerminateThread`) segurando essa trava congela todo acesso a arquivo seguinte, inclusive o log | foto vigia 1.0.83: t1 em `open mass0:/launcher.log` há 51 s e t7 em `open mass0:/vigia.txt` há 48 s, os dois no sema#28; SIO2 com tid=11 há 69 s e t11 já apagado | V |
| `sio2_lock` é um semáforo simples, não recursivo: a mesma tarefa pegar duas vezes fica presa | `src/irx/irx_loader.c:59-80` | V |
| `sio2_path_uses_bus`: `mmceN:`, `mcN:` e a unidade `mass` do MX4SIO usam o SIO2 | `src/irx/irx_loader.c:83-97` | V |
| No EE, tarefas de mesma prioridade não se revezam sozinhas: uma só cede a vez quando espera (semáforo, arquivo, `usleep`) | comportamento conhecido do kernel do EE; o NULD escreve o mesmo em comentário; falta fonte primária nesta pasta | E |

## Capas no PS2 HUB até a 1.0.84

As linhas `covers_mgr.c:N` desta seção são do arquivo da 1.0.84. A 1.0.85 mudou o arquivo, então os números não
batem com o código novo.

| Fato | Fonte | St |
|---|---|---|
| A busca de imagem (`covers_find_file`) testa até 47 nomes × 6 extensões em cada pasta que existe | `src/games/covers_mgr.c:646`, `:680` | V |
| Fora do modo emulador ela sempre usa a lista de pastas de PS1 (11 pastas por raiz), porque `emu_folder` começa como "POPS" | `covers_mgr.c:664`, `:696-698`, `:819-832` | V |
| Raízes testadas quando o HUB inicia do MMCE: `mmce0:`, `mass:`, `mass0:`, `mass1:`, `mmce1:` (e `smb:` com SMB1) | `covers_mgr.c:108-142` | V |
| Sem achar pelo nome, ela lê a lista inteira de cada pasta (readdir) | `covers_mgr.c:872-918` | V |
| `covers_has_cover` faz essa busca de imagem antes de olhar o `.c16`, mesmo quando a capa já é `.c16` | `covers_mgr.c:976-987` | V |
| A conferência do download chama `covers_has_cover` para cada jogo sem a trava do SIO2 | `covers_mgr.c:2272-2275` | V |
| O carregador da tela pega a trava do SIO2 só pela raiz ativa, mas a busca também abre arquivos em outros dispositivos | `covers_mgr.c:1480-1483` | V |
| Imagem achada (ART, PNG, JPG) é decodificada de novo a cada exibição; só capa baixada vira `.c16` | `covers_mgr.c:1338-1409`, `:1120-1140` | V |
| Ao iniciar, a tarefa principal conta todos os `.c16` (readdir de COVER, covers e EMULADORES/*/COVER) e procura PNGs para migrar | `covers_mgr.c:1517-1518`, `:480-628`; chamado por `games_init` (`src/app.c:58`) | V |
| Tamanhos do `.c16`: 256×368 (`<id>.c16`) e 184×264 (`<id>_s.c16`); cabeçalho de 16 bytes: "C16\0", largura, altura, 0 | `src/gfx/cover.h:3-6`; `covers_mgr.c:1070-1083` | V |
| No modo normal de Meus Jogos todo jogo é `PLATFORM_PS2` (USB/MX4SIO/MMCE, HDD e SMB) | `src/games/scan.c:192`, `:364-365`, `:423-428` | V |
| Jogo de HDD recebe id `HDL_<n>`, que não é serial; o nome da partição fica em `filename` | `scan.c:362-365` | V |
| A chave que a tela usa para pedir a capa tem no máximo 63 caracteres ("ID\|NOME") | `src/ui/games.c:805-840`, `char cover_key[64]` em `:878`, `:975`, `:1060` | V |
| `smb_manager_download_file` abre o arquivo local antes de procurar no servidor; quando o arquivo não existe no SMB, apaga o local e grava um erro no log | `src/net/smb_manager.c:400`, `:423-429` | V |
| A importação de capa do SMB testava até 48 nomes por jogo (2 seriais × 3 pastas × 4 extensões × com/sem `_COV`) | `covers_mgr.c:2412-2483` (1.0.84) | V |
| O log e o vigia não usam `sio2_lock`: gravar log com a trava do SIO2 presa não trava | `grep sio2_lock src/util/log.c src/util/watchdog.c` (nenhum resultado) | V |
| As funções `smb_manager_stream_*` já são usadas pelo HMS Player | `src/media/hms_engine.c:54`, `src/ui/hms.c:256` | V |

## Travamentos observados

| Fato | Fonte | St |
|---|---|---|
| Meus Jogos travou com o download de capas ligado na 1.0.80, 1.0.81 e 1.0.83, sempre durante a conferência de capas | logs do console (1.0.83: última linha `covers_dl: verificar 2/69 SLES_504.72 fim`) | V |
| Com o download desligado desde o boot, uma sessão de cerca de 3 min não travou | logs do console (teste A/B, 1.0.83) | V |
| O travamento ao abrir jogo (1.0.83) veio de derrubar a tarefa de capas no meio de um acesso a arquivo | foto vigia 1.0.83 e o `covers_shutdown` antigo | V |
| Até a 1.0.87, um caractere de 3 bytes na tela ("•", "—", "…", "™") parava o HUB num laço sem fim, dentro de `next_glyph` (`src/gfx/gfx.c`). O código andava no texto por um ponteiro convertido para outro tipo, e o compilador passou a ler sempre o mesmo endereço | quatro retratos do emulador com a CPU em `0x0011ad70`; `launcher.elf` da 1.0.87, instruções de `0x11ad70` a `0x11ad80`; testes 88-9 e 88-10 | V |
| O mesmo laço está em 17 das 19 versões guardadas em `Release/`: 1.0.0, 1.0.41 a 1.0.43 e 1.0.75 a 1.0.87. Não está na 1.0.18 nem na 1.0.40 | a mesma sequência de bytes, procurada em cada `launcher.elf` | V |
| O vigia não acusa esse tipo de travamento no PCSX2: o `launcher.log` só termina. Então um log que termina sem nada do vigia pode ser um laço sem fim, e não falta de energia ou botão de reset | testes 88-9 e 88-10 | V |
| Nomes de arquivo com esses caracteres, num pendrive, não travavam a 1.0.87: o driver entrega o nome curto, como `RATCHE~1.TXT` | teste 88-12 | V |
| Nomes com esses caracteres vindos da rede ou do MMCE travariam a 1.0.87 | não testado | E |

Uma sessão de 3 min sem travar não prova que o download é a causa do travamento em Meus Jogos: é uma suspeita
até a foto da tela do vigia no próximo travamento.

## Medidas da 1.0.85 no console (2026-12-09)

Fontes, com o número da linha: `A` = `launcher_prev.log` (download de capas desligado) e `B` = `launcher.log`
(download ligado); `vigia.txt` do mesmo dia. Os arquivos trazem a data 2026-12-10 porque o relógio do PS2 está
adiantado: o PC ainda marcava 2026-12-09, 20:16, quando eles foram lidos. O tempo da linha `Vida:` é uma contagem de quadros (`src/main.c:108`
passa `dt` fixo de 1/60 s), então ela não mede travadas da tela.

| Fato | Fonte | St |
|---|---|---|
| Conferência de 69 jogos em `mmce0:/COVER`, 1 arquivo por jogo, fora de Meus Jogos: 1982 ms e 2375 ms | A:242, B:300 | V |
| A mesma conferência ao entrar em Meus Jogos, com capas, ícones ou criação de VMC lendo e gravando ao mesmo tempo: 5213, 6145, 6365 e 6593 ms | A:372, A:792, A:923, B:504 | V |
| 15 capas baixadas e gravadas só como `.c16` em `mmce0:/COVER`, sem falha. A 16ª que faltava era a segunda cópia de `SLES_556.05`: 15 arquivos deram capa a 16 jogos (de 51 para 67), e só esse serial está repetido entre os baixados | B:53, B:171, B:300-369, B:504 | V |
| 2 dos 69 jogos seguem sem capa porque estão no cache de falhas. Por eliminação: a conferência só pula um jogo sem capa quando o serial é inválido ou está nesse cache, e os 69 seriais são válidos. O log não diz quais são os 2 | B:31 (5 itens no cache), B:504 (67 com capa, 0 para baixar), linhas `Jogo detectado` e `covers_dl_thread` | V |
| Nenhuma imagem foi convertida nas 7 conferências, e não há aviso de imagem no log: o HUB não conseguiu abrir imagem em nenhum dos 8 lugares para as 16 capas que faltavam, nem `mmce0:/covers/SLES-55605.jpg` | A e B, linhas `conferencia`; `covers_import_image` grava aviso quando abre a imagem e não consegue usar | V |
| Entrar em Meus Jogos com o download ligado rodava a conferência duas vezes: 6145 ms e mais 1603 ms. `games_enter_normal` e `app_goto` pediam uma cada. Corrigido na 1.0.86; falta o teste no console | B:397-404, B:504-507; `src/ui/hub.c:368`; `src/app.c`, `app_goto` | V |
| Nas duas partidas pelo Neutrino o carregador de capas parou em 10 ms e a tarefa de ícones em 50 ms e 20 ms, e as duas chegaram ao `run_loader`. Nenhuma pegou a conferência rodando: ela terminou em A:923 e B:506, antes das partidas em A:940 e B:539, e nenhum dos logs tem a linha `Partida: download de capas` | A:908-947, B:504-546; `covers_shutdown` em `src/games/covers_mgr.c` | V |
| Quatro visitas a Meus Jogos sem travar. A mais longa durou entre 30 e 50 s pela contagem de quadros (entrou entre t=140 e t=150, saiu entre t=180 e t=190) | A:251-683, A:708-881, A:911-947, B:400-546 | V |
| Criar a VMC de 8 MB de um jogo novo deixa a tarefa principal parada por mais de 10 s, gravando em `mass0:/VMC` | `vigia.txt` t=271 s e t=278 s; A:921-926 | V |
| Salvar uma mudança na aba Rede das Configurações deixou a tarefa principal parada 7 s. Aos 3 s da parada ela esperava a gravação de `mc0:/OPL/conf_network.cfg`, que tinha acabado de começar. Daí até a tela voltar passaram 3 s ou mais | `vigia.txt` t=71 s (linha `t1`); B:271-282; `src/games/opl_smb.c:401-402` (1.0.85) | V |
| Na mesma sessão, os outros 18 salvamentos do `launcher.ini` não geraram aviso do vigia, que avisa a partir de 3 s de parada. Só o da aba Rede gravava também os dois `conf_network.cfg` do OPL | B:236, B:297-393; `src/util/watchdog.c:232`; `src/ui/settings.c` (1.0.85) | V |
| Enquanto essa gravação em `mc0:` rodava, a tarefa da rede esperava a trava do fileXio para fechar o `mass0:/launcher.log`: uma gravação lenta segura o acesso a arquivos das outras tarefas | `vigia.txt` t=71 s (linhas `t1` e `t12`) | V |
| `clock_t` tem 32 bits e 1.000.000 por segundo no ps2sdk. Tempos em ms calculados com `* 1000` sem 64 bits dão a volta a cada 4,29 s: é o caso das linhas `Rede:`, `Jogos: ... fim` e da carga dos módulos. Exemplo: 1722 ms no total e 4123 ms só depois do Link UP, o que é impossível | `sizeof(clock_t)` no compilador do projeto; B:285; `src/net/net_manager.c:245-246` | V |
| O modo 720p foi confirmado com START e ficou em uso por cerca de 60 s de quadros, até abrir o jogo. O log não mostra se a TV continuou com imagem | B:387-394, B:508-546 | V |
| O SMB não conectou (`STATUS_INVALID_PARAMETER` e depois `POLLHUP`), então a capa pelo SMB não foi testada | B:235, B:276 | V |

## Abertura de jogos e programas

| Fato | Fonte | St |
|---|---|---|
| `LoadELFFromFile` (ps2sdk) reinicia o IOP e entrega o caminho do arquivo em `argv[0]`: os argumentos do HUB começam em `argv[1]` | teste 13 (o mesmo caminho chega em `argv[0]` e em `argv[1]`) | V |
| `run_loader` (`src/loader.c`) não reinicia o IOP, e o programa recebe os argumentos como o HUB escreveu, inclusive um `argv[0]` diferente do arquivo | teste 10 | V |
| `sceSifExitRpc()` antes de `LoadELFFromFile` trava a abertura, porque a função ainda lê o arquivo pelo IOP. O motor OPL tinha essa chamada desde a v1.0.0-beta e parava em "INICIANDO COM OPL..." | teste 8; `git show 85a0476:src/games/neutrino.c`, linha 700 | V |
| O POPStarter precisa do nome do jogo em `argv[0]` (`XX.<jogo>.ELF`). Com o nome em `argv[1]` ele entra no modo HDD e desiste | teste 16; o NULD faz igual: `ref_nuld/launcher.c:2488-2502` | V |
| O POPStarter só procura os arquivos dele em `mass:/POPS/` e o jogo em `mass:/POPS/` e `mass:/POPS0/` a `mass:/POPS9/`. O HUB guarda os dois em `SYS-LOAD/pops` e `EMULADORES/PS1/ROMS`, que ele não olha | teste 16 | V |
| O POPStarter lê o pendrive com o driver USBHDFSD, que leu FAT32 no teste. Se ele lê o pendrive exFAT do usuário não foi testado | teste 16 | E |
| O `OPNPS2LD.ELF` do pacote é o lançador de jogos SMB. Um jogo do pendrive com o motor OPL mostra o erro dele e cai no menu do PS2 | `docs/OPL_SMB_LAUNCHER.md:125`; teste com o arquivo do pacote no PCSX2 | V |
| Os sete caminhos param as tarefas de fundo antes de abrir, em 10 a 60 ms | testes 7 a 13, linhas `Partida (...)` | V |
| `stat` de uma pasta que não existe em `mc0:` devolve sucesso no PCSX2: `mc0:/OPL` "existia" num cartão que só tem outras cinco pastas. Para saber se um arquivo existe no memory card, abrir | teste 9, linha `falha ao gravar mc0:/OPL/conf_network.cfg (1 ms)`, e a lista do cartão | V |

## Volta ao HUB durante o jogo

| Fato | Fonte | St |
|---|---|---|
| Quem lê os seis botões é o `ee_core.elf` do Neutrino, na versão do NULD. Ela termina com `LoadExecPS2(IgrExitPath)` | `ref_nuld/third_party/neutrino-igr/igr.c:317` | V |
| `LoadExecPS2` com um caminho `mc0:` não abre: o carregador da BIOS reinicia o IOP e não carrega os drivers de memory card | PCSX2 com o `ee_core.elf` original; desmontagem do EELOAD dos BIOS SCPH-39001 e SCPH-70004 | V |
| A trava na tela verde: `SifIopReset` (ps2sdk) desliga o canal SIF0 do EE antes do reinício, e o `mtapman` do jogo fica esperando uma transferência que não termina. O IOP não reinicia | teste 2; estado das tarefas do IOP na memória do emulador | V |
| Com o canal desligado só depois que o IOP novo começou, o mesmo jogo voltou 6 de 6 vezes | teste 1; `ps2hub_iop_sync`, em `modules/ee_core_igr/restart.c` desde a 1.0.89 | V |
| Depois da cor verde, o `ee_core.elf` original só espera o IOP. Nada mais pode parar ali: `InitTLB` é uma função vazia nesse arquivo, e o resto são cinco instruções sem laço | desmontagem do original: `0x89dc4` a `0x89e0c` e `0x868d8` | V |
| A espera não tem limite de tempo | desmontagem do original, `0x89e00` a `0x89e08` | V |
| `ExecPS2` encerra as outras threads, apaga semáforos e rotinas de interrupção, reinicia GS, INTC e DMAC, e não mexe na memória do usuário | desmontagem do KERNEL do BIOS SCPH-39001 (`0x800057e8`, `0x80004e68`, `0x800021b0`, `0x8000da90`) | V |
| O kernel do BIOS 2.30 do console faz o mesmo | não lido | E |
| O `ee_core.elf` original trava com estes seis botões. O do pacote tem o texto `PS2HUB-IGR1` desde a 1.0.87 | testes 2 e 6 da 1.0.87; teste 1 da 1.0.89 | V |
| Os 18 pacotes guardados em `Release/`, da 1.0.0 à 1.0.86, trazem o `ee_core.elf` original. O primeiro com a correção é o da 1.0.87 | SHA-256 dos arquivos: todos `5b15a1bc...` | V |
| Na 1.0.87 e na 1.0.88, com o arquivo antigo no cartão, o HUB avisava "Copie a pasta SYS-LOAD/neutrino para poder voltar ao HUB", mas deixava os botões ligados. Apertar os botões parava na tela verde, 2 de 2 vezes | teste 1 da 1.0.89; textos do `launcher.elf` dessas versões | V |
| Desde a 1.0.89 o HUB leva o `ee_core.elf` novo dentro dele e troca o antigo. Um arquivo que ele não conhece não é trocado, e os botões ficam desligados | `src/games/igr.c`; testes 2 e 8 a 15 da 1.0.89 | V |
| O HUB e o Neutrino do pacote não mandam o código do jogo para o MMCE, então não trocam o cartão virtual do slot 1 | nenhum `devctl` de MMCE em `src/`; nenhum `mmce0:` nos textos do `neutrino.elf` | V |
| No console, a 1.0.86 já pedia a saída para `mc0:/BOOT/BOOT.ELF`, então havia um `BOOT.ELF` no cartão | 86a:509, 86b:502 | V |
| Por que nada aconteceu no console com os seis botões na 1.0.86 | não provado: o relato não diz o jogo nem o controle | E |
| Depois das versões novas, os seis botões deixaram o console parado na tela verde | relato do usuário em 2026-12-11. As fotos que ele mandou no mesmo dia mostram a 1.0.88 | V |
| O cartão do console ainda tinha o `ee_core.elf` antigo | não provado. Se tinha, o `launcher.log` da 1.0.88 traz `ee_core.elf de outra versao em '...'` | E |

### Reinício do IOP à força (1.0.89)

| Fato | Fonte | St |
|---|---|---|
| O EE alcança a memória do IOP pelo endereço físico `0x1C000000` | o kernel do BIOS SCPH-39001 usa esse caminho (`0x80007508`, `0x8000e4f8`, `0x8000fd00`), e o Linux do PS2 também (`IOP_RAM_BASE`) | V |
| A cada interrupção, o IOP busca o endereço de destino numa tabela em `0x440`, com `lw k0,tabela(k0)`. Trocar a tabela é trocar dados: não depende do cache de instruções | desmontagem do EXCEPMAN do BIOS SCPH-39001: o `lw` em `0x608` e o `li v0,0x440` em `0x44` | V |
| No fim do reinício normal, o MODLOAD zera os registradores por uma tabela da ROM e chama o `IOPBOOT` com (2, 1, 0, 0) | desmontagem do MODLOAD do IOPRP300, `0x2cec` | V |
| O driver que lê o jogo do MMCE (`mmcefhi.irx`) espera até 2 s num dos modos de leitura e não tem limite no outro. Se o console para por causa dele, não se sabe | desmontagem do `mmcefhi.irx` | V |
| Com a trava da tela verde provocada de propósito, o HUB voltou 6 de 6 vezes, 4 s depois da cor verde | teste 4 da 1.0.89 | V |
| O reinício à força funciona no SCPH-90001, em que o IOP é feito por outro processador | não testado. O PCSX2 não imita esse modelo | E |
| Um laço do IOP com as interrupções desligadas e que não lê a memória não sai nem à força no console, porque as instruções ficam no cache. No PCSX2 saiu | raciocínio sobre o cache do R3000; nesse caso aparece a tela de texto | E |

### A saída passo a passo (1.0.90)

| Fato | Fonte | St |
|---|---|---|
| O NULD sai do jogo nesta ordem: cor azul, `SifInitRpc`, magenta, tira os ganchos do kernel, pede o reinício do IOP (`while (!SifIopReset("", 0))`), verde, espera o IOP (`while (!SifIopSync())`), amarelo, `resetspu`, branco e `LoadExecPS2` | `ref_nuld/third_party/neutrino-igr/igr.c:283-317` | V |
| Cada cor do NULD desliga a imagem (`PMODE = 0`) e pinta só o fundo. Por isso a tela de texto da 1.0.90 é ligada de novo no começo da espera pelo IOP | `igr.c:60`; `ps2hub_iop_sync` chama `scr_show` | V |
| No `ee_core.elf` do pacote, `SifIopReset` começa em `0x85a60`, e a única chamada a ela fica em `0x89db4`, no laço do NULD. Em `0x85a84`, antes de montar o pedido, ela chamava `SifStopDma` | desmontagem do original | V |
| Desde a 1.0.90, `0x85a84` chama `ps2hub_before_reset`. Ela roda uma vez só, antes de o pedido sair: abre a tela de texto, espera 0,5 s e desliga o USB | `modules/ee_core_igr/core.S:12`; `restart.c` | V |
| Se o envio do pedido falhar, o NULD repete `SifIopReset` sem limite. A tela fica então no passo 3 sem `ENVIADO`, com o tempo parado | `igr.c:292`; `ENVIADO` só aparece em `ps2hub_iop_sync` | V |
| O controlador de USB do PS2 fica em `0x1F801600`, e o EE chega nele: o NetBSD do PS2 roda no EE e desliga as interrupções do controlador por esse endereço | NetBSD, [`sys/arch/playstation2/dev/ohci_sbus.c`](https://nxr.netbsd.org/xref/src/sys/arch/playstation2/dev/ohci_sbus.c) (`SBUS_OHCI_REGBASE`, `OHCI_INTERRUPT_DISABLE`) | V |
| O NetBSD do PS2 foi feito para os modelos antigos. O mesmo endereço no SCPH-90001 | não provado | E |
| Para parar o controlador, o RiptOPL desliga as interrupções dele, pede o reset (`HcCommandStatus = 1`) e zera `HcControl`, só se ele estiver funcionando (`HcControl & 0xC0` igual a `0x80`). A 1.0.90 faz o mesmo pelo EE | RiptOPL, `modules/iopcore/cdvdman/cdvdman.c:255-270`; `restart.c` | V |
| No PCSX2 o USB estava ligado em todas as voltas, e depois de desligado o `BOOT.ELF` leu o HUB do pendrive | testes 2, 5 e 7 da 1.0.90 | V |
| Com o jogo lido do HD virtual, os dois números de quadro foram iguais: o controlador estava ligado, mas parado. O PCSX2 o tinha derrubado (`ohci_die: DMA error`) quando o jogo abriu | teste 3 da 1.0.90 | V |
| Num jogo do MMCE, no console, o controlador continua funcionando com as listas do HUB durante o jogo | não provado. O passo 2 da tela e a linha `Volta do jogo` do log vão dizer | E |
| A tela de texto aparece na volta normal e dura uns 0,6 s | teste 4 da 1.0.90 | V |
| No SCPH-90001, com jogo do MMCE, a saída parou no passo `4 ESPERA O IOP ENCERRAR O JOGO` com `0.1 S`, depois de `ESTAVA LIGADO 000000BF` no USB e `ENVIADO` no pedido. O PS2 não desligou sozinho depois de 1 minuto. Com jogo do pendrive, a mesma tela | foto e relato do usuário em 2026-12-11 | V |
| Por que o EE para nesse ponto | não achado; tarefa 9 de `openspec/changes/return-to-hub-from-game/tasks.md` | E |
| Desligar o PS2 pelo EE: comando `0x0F` do CDVD, sem parâmetro, em `0xBF402016`. O NULD faz assim e desligou um SCPH-75001 | `igr.c:197-206`; `ref_nuld/docs/phase12-results.md:12-13` | V |
| O mesmo comando, mandado pela tela de falha da 1.0.90, fechou o PCSX2: `sceCdPowerOff called. Shutting down VM.` | teste 8 da 1.0.90 | V |
| O comando desliga o SCPH-90001 | não testado | E |

## USB ligado no reinício do IOP

| Fato | Fonte | St |
|---|---|---|
| Depois do reinício do IOP, o controlador de USB continua ligado com as listas do programa anterior e grava um contador na memória a cada 1 ms. No PCSX2 a gravação caiu em `0x93B80`, dentro do `bdmfs_fatfs`, e trocou `02002025` por `02000F43`: o IOP travou | memória do IOP antes e depois (HCCA em `0x93B00` + `0x80`) | V |
| Carregar o `usbd` primeiro desliga o controlador. Sem isso o HUB novo abriu 0 de 3 vezes pelo `BOOT.ELF`; com isso, 3 de 3 | PCSX2; `usbd_load` em `src/irx/irx_loader.c` | V |
| A BIOS grava `0x07777777` em `0xBF801570` a cada reinício do IOP, o que pode desligar o canal de memória do USB no console | desmontagem do DMACMAN do BIOS SCPH-39001; efeito no console não medido | E |

## Copiar e gravar arquivos

| Fato | Fonte | St |
|---|---|---|
| `fileXioOpen` espera os códigos `FIO_O_*`: ler é 1 e gravar é 2. Os do C (`O_RDONLY`, `O_WRONLY`) valem 0 e 1 | `io_common.h:29-30` do ps2sdk; valores escritos pelo compilador do projeto | V |
| Com o código do C, o pendrive abre e informa o tamanho certo, mas a leitura devolve 0 byte, sem erro | cópia de teste: `origem fd=2 fio=1 total=405524` e `leu 0 de 262144 pedidos` | V |
| Até a 1.0.86, Copiar e Mover usavam os códigos do C e aceitavam a cópia incompleta como certa | teste 37; `copy_single_file` em `src/fs/filer_ops.c`, sem mudança da 1.0.42 à 1.0.86 | V |
| Com o código 0, o driver do MMCE manda ao cartão `0xFF`: ler, gravar, criar, zerar, tudo ligado | desmontagem do `mmceman.irx`, `0x2b64` a `0x2b98` | V |
| O que o cartão MMCE faz ao receber `0xFF` | firmware não lido | E |
| No memory card não se renomeia: o `mcman` embutido se registra no `ioman` antigo, e a resposta é o erro 48, "Operation unsupported by device" | `[W] BootInstaller: rename ... falhou (errno=48)`; `errno.h:117` e `:331` do ps2sdk; nomes dentro do `mcman.irx` | V |
| No MMCE também não: na tabela do driver, renomear aponta para a mesma função de formatar, que só devolve o erro -134 | desmontagem do `mmceman.irx`, tabela em `0x32b4` (posições 2 e 17) e função em `0x19c0` | V |
| O memory card guarda 32 letras do nome. Um nome maior é gravado cortado, e o arquivo não é achado pelo nome inteiro | teste 47; `mcman` embutido, no PCSX2 | V |
| A leitura de uma pasta que para no meio pode não dar erro ao HUB. Mover conta os arquivos antes de apagar | teste 48, com a parada imitada; num dispositivo real não foi vista | E |
| O driver do MMCE informa o tamanho do arquivo pelas duas formas que a cópia usa | a mesma tabela, posições 15 e 22 | V |
| Renomear de um dispositivo para outro é recusado, inclusive de `mass1:` para `mass0:`. Mover vira copiar e apagar | testes 38 a 40, `falha ao renomear (ret=-1)` | V |

## MX4SIO e MMCE no mesmo console

| Fato | Fonte | St |
|---|---|---|
| Até a 1.0.86 quem impedia os dois juntos era o próprio HUB: com o MMCE ativo ele não carregava o driver do MX4SIO | 86a:35 e 86b:35, `[W] MX4SIO: Conflito SIO2 - mmceman ja esta ativo neste boot` | V |
| O driver do MX4SIO usa só a porta 3 (slot 2) | `modules/mx4sio_bd/src/mx4sio.h:35` | V |
| O `mmceman` usa a porta 2 para `mmce0:` (slot 1) e a 3 para `mmce1:` (slot 2) | desmontagem do `mmceman.irx` embutido | V |
| O `sio2man` embutido registra duas tabelas de funções, 2.7 e 1.2. O `mmceman` troca as funções de trava só na 1.2, e as transferências dele pegam só o semáforo dessas funções novas | desmontagem do `sio2man.irx` (`0x428`, `0x460`) e do `mmceman.irx` (`0x0`, `0x310`, `0x8c4`, `0xab4`); teste 26 | V |
| O driver original do MX4SIO pega a trava pela tabela 2.7, que o `mmceman` não troca. Com os dois carregados, em qualquer ordem, cada um teria a sua trava e os dois usariam o barramento ao mesmo tempo | RiptOPL, `modules/mx4sio_bd/src/sio2man_hook.c` (`sio2man_hook_sio2_lock`); teste 26 | V |
| Na 1.0.87 o driver do MX4SIO pega a trava pela tabela 1.2 (funções 46 e 50). Com o `mmceman` carregado antes, é a mesma trava dele, dos controles e dos memory cards | `modules/mx4sio_bd/src/sio2man_hook.c:119-122` e `:300-316`; testes 26 e 27 | V |
| Com o MX4SIO carregado primeiro, a trava que ele guarda é a antiga. Por isso o HUB não carrega o MMCE depois dele e explica na tela | `mmce_ensure_loaded` em `src/irx/irx_loader.c`; teste 29 | V |
| O PCSX2 não emula o MX4SIO: na primeira transferência o driver fica esperando o bit 12 de `0xBF80826C`, que nunca liga. A 1.0.86, com o driver original, para no mesmo laço | registradores do IOP na foto do estado: `mx4sio+0x1a20` na 1.0.87, `mx4sio+0x192c` na 1.0.86 | V |
| Segunda causa: o driver espera 1 s para olhar o cartão pela primeira vez, e o HUB desistia em 0,8 s e não olhava de novo | `modules/mx4sio_bd/src/mx4sio.c:664`; `mx4sio_ensure_loaded` da 1.0.86 | V |
| Depois que o driver do MX4SIO entra, `mc1:` não responde mais até reiniciar: as transferências da porta 3 pelo `sio2man` viram "nada" | `modules/mx4sio_bd/src/sio2man_hook.c:67-76` | V |
| `mmce1:` também não pode ser usado nessa hora: o `mmceman` não passa por essa função e falaria direto com o cartão do MX4SIO. O HUB não toca em `mmce1:` | desmontagem do `mmceman.irx`; `mmce1_allowed` em `src/irx/irx_loader.c` | V |
| O NULD recusa MX4SIO quando abre de um MMCE, citando o README do NHDDL. A documentação do RiptOPL repete que os dois não usam o par | `ref_nuld/sources.c:155-158`; RiptOPL, `docs/NEUTRINO.md:50-52` | V |
| Os dois juntos funcionam no console | a trava agora é a mesma, mas ninguém testou com um cartão de verdade: falta o console | E |
| Sem cartão no MX4SIO, um toque curto de botão pode se perder enquanto o driver procura | teste 28, no PCSX2; a documentação do RiptOPL também relata | V |
| Sem cartão, cada busca segura o barramento cerca de 0,1 s no console | conta feita pelo código do driver, não medida; no PCSX2 deu 0,16 s (teste 28) | E |
| Com o cartão presente o driver só pergunta o estado dele, uma vez por segundo, se ninguém o usou | `modules/mx4sio_bd/src/mx4sio.c`, `sd_detect` | V |
| O driver embutido até a 1.0.86 era o do PS2SDK. O da 1.0.87 parte do driver do RiptOPL, que tem correções de gravação, com duas mudanças do HUB: a trava e o intervalo das buscas sem cartão. Sem essas duas, compilado aqui sai igual ao dele (12305 bytes, SHA-256 `fba47e11...7520f`) | `modules/mx4sio_bd/ORIGIN.md` | V |
| Para jogo no MX4SIO o RiptOPL sempre usa `-qb` no Neutrino | RiptOPL, `src/platform/sysneutrino.cpp:1332` | V |
| `-dvd=mx4sio:DVD/...` chega ao cartão qualquer que seja o número da unidade `massN:` | desmontagem do `bdmfs_fatfs.irx` do Neutrino (`0x718`): ele procura pelo nome do driver | V |

## Modo de vídeo confirmado

| Fato | Fonte | St |
|---|---|---|
| O 720p foi confirmado com START, em seguida a lista passou para 1080i, que não foi confirmado, e o HUB gravou "Auto (SD)" por cima do 720p | 86b:293-302 | V |
| Na sessão anterior o 720p foi escolhido duas vezes e não teve START em 30 s | 86a:237-253 e 86a:276-284 | V |
| Na 1.0.87 as setas só escolhem, [X] aplica e START confirma. Sem resposta, volta ao último modo confirmado, e o arquivo não muda | testes 17 a 22 | V |

## Jogo em muitos pedaços

| Fato | Fonte | St |
|---|---|---|
| O Neutrino aceita no máximo 64 pedaços (fragmentos), somando o ISO e o memory card virtual, em dispositivos de bloco (USB, MX4SIO). No MMCE não há esse limite | `debug/SYS-LOAD/neutrino/README.md:59-62` | V |
| `DVD\The Simpsons Hit & Run.iso` do pendrive está em 190 pedaços; `The Simpsons Hit & Run (BR).iso` está em 1 | tabela de alocação exFAT do pendrive, só leitura, 2026-12-10 | V |
| Outros jogos do mesmo pendrive acima de 64: Driver Parallel Lines 528, Prince of Persia Warrior Within 499, Ben 10 Vilgax 478, Spider-Man Amigo ou Inimigo 471, Driv3r 428, Darkwatch 417, Resident Evil 4 415, Max Payne 283, Medal of Honor European Assault 196, Spartan 193, NFS Most Wanted Black Edition 181, Devil May Cry 3 179, Burnout Dominator 162 | a mesma leitura | V |
| A contagem do HUB é igual à do Neutrino | teste 23 | V |
| Na 1.0.86 um jogo em 190 pedaços não abre: o Neutrino desiste (`Too many fragments (190)`) e o console cai no menu do PS2 | teste 32 | V |

## NULD (referência)

| Fato | Fonte | St |
|---|---|---|
| Capas numa pasta só, `<homedev>/covers/<id>.c16` e `_s.c16` | `ref_nuld/launcher.c:515-517`, `:590-592` | V |
| `homedev` é `mass0:`, ou `mmce0:`/`mmce1:` quando o argv[0] começa com "mmce" | `ref_nuld/launcher.c:132`, `:2582` | V |
| Conferir a capa = 1 `fopen` do `_s.c16` (gravado por último), checando a altura no cabeçalho | `ref_nuld/launcher.c:1137-1145` | V |
| Capa da pasta ART do OPL (`ART/<SLUS_209.46>_COV.jpg\|png`, na raiz do dispositivo do launcher ou do jogo) vira o par `.c16` uma vez, antes de qualquer download | `ref_nuld/launcher.c:1189-1192`; `ref_nuld/docs/release-v1.2.13.md:10-13` | V |
| Importar da ART e baixar rodam em sequência na mesma tarefa, com a tela inicial já aberta | `ref_nuld/launcher.c:1521` | V |
| Ao abrir jogo, pede parada às tarefas e espera até 1,5 s (150 × 10 ms) | `ref_nuld/launcher.c:2465-2468` | V |

## Pastas do HUB: THEMES, PADS e juegos.ini

| Fato | Fonte | St |
|---|---|---|
| Nos 9 logs do console, da 1.0.78 à 1.0.86, o HUB foi aberto de `mmce0:/launcher.elf` e ficou com 13 temas, os que já vêm no programa. Em todos, `Nenhuma pasta PADS/ encontrada` | logs do console; 86a:10, :17 e :27 | V |
| A lista de busca dos temas não tinha `mmce0:` nem a pasta de onde o HUB foi aberto. A dos `PADS` também não | `s_search_roots` de `src/gfx/theme.c` e de `src/input/usb_pad_mgr.c` na 1.0.87 | V |
| O `juegos.ini` só era gravado em `mass:/` ou no PC | `game_config_save` da 1.0.87 | V |
| Com o HUB numa pasta do pendrive, a 1.0.87 também não acha os temas que estão ao lado dele, e a 1.0.88 acha | teste 88-1 | V |
| O MMCE guarda o que o HUB grava: o valor lido de `mmce0:/SYS-CONF/launcher.ini` mudou de uma abertura para outra (modo de vídeo 3, depois 0, depois 6; tema NULD, depois Aurora) | linha `PS2 Launcher & NULD Console Hub v... (video_mode=N)` dos logs da 1.0.78 à 1.0.86 | V |
| Até a 1.0.87, a linha do log que diz que o `launcher.ini` foi salvo não provava a gravação: o HUB a escrevia sem conferir erro. A 1.0.88 confere | `ini_save` em `src/util/ini.c` | V |
| As operações que a busca de temas usa já funcionam no MMCE deste console: listar uma pasta, medir um arquivo e lê-lo inteiro | listar: `Varrendo pasta: mmce0:/DVD` e os jogos achados, nos 9 logs (`src/games/scan.c:142`); medir e ler: log da 1.0.79, linha 396, `Capa carregada com sucesso [256x368, 171614 bytes disco]: mmce0:/covers/SLES-55605.jpg` (`covers_load_c16_dim` em `src/games/covers_mgr.c`) | V |
| O HUB lê `THEMES` do MMCE de verdade | o PCSX2 não emula o MMCE; falta o console | E |
| A pasta `THEMES` do cartão do usuário está em `mmce0:/THEMES` | os logs não dizem | E |

## Menu em 480p

| Fato | Fonte | St |
|---|---|---|
| Da 1.0.66 à 1.0.70 o 480p era o 720p encolhido, com letra de 4,5 pixels de largura, ilegível | `RELATORIO-VIDEO-PS2.md` (1.0.66), `RELATORIO-LEGIBILIDADE.md` (1.0.70), `RELATORIO-FONTES-SD.md` (1.0.71) | V |
| Da 1.0.71 à 1.0.87 o 480p tinha letra própria numa área de 720x480 pontos, 37% da área do 720p. Por isso faltavam abas, linhas e o painel da direita | `is_sd_font_mode` em `src/gfx/gfx.c`; fotos do teste 88-13 | V |
| Na 1.0.88 a área é de 960x540 pontos, desenhada em 720x480 pixels: 0,75 na largura e 0,889 na altura | `cv_on` em `src/gfx/gfx.c` | V |
| Letras da 1.0.88 em 480p, largura média de A a Z e de a a z: 15,69 pixels nos títulos, 7,92 na interface e 6 nos dados. No 720p a letra de dados tem 8 | `src/gfx/font_data_480p.c`, medido pela tabela de avanços | V |
| As letras vêm da Archivo e da IBM Plex Mono, com licença SIL OFL 1.1 | `tools/font_480p.py` | V |
| A letra de 6 pixels é confortável de ler na TV do usuário | só a TV prova; por isso existe a opção "Letra grande" | E |

## Conquistas (RetroAchievements)

Plano em `openspec/changes/add-retroachievements-via-hublink/`. Fatos F1 a F20 do `design.md` de lá, com as provas.

| Fato | Fonte | St |
|---|---|---|
| O cliente faz tudo que fala com o RA (login, decidir o que desbloqueou); o PS2 só diz qual é o jogo e manda a memória | `ref_OPLarg/higorhgon-OPL/docs/RETROACHIEVEMENTS.md`, introdução | V |
| Protocolo do xeRAbora: UDP 18194; RAP1/RAO1 descoberta, RAQ1/RAA1 jogo, RAG1/RAC1 lista de endereços, RAU1 aviso de desbloqueio, RAH1 sinal de vida | https://github.com/hacan359/xerabora/blob/main/protocol/PROTOCOL.md; `ref_nuld/achievements.h:13-28` | V |
| Hash do jogo = MD5 do nome do executável do `SYSTEM.CNF` e dos bytes dele; o do NULD bate com o rcheevos (Black, `8ee64a78...`) | `ref_nuld/achievements.h:4-5`; `ref_nuld/docs/phase16-results.md`, "Hash" | V |
| Hash no console do NULD: 2526 ms para o Black (executável de 3,37 MB); depois fica em cache | `ref_nuld/docs/phase16-results.md`, "Console (2026-10-03)" | V |
| O agente lê os endereços no VBLANK (`ra.c` no ee_core) e manda ao IOP; o `raagent.irx` manda por UDP. Lista e caixa de correio ficam no armazenamento de módulos (Black: lista em `0xafff0`, caixa em `0xb5000`) | `ref_nuld/third_party/neutrino-igr/ra.c:1-88`; `ref_nuld/docs/phase16b-results.md`, "Sizes" | V |
| O agente do NULD lê só endereços diretos (sem cadeias de ponteiro); conjunto com mais de 1216 bytes diretos não cabe | `ra.c:8`; `ref_OPLarg/NathanNeurotic-RiptOPL/docs/RETROACHIEVEMENTS.md:177-182` | V |
| O pacote do HUB tem o `raagent.irx` do NULD v1.2.14 (SHA-256 `bb1244ac...948d`, igual nos dois) e o `neutrino.elf` aceita `-ra=` (texto `ORBIT ra: %s read, %d bytes`) | `Release/1.0.91-teste/SYS-LOAD/neutrino/`, comparado em 2026-12-16 | V |
| O `ee_core.elf` do HUB parte do `ee_core.elf` do NULD v1.2.14 (SHA-256 `5b15a1bc...26e4`, o mesmo do `Makefile` de `modules/ee_core_igr`) | `sha256sum` dos dois arquivos, 2026-12-16 | V |
| O ee_core do NULD v1.2.14 tem o código de leitura das conquistas: em `0x8afb0`-`0x8b084` estão a espera de 600 quadros (`sltiu ...,601`), o acesso sem cache (`lui 0x2000`) e o teste do canal SIF1 (`0x1000c400`), como em `ra.c` | `objdump -d` do arquivo do NULD, 2026-12-16 | V |
| O HUB troca só 3 instruções do ee_core do NULD (`0x85a84`, `0x89e00`, `0x89fa4`); o resto do código, inclusive o das conquistas, fica igual byte a byte | `cmp -l` dos dois arquivos: fora do cabeçalho ELF, só esses 12 bytes mudam até o fim do segmento original | V |
| O trecho novo do HUB fica em `0x90ec0`-`0x93880`. O segmento do NULD vai até `0x90e88` e a pilha do ee_core começa em `0x94000` (4 KB, `SetupThread` em `0x84238`-`0x84268`). Não há choque com o código nem com a lista e a caixa de correio das conquistas | `readelf -l` e `objdump -d` dos dois arquivos, 2026-12-16 | V |
| As conquistas funcionam com o ee_core do HUB num jogo rodando | falta o teste (tarefa 3.3 da mudança) | E |
| Antes de abrir o jogo a rede do menu precisa ser desligada (o netman segue gravando na memória do EE e o jogo não abria) | `ref_nuld/docs/phase16-results.md`, bug 3 | V |
| No lwIP do ps2sdk não há `SO_RCVTIMEO`; o NULD lê com `MSG_DONTWAIT` (0x08) | `ref_nuld/docs/phase16-results.md`, bug 2 | V |
| O NULD gera a cada partida um `ra.toml` com `smap.irx`, `ministack.irx ip=<PS2>` e `raagent.irx srv=<cliente> me=<PS2>`, `load_order = 30` | `ref_nuld/launcher.c:1408-1427` | V |
| O nome do jogo enviado no RAQ1 precisa ser `SLUS_213.76` (sublinhado e ponto), o mesmo que o agente manda | `ref_nuld/docs/phase16b-results.md`, "Found on the way" | V |
| O xeRAbora tem app Android: o mesmo cliente em C, compilado com NDK, sem PC; precisa ficar fora da economia de bateria | https://github.com/hacan359/xerabora/blob/main/android/README.md; `docs/DEVELOPMENT.md` do xeRAbora | V |
| xeRAbora 2.0.0 quebrou a compatibilidade; o RiptOPL usa o agente do NULD com o xeRAbora 2.2.0, sem teste em console | https://github.com/hacan359/xerabora/releases; `RiptOPL/docs/RETROACHIEVEMENTS.md:13,161-185` | V |
| APK do xeRAbora 2.2.0 baixado em `C:\Projects\terceiros\xerabora-v2.2.0\`, SHA-256 `8463f992...1d5c8a`, igual ao `SHA256SUMS` da release | `sha256sum -c`, 2026-12-16 | V |
| O RA não aprovou o par cliente/agente do xeRAbora: todo desbloqueio conta como softcore | https://github.com/hacan359/xerabora/blob/main/docs/HARDCORE.md | V |
| Jogo com conjunto vindo de compartilhamento de rede para de carregar em cerca de um minuto | `ref_OPLarg/higorhgon-OPL/docs/RETROACHIEVEMENTS.md`, "Do not expect a game ... network share" (relato do autor do xeRAbora) | V |
| O xeRAbora 2.2.0 conversa com o agente do NULD v1.2.14 | falta o teste (tarefas 3.3 e 3.4) | E |
| O Wi-Fi do celular recebe um retrato por quadro sem perder muitos | não medido | E |
| Resposta real do xeRAbora 2.2.0 ao RAQ1: `RAA1 OK <bytes> <pedaços> <total> <ganhas> <sem suporte> <título>`, `RAA1 WAIT` ou `RAA1 NO <motivo>`; o `PROTOCOL.md` mostra só os dois primeiros números | `xerabora v2.2.0 client/src/console.c:465-491` | V |
| O cliente pode mandar cada resposta duas vezes (`send_reply_both`), e o RAA1 não diz de qual jogo é; o HUB esvazia a porta antes de cada pedido | `client/src/console.c:494`, `517-519`; erro achado pelo `tools/ra_teste/rodar.sh` | V |
| `MSG_DONTWAIT` do lwIP do ps2sdk vale 0x08 (no Linux é outro valor) | `ps2sdk common/include/tcpip.h:1650` (imagem ps2hub-builder) | V |
| `GET /game?id=` da página do xeRAbora só entende o número do jogo no RA (`strtoul`); `GET /state` traz o hash do conjunto carregado e a lista com `mode` (0 = falta) | `client/src/webui.c:1460`, `573-634` | V |
| A pergunta RAQ1 feita do menu carrega o conjunto daquele jogo no cliente | comentário em `client/src/webui.c:563-566`; não visto rodando | E |
| Hash do HUB (`ra_hash_iso`) igual ao do rcheevos 1433173 em 3 ISOs geradas | `sh tools/ra_teste/rodar.sh`, 2026-12-16 | V |
| Cabeçalho da lista (`RAWL`, versão 1, 4096 endereços no máximo) igual no NULD v1.2.14 e no xeRAbora 2.2.0; a cauda de ponteiros mudou de `RANL` para `RAN2` e o HUB a corta | `src/games/ra/ra_watch.h`; `xerabora protocol/ra_watch.h`; `diff` dos dois | V |
| App HUB Link 0.2.0 com o cliente xeRAbora v2.2.0 (commit 9eace3f) compilado para 3 arquiteturas | `HUB APK/xerabora/VERSAO.txt`; APK de 19.871.026 bytes, SHA-256 `f1c2c733...644c` | V |
| O app fala com o RA pelos pedidos do rcheevos: POST em `https://retroachievements.org/dorequest.php` com `r=login2` (u, p), `r=gameid` (m), `r=patch` (u, t, g), `r=unlocks` (u, t, g, h), `r=allprogress` (u, t, c); conquista oficial = `Flags` 3; PS2 = console 21; selo em `media.retroachievements.org/Badge/<nome>.png` e `_lock.png` | `HUB APK/xerabora/third_party/rcheevos/src/rapi/rc_api_user.c:28-34,236-238,395-420`, `rc_api_runtime.c:30-31,88-92,119-133,284-298,318-323`, `rc_api_common.c:12,1588-1596`, `include/rc_consoles.h:36`, `include/rc_api_runtime.h:138` | V |
| O cliente embutido lê o login de `<HOME>/.config/xerabora/credentials`, duas linhas (usuário e token); no app HOME = `filesDir` | `HUB APK/xerabora/client/src/config.c:18-64`, `platform.c:148-162`; `app/src/main/cpp/jni_bridge.c:235`; `EngineService.java:146` | V |
| `GET /state` do cliente: `login{ok,user}`, `console{connected,status,seconds}`, `game{id,serial,hash,title,rp,achievements[{state,percent,measured,mode}]}`, `unlocks[{ago}]`; serial vazio quando o conjunto carregado não é o do jogo rodando | `HUB APK/xerabora/client/src/webui.c:449-716` | V |
| O cliente embutido já manda a notificação de cada desbloqueio | `app/src/main/java/io/github/hacan359/xerabora/StatusNotifier.java:311` (`onUnlock`), `EngineService.java:119-123` | V |
| `SO_REUSEADDR` existe no ps2sdk (`0x0004`); se o lwIP do PS2 foi compilado com `SO_REUSE` não foi visto | `$PS2SDK/common/include/tcpip.h:1592` | S |
| Religar o servidor do HUB Link logo depois de usar falhava no `bind` (TIME_WAIT) sem `SO_REUSEADDR`; com ele, o pareamento salvo vale depois de religar | `sh tools/hublink_teste/rodar.sh`, 2026-12-16 (65 ok) | V |
| App HUB Link 0.3.0: cliente do RA e Ao vivo contra servidor e `/state` falsos | `.\gradlew.bat testDebugUnitTest --offline`, 2026-12-16 (`RaClientTest` 7, `RaLiveTest` 6, 0 falha) | V |
| Guia completo das conquistas | `docs/conquistas.md` | - |
| Estatísticas por jogo em `estatisticas.txt` (`chave|vezes|segundos|estrelas|ultima_vez`), nos lugares do `favoritos.txt`; até 256 jogos (o mesmo `FAV_MAX`); cheio, sai o jogo aberto há mais tempo e sem nota | `src/games/favorites.c`; `sh tools/hublink_teste/rodar.sh` (estatísticas 17/0), 2026-12-17 | V |
| O tempo de uma partida só é somado se o jogo voltou ao HUB pelo atalho (recado `IgrReport` válido); desligar ou dar reset perde o tempo, a contagem fica | `src/games/igr.c` (`igr_came_back`), `src/main.c` (`stats_boot`); teste com volta falsa | V |
| Partida acima de 24 h, ou com o fim antes do início, é descartada | padrão aprovado pelo usuário em 2026-12-17, `STATS_MAX_SESSION_S` | D |
| Rotas `/api/estatisticas`, `/api/jogo/nota`, `/api/biblioteca`, `/api/config` e `/api/jogar?console=` | `sh tools/hublink_teste/rodar.sh` (92/0), 2026-12-17 | V |
| Hash do RA de ROM de cartucho: SNES tira 512 bytes de cabeçalho se sobram 512 além de múltiplos de 0x2000; Mega Drive e WonderSwan, MD5 do arquivo | `xerabora/third_party/rcheevos/src/rhash/hash_rom.c:513-523`, `hash.c:538-556`; `RomHashTest` 5/0 | V |
| App 0.4.0: biblioteca por mídia, lista guardada no celular, estatísticas, configurações | `testDebugUnitTest` 20/0 (`LibraryCacheTest` 2, `RomHashTest` 5, `RaClientTest` 7, `RaLiveTest` 6), 2026-12-17 | V |
| Núcleo de conquistas próprio (`libhubra.so`) igual ao xeRAbora num conjunto sintético: mesma resposta RAA1, mesma lista em bytes (com 1 nó de ponteiro), mesmos avisos RAU1 e mesmos desbloqueios no servidor | `sh tools/nucleo_teste/rodar.sh` na pasta `HUB APK`, 2026-12-17 (10/10) | V |
| O RAU1 do xeRAbora sai sem enchimento (11 a 20 bytes): o buffer de 64 bytes é menor que o mínimo de 128 | `xerabora/client/src/console.c:147-159, 579-589`; achado pelo teste acima | V |
| Desbloqueio feito sem internet fica em `fila.txt` e é enviado no próximo login | `rodar.sh`, caso da fila (5/5), 2026-12-17 | V |
| O RetroAchievements pode marcar um cliente novo (User-Agent `HUBLink/...`) | sem fonte; conferir no teste do console | S |
| Teste do UDPFS pelo Wi-Fi aprovado com 30 min jogando sem travar | padrão aprovado pelo usuário em 2026-12-17 | D |
| Hash de PS1 em `.VCD` igual ao do rcheevos (`rc_hash_psx`: executável do BOOT ou PSX.EXE, tamanho do cabeçalho PS-X EXE + 2048, MD5 do nome + conteúdo) | `tools/ra_teste/rodar.sh`, 3 discos sintéticos VCD x .cue no rcheevos 1433173, 3/3 iguais, 2026-12-17; `third_party/rcheevos/src/rhash/hash_disc.c:866-979` | V |
| VCD do POPStarter = 1 MiB de cabeçalho + disco cru de 2352 bytes por setor, dados 24 bytes dentro | `src/games/iso9660.c` vcd_read (serial lido nos consoles); OPL do xeRAbora `src/rahash.c` (commit fc47df1, VCD_HEADER, cita o cue2pops); código do cue2pops não lido | S |
| Capa de ROM de emulador fica em `EMULADORES/<ID>/COVER/<nome da ROM>[_s].c16`, não na COVER da casa; `GET /api/capa?id=` não achava (os "..." no app 0.5.1). Agora `GET /api/capa?console=<ID>&arquivo=<rom>` | `src/games/covers_mgr.c` emu_save_image_as_c16 e emu_cover_name; `tools/hublink_teste` 99/0 (5 casos de capa de ROM), 2026-12-17 | V |
| O `capa_id` de ROM de emulador é cortado em 24 letras: ROMs de nome longo podem repetir o id | `src/games/emu_manager.c` emu_get_cover_id; o app guarda a capa por id + caminho | V |
| `/api/biblioteca` manda o caminho real da ROM (subpasta e pastas do Ember) | `tools/hublink_teste` 94/0, 2026-12-17 | V |
| Jogos no celular (UDPFS) só em ISO, sem ZSO nem conversão | usuário, 2026-12-17: "no celular seria ISO melhor e mais fácil de achar sem conversão" | D |

## Decisões

| Decisão | Origem | St |
|---|---|---|
| A pasta das capas se chama `COVER`, não `covers` como no NULD | usuário, 2026-12-09 | D |
| `COVER` fica onde o `launcher.elf` foi carregado (o mesmo lugar de SYS-CONF e SYS-LOAD): HUB no MMCE → capas no MMCE; HUB no pendrive → capas no pendrive | usuário, 2026-12-09 | D |
| `THEMES`, `PADS` e `juegos.ini` seguem a mesma regra da `COVER`: primeiro a pasta de onde o `launcher.elf` foi carregado. Quem já tem o `juegos.ini` no pendrive continua com ele | usuário, 2026-12-10 (`THEMES`); 1.0.88 (os outros dois, que tinham a mesma falha) | D |
| Em 480p o menu aparece inteiro por padrão. "Letra grande" volta ao tamanho da 1.0.87 | usuário, 2026-12-10 (menu inteiro); 1.0.88 (a opção) | D |
| Memory card (`mc0:`/`mc1:`) nunca guarda capas; nesse caso vale `mass0:`, o padrão do NULD | 1.0.85, baseado em `ref_nuld/launcher.c:132` | D |
| FAT não diferencia maiúsculas de minúsculas no nome, então a conversão testa só `.png` e `.jpg` | não medido no MMCE (firmware do SD2PSX) | E |
| A conversão testa no máximo 8 arquivos por jogo sem capa: 4 lugares (COVER, ART da casa, ART do dispositivo do jogo, covers antiga) × `.png`/`.jpg` | 1.0.85; o NULD usa 4 (`ref_nuld/launcher.c:1189-1192`) | D |
| A tentativa de conversão sem imagem achada não se repete na mesma sessão (lista de até 512 jogos); a busca manual tenta de novo | 1.0.85, para a conversão rodar uma vez por boot como no NULD | D |
| O `BOOT.ELF` do memory card é atualizado sozinho na primeira partida de cada versão, com aviso na tela | 1.0.87; sem ele os seis botões não têm para onde voltar | D |
| O driver do MX4SIO entra sozinho 1,5 s depois do boot e procura o cartão por 15 s. Sem cartão, não tenta de novo nos próximos boots; abrir a aba MX4SIO em Arquivos tenta de novo | 1.0.87; tempos escolhidos, não medidos | D |
| Se o console travar duas vezes seguidas nessa hora, o HUB para de carregar o driver sozinho. SELECT segurado no boot também pula | 1.0.87 (`src/games/mx4sio_auto.c`); teste 45 | D |
| Com um Memory Card no slot 2 o driver do MX4SIO não entra, para não tomar o cartão | 1.0.87 (`slot2_has_memory_card`) | D |
| Depois de 15 buscas sem cartão, o driver do MX4SIO passa a procurar a cada 5 s, para o menu perder menos toques de botão | 1.0.87 (`sd_detect_thread`); tempos escolhidos, não medidos | D |
| A tarefa de capas roda com prioridade 0x4C, abaixo do carregador da tela (0x48) e acima do SaveIcon (0x50) | 1.0.85; depende da linha **E** sobre prioridades iguais; o atraso da tela durante uma conversão ainda não foi medido | D |
| O cliente de conquistas vai dentro do app HUB Link (código C do xeRAbora, MIT, numa versão fixa); o app do xeRAbora serve só para o teste | usuário, 2026-12-16 | D |
