# Guia dos emuladores do PS2 HUB (1.0.91)

Este guia explica a **Central de Emuladores**:
- onde criar as pastas;
- como ligar cada emulador ao seu executável (`.elf`);
- como o HUB abre o jogo e baixa as capas;
- o que já foi testado e o que ainda falta.

Cada fato traz a fonte: arquivo e linha do código ou linha do log do PCSX2. O que ainda não foi testado está marcado como
**pendente**.

---

## 1. Pastas

O HUB junta os jogos da pasta `EMULADORES/` de todas as unidades (desde a 2.1.2-teste): MMCE, pendrive, MX4SIO, HD
interno e rede. No HD, a pasta fica na raiz da partição `+OPL` ou `__common`. Na rede, na raiz do compartilhamento.
O executável é procurado em `SYS-LOAD/` na mesma ordem, menos na rede.

O núcleo do RetroArch (Mega Drive e WonderSwan) só lê pendrive, MX4SIO e HD. Se o jogo está no MMCE ou na rede, o HUB
copia o jogo para `SYS-LOAD/hub_tmp`, numa dessas unidades, e abre de lá. Sem nenhuma delas, ele avisa e não abre. As
gravações e a configuração do núcleo ficam na unidade usada, em `SYS-LOAD/<pasta do emulador>/retroarch`.

```text
(raiz do pendrive ou do cartão MMCE)
├── EMULADORES/
│   ├── SNES/
│   │   ├── ROM/        ← os jogos (também vale ROMS/ ou roms/)
│   │   ├── COVER/      ← as capas, criadas pelo HUB
│   │   └── sistema.ini ← opcional (ver seção 4)
│   ├── MEGADRIVE/
│   ├── WONDERSWAN/
│   │   ├── ROM/
│   │   └── COVER/
│   └── POPS/           ← jogos de PS1 (.VCD)
└── SYS-LOAD/
    ├── snesticle/      ← executável do SNES
    ├── pgen/           ← executável do Mega Drive
    ├── wonderswan/     ← executável do WonderSwan
    ├── pops/           ← POPSTARTER.ELF + POPS.ELF, IOPRP252.IMG, POPS_IOX.PAK
    └── ember/          ← ember.elf (segundo motor do PS1)
```

Regras:
- **O nome da pasta é o ID do console.** `EMULADORES/WONDERSWAN` vira o console `WONDERSWAN`. Maiúsculas e minúsculas
  não importam.
- **Pasta das ROMs.** O HUB testa `ROMS/`, `roms/` e `ROM/`, em qualquer caixa de letra. Se nenhuma existir, usa a própria pasta do
  console. A busca desce no máximo um nível de subpasta. Fonte: `src/games/emu_manager.c`, `check_and_add_console`.
- **Pasta das capas.** É sempre `<pasta do console>/COVER`. O HUB grava as capas lá.
- **Disponível.** Um console só aparece como DISPONÍVEL se tiver executável e pelo menos 1 ROM. Fonte: `emu_manager.c`,
  `c->is_available = (motor_elf && game_count > 0)`.

---

## 2. Consoles que o HUB já conhece

| ID da pasta | Extensões das ROMs | Executável padrão | Como a ROM vai para o emulador |
|---|---|---|---|
| `SNES` | sfc, smc, swc, fig, zip, gz | `SYS-LOAD/snesticle/*.elf` | `rom=<caminho>` em argv[1] e `autoload.txt` |
| `MEGADRIVE` | bin, gen, md, smd, zip, gz | `SYS-LOAD/pgen/*.elf` | caminho puro em argv[1] (núcleo do RetroArch); `rom=<caminho>` se o arquivo tiver `pgen` no nome |
| `WONDERSWAN` | ws, wsc, pc2, zip | `SYS-LOAD/wonderswan/*.elf` | caminho puro em argv[1] |
| `POPS` / `PS1` | cue, vcd | `SYS-LOAD/pops/POPSTARTER.ELF` | pelo POPStarter ou pelo Ember (seção 3) |

Fonte: tabela `s_builtin_consoles` em `src/games/emu_manager.c`.

**Uma pasta com outro nome** (por exemplo `EMULADORES/NES`) também aparece na Central. Ela usa as extensões
`sfc,smc,swc,bin,rom,zip` e não tem executável. Para ela funcionar, crie o `sistema.ini` (seção 4) ou escolha o executável
com SELECT (seção 3).

---

## 3. Ligar o emulador ao executável: botão SELECT (novo na 1.0.91)

Na **Central de Emuladores**, selecione o console e aperte **SELECT**. Abre uma lista de pastas e arquivos `.elf`. Ela
começa na pasta do executável atual ou, se não houver, em `SYS-LOAD`.

| Botão | Ação |
|---|---|
| ↑ ↓ | anda na lista (← → pulam 8 linhas) |
| X | entra na pasta, ou escolhe o `.elf` |
| O | volta uma pasta; na raiz do dispositivo, fecha |
| SELECT | fecha sem mudar nada |

A escolha fica salva no `launcher.ini`, na seção `[Emulators]`:

```ini
emu_motor_WONDERSWAN=mass0:/SYS-LOAD/wonderswan/mednafen_wswan_libretro_ps2.elf
emu_motor_EMBER=mass:/SYS-LOAD/ember/ember.elf
emu_motor_POPS=mass:/SYS-LOAD/pops/POPSTARTER.ELF
```

**Ordem em que o HUB acha o executável de um console:**
1. o escolhido com SELECT (`emu_motor_<ID>`), se o arquivo ainda existir. Se ele sumir, o log diz
   `motor escolhido para <ID> nao existe mais` e o HUB passa para o próximo item;
2. o `motor=` do `sistema.ini` da pasta do console;
3. o padrão da tabela da seção 2.

**Atenção nos itens 2 e 3.** O HUB pega um `.elf` da pasta indicada. Se a pasta tiver mais de um, a escolha depende da
ordem do disco. Deixe só um `.elf` na pasta, ou use o SELECT. Fonte: `find_motor_in_dir` em `emu_manager.c`.

### PS1: dois motores, POPStarter e Ember

No console `POPS`, o SELECT pergunta primeiro qual motor trocar: **POPStarter** ou **Ember**. Cada opção mostra onde
está o motor hoje. Depois abre a lista de arquivos.

- **POPStarter.** O HUB também muda a pasta do POPS (`pops_engine_dir`) para a pasta do arquivo escolhido. O POPStarter
  procura `POPS.ELF`, `IOPRP252.IMG` e `POPS_IOX.PAK` nessa mesma pasta. O arquivo precisa se chamar `POPSTARTER.ELF`.
- **Ember.** Ele é procurado primeiro no escolhido com SELECT. Depois, nos caminhos padrão (`SYS-LOAD/ember/ember.elf`,
  `EMBER/ember.elf` e outros). Fonte: `ember_find_elf` em `src/games/ember.c`.
  - **Pasta dos jogos:** `EMBER/games/<nome do jogo>/`, com o `.cue` e o `.bin` dentro, em qualquer unidade. O Ember 0.81
    não abre jogos de outro lugar.
  - **BIOS:** a sua `bios.bin`, de 512 KB, em `SYS-LOAD/ember/`. O HUB copia para a pasta dos jogos.
  - **Opções:** `EMBER/settings.txt`, que o HUB cria uma vez e não muda mais. `debug: on` mostra os passos na TV.
- **Na lista de jogos do PS1, △ abre as opções do jogo:**
  - a linha 1 escolhe **POPStarter** ou **Ember**, só para esse jogo;
  - a linha 2 mostra o caminho do executável que vai ser usado;
  - arquivos `.cue` sempre abrem no Ember.

---

## 4. `sistema.ini` (opcional, dentro de `EMULADORES/<ID>/`)

```ini
nome=Nintendo NES
extensoes=nes,zip
motor=SYS-LOAD/nes/*.elf
capas=https://github.com/usuario/repositorio/tree/main/Named_Boxarts
```

- Os nomes em inglês também valem: `name`, `extensions` e `core`.
- `capas=` (opcional) é o link do GitHub com as capas **só deste console**. Sem ela, vale o link do `launcher.ini`
  (`snes_boxart_url`, `megadrive_boxart_url`, `ps1_boxart_url`, `wonderswan_boxart_url`). Console sem link não baixa capa.
- O HUB pede ao GitHub a lista de arquivos do link e escolhe a capa pelo nome da ROM, sem ligar para maiúsculas, acentos,
  "The" ou o que vem entre parênteses. Fonte: `src/games/boxart_index.c`.
- `motor=` é uma **pasta** (com ou sem `*.elf`), não um arquivo. Para apontar um arquivo exato, use o SELECT.
- Fonte: `parse_sistema_ini` e `resolve_motor_elf` em `emu_manager.c`.

---

## 5. Como o HUB abre o jogo

1. Confere se o executável e a ROM existem. Os caminhos `mass:/` viram `mass0:/`.
2. Grava o último console e o último jogo no `launcher.ini`. Grava também o `autoload.txt` com o caminho da ROM na pasta
   do executável e na raiz do pendrive. Isso serve ao SNESticle; os outros ignoram.
3. Desliga a rede, o som e o controle, e abre o executável assim:
   - **SNESticle (e Mega Drive com executável que não é RetroArch):** argv[1] = `rom=mass0:/EMULADORES/.../jogo.sfc`;
   - **WonderSwan e qualquer núcleo do RetroArch** (nome com `_libretro`): argv[1] = `mass0:/EMULADORES/.../jogo.wsc`.

**Por que o RetroArch serve.** Em `frontend/drivers/platform_ps2.c`, a função `frontend_ps2_get_env()` usa argv[1] como o
jogo a abrir. O mesmo arquivo reinicia o IOP sozinho (`SifIopReset`).

**Onde baixar os núcleos.** Os núcleos do RetroArch para PS2 ficam em
<https://buildbot.libretro.com/nightly/playstation/ps2/latest/>. Na data deste guia havia `mednafen_wswan` (WonderSwan),
`picodrive` (Mega Drive), `fceumm` e `quicknes` (NES), `snes9x2002` (SNES), `gpsp` e `mgba` (GBA), `gambatte` (GB/GBC),
`smsplus` (Master System) e outros.

**Para usar um núcleo:**
1. Copie o `.elf` para `SYS-LOAD/<pasta>/`.
2. Deixe só ele na pasta, ou escolha com SELECT.

---

## 6. Capas dos emuladores

**Endereços.** Ficam no `launcher.ini`, seção `[Emulators]`. Se a linha estiver vazia, vale o padrão do código
(`src/util/ini.c`):

| Linha | Padrão |
|---|---|
| `snes_boxart_url` | `https://github.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/tree/master/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts` |
| `megadrive_boxart_url` | `https://github.com/herichmarcelo/Sega_-_Mega_Drive_-_Genesis/tree/master/Named_Boxarts` |
| `ps1_boxart_url` | `https://github.com/herichmarcelo/psx-Cover` |
| `wonderswan_boxart_url` (novo) | `https://github.com/herichmarcelo/Project_Covers/tree/main/Covers/WonderSwan` |

**Como funciona:**
- **Busca pelo nome da ROM.** Primeiro o nome exato do arquivo, sem a extensão. Depois o nome limpo, sem `(...)` e
  `[...]`. Depois variações com `(USA)`, `(Europe)` e `(Japan)`. Em cada tentativa: `.png` e `.jpg`, e a pasta `main`
  e depois `master`. Fonte: `get_emu_boxart_candidates` em `covers_mgr.c`.
- **Gravação em `.c16`.** A capa baixada vira `.c16`, o formato que o PS2 desenha direto. Vira dois arquivos em
  `EMULADORES/<ID>/COVER/`: `<nome da ROM>.c16` (grande) e `<nome da ROM>_s.c16` (pequeno). O `<nome da ROM>` é o nome
  exato do arquivo, sem a extensão.

  | Console | Grande | Pequena |
  |---|---|---|
  | Mega Drive, WonderSwan e os outros | 256x368 | 184x264 (formato de capa de PS2) |
  | SNES | 256x178 | 184x128 (deitada) |
  | PS1 (POPS) | 256x256 | 184x184 (quadrada) |
- **Imagens antigas.** Se já houver um `.png` ou `.jpg` com o nome da ROM em `COVER/`, ele é convertido para `.c16`
  na conferência. A conferência roda depois de 60 s de HUB ligado e não depende do download estar ligado.
- **Download.** Só baixa se **Download de Capas** estiver ligado em Configurações (`cover_download=1` no
  `launcher.ini`) e houver rede.
- **Quando a conversão falha.** O log mostra o passo que falhou e o código de erro (`fopen`, `cabecalho`, `pixels` ou
  `fclose`). A imagem que não converte não é baixada de novo na mesma sessão.
- **DISC.** Nos emuladores não aparece o cartão "DISC / No disc", porque não há disco para rodar.

---

## 7. O que está testado hoje (PCSX2, pacote 1.0.91-teste)

| Item | Estado | Prova |
|---|---|---|
| WonderSwan aparece na Central, com ROM e executável | **testado, funciona** | log `[1385.5905] console [WONDERSWAN] ... 1 ROM(s), motor: .../oswanps2.elf (Pronto)` |
| Capa do WonderSwan baixada pelo nome limpo e gravada em `.c16` 256x368 | **testado, funciona** | log `[1454.5929] ... Colosseum.png -> HTTP 200` e `[1455.5415] capa .c16 de WONDERSWAN salva` |
| Capa aparece na lista depois do download | **testado, funciona** | log `[1455.6748] Jogos: capa WONDERSWAN_... fim (ok)` |
| HUB abre o executável do WonderSwan com a ROM em argv[1] | **testado, funciona** | log `[1554.1583] Emu: Executando .../oswanps2.elf com argv[1]=mass0:/...wsc` |
| Oswan PS2 v0.1 roda o jogo | **testado, não funciona** | para em `Please wait, pad(0,0) is in state EXECCMD`; ele não tem driver USB. Foi tirado de uso: está em `SYS-LOAD/wonderswan/OSWAN_antigo/` |
| Núcleo `mednafen_wswan_libretro_ps2.elf` roda o jogo | **pendente** | copiado para o disco virtual (hash igual); ainda não aberto |
| SELECT na Central (lista, escolha, `emu_motor_<ID>`) | **pendente** | compila; ainda não usado no PCSX2 |
| PS1: escolher POPStarter e Ember com SELECT | **pendente** | compila; ainda não usado |
| Capas de SNES e Mega Drive em `.c16` | **pendente** | antes falhavam por disco cheio (64 KB livres). Lixeira esvaziada: 926 MB livres. Falta retestar |
| SNES com SNESticle | funcionava nas versões anteriores | executável achado: log `[1385.4589] ... SNESticleRevive v1.1.1.elf (Pronto)` |
| Mega Drive | **sem executável** | log `motor nao encontrado para console MEGADRIVE (SYS-LOAD/pgen/*.elf)`; candidato: núcleo `picodrive` do RetroArch |
| NES | **sem executável** | pasta existe sem `sistema.ini`; candidatos: `fceumm` ou `quicknes` |

Quando um item pendente for testado, troque o estado nesta tabela e cole a linha do log como prova.
