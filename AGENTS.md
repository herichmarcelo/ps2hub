# Guia para IAs e novos programadores

PS2 HUB: menu para PlayStation 2, em C, com o ps2sdk. O estudo completo está em
[`docs/ENGENHARIA_PS2_HUB.md`](docs/ENGENHARIA_PS2_HUB.md). Leia a seção do assunto antes de mudar o código.

## Regras

1. **Nada está pronto sem prova.** Diga sempre onde foi testado: console, PCSX2 ou PC. Sem prova, escreva "suspeita".
2. O PCSX2 não simula MMCE, MX4SIO nem as paradas de hardware usadas pelo GSM.
3. **Nada da Sony no repositório ou no pacote:** BIOS, `POPS.ELF`, `POPS_IOX.PAK`, `IOPRP252.IMG`. Nem jogos.
4. O `ember.elf` vai sem modificação e com a licença dele.
5. Nunca grave senha, token ou chave no log ou no Git. A chave que assina as atualizações fica fora do projeto.
6. Não fixe a unidade: o usuário pode usar MMCE, pendrive, MX4SIO, HD ou rede.
7. Textos da tela e documentos em português simples. Mudou algo que o usuário vê? Registre no `CHANGELOG.md`.
8. Não publique nem envie nada ao GitHub sem o dono pedir.

## Comandos

```sh
docker build -t ps2hub-builder .   # uma vez
sh scripts/build.sh debug          # debug/launcher.elf
sh scripts/build.sh release        # Release/<VERSION>/, não sobrescreve
sh tools/capas_teste/rodar.sh      # os outros testes: tools/*_teste/rodar.sh e tools/atualizacao/teste.sh
```

- Mudou um `.h`? Rode `make clean_objs` antes: o `Makefile` não refaz os `.o` que o usam.
- `debug/` não está no Git. Extraia nela o zip da última release para ter os motores e o `ee_core.elf` original.

## Onde mexer

| Quero mudar | Arquivos |
|---|---|
| Como um jogo abre | `src/games/launch.c`, `src/games/neutrino.c`, `src/games/opl_smb.c`, `src/loader.c` |
| Emuladores | `src/games/emu_manager.c`, `src/ui/emulators.c` |
| PS1 | `src/games/ember.c`, `src/games/popstarter.c` |
| Volta do jogo e GSM do Neutrino | `modules/ee_core_igr/`, `src/games/igr.c`, `src/games/gsm.c` |
| Drivers do IOP | `src/irx/irx_loader.c`, `modules/` |
| Capas | `src/games/covers_mgr.c`, `src/games/boxart_index.c` |
| Rede e atualização | `src/net/` |
| Vídeo | `src/gfx/gfx.c` |
| Controle USB | `src/input/`, `modules/freepad/`, `modules/opl_patches/` |
| Telas e textos | `src/ui/`, `src/util/i18n.c` |

## Armadilhas

- `sio2_lock()` não é recursiva. Use-a em todo caminho para o qual `sio2_path_uses_bus()` devolve 1.
- MMCE carrega antes do MX4SIO.
- Nunca use `TerminateThread` em uma thread que pode estar em uma operação de arquivo.
- `LoadELFFromFile` reinicia o IOP; `run_loader` não. Não chame `sceSifExitRpc()` antes do primeiro.
- As pilhas das threads são pequenas: variável grande vai para `static` ou `malloc`.
- Leituras e gravações no MMCE: buffer alinhado a 64 bytes, em blocos de 2048.
- `clock_t` tem 32 bits. Multiplique em `long long`.
- `fileXioOpen` usa `FIO_O_*`, e não `O_*`.
- Neutrino: até 255 letras de argumentos e arquivo em até 64 pedaços.
- Login SMB recusado não se repete: o Windows bloqueia a conta.

## Receitas

**Novo emulador**
1. Descubra no código dele quais drivers carrega e como recebe o jogo. Ele reinicia o IOP?
2. Crie `EMULADORES/<CONSOLE>/` com `sistema.ini` ([guia](docs/guia_emuladores.md)). Muitas vezes isso basta.
3. Se for um núcleo do RetroArch, o nome precisa ter `libretro`. O jogo vai puro em `argv[1]`.
4. Outro contrato? Ajuste `is_libretro()`, `motor_can_read()` e a montagem do `argv` em `emu_launch_game()`.
5. Teste com o jogo no pendrive **e** no MMCE.

**Novo driver do IOP**
1. Ponha o código em `modules/<nome>/`, com um `ORIGIN.md`: de onde veio, commit, licença e o que mudou.
2. Carregue em `src/irx/irx_loader.c`. Se usar o SIO2, siga a trava 1.2 (seção 5.2 do guia).
3. Escreva a linha de log com o id e o retorno da carga.

**Nova tela**
1. Copie uma pequena de `src/ui/` e declare em `src/ui/screens.h`.
2. Passe todo texto pelo `i18n`. Confira em 480i, onde cabe menos.

**Defeito no console**
1. Peça `launcher_prev.log`, `partidas.txt` e `vigia.txt`, ou use `tools/pegar_logs.py`.
2. A última linha antes da troca de programa diz de quem é o problema.
3. Corrija uma coisa por vez, gere uma versão `-teste` e diga exatamente o que o usuário deve olhar.
