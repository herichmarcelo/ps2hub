# Itens a corrigir da 1.0.90: investigação

Origem: a planilha `Itens a correção.xlsx`, com os testes do usuário no PCSX2 e no console (SCPH-90001), de 2026-12-12.
Este documento só investiga. Nada foi mudado no código.

- **Fato:** visto no código, num arquivo ou num teste, com o lugar indicado.
- **Suspeita:** ainda sem prova. Cada suspeita diz o que a provaria.

## O que a planilha diz

| Item | PCSX2 | Console |
|---|---|---|
| Temas | ok | ok |
| Neutrino | ok | ok, mas o The Thing ficou piscando cores e não abriu |
| OPL | tela preta | tela preta |
| POPS (PS1) | tela preta | tela preta |
| SNES (Aladdin) | tela preta; parece ter subido o IOP do USB | abre o emulador sem a ROM; o IOP do MMCE não subiu |
| Ember (PS1) | ok, criou o memory card | tela preta, não criou o memory card |
| HDD Manager | ok, com o HD virtual | trava depois de dizer que não achou o HD |
| Player HMS | MP3 ok; alguns vídeos não rodam | MP3 não toca |
| Mapeador USB | não testado | vê o controle sem fio na porta 2, mas ele não funciona |

Para investigar: OPL por argumentos, VMC por jogo, boot no memory card e créditos.

## Como juntar provas (vale para todos os itens)

- **Fato:** no console, o HUB grava o log na raiz do pendrive. `launcher.log` é a sessão atual e `launcher_prev.log` é a
  anterior. Sem pendrive, o log vai para a pasta do HUB, e nunca para o memory card (`src/main.c:43-52`,
  `src/util/log.c:156-175`).
- **Fato:** no PCSX2 o log vai para `host:launcher.log` (`src/util/log.c:106`), e cada sessão apaga a anterior. Não há
  nenhum `launcher.log` dentro do projeto.
- **Depois de um teste que travar:** resete o console, deixe o HUB abrir de novo e copie o `launcher_prev.log`. Esse é o
  log da sessão que travou.
- Anote também de onde o jogo ou a ROM foi aberto: do pendrive ou do cartão do MMCE.

## 1. OPL: tela preta no PCSX2 e no console

Fatos:
- O OPL do pacote é o RiptOPL 1.6.0: os textos `RiptOPL` e `1.6.0` estão dentro de `SYS-LOAD/opl/OPNPS2LD.ELF`.
- O HUB abre o OPL sem argumentos (`src/games/neutrino.c:899-903`). Antes disso, ele grava:
  - `conf_last.cfg` com `last_played=<nome do jogo>`;
  - `conf_opl.cfg` com `remember_last_game=1`, `auto_start_last=1` e `auto_start=0` (`neutrino.c:801-875`).
  A ideia é o OPL abrir sozinho o último jogo.
- Antes de abrir, o HUB desliga rede, SMB, HD, som, controle e vídeo (`neutrino.c:877-888`).
- Os nomes `remember_last_game`, `auto_start_last` e `last_played` não aparecem como texto no arquivo do RiptOPL. Ele
  parece comprimido, então isso não prova nada.

Suspeitas:
- Os nomes que o OPL lê podem ser outros. Lembro de `remember_last` e `autostart_last` no OPL oficial, mas não conferi.
  Para provar, conferir no código do RiptOPL.
- Com um nome errado, o OPL mostraria o menu dele. A tela preta indica que ele parou antes de desenhar.

Próximo passo: como também falha no PCSX2, dá para repetir no emulador e ler o log do EE e do IOP, sem usar o console.

## 2. POPS: tela preta no PCSX2 e no console

Fatos:
- O HUB confere os arquivos antes de abrir (`src/games/popstarter.c`, `popstarter_validate`). Ele exige o
  `POPS_IOX.PAK`. Se achar só um `POPS.PAK`, para com a mensagem "POPS_IOX.PAK ausente (encontrado POPS.PAK: renomeie)"
  (`popstarter.c:148-161`, `:212`, `:360-361`).
- A pasta `debug/SYS-LOAD/pops/` tem `POPS.PAK`, e não `POPS_IOX.PAK`.
- O HUB procura os arquivos do POPS em `mass:/SYS-LOAD/pops`, `mass0:`, `host:`, `mc0:`, `mc1:`, `mass:/POPS`,
  `mass:/EMULADORES/…` e `mass:/SYS-LOAD` (função `find_file_in_candidate_paths`). O arquivo `popstarter.c` não cita
  `mmce` em lugar nenhum.
- O HUB abre o POPStarter pelo `run_loader` com `argv[0] = <pasta do VCD>XX.<nome>.ELF`
  (`popstarter.c:415-419`, `:463-473`). O POPStarter não recebe o lugar do `POPS.ELF` que o HUB achou.
- Nos testes apareceu tela preta, e não a mensagem do HUB. Então a conferência passou, e o POPStarter chegou a ser
  aberto.

Suspeita: o POPStarter procura o `POPS.ELF` e o `POPS_IOX.PAK` por conta própria, na pasta `POPS` da unidade (por
exemplo `mass:/POPS/`), e não em `SYS-LOAD/pops/`. Se não achar, a tela fica preta. Para provar, ver na documentação do
POPStarter onde ele procura, e testar no PCSX2 com os arquivos em `mass:/POPS/`.

## 3. SNES (SNESticle): tela preta no PCSX2; no console abre sem a ROM

Fatos:
- O emulador do pacote é o SNESticle Revive v1.1.1. O arquivo contém os textos `autoload.txt`, `rom='%s'`, `mmce0:`,
  `mmce1:`, `mass0:`, `MX4SIO` e `BDM`. Então ele conhece o argumento `rom=` e o `autoload.txt`, e tem algum suporte a
  MMCE e MX4SIO.
- O HUB passa `argv[1] = "rom=<caminho>"` (`src/games/emu_manager.c:980-1001`). Também grava o mesmo caminho num
  `autoload.txt` ao lado do emulador e na raiz do pendrive (`emu_manager.c:935-970`).
- No caminho da ROM, `mass:` vira `mass0:`. Os outros, como `mmce0:`, vão como estão (`emu_manager.c:917-923`).
- O nome do arquivo do emulador tem espaços: `SNESticleRevive v1.1.1.elf`.

Suspeitas:
- Se a ROM estava no cartão do MMCE, o SNESticle talvez não carregue o driver do MMCE quando é aberto desse jeito. A
  planilha diz que o IOP do MMCE não subiu.
- Os espaços no nome podem atrapalhar o `argv[0]`.

Para provar:
- O `launcher_prev.log` mostra as linhas `Emu: autoload.txt gravado em … com caminho: …` e
  `Emu: Executando … com argv[1]=rom=…`, com o caminho exato.
- Testar a mesma ROM no pendrive e no cartão do MMCE.

## 4. Ember (PS1): ok no PCSX2; tela preta no console

Fatos:
- Antes de abrir, o HUB altera o próprio `ember.elf` no disco (`src/games/ember.c:102-200`). Ele troca bytes em cinco
  lugares fixos (0x106584, 0x1bbc28, 0x156cc8, 0x157cf8 e 0x15804c), só onde os bytes originais conferem.
- Abre pelo `run_loader`, que mantém ligado o IOP do HUB (`ember.c:264-284`), com
  `argv = {ember.elf, ember.elf, <jogo>}` (`ember.c:278-281`).
- Procura o `ember.elf` também em `mmce0:/SYS-LOAD/ember/` (`ember.c:20-21`). Se faltar o `bios.bin`, copia uma BIOS
  com outro nome para ele (`ember.c:60-70`).
- O Ember sabe ler do MMCE: o `ember-launcher.cfg` dele cita `mmce?:/EMBER/` e diz que, sem configuração, procura "MMCE
  first, then USB".
- O HUB já registrou um problema de escrita no MMCE: "O_TRUNC em arquivo existente deu errno=1 no MMCE"
  (`src/fs/boot_installer.c:49`).

Suspeitas:
- A diferença mais clara entre o PCSX2 e o console é que, no console, o HUB abre do cartão do MMCE. Com o IOP do HUB
  ligado, o Ember encontra os drivers que o HUB deixou. Se carregar o driver do MMCE de novo por cima, pode travar.
- A alteração do `ember.elf` dentro do cartão do MMCE (aberto com `r+b`) pode falhar ou ficar pela metade.

Para provar:
- O `launcher_prev.log` mostra as linhas `Ember: …`: quais trocas foram feitas e qual caminho do jogo foi passado.
- Comparar o `ember.elf` do cartão com o do pendrive: tamanho e SHA-256.

## 5. HDD Manager: ok no PCSX2; trava no console

Fatos:
- O console do usuário não tem HD.
- O HUB carrega DEV9, `ps2atad`, `ps2hdd` e `ps2fs` numa tarefa separada e depois pergunta se há disco
  (`src/fs/hdd_manager.c:126-208`).
- Sem disco, mostra a janela "Nenhum Disco ATA Detectado", com o texto "O subsistema não conseguiu se comunicar com o
  disco rígido" e os botões Tentar Novamente e Voltar (`src/ui/utilities.c:1213-1228`). Então a detecção funcionou: o
  travamento vem depois da mensagem.

Suspeita: os drivers do HD ficam carregados no IOP de um console sem HD e deixam o IOP ocupado. O controle também passa
pelo IOP: se o IOP não responde, a tela fica parada e os botões não funcionam.

Para provar:
- O `launcher_prev.log` mostra `HDD: hddCheckPresent retornou X em Y ms` e o que veio depois.
- Apertar ○ assim que a mensagem aparecer, para ver se a volta funciona.

## 6. Player HMS: MP3 toca no PCSX2, mas não no console

Fatos:
- O som do HMS sai pelo `audsrv` (`src/media/hms_engine.c:465-498`).
- Se o formato for recusado, o erro "audsrv_set_format falhou" vai para a tela do player (`hms_engine.c:465-467`).

Sem o log e sem saber se aparece alguma mensagem, não dá para separar as causas. Falta saber:
- se aparece alguma mensagem;
- de qual unidade veio o MP3;
- o que diz o `launcher_prev.log`.

## 7. Neutrino: The Thing pisca cores e não abre no console

Fatos:
- No console, os outros jogos abriram pelo Neutrino.
- O `ee_core.elf` do HUB (r3) troca três chamadas: `0x85a84`, `0x89e00` e `0x89fa4`
  (`modules/ee_core_igr/ORIGIN.md:14-16`). Não conferi se alguma delas também roda quando o jogo começa.

Testes que separam as causas:
- Abrir o The Thing com o `ee_core.elf` original do Neutrino. Se piscar igual, a causa não é a troca do HUB.
- Conferir se há um modo de vídeo (GSM) ligado para todos os jogos ou para esse jogo, e testar sem ele.

## 8. Mapeador de controle USB: o controle sem fio não funciona

Fatos:
- O HUB procura o perfil do controle em `PADS/<VID>_<PID>.pad` (`docs/suporte_controles_usb_hid.md:27-30`).
- O exemplo de Xbox no documento é o controle com fio, `045E_028E`.

Suspeita: receptores sem fio costumam usar um protocolo diferente do controle com fio.

Para provar: uma foto da tela do mapeador com o nome, o VID e o PID do receptor.

## 9. OPL por argumentos (o "core legado")

Fatos:
- O HUB já abre um OPL por argumentos: o lançador OPL-SMB (`src/games/opl_smb.c:496-497`, `argc=4`), do
  `sysload-opl-launcher`.
- Para pendrive, MMCE e MX4SIO, o HUB não usa argumentos: grava o "último jogo" e abre o OPL sem nada (item 1).

Suspeita: o OPL tem um modo de abrir o jogo direto por argumentos, usado pelo lançador do HD. Se o RiptOPL 1.6.0 aceitar
esse modo para pendrive e MMCE, ele substituiria o "último jogo". Não conferi.

## 10. VMC por jogo: só aparece o pendrive

Fatos:
- A lista de VMC procura só em `mass:/VMC`, `mass0:/VMC` e `mass:/` (`src/fs/vmc_manager.c:221-224`). Não procura no
  cartão do MMCE, no MX4SIO nem no HD. Isso bate com o teste.
- A criação monta o caminho a partir da unidade do jogo, `<unidade>/VMC/<arquivo>` (`src/fs/vmc.c`, perto da linha
  320). Não conferi quais unidades ela aceita.

## 11. Boot no memory card (para discutir)

Fatos:
- Antes de abrir cada jogo, o HUB confere o `mc0:/BOOT/BOOT.ELF` e o `mc0:/BOOT/PS2HUB.TXT` (`src/games/launch.c:62-68`,
  função `boot_installer_prepare_return`).
- Se o `BOOT.ELF` do cartão não for o do HUB (tamanho ou CRC diferentes), o HUB apaga o arquivo e grava o dele
  (`src/fs/boot_installer.c:172-175` e `:380-382`). Não pergunta nada e não guarda cópia do arquivo antigo. A tela só diz
  "GRAVANDO NO MEMORY CARD… Só na primeira vez desta versão do HUB. Não desligue." (`launch.c:55-57`).
- Quando não havia nenhum `BOOT.ELF`, o HUB também mexe no FreeMcBoot (`boot_installer.c:212-267`, `:380`). No
  `mc0:/SYS-CONF/FREEMCB.CNF`, ele põe `LK_Auto_E1 = mc?:/BOOT/BOOT.ELF`, que é o programa que abre sozinho no boot, e um
  item "PS2 HUB" no menu. Antes, guarda uma cópia em `FREEMCB.CNF.bak`.
- Não há nada para o PS2BBL nem para o OSDMenu: o instalador só conhece o `FREEMCB.CNF`.
- Na tela de Configurações, a instalação sempre liga as duas coisas (`src/ui/settings.c:1608`). No assistente da
  primeira vez, a pessoa escolhe (`src/ui/wizard.c:112`).

Consequência: quem guarda o wLaunchELF ou outro programa em `mc0:/BOOT/BOOT.ELF` perde esse arquivo na primeira vez
que abre um jogo pelo HUB.

## 12. Créditos

Fatos:
- A aba de créditos do HUB (`src/ui/settings.c:56-110`) traz ps2homebrew, ps2max32, danielnuld, ffgriever-pl,
  HardLevel, xlenore e NULD. Não traz RiptOPL (NathanNeurotic), Ember nem "xerabora".
- O README cita o RiptOPL (NathanNeurotic), mas não cita o Ember.
- O OPL do pacote é o RiptOPL 1.6.0 (item 1).

Falta o nome certo e o link de "xerabora".

## Passo a passo para quarta (do mais importante ao menos)

Antes de começar:
- Abra uma conversa nova, porque esta ficou longa e cada mensagem dela gasta mais limite. Peça para ler este arquivo e a
  seção 9 de `openspec/changes/return-to-hub-from-game/tasks.md`.
- Traga as provas do console pedidas em cada passo. Sem elas, os passos do console continuam como suspeita.
- Faça um item por vez, nesta ordem: corrigir, compilar uma versão de teste, testar no PCSX2, testar no console e
  documentar.

1. **Boot no memory card (item 11).**
   - O problema: o HUB apaga o `BOOT.ELF` de quem já tem um.
   - Por que vem primeiro: o usuário perde um arquivo, e a release publicada já faz isso. A volta do jogo usa esse mesmo
     arquivo, então a decisão daqui muda o passo 2.
   - O que decidir: perguntar antes de gravar, guardar uma cópia do arquivo antigo, ou pôr o do HUB numa pasta própria.
     A pasta própria exige mudar também o `ee_core.elf`.
   - Como provar: no PCSX2, um memory card que tem outro `BOOT.ELF` continua com ele depois de abrir um jogo.
2. **Reboot: a volta do jogo trava (seção 9 do `tasks.md`).**
   - Discutir antes de mexer.
   - Depois, gerar a versão de teste que muda a cor da borda antes de cada ação da espera.
   - No console, tirar uma foto a cada 10 s, esperando 2 minutos.
3. **PS1: POPS (item 2) e Ember (item 4).**
   - Por que: hoje nenhum jogo de PS1 abre no console.
   - POPS, no PCSX2: ver onde o POPStarter procura o `POPS.ELF` e o `POPS_IOX.PAK`, e testar com eles em `mass:/POPS/`.
   - Ember: traga o `launcher_prev.log` do teste e diga se o Ember estava no pendrive ou no cartão do MMCE.
4. **OPL (item 1).** No PCSX2: conferir os nomes das opções que o RiptOPL lê e ver no log onde ele para.
5. **VMC por jogo, que só lista o pendrive (item 10).**
   - A causa já está provada (`vmc_manager.c:221-224`).
   - Testar no console com o cartão do MMCE e com o MX4SIO.
6. **HDD Manager, que trava num console sem HD (item 5).**
   - Traga o `launcher_prev.log`.
   - Teste se o ○ funciona logo que a mensagem aparecer.
7. **SNES (item 3).**
   - Primeiro no PCSX2.
   - No console: traga o `launcher_prev.log` e teste a mesma ROM no pendrive e no cartão do MMCE.
8. **MP3 no HMS (item 6).** Traga o `launcher_prev.log`, diga se aparece alguma mensagem e de onde veio o MP3.
9. **The Thing (item 7).** Testar com o `ee_core.elf` original do Neutrino e sem modo de vídeo (GSM).
10. **Controle USB sem fio (item 8).** Traga a foto com o VID e o PID. Pode ser um receptor que o HUB não reconhece.
11. **OPL por argumentos (item 9).** Pesquisar se o RiptOPL 1.6.0 abre um jogo do pendrive ou do MMCE por argumentos.
12. **Créditos (item 12).**
    - O que entra: RiptOPL (NathanNeurotic), Ember e "xerabora".
    - Traga o nome certo e o link dos dois últimos.
    - É rápido e pode entrar junto com qualquer versão.

## Andamento em 2026-12-16 (pacote de teste `Release/1.0.91-teste/`)

Corrigido no código, falta provar no console:
- **Passo 1, boot no memory card:** o HUB reconhece o próprio `BOOT.ELF` pelo texto `PS2HUB`, que está em todos os
  `BOOT.ELF` do HUB da 1.0.0 à 1.0.90.
  - Se o `mc0:/BOOT/BOOT.ELF` for de outro programa, pergunta antes de trocar: [X] troca, [O] mantém.
  - Ao trocar, o arquivo antigo é copiado e conferido em `BOOT_OLD.ELF`. Se já existir um `BOOT_OLD.ELF`, nada é gravado.
  - O "manter" fica guardado no `launcher.ini` (`boot_mc_keep=1`), e a volta do jogo vai para o menu do PS2.
  - O `BOOT.ELF` do próprio HUB, que o exploit do cartão abre no console de teste, continua sendo atualizado sem
    pergunta.
  - Código: `src/fs/boot_installer.c`, `src/games/launch.c`.
- **Passo 2, Reboot:** a espera pelo IOP só lê o aviso, como o NULD, e não religa mais o canal SIF0
  (`modules/ee_core_igr/restart.c`, `wait_flag`). Revisão `PS2HUB-IGR1 r4`, e a tela mostra `VOLTA R4`.
- **Passo 3, POPS:** antes de abrir, o HUB copia o `POPS_IOX.PAK` para `mass:/POPS/`, o único lugar onde o POPStarter
  procura no modo USB. O POPStarter não lê jogos do cartão do MMCE.
- **Passo 5, VMC:** a lista também procura em `mmce0:/VMC`, `mmce1:/VMC` e no MX4SIO.

Não testado no PCSX2. A bancada precisa de novas imagens de pendrive e de memory card.

Ainda abertos, esperando as provas pedidas em cada passo: Ember (3), OPL (4), HDD Manager (6), SNES (7), MP3 (8),
The Thing (9), USB sem fio (10) e OPL por argumentos (11).

## Andamento em 2026-12-16, segunda parte (mesmo pacote `Release/1.0.91-teste/`, refeito)

Decisão do usuário: terminar todos os itens antes de testar no console. Nada disto foi testado no PCSX2 nem no console.
O HUB compilou sem erro novo.

### OPL (passo 4) e OPL por argumentos (passo 11): corrigido

Fatos:
- O `SYS-LOAD/opl/OPNPS2LD.ELF` do pacote não é o OPL. É o lançador SMB do SYS-LOAD (`sysload-opl-launcher`): os dois
  arquivos são iguais byte a byte, e o texto `SYS-LOAD OPL SMB Launcher` está dentro dele. Sem argumentos, ele mostra
  "Uso: OPNPS2LD.ELF <iso> <gameid> <CD|DVD> smb" e para (`sysload-opl-launcher/src/sysload/main.c:439-445`). Até a
  1.0.90, o HUB abria esse arquivo sem argumentos para os jogos do pendrive. Essa é a tela preta do OPL.
- O "último jogo" nunca funcionaria. O HUB gravava `remember_last_game` e `auto_start_last` no `conf_opl.cfg`. O RiptOPL
  lê `remember_last` e `autostart_last` (`ref_OPLarg/NathanNeurotic-RiptOPL/include/config.h:190-193`), e esses ficam no
  `settings_riptopl.cfg` (`config.h:28`). O `last_played` é o ID do jogo (`src/sources/bdmlaunch.cpp:500`), e não o nome
  do arquivo.
- O fork do higorhgon (`ref_OPLarg/higorhgon-OPL`) abre um jogo por argumentos (`src/opl.c:5602-5636`):
  - `<arquivo.iso> <ID> <CD|DVD> bdm` para pendrive e MX4SIO;
  - `<arquivo.iso> <ID> <CD|DVD> mmce <0|1>` para o cartão do MMCE.
- O `RIPTOPL.ELF` desse fork é a versão comprimida do `opl.elf` da mesma compilação: os dois são de 2026-12-01 09:19, com
  2 s de diferença, e o Makefile faz um a partir do outro (`Makefile:550-556`). O `opl.elf` tem as funções
  `autoLaunchBDMGame`, `autoLaunchMMCEGame` e `mmceAutoLaunchSetup`.

O que mudou:
- O pacote leva o `RIPTOPL.ELF` em `SYS-LOAD/opl/`, ao lado do lançador SMB, com um `LEIAME.txt` que diz de onde ele
  veio. A licença é AFL 3.0.
- Novo `opl_gui_find_elf` (`src/games/neutrino.c`). Ele procura o `RIPTOPL.ELF` primeiro na pasta de onde o HUB abriu e
  depois em `mmce0:`, `mmce1:`, `mass:`, `mass0:`, `mass1:`, `mc0:`, `mc1:` e `host:`. Um arquivo que tenha o texto
  `OPL SMB Launcher` é pulado. O lançador SMB (`opl_smb.c`) continua igual.
- O `opl_launch` passa os argumentos de cima e não grava mais o `conf_last.cfg` nem o `conf_opl.cfg`.
- O CFG de um jogo do cartão do MMCE agora vai para `mmce<slot>:/CFG`, que é onde o OPL lê. Antes ia para `mass:/CFG`.

Limites, vistos no código do OPL:
- O jogo precisa estar direto em `<unidade>/DVD/` ou `/CD/` (`higorhgon-OPL/src/mmcesupport.c:413`). Com uma subpasta, o
  HUB abre o OPL sem argumentos, ou seja, no menu dele, e escreve isso no log.
- Com `bdm`, o OPL usa a primeira unidade `mass` que responder (`RiptOPL src/app/autolaunch.cpp:211-246`). Com pendrive e
  MX4SIO ligados juntos, um jogo da segunda unidade pode não ser achado. Nesse caso o OPL abre no menu.
- Os jogos do PCSX2 (`host:`) abrem o OPL no menu.

Teste do usuário (2026-12-16, foto): com o motor OPL escolhido, o jogo abriu com "INICIANDO COM NEUTRINO". Fato: quando
não achava o OPL, o HUB trocava para o Neutrino sem avisar (`src/ui/games.c`, antes da linha 669). Com a busca nova, que
pula o lançador SMB, isso acontece onde não houver um `RIPTOPL.ELF`. O teste foi no PCSX2. O `emulog.txt` do emulador
mostra:
- O HUB abriu de `host:launcher.elf`, com `host:` em `Release\1.0.91-teste`.
- Com `HostFs = false`, o HUB não lê nada pelo `host:` depois de abrir. Por exemplo: "Nenhuma pasta PADS/ ... host:PADS",
  e o pacote tem `PADS/`.
- O HUB achou só o lançador SMB em `mass:` e `mass0:`, que no emulador é o `C:\Projects\disco10gigas.vhd` (`[USB1]` do
  `PCSX2.ini`). Essa imagem não tem o `RIPTOPL.ELF`.
Corrigido: agora aparece a janela "OPL nao encontrado" e o jogo não abre. A busca também olha `host:debug/SYS-LOAD/opl/`
(PCSX2), e o log diz de onde o HUB abriu.

Suspeita: o `LoadELFFromFile` põe o caminho do ELF como `argv[0]` sozinho. O HUB passa só os outros argumentos, como o
`opl_smb.c:497` já faz. Não conferi no código do ps2sdk. Prova: no log, a linha `OPL: argc=5 ...` e o jogo abrindo.

### Ember (passo 3): duas mudanças seguras, a causa continua sem prova

Fatos:
- O Ember era o único lançador por `run_loader` que não fechava a porta do controle antes da troca. Neutrino, POPS e
  emuladores chamam `pad_shutdown()` (`neutrino.c:692`, `popstarter.c:496`, `emu_manager.c:976`). Agora o Ember também
  chama.
- O `ember.elf` do pacote já tem as cinco trocas: os bytes nos cinco lugares já são os novos. Mesmo assim, o HUB abria o
  arquivo para escrita (`r+b`). Agora ele só abre para escrita se faltar alguma troca.
- O `ember.elf` carrega `rom0:SIO2MAN`, `rom0:PADMAN`, `rom0:MCMAN` e `rom0:MCSERV` (textos dentro do arquivo). O
  RiptOPL diz que o Ember não reinicia o IOP e usa os drivers que já estão carregados
  (`RiptOPL src/platform/system.cpp:1300-1312`).

Suspeita: o controle aberto ou os módulos `rom0:` por cima dos drivers do HUB, que no console de teste incluem o do MMCE.
Prova: as linhas `Ember: …` do `launcher_prev.log`. Diga também de onde veio o jogo.

### HDD Manager (passo 6): sem correção, só log

No código não achei o que trava depois da mensagem "Nenhum Disco ATA Detectado". O HUB passou a escrever no log o fim da
tarefa do HD (`HDD: [Worker] fim sem disco; IOP liberado`) e as teclas da janela (`HDD UI: [X] …` e `HDD UI: [O] …`).
Prova: o `launcher_prev.log` depois do travamento. A última linha diz se a tarefa terminou e se a tecla chegou.

### SNES (passo 7): corrigido no SNESticle

Fatos:
- O `SNESticleRevive v1.1.1.elf` do pacote era igual (SHA-1) ao `C:\Projects\SNESticleRevive\build\SNESticle.stripped.elf`.
  O código do pedido de ROM está em `src/platform/ps2/system/mainloop_launch.cpp`, que ainda não tem commit naquele
  repositório.
- Para uma ROM em `mass`, ele sobe o driver do USB. Para `mmce0:`/`mmce1:`, ele não carregava nada.
- O suporte a MMCE do SNESticle vem desligado (`embedded_irx.cpp:598`, `s_mmce_enabled = 0`). O MMCE e o MX4SIO não
  convivem: ligar um desliga o outro (`embedded_irx.cpp:612-628` e `:771-775`).
- Isso bate com o console: o emulador abre sem a ROM, e o IOP do MMCE não sobe.

O que mudou no SNESticle:
- Para uma ROM em `mmce`, ele sobe o driver do MMCE (`MmceLoadForLaunch`) e espera o cartão responder, até 5 s. O MMCE fica
  ligado nesta sessão. A configuração só muda se a pessoa salvar as opções de vídeo do SNESticle.
- Nesse caso, o MX4SIO não sobe na abertura (`mainloop_init.cpp`).
- Foi compilado com a imagem `ps2dev-custom` e as mesmas opções da compilação anterior. O arquivo novo foi copiado para
  `debug/SYS-LOAD/snesticle/`, e o antigo ficou guardado fora do projeto.

Não explicado: a tela preta no PCSX2. Prova: o `launcher_prev.log` e o caminho da ROM.

### MP3 no HMS (passo 8): sem correção, só mensagem e log

Fato: um erro do decodificador que não é recuperável saía do laço sem mensagem (`src/media/hms_engine.c`,
`play_mp3_loop`). Agora esse erro aparece na tela do player. O log ganhou estas linhas: arquivo aberto e tamanho, formato
e resposta do `audsrv_set_format`, primeiro quadro enviado e o resumo do fim. Prova: o `launcher_prev.log` depois de
tentar tocar um MP3.

### The Thing (passo 9): sem correção

Não há nada no código que separe esse jogo. Ele não está no `compat.toml` do Neutrino. Os testes do item 7 continuam
valendo. Agora dá também para testar esse jogo com o OPL: Triângulo, motor OPL.

### Controle USB sem fio (passo 10): sem correção

Fato: o driver do IOP só aceita, sem perfil, uma interface HID, um controle XInput com fio (classe `0xFF`, subclasse
`0x5D`, protocolo `0x01`) ou um controle GIP (`modules/ds34usb/iop/ds34usb.c:210-225`). Com perfil, ele aceita o aparelho,
mas lê os dados como HID.

Suspeita: o receptor sem fio usa outro protocolo. O do Xbox 360 sem fio usa o protocolo `0x81`, mas isso eu sei de
memória e não conferi aqui. Prova: a foto da tela do mapeador com o VID e o PID.

Atualização de 30/12/2026, com o vídeo do usuário (HUB 2.0.1):
- Fato: o controle é o `20BC:5500`. O driver aceita o dongle, e o mapeador parava em "Passo 1/20".
- Fato: no PC, com um controle simulado, o botão usado para acordar o controle entrava na calibração como ruído e
  escondia os botões do mesmo byte. Corrigido em `src/ui/usb_pad_wizard.c`; teste em `tools/pad_teste/rodar.sh`.
- Fato: a `2.0.2-teste`, só com essa correção, não funcionou no console.
- Fato: lido no PC (`tools/pad_teste/leitura_20BC.txt`), o dongle tem três interfaces HID, que mandam a mesma quantidade
  de relatórios. O controle vem na primeira: 9 bytes, sem report ID.
- Fato: com o driver lendo as três (`Release/2.0.3-teste`), o usuário confirmou que o controle funciona no menu do PS2.
  Simulado, o driver antigo para no Passo 1 e o novo faz os 20 passos.
- Fato: com a `2.0.3-teste`, o controle não funcionou no Metal Slug pelo OPL (teste do usuário). Três causas no código: o
  OPL do pacote não lia perfis `.pad`; `src/games/neutrino.c` testava `usb_pad_mgr_get_block(...) == 0`, mas a função
  devolve 1 quando dá certo; e gravava `$PadEmuSettings=1`, que no OPL é Bluetooth sem porta (USB na porta 1 é 256).
- Fato: com a `2.0.4-teste`, o usuário confirmou que funcionou no console (teste pedido: Metal Slug pelo OPL). O que mudou:
  - HUB: com o controle ligado e com perfil, grava `CFG/<ID>.pad` (180 bytes) e liga o PADEMU. No MX4SIO não liga, porque
    o cartão e o PADEMU usam o mesmo barramento (`higorhgon-OPL/src/bdmsupport.c`, aviso do próprio OPL).
  - OPL (`ref_OPLarg/higorhgon-OPL`, fora do git do HUB): lê esse arquivo ao abrir por argumentos e passa ao
    `usb_pademu`, copiado de `modules/pademu`. O `RIPTOPL.ELF` novo tem md5 `3cc325a8...` e já está em
    `debug/SYS-LOAD/opl`; o anterior ficou em `Release/opl_anterior`.
  - `modules/pademu`: lê as três interfaces do dongle (`usbextra.h`, o mesmo código do menu) e devolve a porta ao
    controle original quando não há controle USB.
- Simulado (`tools/pad_teste`, parte 3): com o dongle que trava, o driver antigo do jogo acerta 0/16 e o novo 16/16.
- Fato: com a `2.0.5-teste`, o usuário confirmou que funcionou no console, em jogo da rede. O que mudou: O HUB (`src/games/opl_smb.c`) grava os
  perfis nas chaves `hub_pad0..2` do `conf_network.cfg`, só com o controle ligado. O `OPNPS2LD.ELF` lê
  (`sysload-opl-launcher/src/sysload/hubpad.h`) e carrega os mesmos dois módulos do `RIPTOPL.ELF` aprovado (md5 iguais).
  Simulado: `tools/pad_teste`, parte 4. O `OPNPS2LD.ELF` novo já está em `debug/`; o anterior, em `Release/opl_anterior`.

### Fora destes itens, visto de passagem

- O `debug/SYS-LOAD/` tem o arquivo `SNESticleRevive v1.1.1.elf.bak` (5 MB) solto na raiz, e ele vai para o pacote e
  para o zip. Não mexi nele.

## Favoritos e últimos jogados (2026-12-16, pedido do usuário)

O que foi feito (no código; compilado, ainda não testado no PCSX2 nem no console):
- Módulo novo `src/games/favorites.c/.h`. Ele guarda os dados em `favoritos.txt` e `recentes.txt`, com uma chave por
  linha. Exemplos: `PS2|SLUS_210.65`, `PS1|...`, `APP|<caminho>`, `EMU|SNES|<arquivo>`.
- Onde grava: primeiro na pasta de onde o HUB abriu, depois em `mass:/` e `mass0:/`. A trava do barramento é a mesma
  do `juegos.ini`. No PCSX2, com `HostFs = false`, o `host:` recusa, e os arquivos vão para o pendrive virtual.
- Tela de jogos e listas dos emuladores (`src/ui/games.c`):
  - L1/R1 trocam a vista: TODOS → FAVORITOS → ÚLTIMOS JOGADOS. A escolha vale separada para Meus Jogos e para os
    emuladores.
  - R3 ou SELECT marcam e desmarcam o favorito. O SELECT é para controle sem R3; L2+R2+SELECT continua sendo o
    atalho de 480p.
  - Aparece uma estrela amarela na capa e na linha da lista, e um aviso "ADICIONADO/REMOVIDO DOS FAVORITOS".
  - O ✕ grava o jogo como último jogado antes de abrir. Isso vale para todos os motores, inclusive SMB e ELF.
  - A vista ÚLTIMOS mostra os 10 mais recentes daquela tela. O arquivo guarda 40.
- Mudança do plano: o item "Favorito" no menu do Triângulo não foi feito. O menu de PS2 já tem 11 linhas no limite
  da caixa, e as ROMs de emulador não têm menu. O SELECT cobre o controle sem R3 em todas as telas.
- Correção junto: "Buscar Capa" no menu do Triângulo usava `games_get_at(s_filter, s_sel)` e não a lista que está na
  tela.

Não verificado: aparência da estrela nos temas e nos modos SD, gravação no cartão MMCE, e o tempo de refazer a lista
com muitas ROMs (até 512 itens × 40 recentes; só acontece quando algo muda).

## OPL por argumentos: tela preta no PCSX2 (2026-12-16)

Fatos:
- O `RIPTOPL.ELF` do HD virtual, o do pacote, o de `debug/` e o de `ref_OPLarg/higorhgon-OPL/` têm o mesmo sha256
  (`1466bed1…`). A cópia na imagem foi conferida por hash às 08:22.
- Esse binário foi compilado na própria pasta do fork em 2026-12-01, junto com o `opl.elf`. O fork está no branch
  `feat/mmce-smb-autolaunch`, commit `4bc8ddf`, sem alterações.
- Argumentos: o `LoadELFFromFile` do ps2sdk (`libelf-loader2.a`, função `elf_loader_exec_elf_prepare_arginfo`) põe o
  caminho do ELF como `argv[0]` e copia os outros depois. O OPL recebe `[caminho, arquivo.iso, ID, DVD, bdm]`
  (argc=5), que é o que `src/opl.c:5602-5616` espera. O texto todo cabe no limite de 256 bytes do carregador.
- No modo `bdm` por argumentos, o fork força os drivers de USB, i.LINK, MX4SIO e HD (`miniInit`, `src/opl.c:5017-5022`).
  O próprio código diz: "iLink will break pcsx2 however".
- Ordem dos drivers (`bdmsupport.c:1085-1113`): USB, i.LINK, MX4SIO, HD. O log do PCSX2 para logo depois da recusa
  do i.LINK ("Unsupported console detected").

Suspeita: no PCSX2 o OPL para no driver do MX4SIO. O PCSX2 não emula o MX4SIO, e o driver do próprio HUB já
ficava esperando esse chip no emulador (memória `bancada-pcsx2`). No console, com o MX4SIO de verdade, isso não deve
acontecer.

Conclusão: o OPL por argumentos (modo `bdm`) não dá para provar no PCSX2. O teste tem que ser no console.

Novo log do usuário (2026-12-16, colado no chat): NFS Underground 2 e Battle Stadium D.O.N. pelo motor OPL. Nos dois
jogos o padrão é igual: argumentos certos, troca do IOP pelo OPL, carga do BDM/FAT, "Unsupported console detected" e
nada mais. A trava durou 22 minutos (996 s → 1739 s).
Mais um apoio à suspeita do MX4SIO:
- O fork embute o `mx4sio_bd.irx` do ps2sdk (`Makefile:826`).
- O próprio HUB pula esse driver no PCSX2: `src/irx/irx_loader.c:293-294`, "PCSX2 detectado - ignorando carga para
  evitar deadlock de SIO2 SPI". Essa linha aparece no mesmo log.
Continua como suspeita, porque o OPL não escreve no log em qual driver parou.

## Emuladores sem cartucho e aba PT-BR (2026-12-16, pedido do usuário)

- Os cartuchos desenhados do SNES e do Mega Drive saíram: o código em `games.c` e os arquivos
  `src/gfx/snes_cart_data.*` e `md_cart_data.*` (cerca de 170 KB de imagem no ELF). Os arquivos foram apagados, e o
  git ainda tem a cópia. Agora:
  - o SNES usa a capa no formato do PS2, deitada;
  - Mega Drive, NES e os outros consoles usam a capa do PS2 em pé;
  - o PS1 continua quadrado.
- Aba PT-BR, só em Meus Jogos:
  - L1/R1 agora passam por TODOS → FAVORITOS → ULT. JOGADOS → bandeira do Brasil.
  - Um jogo com "(BR)" no título ou no nome do arquivo entra sozinho.
  - L3 marca e desmarca os outros, que ficam gravados em `ptbr.txt`, no mesmo lugar dos favoritos.
  - Os jogos PT-BR mostram uma bandeira pequena no canto da capa.
- Não verificado na tela: a bandeira, a capa deitada do SNES, e se as quatro abas cabem no rodapé em 720p. Se não
  couberem, o nome da vista aparece junto do contador.
- Motores hoje (fato): só o SNES tem motor no pacote (SNESticle, aberto por `rom=` e `autoload.txt`). O Mega Drive
  procura `SYS-LOAD/pgen/*.elf`, e o NES não tem motor.

## Capas de SNES / Mega Drive não baixavam (2026-12-16)

Fatos, pelo `emulog.txt` do PCSX2:
- POPS: a tarefa de capas termina em 0,1 s ("todas as capas de ROMs de POPS estao presentes").
- SNES (64 ROMs): a tarefa escreve "conferindo capas locais..." e depois mais nada. Nas linhas 3399 a 3450, mais de 2
  minutos, não aparece a contagem nem nenhum "Tentando ... HTTP".
- Mega Drive (211 ROMs): a tarefa nem começa. `covers_start_downloader` só marca "fazer de novo" enquanto a do SNES
  ainda roda.

Causa (código): para cada ROM, `emu_count_missing_cb` chamava `covers_has_emu_cover`, que roda `covers_find_file`
duas vezes. Cada chamada testa uns 10 nomes × 6 extensões em cada pasta que existe, em `mass:` e em `mass0:` (o mesmo
pendrive), e depois lê as pastas inteiras. São dezenas de milhares de aberturas de arquivo antes do primeiro
download. Que isso é só lentidão, e não uma trava, é dedução: o tempo de cada abertura não foi medido.

Correção (`covers_mgr.c`):
- Nos consoles de emulador, menos o POPS, a pasta `COVER` do console é lida uma vez e os nomes ficam na memória.
- Cada ROM é conferida ali (`emu_rom_has_cover`). O POPS continua com a busca antiga.
- Uma capa baixada entra na lista na hora.
- O log mostra "N imagem(ns) ja na pasta ...".

Atenção: as capas dos emuladores só baixam com a tela do console aberta, e com `cover_download=1`. A conferência
dos 60 s do boot cuida só dos jogos de PS2.

## Capas de SNES baixadas mas não aparecem; Mega Drive quadrado (2026-12-16, 2º teste)

Fatos, pelo log do teste:
- O download agora funciona: 37 capas baixaram com HTTP 200 e foram salvas em `mass:/EMULADORES/SNES/COVER`, e
  também 2 do Mega Drive. Houve 127 respostas 404, de jogos que não estão no repositório (traduções, hacks,
  nomes fora do padrão No-Intro).
- Ao abrir a tela, nenhuma capa de SNES carrega ("fim (sem capa)"). As do POPS carregam.

Causas (código):
1. A chave da capa no emulador é `SNES_<slug>|<arquivo>`. `covers_is_valid_serial("SNES_alien_3")` diz que é um
   código de PS2, porque são 4 letras seguidas de `_`. Assim `covers_find_file` só procurava em `<raiz>/COVER`, nunca
   em `EMULADORES/SNES/COVER`. Agora, no modo emulador, a chave nunca é tratada como código de PS2.
2. `GAMES_COVER_KEY_LEN` era 64 e cortava nomes longos (ex.: "Addams Family, The - Pugsley's Sc"), que nunca batem
   com o arquivo. Agora é 128.
3. Mega Drive quadrado: as ROMs de emulador entram com `PLATFORM_APPS` (`emu_manager.c:664`), e a tela desenhava APP
   como quadrado. No modo emulador, agora só o POPS é quadrado, o SNES fica deitado e os outros em pé (como PS2).

- Emuladores sem o card vazio "DISC / No disc" (draw_cover_card volta sem desenhar quando g==NULL no modo emulador). O menu de PS2 nao muda.

## Capas dos emuladores em .c16 (2026-12-16)

Pedido: todas as capas em .c16, como nos jogos de PS2 (baixa, converte e a tela lê o .c16).
- Lugar: `<pasta COVER do console>/<nome da ROM>.c16` (grande) e `_s.c16` (pequena, gravada por último).
  Exemplo: `mass:/EMULADORES/SNES/COVER/Top Gear (USA).c16`.
- Tamanhos:
  - POPS: quadrado, 256x256 e 184x184.
  - SNES: deitado, 256x178 e 184x128. A GS do HUB desenha no máximo 256 de largura (`gfx.c` SLOT_W 256).
  - Mega Drive e os outros: em pé como o PS2, 256x368 e 184x264.
- A tarefa de capas, com a tela do console aberta:
  - tem `.c16` → pronto;
  - tem PNG/JPG na pasta → converte uma vez (a original fica);
  - senão → baixa e grava direto em `.c16`. Só se a imagem não for lida fica o PNG.
  - A conversão roda mesmo com o download desligado; só a rede depende de `cover_download`.
- Tela: lê o `.c16` (1 abertura de arquivo). Sem ele, cai na busca antiga da imagem até a conversão.
- A busca manual de capa do emulador também grava em `.c16`.
- Código: `covers_mgr.c` (bloco "Capas de emulador em .c16") e `cover.c` (`cover_from_image_wh`).

### Teste: capas demoram (2026-12-16)
Fatos, pelo log:
- As 53 conversões para `.c16` do SNES falharam ao gravar em `mass:/EMULADORES/SNES/COVER`. Nenhum `.c16` foi criado.
- Por isso a tela segue decodificando PNG: cerca de 8 s por capa no PCSX2 (ex.: 7833 → 7841 → 7849 s).

Suspeita (não confirmada): disco virtual cheio. Antes da cópia do SYS-LOAD sobravam ~67 MB; depois disso a sessão
baixou 115 PNGs (55 MB). O VHD não pôde ser lido porque o PCSX2 o mantém aberto.

Mudanças:
- `write_single_c16` agora registra o passo e o errno da falha (fopen, cabeçalho, pixels, fclose).
- Imagem que não converte não conta mais como "convertida" e não é baixada por cima.

Confirmado depois (com o PCSX2 fechado): o VHD tinha 64 KB livres de 10 GB. A lixeira do Windows dentro dele
(`$RECYCLE.BIN`, 8637 arquivos, ~807 MB) foi esvaziada com o aval do usuário; agora sobram ~926 MB livres.
Falta retestar no PCSX2 se os `.c16` são gravados e se as capas abrem rápido.

### WonderSwan na Central de Emuladores (2026-12-16)
- Console novo na tabela do HUB: `WONDERSWAN`, extensões `ws,wsc,pc2,zip`, motor `SYS-LOAD/wonderswan/*.elf`
  (o `oswanps2.elf`). ROMs em `EMULADORES/WONDERSWAN/ROM` e capas em `EMULADORES/WONDERSWAN/COVER`.
  Antes ele caía no padrão de pasta desconhecida (extensões do SNES, sem motor).
- Capas: `launcher.ini` ganhou `wonderswan_boxart_url`, padrão
  `https://github.com/herichmarcelo/Project_Covers/tree/main/Covers/WonderSwan`. Busca pelo nome da ROM
  (primeiro o nome exato do arquivo). Formato de PS2 (256x368 / 184x264), gravado em `.c16`.
- Abertura do jogo: o caminho da ROM vai puro em argv[1] (o SNES continua com `rom=`).
  Suspeita, não confirmada: o README do oswanps2 não foi lido (o PCSX2 estava com o disco aberto).
  Se o emulador ignorar o argv, ele abre o menu dele (romlist.ini).

### SELECT na Central de Emuladores: escolher o executável (2026-12-16)
- SELECT abre um navegador de pastas (pastas e `.elf`), começando na pasta do executável atual ou em `SYS-LOAD`.
  [X] entra na pasta ou usa o `.elf`; [O] volta uma pasta (na raiz, fecha); SELECT fecha.
- A escolha vai para o `launcher.ini` como `emu_motor_<ID>=caminho` e vale antes da busca automática.
- PSX: primeiro escolhe qual motor (POPStarter ou Ember), depois o arquivo. POPStarter também muda
  `pops_engine_dir` para a pasta escolhida (POPS.ELF, IOPRP252.IMG e POPS_IOX.PAK ficam junto).
- Na lista de jogos do PSX, o △ (que já existia) escolhe POPStarter ou Ember por jogo; a linha de status
  agora mostra o caminho do executável escolhido. O painel do PSX na Central mostra também o Ember.
- Código: `ui/emulators.c` (bloco "SELECT"), `util/ini.c/h` (`ini_emu_motor`), `games/emu_manager.c`,
  `games/ember.c`, `ui/games.c`.

### Teste do WonderSwan no PCSX2 (2026-12-16)
Fatos, pelo log:
- Console achado: 1 ROM, motor `mass:/SYS-LOAD/wonderswan/oswanps2.elf` (Pronto).
- Capa: o nome com "(PT-BR)" deu 404; o nome limpo deu HTTP 200 e virou `.c16` 256x368 (agora grava, o disco tem espaço).
- O `OSWAN/PS2 v0.1` abre, carrega SIO2MAN/PADMAN/MCMAN da ROM do console e para em
  "Please wait, pad(0,0) is in state EXECCMD". Os módulos ganham id 41-44, seguindo os do HUB (até 40):
  o IOP não foi reiniciado antes dele.
- Ele não carrega driver USB (só cdfs e fileXio); a pasta dele tem SYSTEM.CNF (feito para CD).
Suspeitas (não confirmadas): a tela preta vem do PADMAN carregado duas vezes; e mesmo passando disso ele não lê o pendrive.

Saída: núcleo do RetroArch. O buildbot da libretro tem `mednafen_wswan_libretro_ps2.elf` (Beetle Cygne), e também
`picodrive` (Mega Drive), `fceumm`/`quicknes` (NES), `snes9x2002`. O RetroArch PS2 reinicia o IOP sozinho e usa argv[1]
como ROM (`frontend/drivers/platform_ps2.c`). O HUB agora manda o caminho puro para qualquer `*_libretro*.elf`.
- 2026-12-16: `mednafen_wswan_libretro_ps2.elf` (buildbot de 14/12/2026, 1.959.668 bytes) copiado para
  `SYS-LOAD/wonderswan/` no VHD (hash igual); `oswanps2.elf` guardado em `SYS-LOAD/wonderswan/OSWAN_antigo/`.
  Falta o teste no PCSX2.

### OPL por argumento: tela preta no PCSX2 e "Unsupported console detected" (2026-12-16)
Fatos:
- O `RIPTOPL.ELF` do pacote é o fork do higorhgon (`feat/mmce-smb-autolaunch`), não o RiptOPL do NathanNeurotic
  (`SYS-LOAD/opl/LEIAME.txt`). O md5 do pacote é igual ao de `ref_OPLarg/higorhgon-OPL/RIPTOPL.ELF` (2ab76826...).
- O HUB abriu com `argc=5 ... midia=DVD modo=bdm` (log 43.8753). O OPL recebeu e reiniciou o IOP (log 44.69 e 51.05).
- "Unsupported console detected. Not loading." vem do `iLinkman` do ps2sdk (`iop/iLink/iLinkman/src/iLink.c`):
  ele se recusa quando a BIOS é mais nova que 1.60. A do PCSX2 é 2.00. Não é erro do jogo: o driver de i.Link
  só não carrega (também acontece em PS2 que não têm porta i.Link).
- No modo `bdm`, o fork liga todos os transportes (`src/opl.c:5019-5022`: USB, iLink, MX4SIO, HD) e carrega na ordem
  USB → iLink → **MX4SIO** → HD (`src/bdmsupport.c:1085-1103`). O log para logo depois da linha do iLink.
- O RiptOPL do NathanNeurotic (ramo `rebuild/main`, `src/sources/bdmsupport.cpp`, ~linha 1413) não carrega o MX4SIO
  quando aberto de `host:` e explica: no PCSX2 o teste inicial do `mx4sio_bd` nunca termina (espera um bit do SIO2
  que o PCSX2 não liga) e a tela fica parada para sempre. O fork do higorhgon não tem essa proteção.
- O próprio HUB já evita o MX4SIO no PCSX2 pelo mesmo motivo (`src/irx/irx_loader.c`, `mx4sio_can_load`).

Suspeita forte (não confirmada): a tela preta no PCSX2 é o `MX4SIO_BD` travado no teste inicial. No console de verdade
esse teste termina, então lá o modo `bdm` deve abrir o jogo. Falta o teste no console.
Correção possível: no fork, não carregar MX4SIO (e iLink) quando estiver no PCSX2, e recompilar o RIPTOPL.ELF.

**Correção aplicada no fork (2026-12-16), ainda sem teste:**
- `ref_OPLarg/higorhgon-OPL/src/bdmsupport.c`: nova função `bdmRunningOnEmulator()`. Ela pergunta uma vez se o
  `host:` responde (só o PCSX2 e o ps2client têm esse dispositivo; no console real o `fileXioDopen("host:")` falha na hora).
  Se responder, o OPL não carrega o MX4SIO nem o i.Link: em `bdmShouldQueueModuleLoad`, em `bdmLoadBlockDeviceModules`
  e em `bdmEnsureTransportLoaded`. O HUB usa o mesmo teste (`src/irx/irx_loader.c`, `is_running_on_pcsx2`).
- Não dá para olhar a pasta de onde o OPL abriu, como faz o RiptOPL do NathanNeurotic: o HUB abre o OPL de `mass:/SYS-LOAD/opl`.
- Compilado com `ps2hub-builder` (git instalado no container), `make RIPTOPL.ELF`: só `obj/bdmsupport.o` foi refeito.
  Versão dentro do ELF: `v1.2.0-Beta-3-4bc8ddf-PS2DEVPINNED`. O símbolo `bdmRunningOnEmulator` está no `opl.elf`.
- `RIPTOPL.ELF` novo: md5 `7cc9ded90f10…`, sha256 `55ad51acc16a12de…`, 1.486.212 bytes. Copiado para `debug/SYS-LOAD/opl/`
  e para o pacote `1.0.91-teste` (zip refeito, 142 arquivos). O antigo (md5 `2ab76826…`) ficou guardado no scratchpad.
- Limite: se o PCSX2 abrir sem o `host:` ligado (por exemplo, de um disco), o teste não percebe o emulador e o MX4SIO
  volta a ser carregado.
- Copiado para o HD virtual em 2026-12-16 15:55 (`SYS-LOAD/opl/RIPTOPL.ELF`: md5 antes `2ab76826…`, depois `7cc9ded9…`,
  sha256 igual ao do fork). Falta testar o NFS pelo HUB no PCSX2.
  Prova esperada no log: a linha "Unsupported console detected" some (o i.Link nem é carregado) e o jogo carrega.

### L2: ordem da lista de jogos (2026-12-17)
Pedido: L2, se estiver livre, ordena os jogos em A-Z, Z-A ou agrupados por unidade.
Fatos:
- Na tela de jogos o L2 só era usado junto com R2 e SELECT: o atalho de 480p (`src/app.c:299`) e a exceção do R2 de
  conquistas (`src/ui/games.c`). O L2 sozinho estava livre.
- A lista vinha na ordem da busca, que agrupa por unidade (MX4SIO, MMCE, USB...).
Feito (`src/ui/games.c`, `src/util/ini.c/.h`):
- L2 alterna UNIDADE → A-Z → Z-A. A troca acontece ao **soltar** o L2 e é cancelada se R2 ou SELECT forem apertados junto.
- Vale para Todos, Favoritos, PT-BR e as ROMs dos emuladores; Últimos jogados mantém a ordem em que foram jogados.
- O jogo selecionado continua selecionado depois da troca. Aviso "ORDEM: A-Z" na tela e dica "L2 A-Z" no rodapé
  quando sobra espaço.
- A escolha fica no `launcher.ini` como `games_sort=0|1|2`.
- Compilado: pacote `1.0.91-teste` refeito (142 itens, sem arquivos da Sony, RIPTOPL `7cc9ded9`), `launcher.elf` 5.313.420 bytes.
Falta: testar no PCSX2/console.

### ZSO e Neutrino (2026-12-17)
Fatos:
- O Neutrino do pacote (v1.8.0-61, `SYS-LOAD/neutrino/README.md:168-176`) abre só `.iso` em USB, MX4SIO, MMCE, i.Link,
  HD e rede. O ZSO só aparece no servidor UDPFS do PC (`README.md:214-229`, `--enable-compression`), que descomprime no
  caminho e entrega uma ISO comum ao PS2.
- Por isso o HUB abre `.zso` sempre pelo OPL (`src/ui/games.c:961-962`) e avisa "Formato ZSO requer motor OPL" se faltar o OPL.
- Conquistas não valem para ZSO: o hash do rcheevos precisa da ISO (`src/games/ra_client.c:412-419`).
Decisão do usuário: no celular como servidor de jogos (UDPFS), só ISO, sem conversão.

### VMC Manager: ícone 3D do save no painel de detalhes (2026-12-17)
Pedido (foto do usuário): mostrar o ícone ("ICO") do save no espaço vazio à direita de DIRETORIO / TAMANHO / DATA / ARQUIVO ICONE.
Fatos:
- A lista de jogos já desenha o ícone 3D do save girando (`save_icon_draw`, `src/ui/games.c`), mas procura pelo ID do jogo
  (`SLUS_213.51`), e não por uma pasta de save escolhida num cartão.
Feito:
- `src/games/save_icon.c/.h`: `load_dir_icon()` (o leitor que já existia, separado em função) e duas funções novas:
  `save_icon_request_vmc_save(vmc, pasta)` e `save_icon_draw_vmc_save(vmc, pasta, x, y, ângulo)`. O pedido entra numa fila
  própria de 4 lugares, atendida antes da fila dos jogos, pela mesma thread e sob o mesmo `sio2_lock`. A VMC é aberta à
  parte (o VMC Manager mantém a sua aberta para as operações). Chave do ícone na RAM: "V" + hash do caminho + pasta.
- `src/ui/utilities.c` (painel DETALHES DO SAVE SELECIONADO): o ícone gira numa caixa de 64x64 à direita das quatro
  linhas, que ficam mais estreitas para não passar por baixo dele. Só quando o save tem `icon.sys`. Log:
  "VMC Manager: icone 3D de '<pasta>' em <vmc>: ok / nao achou".
- Pacote `1.0.91-teste` refeito: 142 itens, sem arquivos da Sony, RIPTOPL `7cc9ded9`.
Falta: testar no PCSX2/console (abrir Utilidades > VMC Manager > um cartão > um save).
- Ajuste (2026-12-17, foto do usuário: "muito escuro"): `draw_ram_icon` em `src/games/save_icon.c`.
  - Suspeita forte: nos `.ico` do PS2 a cor do vértice vai até 0x80 (o 1.0 do GS), e o código dividia por 255, deixando o
    ícone pela metade. Agora, se nenhum vértice passa de 0x80, 0x80 vale 1.0 (medido uma vez por ícone).
  - Luz mínima de 0,45 por canal: o lado de costas para as luzes do `icon.sys` ficava quase preto (valor escolhido a olho).
  - Vale também para o ícone da lista de jogos, que usa o mesmo desenho. Pacote refeito (142 itens, sem Sony, RIPTOPL 7cc9ded9).

### Medida do boot: o "antes" (2026-12-17, PCSX2)
Feito: `src/util/boottime.c/.h` + marcas em `src/main.c` e `src/app.c`. O log mostra `BOOT-TEMPO: <etapa> <ms> ms (total)`
e, no primeiro quadro, `BOOT-TEMPO resumo: ...`. Não mede a leitura do `launcher.elf` antes do `main` (isso só aparece
no boot pelo `BOOT.ELF`, em "BOOT: iniciado de ... por BOOT.ELF:<tempo>").

Medido no PCSX2 (HUB aberto de `host:`, pendrive = HD virtual exFAT, tema Crash - Tropical Adventure, 720p, 7 ISOs,
279 ROMs), `emulog.txt` de 2026-12-17 15:40. Total até o primeiro quadro: **6310 ms**.

| Etapa | ms | O que pesa (fato do log) |
|---|---|---|
| IOP e fileXio | 48 | |
| USB (BDM e pendrive) | 623 | espera o pendrive aparecer |
| launcher.ini, idioma e estatísticas | 728 | 348 ms até achar o `launcher.ini` (achado em `mc0:`), 345 ms até achar o idioma |
| controle | 244 | espera o controle ficar pronto (`pad_wait_ready`) |
| vídeo | 40 | |
| som | 148 | |
| **temas** | **1525** | ler os 8 temas: 108 ms; **decodificar o fundo JPEG 1280x720 do tema ativo: ~1300 ms** ("fondo.jpg ... leitura em 105 ms, total 1405 ms") |
| tela inicial | 0 | |
| **jogos** | **1281** | a **primeira ISO de cada pasta leva ~500-575 ms** (mass0:DVD e mass0:DVD/Save Tudo Liberado); as outras ~15 ms. A mesma pasta é varrida com 4 nomes (`mass0:DVD`, `mass0:/DVD`, `mass:DVD`, `mass:/DVD`), mas as repetições custam ~1 ms |
| emuladores | 276 | 211 ROMs de Mega Drive: ~85 ms |
| **outras telas** | **1365** | **~1130 ms antes de "VMC Manager: inicializado"** (procura das VMCs); o idioma é lido de novo (~35 ms) |
| rede e HUB Link | 11 | só o pedido; a rede sobe em segundo plano |
| primeiro quadro | 14 | |

Suspeitas a confirmar antes de mexer (não provadas):
- Fundo do tema: guardar o fundo já convertido (formato do PS2) depois da primeira vez, ou desenhar o primeiro quadro
  com a cor do tema e carregar o JPEG depois. Ganho esperado: ~1,3 s.
- VMC Manager: procurar as VMCs só quando a tela abrir. Ganho esperado: ~1,1 s.
- Primeira ISO de cada pasta: descobrir se é a listagem da pasta ou a leitura da ISO (por exemplo a checagem de
  fragmentos do change `refuse-fragmented-games`) e guardar o resultado por nome + tamanho.
- `launcher.ini` e idioma: ~700 ms procurando em vários lugares; guardar onde foram achados na última vez.
- No console real os tempos de leitura (MMCE, pendrive) são outros: repetir a medida lá.

### Aviso "ULTIMOS JOGADOS" fora da caixa (2026-12-17)
Foto do usuário (480p, tema Crash): ao trocar de aba com L1/R1, o texto do aviso passava da borda direita.
Fato: a caixa tinha largura fixa de 420 pontos (`src/ui/games.c`, "Banner Central Transitorio"), e a letra de título
do 480p é maior. Agora a largura vem do texto (mínimo 300, máximo a tela menos 40) e, se ainda não couber, o texto é
cortado com "..." (`ui_text`). Pacote refeito. Falta ver na TV/PCSX2 em 480p.

## launcher.elf comprimido (2026-12-18)
- O `make release` agora comprime o `launcher.elf` com o `ps2-packer` (5.339.852 -> 1.654.484 bytes). `PACK=0` gera sem compressão.
- O usuário abriu o HUB comprimido no PCSX2 e funcionou. Falta o teste no PS2 físico.
- A conferir no console: o tempo de abertura pelo MMCE, e se o HUB continua sabendo de onde foi aberto (`g_boot_path`,
  usado pelas capas e pelo `PS2HUB.TXT`). Suspeita, sem prova: o stub do `ps2-packer` precisa repassar o `argv[0]`.

## MX4SIO não aparece depois da volta do jogo (2026-12-29, relato do usuário no PS2)
Fato: a volta pelos seis botões chegou ao HUB no console. Os jogos do MX4SIO não apareceram. Causa ainda sem prova: falta
o `launcher.log` da volta. Linhas que decidem:
- `SELECT no boot - driver nao carregado sozinho`: SELECT foi o último botão solto (falha 1);
- `slot 2 tem um Memory Card` ou `sem cartao na ultima busca`: falha 2;
- `MX4SIO-BD carregado` e depois `nenhum cartao SD em 15 s`: o driver entrou e o cartão não respondeu (falta estudar o driver).
Falhas achadas no código e corrigidas:
1. `src/main.c`: só SELECT segurado valia como modo seguro, mesmo na volta. Agora o recado do `ee_core` (`igr_came_back`) conta.
2. `src/games/mx4sio_auto.c`: uma única falha gravava "sem cartão" (`mx4sio_auto=4`) mesmo em quem já teve cartão, e o
   driver não subia mais em nenhum boot. Agora mantém o automático e tenta mais 3 vezes, a cada 3 s.

Resposta do usuário (2026-12-29): desligando e ligando o PS2, os jogos do MX4SIO voltam. Isso descarta a falha 2 como causa (o
"sem cartão" gravado continuaria depois de desligar). Resta a falha 1 ou o cartão, que não perde a energia na volta do jogo.

3. Falha achada no driver: `spisd_init_card()` só mandava `CMD0`. Um cartão interrompido no meio de uma leitura (`CMD18`) pode
   só aceitar `CMD12`. Agora o driver manda `CMD12` quando a resposta ao `CMD0` não é nem "pronto" nem vazia.
   - Teste no PC com cartão simulado (`sh tools/mx4sio_teste/rodar.sh`): preso na leitura, driver antigo 0/1000, novo
     1000/1000; ligado do zero, 1000/1000 nos dois, sem `CMD12`.
   - **Suspeita forte, sem prova:** que o cartão do usuário fica nesse estado. Só o console prova.
   - Não cobre: cartão interrompido no meio de uma gravação (VMC no MX4SIO).

## RiptOPL não abre os jogos (2026-12-29)

Testes no PCSX2 com `HostFs = true`, o RIPTOPL.ELF do pacote e um jogo real (Battle Stadium D.O.N., `MALL_026.04`).

| Teste | Antes | Depois |
|---|---|---|
| `runner_ps2=1` (OPL nas Configurações), jogo sem motor próprio | abre pelo Neutrino | abre pelo RiptOPL, jogo na tela |
| Um pendrive, motor OPL | tela preta, última linha `file 'host0:' can't open` | jogo na tela |
| Dois pendrives, jogo em só um deles, motor OPL | tela preta, a mesma linha | jogo na tela |

Causas:
- `runner_ps2` só era lido e gravado pelo `ini.c` e pelo `settings.c`. Novo `game_config_apply_ps2_default`.
- `host0:` no `ee_core/src/iopmgr.c` e no `imgdrv.c` do fork: o PCSX2 atende o `host:` no lugar do driver. É o mesmo caso
  do commit `b5f824a` do `sysload-opl-launcher`. **Vale só para o emulador**: não explica uma falha no console.
- `autoLaunchBDMGame` ficava com a primeira unidade que respondesse. O OPL numera as unidades por conta própria: num teste, a
  `mass1` do HUB era a `mass0` do OPL. Agora procura o arquivo do jogo em cada unidade, com até 4 novas voltas para um
  cartão lento. Lido no código; o caso da unidade errada não foi visto falhando sozinho, por causa do `host0:`.
- A suspeita antiga da tela preta (MX4SIO no PCSX2) era de outro ponto, corrigido em 2026-12-16.

Compilar o fork: o Makefile não percebe mudança no `ee_core` nem no `imgdrv`. Usar
`make -W ee_core -W modules/iopcore/imgdrv RIPTOPL.ELF` e conferir que o `opl.elf` tem `img0:` e não tem `host0:`.
Mudança em `.h` do HUB: `make clean_objs` antes, porque o Makefile não refaz os `.o` que usam o `.h`.

SMB no console (log da 1.0.89, 2026-12-12): conectou em SMB2, listou 2 jogos e abriu o Burnout 3 pelo `OPNPS2LD.ELF` do
MMCE. O log acaba na troca de programa: não se sabe se o jogo abriu. O lançador mostra os passos `[1/8]` a `[8/8]` na TV.
Não testado de novo hoje: falta um servidor SMB na bancada.

### Com o HUB no MMCE (1.0.94)
O usuário confirmou que a falha é no PS2. No log da 1.0.89 o HUB dele abre de `mmce0:`. Lido no código do fork: `miniInit`
no modo `bdm` carrega o `mx4sio_bd` e depois `resolveBootDirToMass` carrega o `mmceman`, porque o RIPTOPL.ELF veio do
`mmce0:`. O `mx4sio_bd` do OPL é o original, com uma trava do SIO2 diferente da do `mmceman` (`docs/sources.md`, tabela do
SIO2). Agora esse caso pula as configurações globais do OPL. **Suspeita forte, não prova**: o PCSX2 não emula MMCE nem MX4SIO,
e não há log de uma partida pelo RiptOPL no console. No PCSX2 só dá para conferir que o jogo abre sem essas configurações.

## Player HMS na 2.0 (2026-12-30)

Relato: "ele não acha meu MMCE, não roda nem vídeo e áudio via SMB". Tudo abaixo foi conferido no PCSX2, com um servidor SMB
de teste. **Falta o console**: o PCSX2 não emula MMCE nem MX4SIO.

| O que falhava | Causa provada | Como ficou |
|---|---|---|
| MMCE não aparece | a tela só tinha USB, MC0, MC1, HDD e REDE | aba MMCE; leitura em blocos de 2 KB com a trava do SIO2 |
| AVI derruba o HUB | faltavam as opções de compilação do SMS | imagem igual ao quadro do ffmpeg; 15 s de som sem perda |
| MPG sem som, lento na rede | o som era ignorado; leitura de bloco em bloco | cerca de 330 KB/s, contra 55 antes; som completo |
| MPG congela no fim | a `libmpeg` esperava mais dados | passa para o próximo |
| OGG em silêncio | `DSP_IMDCT` recebia sinal e devolvia zeros | pico 25088, contra 25143 no ffmpeg |
| Rede cai | dois usos do SMB ao mesmo tempo e conexão morta | trava no SMB e reconexão em cerca de 1 s |

- A leitura do MMCE foi exercitada com um pendrive no lugar do cartão (mesmo código, outro caminho). Isso prova a lógica, não o
  cartão de verdade.
- **MP3 mudo no console (item 6): continua sem causa conhecida.** O log agora mostra o pico do som (`pico`). Pico maior que
  zero e TV muda quer dizer que o problema vem depois do decodificador.
