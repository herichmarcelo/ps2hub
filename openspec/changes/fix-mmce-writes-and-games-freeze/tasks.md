# Tasks

## 1. Instalador do BOOT.ELF (design D1, D2)

- [x] 1.1 Em `src/fs/boot_installer.c`, criar `write_file_chunked(path, data, size)`: `open` com `O_WRONLY|O_CREAT|O_TRUNC`, laço de `write` em blocos de 2048 bytes conferindo cada retorno, e conferência do retorno de `close`. Devolve os bytes gravados. Verificar compilando com `make debug` sem avisos novos nesse arquivo.
- [x] 1.2 Criar `verify_file(path, data, size)`: relê com `open`/`read` em blocos de 2048 bytes e compara com `memcmp`. Devolve 1 se o tamanho e o conteúdo baterem. Verificar compilando com `make debug`.
- [ ] 1.3 Trocar o `fwrite` de `boot_installer_install_dev()` pelo fluxo do D2: gravar `BOOT/BOOT.TMP`, verificar, apagar o `BOOT.ELF`, renomear. Se o `rename` falhar, gravar direto em `BOOT.ELF` e verificar. Em qualquer falha, apagar o arquivo incompleto e devolver uma mensagem com os bytes gravados. Verificar no PCSX2 instalando em `mc0:` e conferindo no log `BootInstaller: verificado <n> bytes` com n = `size_boot_stub_elf`.
- [ ] 1.4 Registrar no log o tamanho gravado, o tamanho relido, se o `rename` funcionou e o caminho final. Verificar no log do PCSX2 da tarefa 1.3.

## 2. Log em arquivo que sobrevive a travamento (design D3)

- [x] 2.1 Em `src/util/log.c`, trocar o `FILE *s_file` por um caminho guardado (`s_log_path`). Gravar cada linha com `open(O_WRONLY|O_APPEND|O_CREAT)` + `write` + `close`, protegido por um semáforo criado em `log_init()`. Manter o `host:launcher.log` do PCSX2 funcionando. Verificar no PCSX2 que `launcher.log` contém as linhas do boot.
- [ ] 2.2 Em `log_open_file()`, manter `remove(prev)` + `rename(cur, prev)`. Se o `rename` falhar e `cur` existir, copiar o conteúdo em blocos de 2 KB para `prev` e apagar `cur`. Depois gravar as linhas do buffer. Verificar no PCSX2, iniciando duas vezes, que `launcher_prev.log` tem a sessão anterior.
- [x] 2.3 Em `src/main.c`, confirmar que, iniciado de `mmce0:/launcher.elf` sem pendrive, a pasta usada é `mmce0:/`, e registrar `LOG: gravando em <caminho>` como primeira linha do arquivo. Verificar no PCSX2 que a linha aparece com o caminho `host:` ou `mass0:/`.

## 3. Acesso seguro ao SIO2 (design D4, D5)

- [x] 3.1 Em `src/irx/irx_loader.c`/`.h`, criar `sio2_lock()`/`sio2_unlock()` (semáforo de contagem 1, criado junto com o `iop_mod_lock`), com comentário dizendo que só funções folha podem usá-la. Verificar compilando com `make debug`.
- [x] 3.2 Em `src/games/scan.c`, envolver com `sio2_lock()`/`sio2_unlock()` cada `opendir`, laço de `readdir` e `closedir` de `scan_directory()` quando o caminho for `mmce*:` ou uma unidade MX4SIO, travando por diretório. Verificar no PCSX2 que a lista de jogos continua aparecendo igual (no PCSX2 o caminho é `host:`, que não usa a trava).
- [ ] 3.3 Em `src/games/save_icon.c`, pular `mcN:` no slot do MMCE (D5) e envolver com a trava os acessos a `mc*:` e `mmce*:`. Verificar no PCSX2 que os ícones de save de `mc0:` continuam aparecendo (sem MMCE, nada é pulado).
- [ ] 3.4 Em `src/games/covers_mgr.c`, envolver com a trava as leituras de capas quando a raiz é `mmce*:`. Verificar no PCSX2 que as capas continuam aparecendo.

## 4. Entrada em Meus Jogos: log de etapas e modo L1 (design D6)

- [x] 4.1 Em `src/app.c`, registrar `Jogos: <etapa> inicio` e `Jogos: <etapa> fim (<ms> ms)` para rede, capas e SMB. Em `src/ui/games.c`, fazer o mesmo para a varredura de jogos, o primeiro carregamento de capa e a primeira busca de ícone. Verificar no log do PCSX2 que cada `inicio` tem o seu `fim`.
- [ ] 4.2 Ler o L1 ao entrar em SCREEN_GAMES. Se estiver pressionado, ligar `g_games_diag`, registrar `Jogos: modo diagnostico (L1)` e pular rede, capas, SMB e `save_icon_request()`. Desligar a flag ao sair da tela. Verificar no PCSX2 que, com L1, o log mostra o modo diagnóstico e não mostra `rede inicio`.
- [x] 4.3 Documentar no `CHANGELOG.md` (1.0.78) as correções do BOOT.ELF no MMCE, do log no MMCE e do travamento, e a dica do L1. Verificar que a entrada existe e cita o L1.

## 5. Release e teste no console

- [x] 5.1 Mudar `VERSION` para 1.0.78 e rodar `make release`. Verificar que `Release/1.0.78/` existe e que `BOOT/BOOT.ELF` tem o tamanho de `size_boot_stub_elf`.
- [ ] 5.2 Pedir ao usuário que teste no SCPH-90001 com MMCE: gravar o BOOT.ELF pelo assistente e conferir no PC que `E:\BOOT\BOOT.ELF` tem o tamanho correto e inicia; entrar em "Meus Jogos" com e sem L1; mandar `launcher.log` e `launcher_prev.log`. Verificar com o tamanho do arquivo e os logs recebidos.
- [ ] 5.3 Ler os logs. Se ainda travar, identificar a última etapa com `inicio` sem `fim` e registrar no `design.md` o próximo passo. Verificar que os cenários da spec `games-screen-entry` passam no console ou que a causa restante está documentada.

## Workflow follow-up

- Commit das mudanças e tag `v1.0.78` depois do teste no console, com aprovação do usuário.
- Arquivar a change com `openspec archive fix-mmce-writes-and-games-freeze`.
- Se o log mostrar o mesmo limite de 4 KB em downloads ou VMC no MMCE, abrir uma change separada.

## 6. Ajustes após o teste 1 (design D7, D8)

- [x] 6.1 Em `boot_installer.c`, copiar cada bloco para um buffer estático alinhado em 64 bytes antes do `write`, apagar o arquivo antes do `open` (sem `O_TRUNC`) e registrar o retorno e o errno do primeiro `write` que falhar. Verificar compilando com `make debug`.
- [x] 6.2 Em `log.c`, gravar cada linha a partir de um buffer estático alinhado. Verificar compilando com `make debug`.
- [x] 6.3 Em `save_icon.c`, mudar a prioridade da thread para 0x50, pular `mc0:`/`mc1:` sempre que o `mmceman` estiver ativo e registrar cada passo da busca local. Verificar compilando com `make debug` e conferindo os textos novos no ELF.
- [x] 6.4 Gerar a 1.0.79 (VERSION e CHANGELOG) com `make release`. Verificar que `Release/1.0.79/BOOT/BOOT.ELF` tem o tamanho de `size_boot_stub_elf`.

## 7. Travamento no Gerenciador de Arquivos (1.0.80, em 480i)

- [x] 7.1 Análise do log 1.0.80: depois de `Ecra: 0 -> 7` não há nenhuma linha, nem a `Vida:` (travamento real, antes de t=250 s). A verificação de capas (`covers_dl: verificando capas locais...`) começou e não terminou.
- [x] 7.2 1.0.81 só de diagnóstico: vigia (watchdog), passos do Gerenciador e do Filer, `inicio`/`fim` por jogo na verificação de capas, dono do SIO2 e informações do sistema
- [x] 7.3 Teste 1.0.81: o Gerenciador não travou. O travamento veio em Meus Jogos, em t≈105 s, durante a verificação de capas (11/69), e o log parou sem nenhum aviso do vigia. Fatos: a tarefa principal tem prioridade 1 e o vigia tinha 2; o log usa uma trava única para todas as tarefas.
- [x] 7.3b 1.0.82: vigia com prioridade 0, retrato de todas as tarefas gravado direto em vigia.txt no outro dispositivo, e registro de quem está gravando no log
- [x] 7.3c 1.0.83 (antes do teste da 1.0.82): o acesso a arquivos do EE passa por uma fila única no IOP (fileXio). Se ela trava, nem o vigia.txt é gravado. A 1.0.83 mostra o retrato na tela quando a gravação não termina em 8 s e anota a operação de arquivo de cada thread (_open/_read/_write/_close/_stat via --wrap)
- [x] 7.3d Teste 1.0.83: travou entre t=60 e 70 s em Meus Jogos, sem vigia.txt. A ultima linha repete o padrao da 1.0.81: verificacao de capa com capa=0 para uma capa que existe (SLES-50472.c16, carregada na mesma sessao; na 1.0.81, SLUS-20062.c16). Antes dela, o icone de save registrou "inicio" e nao chegou a linha seguinte (no codigo, so ha o sio2_lock entre as duas). Os 3 travamentos registrados (1.0.80, 1.0.81, 1.0.83) ocorreram com a verificacao automatica de capas rodando, ate ~1 min depois do inicio dela. A verificacao abre arquivos em mmce0:, mmce1: (slot 2 tem MX4SIO, nao MMCE), mass0:, mass1: sem a trava do SIO2.
- [x] 7.3e Teste A/B (1.0.83, 1 sessao, nao 2): download de capas desligado desde o boot (nenhuma linha `covers_dl` no log). Cerca de 3 min em Meus Jogos (t≈3-105 s e 120-180 s, Configuracoes no meio), sem travar e sem retrato do vigia. Indicacao a favor da verificacao como gatilho, mas 1 sessao de 3 min nao e prova. O Gerenciador de Arquivos nao foi usado nesta sessao.
- [x] 7.3f Travamento novo na partida de SLUS_206.24 pelo Neutrino (foto da tela do vigia em t=248 s + vigia.txt de t=183/190 s + log):
  - O log termina no argv[10] (launcher.log:1605). Pelo codigo, em seguida vem `covers_shutdown()` e `save_icon_shutdown()` (neutrino.c:531-532), que fazem TerminateThread/DeleteThread (covers_mgr.c:2543-2544, save_icon.c:915-916).
  - Na foto as threads t10 (icones, p80) e t11 (capas, p72) nao existem mais, mas o SIO2 segue marcado "tid=11 ha 69s": t11 foi apagada segurando a trava do SIO2.
  - A principal (t1) esta ha 51 s no `open` de mass0:/launcher.log e o gravador do vigia (t7) ha 48 s no `open` de mass0:/vigia.txt; as duas esperam o mesmo semaforo #28.
  - #28 e a trava unica do fileXio: o fileXioOpen do launcher.elf 1.0.83 faz WaitSema(trava) -> WaitSema(conclusao) -> sceSifCallRpc -> SignalSema(trava), e o sceSifCallRpc cria um semaforo temporario por chamada (por isso #46/#48 no vigia.txt). Em t=183/190 s t1 e t11 se revezavam no #28. Duas threads esperando o mesmo semaforo so e possivel na trava (a conclusao so e esperada por quem ja tem a trava).
  - Nenhuma thread viva esta dentro de um acesso a arquivo fora as duas que esperam. Conclusao: a t11 foi morta dentro de um acesso a arquivo, com a trava do fileXio presa; dali em diante todo acesso a arquivo espera para sempre.
  - Antes, de t≈179 s em diante, a t11 ficou mais de 18 s com o SIO2 testando nomes de capa de SLUS_216.61 em mmce0:/ART (`covers_find_file` testa ate 47 nomes x 6 extensoes por pasta).
  - Mesmo padrao (espera curta e depois TerminateThread) existe no tocador de midia (hms_engine.c:1205) e na Loja (store.c:685), fora de Meus Jogos e do Gerenciador.
- [ ] 7.4 Partida pelo Neutrino sem matar threads no meio do trabalho:
  - capas, download de capas e icones recebem um pedido de parada e param sozinhos num ponto sem trava, conferindo o pedido entre um arquivo e outro, inclusive dentro de `covers_find_file`;
  - so depois sao apagados; espera maxima de 10 s por tarefa;
  - se uma tarefa nao parar, ela nao e morta e o log diz qual;
  - o log registra o tempo de cada parada.
  - Verificar no console: iniciar um jogo logo apos entrar em Meus Jogos, com capas carregando, 3 a 5 vezes, sem travar.
  - Implementado na 1.0.84 (covers_mgr.c: `covers_shutdown`, `cover_loader_park`, paradas em `covers_find_file`, `covers_load_c16_dim` e na verificacao do download; save_icon.c: `save_icon_shutdown`, parada no inicio do laco e na busca local). Release/1.0.84 gerada sem erros; os textos `Partida:` estao no launcher.elf (SHA256 3ac2418a...). Falta o teste no console.
  - Teste parcial em 2026-12-09, na 1.0.85 (que inclui a 1.0.84): 2 partidas sem travar, com as tarefas paradas em 10 ms (carregador de capas) e em 50 ms e 20 ms (icones). Nenhuma partiu com a conferencia de capas rodando. Faltam 1 a 3 partidas, entre elas uma antes dos 60 s e uma logo ao entrar em Meus Jogos, com a conferencia rodando.
- [ ] 7.5 Travamento em Meus Jogos com o download de capas ligado: reproduzir com a versao da 7.4 e fotografar a tela do vigia. Corrigir so com base no retrato.
  - A 1.0.85 (change `centralize-covers-in-cover-folder`) troca a verificacao que estava rodando quando o log parou (7.1, 7.3): agora e 1 arquivo por jogo em `<casa>/COVER`, com a trava do SIO2. Isso nao prova a causa do travamento. O teste desta tarefa passa a ser a 6.3 daquela change: Meus Jogos por 5 min com o download ligado; se travar, foto da tela do vigia.
