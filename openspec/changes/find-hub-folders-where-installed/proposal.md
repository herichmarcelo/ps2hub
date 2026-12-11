# Proposal

## Why

Com o HUB instalado no MMCE, os temas da pasta `THEMES` não aparecem. No PCSX2 eles aparecem, porque lá o HUB fica
num pendrive.

**Fatos:**
- O HUB procura temas numa lista fixa: pendrive, HDD, memory card e PC. A lista não tem `mmce0:` nem a pasta de onde
  o HUB foi aberto (`src/gfx/theme.c:110-128`, `s_search_roots`).
- O log do console confirma: aberto de `mmce0:/launcher.elf`, o HUB ficou com 13 temas (86a:10 e :27). Os temas que
  já vêm dentro do programa são exatamente 13 (`src/gfx/theme.c`, `s_builtin_themes`).
- A mesma falha existe em dois outros lugares:
  - `PADS` (perfis de controle USB): lista fixa sem o MMCE (`src/input/usb_pad_mgr.c:20-31`). O log do console diz
    `USB PAD: Nenhuma pasta PADS/ encontrada no armazenamento` (86a:17).
  - `juegos.ini` (opções de cada jogo): lido e gravado só no pendrive ou no PC (`src/games/config.c:10-16` e
    `game_config_save`). Sem pendrive, a opção escolhida não fica guardada.
- O MMCE guarda o arquivo de configuração gravado pelo HUB. O valor lido de `mmce0:/SYS-CONF/launcher.ini` (86a:11)
  mudou de uma abertura para outra: modo de vídeo 3 na 1.0.78, 0 na 1.0.79 e na 1.0.80, 6 na 1.0.85 e na 1.0.86
  (linha `PS2 Launcher & NULD Console Hub v... (video_mode=N)` de cada log); tema NULD até a 1.0.80 e Aurora depois
  (86a:27). A linha "salvo com sucesso" sozinha não prova nada: o HUB a escrevia sem conferir o arquivo.

**O que não se sabe:** se a pasta `THEMES` do cartão do usuário está em `mmce0:/THEMES` ou em outro lugar. O log da
1.0.86 não diz.

**Pedido do usuário (2026-12-10):** a pasta `THEMES` tem que ser achada no MMCE ou onde o HUB estiver instalado.

## What Changes

- **Temas:** o HUB procura primeiro em `<casa>/THEMES` e `<casa>/THEME`, e só depois na lista antiga. `<casa>` é a
  pasta de onde o `launcher.elf` foi carregado, a mesma de `SYS-CONF` e `COVER`.
- **MMCE na lista:** com o driver do MMCE carregado, `mmce0:/THEMES` e `mmce0:/THEME` também entram, mesmo com o HUB
  aberto de outro lugar.
- **Sem repetir:** a pasta que já foi lida não é lida de novo com outro nome (`mass:` e `mass0:` são o mesmo
  pendrive).
- **Leitura da imagem de fundo:** em blocos, com a trava do barramento quando o tema está no MMCE, no MX4SIO ou no
  memory card.
- **Log:** uma linha por pasta de temas achada, com o número de temas e o tempo gasto. Sem nenhuma, uma linha diz
  onde o HUB procurou.
- **PADS:** a mesma ordem, `<casa>/PADS` primeiro.
- **juegos.ini:** o HUB usa o arquivo que já existe. Quando não existe nenhum, cria em `<casa>`.

**Fora desta mudança:**
- o VMC Manager de Utilidades, que só olha `mass:/VMC`;
- a pasta do POPStarter, que só funciona do pendrive;
- mudar de lugar temas, perfis ou opções que o usuário já tem.

## Capabilities

### New Capabilities
- `hub-folders`: onde o HUB procura os temas, os perfis de controle USB e as opções de cada jogo.

### Modified Capabilities
Nenhuma (`openspec/specs` ainda não tem specs).

## Impact

- `src/util/ini.c` e `ini.h`: a função que diz a casa do HUB passa a ser pública.
- `src/gfx/theme.c`: busca dos temas, dos ícones do tema e leitura da imagem.
- `src/input/usb_pad_mgr.c` e `src/games/config.c`.
