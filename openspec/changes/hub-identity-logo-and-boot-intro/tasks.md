# Tarefas

Provas do PCSX2 (2026-12-17): fotos e logs em
`C:\Users\Herich_Marcelo\AppData\Local\Temp\claude\s\970098512462\scratchpad\fotos\` (pasta temporária), com
`teste.py` e `build.sh` na pasta de cima. Imagem de pendrive com 14 jogos falsos (12 em `DVD`, 2 em `CD`),
`HostFs = true` (o HUB pula MMCE e MX4SIO no emulador).

## 1. Logo H

- [x] 1.1 Trocar o corpo de `splash_mark()` em `src/gfx/splash.c` pelo logo H em vetor (design D1), com `FG` e
  `ACID`, mantendo o desvio do Sly Cooper; verificar: `launcher.elf` compila sem aviso novo nesse arquivo.
  Prova: `make launcher.elf` sem aviso em `splash.c` (o `seg`/`stroke` que só o "Ø" usava foram tirados).
- [x] 1.2 Atualizar o comentário de `splash_mark` em `src/gfx/splash.h` e o cabeçalho de `src/ui/hub.c`;
  verificar por leitura. Também `hub_logo()` declarado em `splash.h`.
- [x] 1.3 Teste no PCSX2: fotos do Início em 2 temas de cores diferentes e no cabeçalho compacto (SD); verificar
  que o H, os octógonos, as miras e as cantoneiras aparecem com as cores do tema.
  Prova: `a1_home.png` (NULD, 720p, destaque verde-limão), `tech_home.png` (Techstep, amarelo),
  `papel_sd_home.png` e `sd2_r008_013.9.png` (Papel, 480i, cabeçalho compacto, vermelho e texto escuro).
- [ ] 1.4 Teste de aprovação no console: foto da TV com o cabeçalho do Início em 720p e em 480p. **Falta.**

## 2. Contadores e intro

- [x] 2.1 Contar jogos por dispositivo em `src/games/scan.c` (`games_scan_dev_count`) e ROMs/consoles em
  `src/games/emu_manager.c` (`emu_boot_rom_total`); verificar que a soma por dispositivo é igual ao total.
  Prova: a intro mostrou USB 14 e TOTAL 14 com "Varredura rapida concluida: 14 jogo(s)" no log (`a1_log.txt`).
- [x] 2.2 Criar `src/ui/intro.c`/`.h` (thread 0x70, logo, linhas por dispositivo, estado de HD/SMB, emuladores)
  e os textos em `src/util/i18n.c`; ligar em `src/app.c` entre `games_init` e `emulators_init`; `Makefile`;
  verificar: compila. Prova: `make release` saiu com 0.
- [x] 2.3 Log com tempo: "Jogos: varredura fim (N jogos, T ms)", "Emuladores: varredura fim (...)" e
  "Intro: Q quadros em T ms"; verificar as linhas no log do PCSX2. Prova (`a1_log.txt`):
  `Jogos: varredura fim (14 jogos, 245 ms)`, `Emuladores: varredura fim (5 consoles, 0 ROMs, 103 ms)`,
  `Intro: 22 quadros em 358 ms (espera do ultimo quadro: 8 ms)`.
- [x] 2.4 Teste no PCSX2: foto da intro com a contagem subindo e tempo comparado com a mesma compilação sem a
  chamada da intro (mesma imagem). Prova: fotos `a1_r005..a1_r008` (USB 1 → 10 → 14); tempo da varredura de
  jogos 246 e 246 ms sem intro (`s1_log.txt`, `s2_log.txt`) e 245, 245 e 245 ms com intro (`a1`, `i2`, `i3`);
  emuladores 103 ms nos cinco. Custo medido da intro: a espera do último quadro, 2 a 8 ms.
  Em 480i o "ã" de "não achado" saía como "Û" (letra SD): o texto virou "ausente" (`sd2_r006_013.1.png`).
- [ ] 2.5 Teste de aprovação no console: tempo da varredura no `launcher.log` com a 1.0.91-teste (com intro) e com
  um pendrive igual na versão anterior, e foto da intro na TV. **Falta.** No console a varredura leva mais tempo
  que no PCSX2 (USB e MMCE de verdade), então a intro deve ficar mais tempo na tela.

## 3. Pacote

- [x] 3.1 Atualizar `CHANGELOG.md` (1.0.91) com o logo e a intro; verificar por leitura.
- [x] 3.2 Apagar `Release/1.0.91-teste` e rodar `make release APP_VERSION=1.0.91-teste`; verificar: 142 itens
  (ou explicar a diferença), nenhum arquivo da Sony, `SYS-LOAD/opl/RIPTOPL.ELF` com md5 começando em 7cc9ded9.
  Prova: zip com 142 itens (a pasta tem 144: os 142, o zip e o `SHA256SUMS.txt`; mesma lista do pacote anterior),
  nenhum `bios.bin`, `Scph7003.bin`, `IOPRP252.IMG`, `POPS.ELF` ou `POPS.PAK` no zip, md5 do RIPTOPL.ELF
  `7cc9ded90f10b10a48b8abd02d672603`, e o `launcher.elf` do pacote tem o texto "Intro: ligada".
