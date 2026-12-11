# Tasks

## 1. Código

- [x] 1.1 `src/games/launch.c/.h`: `launch_show`, `launch_stop_tasks` e `launch_resume_tasks`. Prova: testes 7 a 14
- [x] 1.2 Os sete caminhos chamam `launch_stop_tasks` depois da mensagem e antes de desligar SMB, rede, HDD, som e tela. Prova: testes 7 a 13, linhas `Partida (...)`
- [x] 1.3 OPL: mensagem e parada antes de gravar os arquivos de configuração. Prova: testes 8 e 9
- [x] 1.4 Ember: mensagem, SMB e rede desligados. POPStarter: vigia desligado. Prova: testes 10 e 11
- [x] 1.5 `downloads_shutdown`: a fila para e guarda o `.part`. Prova: compila e é chamada nos sete caminhos. Não foi testada com um download em andamento
- [x] 1.6 `smb_manager_shutdown`: espera a conexão em andamento e não destrói a conexão em uso. Prova: compila. Não foi testada com um servidor SMB
- [x] 1.7 `filer_launch_elf`: se o programa não abrir, as tarefas e o vigia voltam. Prova: teste 14
- [x] 1.8 OPL sem `sceSifExitRpc` antes de `LoadELFFromFile`. Prova: teste 8 (a 1.0.86 travou, a 1.0.87 abriu)
- [x] 1.9 POPStarter com `run_loader` e o nome do jogo em `argv[0]`. Prova: testes 10 e 16
- [x] 1.10 Aviso na tela quando um `.ELF` não abre. Prova: teste 14

## 2. Teste no PC

- [x] 2.1 PCSX2, com um programa sonda no lugar de cada programa: os sete caminhos abrem com a tarefa de capas trabalhando, e o log mostra `Partida (<caminho>)` antes da abertura. Os argumentos são os da 1.0.86, menos no POPStarter, que mudou de propósito. Prova: testes 7 a 13. OPL pela rede: com uma cópia de teste e sem servidor
- [x] 2.2 PCSX2: um `.ELF` inválido volta para o HUB, e as capas voltam a carregar. Prova: teste 14
- [x] 2.3 PCSX2: a mesma sonda na 1.0.86. O OPL travou; os outros abriram. Prova: teste 8 e `docs/sources.md`, "Abertura de jogos e programas"

## 3. Versão

- [x] 3.1 `VERSION` 1.0.87, `CHANGELOG.md` e `make release`. Verificar no `launcher.elf`, pela desmontagem, que os sete caminhos chamam `launch_stop_tasks` antes de `smb_manager_shutdown`. Prova: desmontagem do `launcher.elf` da `Release/1.0.87` em 2026-12-10, os sete nessa ordem

## 4. Teste de aprovação no console (1.0.87)

- [ ] 4.1 Pelo Neutrino: entrar em Meus Jogos e abrir um jogo na hora. O log mostra `Partida (Neutrino)` com o tempo, e o jogo aparece na TV
- [ ] 4.2 Por cada outro caminho que o usuário usa (OPL, POPStarter, Ember, emulador, `.ELF`): abrir na hora em que as capas carregam. Anotar o tempo de cada linha `Partida (<caminho>)`
- [ ] 4.3 Abrir um `.ELF` inválido em Arquivos: o aviso aparece, e em Meus Jogos as capas e os ícones voltam a carregar
