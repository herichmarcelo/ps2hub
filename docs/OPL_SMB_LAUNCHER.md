# SYS-LOAD OPL SMB Launcher (`sysload-opl-launcher`)

Documentação técnica completa da arquitetura, contrato de execução, fluxo de boot EE/IOP, integração com o `PS2_HUB` e histórico de depuração do lançador minimalista SMB-only (`OPNPS2LD.ELF`), validado em funcionamento no PCSX2 com jogos de PS2 via SMB2 (`SMBv2` / `smb2man` + `smb2_cdvdman`).

---

## 1. Visão Geral, Base e Licença

- **Objetivo:** Substituir o OPL completo por um lançador headless (sem interface gráfica) dedicado exclusivamente ao boot de jogos PS2 (`.iso` / `.zso`) via **SMB** (SMBv2/v3 com fallback para SMBv1) a partir de argumentos recebidos do `PS2_HUB` (SYS-LOAD).
- **Base escolhida:** Fork de `NathanNeurotic/RiptOPL` (branch `rebuild/main` em `sysload-opl-launcher/`), mantendo o histórico Git e incorporando a proposta de lançamento por argumento inspirada em `higorhgon/Open-PS2-Loader` (`feat/mmce-smb-autolaunch`).
  - O `RiptOPL` foi escolhido como base por já possuir suporte completo a **SMBv2** tanto no lado do navegador (`modules/network/smb2man`) quanto no leitor in-game (`modules/iopcore/cdvdman` compilado com `USE_SMB2=1`), além de `ps2ips.irx` corrigido e `ee_core` atualizado.
- **Licença e Créditos:** Academic Free License (**AFL 3.0**), preservando `LICENSE`, avisos de copyright e créditos a **Open PS2 Loader**, **RiptOPL** (`NathanNeurotic`) e **higorhgon**.

### O que foi removido em relação ao OPL completo
Na construção do executável mínimo ([Makefile](file:///c:/Projects/PS2_HUB/sysload-opl-launcher/Makefile) e [main.c](file:///c:/Projects/PS2_HUB/sysload-opl-launcher/src/sysload/main.c)), ficaram de fora todos os subsistemas não essenciais ao boot SMB:
- Interface gráfica (GUI), renderização `gsKit`/`libfreetype`, temas, idiomas, fontes, capas (`ART`), áudio/SFX.
- Modos de armazenamento locais/alternativos na pilha principal de jogo: `BDM`, `USB` (mantido apenas como leitor temporário pré-reset caso `conf_network.cfg` esteja em `mass:` após `LoadELFFromFile`), `MMCE`, `HDD` interno, `iLink`, `UDPBD`/`UDPFS`, `HTTP`, `PS1/POPStarter`, `Neutrino`.
- Recursos extras de runtime: `VMC`, `GSM` e `Cheats` (no `ee_core`, `GSM1080P=0`). O controle USB (`PADEMU`) entrou na 2.0.6.

---

## 2. Contrato de Argumentos e Configuração

### Contrato `argv`
```text
OPNPS2LD.ELF <iso> <gameid> <CD|DVD> smb [mode=<hex>] [return=<caminho_de_ELF>]
```

- `argv[0]`: Caminho do próprio ELF (ex.: `mass:/SYS-LOAD/opl/OPNPS2LD.ELF`), usado para localizar `conf_network.cfg` na mesma pasta.
- `<iso>`: Nome do arquivo `.iso` ou `.zso` (ex.: `Burnout 3 - Takedown.iso`).
- `<gameid>`: ID do jogo (ex.: `SLES_525.84`).
- `<CD|DVD>`: Tipo de mídia (`SCECdPS2CD` ou `SCECdPS2DVD`), definindo também a subpasta (`CD\` ou `DVD\`) no compartilhamento SMB.
- `smb`: Modo único aceito.
- `mode=<hex>` *(opcional)*: Máscara de compatibilidade (`compat_flags & 0x3F`) repassada ao `cdvdman` e ao `ee_core` (`_CompatMask`).
- `return=<elf>` *(opcional)*: Caminho do ELF de retorno gravado em `EECoreConfig_t.ExitPath` (padrão `"Browser"`) e usado por `fail_and_return()` em caso de erro.

### Tolerância a `LoadELFFromFile` (`argv[0]` duplicado)
O `PS2_HUB` ([opl_smb.c](file:///c:/Projects/PS2_HUB/src/games/opl_smb.c#L505)) chama `LoadELFFromFile(elf_path, 4, argv_exec + 1)`, que pode passar o `elf_path` tanto como caminho quanto duplicado em `argv[0]`/`argv[1]`. Em [main.c](file:///c:/Projects/PS2_HUB/sysload-opl-launcher/src/sysload/main.c#L416-L420), se `argc >= 6`, `strcmp(argv[0], argv[1]) == 0` e `strcmp(argv[5], "smb") == 0`, o parser avança `argv++` e decrementa `argc--`.

### Configuração de Rede (`conf_network.cfg`)
Lida da pasta de `argv[0]` (com fallback para `mass0:/` e `mc0:/OPL/conf_network.cfg`). Nenhuma senha trafega por `argv`.
Chaves utilizadas em [main.c](file:///c:/Projects/PS2_HUB/sysload-opl-launcher/src/sysload/main.c):
- `eth_linkmode`, `ps2_ip_use_dhcp`, `ps2_ip_addr`, `ps2_netmask`, `ps2_gateway`, `ps2_dns`
- `smb_share_use_nbns`, `smb_share_nb_addr`, `smb_ip`, `smb_port`, `smb_share`, `smb_user`, `smb_pass`
- `eth_prefix`, `smb_version` (padrão `2`), `net_timeout` (padrão `30`)
- `hub_pad0`, `hub_pad1`, `hub_pad2`: perfis do controle USB, 60 bytes em hexadecimal cada. O HUB só os grava com um controle
  mapeado ligado (`src/sysload/hubpad.h`). Com as três, o lançador carrega também o `usbd` e o `usb_pademu`, e mostra
  "Controle USB no jogo: ligado". Veja [`suporte_controles_usb_hid.md`](suporte_controles_usb_hid.md).

---

## 3. Integração com o `PS2_HUB` (`src/games/opl_smb.c`)

Antes de passar o controle ao `OPNPS2LD.ELF`, o `PS2_HUB` ([opl_smb.c](file:///c:/Projects/PS2_HUB/src/games/opl_smb.c)):
1. Localiza `OPNPS2LD.ELF` na pasta do launcher (`SYS-LOAD/opl/OPNPS2LD.ELF`).
2. Mostra "INICIANDO VIA OPL (SMB)..." e atualiza o `conf_network.cfg` na pasta do `OPNPS2LD.ELF` e em `mc0:/OPL/`, se existir, via `sync_opl_network_cfg()` ([opl_smb.c](file:///c:/Projects/PS2_HUB/src/games/opl_smb.c#L292-L439)):
   - Este é o único lugar que grava o arquivo. Até a 1.0.85, cada mudança na aba Rede das Configurações também gravava, e a tela parou 7 s no console de teste (`docs/sources.md`).
   - O conteúdo novo é comparado com o do arquivo e só é gravado se mudou. As linhas que não são do HUB (`eth_prefix`, `smb_version`, `net_timeout_sec`) são mantidas. O log mostra `gravado` ou `ja estava em dia` e o tempo em ms.
   - Quando `net_mode == 0` (DHCP no HUB) e o HUB já está conectado (`net_manager_is_connected()` com IPv4 válido), grava **`ps2_ip_use_dhcp=0`** com o IP, máscara, gateway e DNS ativos obtidos pelo HUB (`net_manager_get_*()`). Isso evita que o `OPNPS2LD.ELF` perca tempo ou dê timeout renegociando DHCP após o reset do IOP.
3. Encerra `smb_manager_shutdown()`, `net_manager_shutdown()`, `hdd_manager_shutdown()`, `sound_shutdown()`, `pad_shutdown()` e `gfx_shutdown()`.
4. Executa `LoadELFFromFile(elf_path, 4, argv_exec + 1)`.

---

## 4. Fluxo Completo de Boot (`PS2_HUB` → `OPNPS2LD.ELF` → `ee_core` → Jogo)

1. **Entrada e Vídeo (`main.c`):**
   - `DEBUG_BGCOLOR(0x004000)` + `init_scr()` + `scr_clear()` logo no início do `main()`, antes de qualquer chamada RPC, garantindo console de texto na tela mesmo vindo do modo 720p do `PS2_HUB`.
   - `setvbuf(stdout, NULL, _IONBF, 0)` + `fflush(stdout)` em `con_log()` para saída imediata no TTY/PCSX2.
2. **Leitura de `conf_network.cfg` em `mass:` pós-`LoadELFFromFile`:**
   - Como `LoadELFFromFile` reinicia o IOP com apenas `rom0:SIO2MAN`, `MCMAN` e `MCSERV`, o dispositivo `mass:` está desmontado quando `OPNPS2LD.ELF` inicia.
   - Se `boot_dir` começar com `mass` e `fopen()` falhar, `load_net_config()` carrega temporariamente `bdm.irx`, `bdmfs_fatfs.irx`, `usbd.irx` e `usbmass_bd.irx` (até 25 tentativas de 100 ms) **exclusivamente** para ler `conf_network.cfg`.
3. **Passo `[1/8]` — Reset limpo do IOP:**
   - `SifIopReset("", 0)` + `SifIopSync()` apaga todos os módulos anteriores (incluindo os módulos USB temporários), deixando o IOP limpo apenas para a pilha SMB.
   - Aplica `sbv_patch_enable_lmb()` e `sbv_patch_disable_prefix_check()`.
4. **Passo `[2/8]` — Sistema de arquivos:**
   - Carrega `iomanX.irx` e `fileXio.irx` e inicializa `fileXioInit()`.
5. **Passo `[3/8]` — Pilha de Rede IOP (ordem obrigatória):**
   - `ps2dev9.irx` → `netman.irx` → `NetManInit()` → `SMSUTILS.irx` → `smap.irx` → `NetManSetLinkMode(NETMAN_NETIF_ETH_LINK_MODE_AUTO)` → `ps2ip-nm.irx` → `ps2ips.irx` → `ps2ip_init()`.
   - O ELF é linkado com **`-lps2ips`** (RPC para `ps2ip-nm.irx` no IOP), e **não** com `-lps2ip` (pilha lwIP no EE).
6. **Passo `[4/8]` — Driver SMB e Conexão:**
   - Carrega `smb2man.irx` (com fallback para `smbman.irx` se necessário) e `nbns.irx` se `smb_use_nbns == 1`.
   - Aguarda Link Ethernet (`NETMAN_NETIF_ETH_LINK_MODE`), aplica IP estático (ou DHCP com fallback para IP estático de `conf_network.cfg`), executa `SMB_DEVCTL_LOGON` e `SMB2_DEVCTL_OPENSHARE_ASYNC` (polling de `SMB2_DEVCTL_CONNECTSTATE`).
7. **Probe da ISO e Patch de `cdvdman` / `IOPRP`:**
   - Abre a ISO em `smb0:<prefix>\<CD|DVD>\<iso>`, lê o tamanho (`media_lsn`) e procura o descritor de camada dupla (`layer1_start`) via `probe_iso_lba_and_logo()`.
   - Localiza `CDVDMAN_SETTINGS_DEFAULT_COMMON` dentro de `smb2_cdvdman.irx` (ou `smb_cdvdman.irx`) e preenche IP, porta, share, usuário, senha, filename, `media`, `mediaLsnCount`, `layer1_start`, `flags` e `fakemodule_flags` (`DEV9 | SMAP`).
   - Fecha a sessão SMB (`CLOSESHARE`, `LOGOFF`, `NetManDeinit()`), limpa `0x00084000..0x00100000`, gera a imagem `IOPRP` via `patch_IOPRP_image()` e empacota a tabela `irxtab_t` em `OPL_MOD_STORAGE_ADDR` (`0x00097000`) contendo: `udnl`, `IOPRP`, `imgdrv`, `resetspu`, `smap_ingame`, `ingame_smstcpip` e `smbinit`.
8. **Passos `[7/8]` e `[8/8]` — Handoff para `ee_core` e Boot do Jogo:**
   - Em modo kernel (`ee_kmode_enter()`), instala `init_load_exec_ps2((void *)eh->entry)` e `init_user_memory(mod_storage_end)`.
   - Preenche `EECoreConfig_t` (`EE_CORE_MAGIC_0/1`, `GameModeDesc = "ETH_MODE"`, IP/NM/GW, `CustomOSDConfigParam`, `GameID`, `_CompatMask`, `ExitPath`, `ModStorageStart/End`), copia os segmentos de `ee_core.elf` para a RAM (`0x00084000+`), descarrega RPCs, faz `FlushCache(0/2)` e chama `ExecPS2((void *)eh->entry, NULL, 1, ee_argv)` com `cdrom0:\<GAMEID>;1`.
   - Dentro do `ee_core`, `New_Reset_Iop()` usa `imgdrv.irx` (`img0:`) + `udnl.irx` para aplicar o `IOPRP` com `smb2_cdvdman.irx` in-game e sobe o ELF do jogo.

---

## 5. Problemas Encontrados e Soluções Aplicadas (Bring-up no PCSX2)

| Sintoma observado | Causa raiz identificada | Correção e commit |
|---|---|---|
| `[ERRO -10] Uso: OPNPS2LD.ELF ...` mesmo com 5 argumentos | `LoadELFFromFile` duplicou o caminho do ELF em `argv[0]` e `argv[1]`, deslocando `smb` para `argv[5]` | Ajuste de `argv++`/`argc--` no parser quando `argv[0] == argv[1]` e `argv[5] == "smb"` ([9f0f26e](file:///c:/Projects/PS2_HUB/sysload-opl-launcher)) |
| `[ERRO -12] conf_network.cfg nao encontrado` | `LoadELFFromFile` reinicia o IOP sem driver USB (`mass:`), impedindo `fopen("mass:/SYS-LOAD/opl/conf_network.cfg")` | Montagem temporária de `bdm` + `bdmfs_fatfs` + `usbd` + `usbmass_bd` antes do `SifIopReset` ([b49e6e6](file:///c:/Projects/PS2_HUB/sysload-opl-launcher)) |
| Tela preta imediata sem logs após adicionar `fileXioInit()` | Chamar `fileXioInit()` antes de `init_scr()` quando `filexio.irx` ainda não existe no IOP bloqueava o início do `main()` | Removido `fileXioInit()` pré-reset; `DEBUG_BGCOLOR` + `init_scr()` movidos para a 1ª linha de `main()` ([b49e6e6](file:///c:/Projects/PS2_HUB/sysload-opl-launcher)) |
| `Erro ao carregar ps2ip (id=-200, res=0)` | `ps2ip-nm.irx` importa símbolos de `netman.irx`, mas estava sendo carregado antes de `netman` e `smap` | Ordem alinhada ao `RiptOPL` (`netsupport.cpp`): `ps2dev9` → `netman` → `NetManInit()` → `smsutils` → `smap` → `ps2ip` → `ps2ips` ([16a5e5e](file:///c:/Projects/PS2_HUB/sysload-opl-launcher)) |
| `[ERRO -312] Timeout no DHCP` | `PS2_HUB` já havia obtido IP via DHCP, mas gravava `ps2_ip_use_dhcp=1` no `conf_network.cfg` | `PS2_HUB` passou a gravar `ps2_ip_use_dhcp=0` quando conectado ([opl_smb.c](file:///c:/Projects/PS2_HUB/src/games/opl_smb.c#L317-L327)); launcher ganhou fallback para IP estático se DHCP expirar ([223f354](file:///c:/Projects/PS2_HUB/sysload-opl-launcher)) |
| `[ERRO -303] Falha ao abrir compartilhamento SMB` (timeout de 5s após TCP SYN) | Launcher linkava `-lps2ip` + `ps2ipInit()` (lwIP no **EE**), que capturava os pacotes recebidos do `netman` antes de chegarem ao `ps2ip-nm.irx` + `smb2man.irx` no **IOP** | Trocado para `-lps2ips`, `ps2ip_init()` e `modules/network/ps2ips/ps2ips.irx` do RiptOPL ([b84fcc7](file:///c:/Projects/PS2_HUB/sysload-opl-launcher)) |
| Tela piscava rosa e travava preta em `New_Reset_Iop()` com `file 'host0:' can't open` | Com o **HLE Host** ativo no PCSX2 (`host:`), o emulador interceptava `host0:` antes do `imgdrv.irx` quando `udnl.irx` tentava ler o `IOPRP` | Dispositivo do `imgdrv.irx` e `iopmgr.c` renomeado de `"host"` / `"host0:"` para `"img"` / `"img0:"` ([b5f824a](file:///c:/Projects/PS2_HUB/sysload-opl-launcher)) |

---

## 6. Como Compilar

### Lançador (`sysload-opl-launcher`)
```powershell
docker run --rm -v "c:\Projects\PS2_HUB\sysload-opl-launcher:/src" -w /src ps2hub-builder make -j4
Copy-Item c:\Projects\PS2_HUB\sysload-opl-launcher\OPNPS2LD.ELF c:\Projects\PS2_HUB\debug-opl\OPNPS2LD.ELF -Force
```
*(Para limpar também submódulos caso altere `imgdrv` ou `ee_core`: `make -C modules/iopcore/imgdrv clean && make -C ee_core clean && make -j4`.)*

### Hub (`PS2_HUB`)
```powershell
docker run --rm -v "c:\Projects\PS2_HUB:/src" -w /src ps2hub-builder make -j4
```
O binário gerado fica em `debug/launcher.elf` e sincroniza `conf_network.cfg` automaticamente na pasta do `OPNPS2LD.ELF` ao iniciar um jogo SMB.

---

## 7. Limitações Conhecidas e Pendências

- **ISOs em `mass:` (USB) ainda não rodam via OPL (`sysload-opl-launcher`) e requerem verificação:**
  - Nesta primeira versão, o lançador opera exclusivamente no modo `smb` (`ETH_MODE` / `smb2_cdvdman` / `smb_cdvdman`).
  - Os módulos `bdm.irx`, `bdmfs_fatfs.irx`, `usbd.irx` e `usbmass_bd.irx` carregados no início de [main.c](file:///c:/Projects/PS2_HUB/sysload-opl-launcher/src/sysload/main.c) são usados **apenas** temporariamente para ler `conf_network.cfg` de `mass:` e são removidos em seguida pelo `SifIopReset("", 0)`.
  - O suporte/verificação para rodar ISOs diretamente de `mass:` via OPL (modo `BDM_USB_MODE`, `bdm_cdvdman` e fluxo de `PS2_HUB` para USB via OPL) permanece pendente de implementação e testes.
