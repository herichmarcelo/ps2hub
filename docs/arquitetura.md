# Arquitetura — PS2 Launcher

Documento escrito **antes** da integração Neutrino/POPStarter (Fase 3). Flags e caminhos abaixo vêm do README oficial do Neutrino, da wiki do POPStarter (modo USB) e do código-fonte do nhddl (branch `legacy`). Nada aqui foi inventado.

## Orçamento de memória (EE 32 MB)

| Uso | Orçamento | Notas |
|-----|-----------|--------|
| Framebuffers GS 640×448 CT32 ×2 | ~2,3 MB VRAM | PAL 640×512 um pouco mais |
| FONTM (ROM) | ~1–2 MB VRAM | Sem FreeType na Fase 1 (custo alto) |
| Cache LRU de capas | **2 MB EE** | ~16 capas PNG 72×90 (Fase 2) |
| Catálogo JSON + fila de download | 256 KB | Fase 5 |
| Heap geral / UI | 1 MB | Strings, listas de jogos |
| Reserva IOP/módulos | — | Módulos IRX no IOP, não no EE |

Nunca carregar todas as capas de uma vez. LRU na Fase 2.

## Retângulos arredondados (escolha)

**Primitivas gsKit**, não 9-slice.

- Miolo: dois sprites (faixa horizontal inset pelo raio + faixa vertical inset pelo raio).
- Cantos: `gsKit_prim_triangle_fan` com 8 segmentos por quarto de círculo.

Justificativa: a UI usa muitos tamanhos (tile 100×100, cartão de novidade, painéis). Uma textura 9-slice ocuparia VRAM e exigiria filtro bilinear (cantos borrados em 640). Fans de ~10 vértices por canto cabem no GIF sem alocar textura. Custo por tile ≈ 4 fans + 2 sprites, irrelevante a 60 Hz.

## Neutrino (PS2)

Fonte: [rickgaiser/neutrino README](https://github.com/rickgaiser/neutrino).

ELF externo `neutrino.elf` + pastas `modules/` e `config/` ao lado. O launcher **não** embute o Neutrino.

### Busca do ELF (ordem do nhddl)

1. Pasta do próprio launcher (`cwd` + `neutrino.elf`)
2. `massX:/neutrino/neutrino.elf`
3. `hdd0:/<partição OPL>/neutrino/neutrino.elf` (`+OPL`, `OPL` ou `__common`)
4. `mmceX:/neutrino/neutrino.elf`
5. `mcX:/APPS/neutrino/neutrino.elf`
6. `mcX:/NEUTRINO/NEUTRINO.ELF` e `mcX:/NEUTRINO/neutrino.elf`

### Argumentos documentados

```
neutrino.elf -bsd=<driver> -bsdfs=<driver> -dvd=<modo> [opções]
```

| Flag | Valores | Uso no launcher |
|------|---------|-----------------|
| `-bsd=` | `no`, `ata`, `usb`, `mx4sio`, `udpbd`, `udpfs`, `ilink`, `mmce`, `smb`, `nfs` | Sempre (nhddl também sempre passa) |
| `-bsdfs=` | `exfat` (padrão), `hdl`, `bd` | Só block device; `hdl` no modo HDL |
| `-dvd=` | `no`, `esr`, ou caminho `usb:arquivo.iso` | Sempre o ISO |
| `-gc=` | dígitos `0,1,2,3,5,7` combináveis (`-gc=23`) | Config por jogo |
| `-gsm=` | `v:c` ex. `fp2`, `fp2:1` | Config por jogo |
| `-cfg=` | ficheiro **sem** `.toml` | Extra por jogo |
| `-cwd=` | caminho | Se o loader não deixar CWD certo |
| `-mc0=` / `-mc1=` | `no` ou ficheiro | VMC |
| `-logo` | flag | Opcional |
| `-dbc` | flag | Cores de debug |
| `-qb` | flag | Quick-boot (nhddl sempre, excepto HDL) |
| `--b` | resto vai para o ELF do jogo | Não usar por agora |

**Não usar `-mt`:** não está no README.

Exemplos oficiais:

- `neutrino.elf -dvd=usb:path/to/filename.iso`
- `neutrino.elf -dvd=mx4sio:path/to/filename.iso`
- `neutrino.elf -bsd=ata -bsdfs=hdl -dvd=hdl:filename.iso`

### Como o nhddl chama o ELF (copiar na Fase 3)

O README do Neutrino **não** descreve a chamada a partir de outro ELF. O nhddl (`src/neutrino.c`, `launchELF`):

1. Monta `argv[]` com `argv[0] = caminho do neutrino.elf` e os restantes `-chave=valor` / `-flag`.
2. Limite combinado **~255 caracteres** (README nhddl). Truncar e logar aviso.
3. Move o stack para `0xffff0`, zera RAM alta, `SifLoadElf(argv[0], &elfdata)`.
4. Copia argv para uma região kernel (`._launch_args`).
5. Zera a RAM do launcher, `FlushCache`, `_ExecPS2(epc, gp, argc, largv)`.

**TODO (Fase 3):** reler o linkfile/`._launch_elf` do nhddl ao implementar; não inventar outro loader. `LoadExecPS2` da libc pode ser mais simples se o IOP continuar vivo — validar no hardware; se falhar, copiar o método `_ExecPS2` à letra.

O nhddl **sempre** passa `-bsd=`, `-dvd=` (caminho completo da ISO) e `-qb` (excepto HDL).

### Varredura (nhddl)

- `.iso` até **5** níveis de pasta.
- Ignorar pastas `APPS`, `ART`, `CFG`, `CHT`, `LNG`, `THM`, `VMC`, `XEBPLUS`, `MemoryCards`, `nhddl`, e nomes que começam por `.` ou `$`.
- Cache de IDs em ficheiro (`cache.bin` no nhddl; o nosso será texto/binário simples).
- ID lido de `SYSTEM.CNF` dentro da ISO (parser ISO9660 mínimo, Fase 2).
- Capas: `ART/<ID>_COV.png` 140×200 (nhddl) **e** `.jpg` estilo OPL.

## POPStarter (PS1) — Plano A (Zero Cópias em Disco)

Fontes: [Quickstart USB](https://nathanneurotic.github.io/POPSLoader/wiki/quickstart-usb.html), [USB Mode](https://nathanneurotic.github.io/POPSLoader/wiki/usb-mode.html), e documentação interna detalhada em [`docs/popstarter_plano_a.md`](popstarter_plano_a.md).

- Dispositivo FAT12/16/32, **não NTFS**.
- Executável base e arquivos de suporte centralizados em `mass:/SYS-LOAD/pops/`:
  - `POPSTARTER.ELF` (carregador real executado no EE)
  - `POPS.ELF` (núcleo de emulação nativa — nunca executado diretamente)
  - `IOPRP252.IMG` (módulo de BIOS do IOP)
  - `POPS_IOX.PAK` (pacote de drivers IOX — renomear caso esteja como `POPS.PAK`)
- Jogos `.VCD` armazenados em `EMULADORES/POPS/` (ou `POPS/`).
- **Plano A (sem cópias de ELF)**: O HUB carrega o `POPSTARTER.ELF` real e passa `argc=1` com `argv[0] = "<pasta_vcd>/XX.<Nome_VCD>.ELF"`. O POPStarter descobre o `.VCD` pelo nome de invocação sem necessidade de gerar cópias físicas no disco.
- Validação preventiva na UI: se algum dos arquivos de suporte faltar, o HUB exibe diagnóstico específico antes do boot para evitar tela preta.
- Retorno ao Hub (IGR): atalho `L2 + R2 + START + SELECT` com checagem e instalação automática do stub de retorno em `mc0:/BOOT/BOOT.ELF`.
- Depuração interativa configurável via `debug_pops=1` no `launcher.ini`.

## Loja (Fase 5)

Catálogo JSON remoto (URL em `launcher.ini`). Apenas homebrew livre. Sem BIOS, ISOs comerciais ou links piratas. SHA-256 antes de aceitar o ficheiro. Offline: zip/catálogo no USB.

Ver `docs/catalogo.md`.

## Fases

| Fase | Estado |
|------|--------|
| 1 Visual + pad + home | Concluída |
| 2 Meus Jogos (scan, ISO9660, LRU) | Concluída |
| 3 Neutrino + POPStarter | Concluída |
| 4 Apps + file manager (wLaunchELF Modern Dual-Pane) | Concluída |
| 5 Rede + loja (Catálogo, SHA-256 e Downloads) | Concluída |
| 6 Config (launcher.ini), i18n completo, HDD/SMB | Concluída |
