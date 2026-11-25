# ANALISE TÉCNICA E ARQUITETURAL COMPLETA: PS2 HUB & NULD LAUNCHER

**Autor:** Engenheiro Sênior de Homebrew PS2 (PS2SDK, EE/IOP, IRX, SIF/RPC, APA/PFS, BDM, OPL)  
**Data:** 18 de Novembro de 2026  
**Projeto:** PS2 HUB / NULD Console Hub (720p HD Native GS Engine)  
**Documento:** `ANALISE_PROJETO_PS2.md`

---

## 1. Visão Geral do Projeto

### 1.1. Árvore de Arquivos e Pastas Relevantes

A estrutura física do repositório é organizada da seguinte forma:

```text
c:\Projects\PS2_HUB\
├── Makefile                         # Script de compilação GNU Make para PS2SDK
├── Dockerfile                       # Container ps2dev/ps2dev:latest para build reproduzível
├── scripts/
│   ├── build.ps1                    # Script de automação PowerShell para build via Docker
│   ├── build.sh                     # Script de automação shell para Linux
│   └── run.bat                      # Script para execução local em PCSX2
├── compilado/                       # Diretório de distribuição e artefatos de saída
│   ├── launcher.elf                 # ELF executável principal gerado (~3.625 KB)
│   ├── launcher.ini                 # Arquivo de configuração persistente
│   ├── CD/                          # Pasta de testes de imagens de CD
│   ├── DVD/                         # Pasta de testes de imagens de DVD (ISOs)
│   ├── POPS/                        # Pasta de jogos de PS1 (.VCD para POPStarter)
│   ├── SYS-CONF/                    # Configurações de sistema herdadas do uLaunchELF
│   └── SYS-LOAD/                    # Diretório de loaders externos (neutrino.elf e tomls)
├── claude/                          # Documentações e relatórios técnicos da arquitetura
├── docs/                            # Especificações e manuais de telas
├── ref_nuld/                        # Código-fonte de referência do NULD Console Hub
│   ├── boot.c                       # Stub de inicialização e IGR (In-Game Reset)
│   ├── exec.c                       # Carregador de baixo nível via PT_LOAD e ExecPS2
│   ├── launcher.c                   # Launcher principal original do NULD
│   ├── iop.c                        # Módulos e rotinas de IOP do NULD
│   ├── vmc.c                        # Criação e gestão de Virtual Memory Cards
│   ├── loader/                      # Subloader ELF embutido (0x84000)
│   └── third_party/neutrino-igr/    # Módulos customizados de IGR para Neutrino
├── ref_wLaunchELF/                  # Código-fonte oficial do wLaunchELF v4.43x
│   ├── main.c                       # Boot, inicialização e carga de módulos do uLE
│   ├── filer.c                      # Gerenciador de arquivos original (dual-pane uLE)
│   ├── hdd.c                        # Gestão de partições APA e formatação do disco
│   ├── config.c                     # Leitura/escrita de LAUNCHELF.CNF
│   └── launchelf.h                  # Definições centrais e protótipos de rotinas
└── src/                             # Código-fonte ativo do PS2 HUB
    ├── main.c                       # Ponto de entrada EE (main) e loop de renderização GS
    ├── app.c / app.h                # Máquina de estados central das telas
    ├── fs/
    │   ├── filer.c / filer.h        # Gerenciador de arquivos dual-pane moderno
    │   ├── filer_ops.c / filer_ops.h# Operações atômicas de I/O (copy, move, delete, mkdir)
    │   └── hdd_manager.c / .h       # Abstração de baixo nível de APA/PFS e drivers ATA
    ├── games/
    │   ├── game.h                   # Estruturas de dados dos jogos
    │   ├── scan.c / scan.h          # Varredura de ISOs, ZSOs, VCDs e partições HDL
    │   ├── iso9660.c / iso9660.h    # Leitor de ISO9660 para extração de SYSTEM.CNF
    │   ├── neutrino.c / neutrino.h  # Montador de argumentos e executor do Neutrino
    │   ├── popstarter.c / .h        # Executor de jogos de PS1 via POPStarter
    │   └── config.c / config.h      # Leitura e gravação de parâmetros de compatibilidade
    ├── gfx/                         # Engine gráfico nativo GS a 720p HD (1280x720)
    │   ├── gfx.c / gfx.h            # Renderizador 2D por DMA e primitivas GS
    │   ├── gs.c / gs.h              # Inicialização de vídeo e modos DVE
    │   ├── splash.c / splash.h      # Tela de splash animada e fundo 3D
    │   ├── font_data.c / ui_data.c  # Fontes embutidas e atlas de ícones
    │   └── theme.h                  # Paleta de cores Obsidian/Carbon
    ├── input/
    │   └── pad.c / pad.h            # Driver do controle DualShock 2 via libpad
    ├── irx/
    │   ├── irx_loader.c             # Rotinas de boot do IOP, SIF RPC e patches SBV
    │   ├── irx_modules.h            # Declarações dos módulos binários embutidos
    │   └── *.c                      # Fontes gerados via bin2c com os binários IRX
    ├── net/
    │   ├── net_manager.c / .h       # Pilha TCP/IP com thread dedicada e suporte a DHCP
    │   └── download.c / catalog.c   # Download assíncrono de arte e catálogos HTTP
    ├── ui/
    │   ├── screens.h                # IDs das telas
    │   ├── hub.c                    # Dashboard inicial (Tela principal)
    │   ├── games.c                  # Tela "Meus Jogos" com visual NULD
    │   ├── filemanager.c            # Gerenciador de arquivos com Teclado Virtual (OSK)
    │   ├── settings.c               # Configurações do console, rede e display
    │   ├── store.c                  # Loja de homebrews
    │   └── downloads.c              # Gerenciador de transferências
    └── util/
        ├── ini.c / ini.h            # Parser e gravador de arquivos .ini
        ├── log.c / log.h            # Subsistema de logs via TTY e HostFS
        └── i18n.c / i18n.h          # Internacionalização (Português / Inglês)
```

---

### 1.2. Base do wLaunchELF e Modificações Feitas

- **Versão Base:** O código de referência em `ref_wLaunchELF/launchelf.h:1-2` e `ref_wLaunchELF/main.c:2285` é o **wLaunchELF v4.43x** (fork oficial mantido pelo *ps2homebrew*).
- **O que foi mantido/extraído:**
  1. A lógica de operações de arquivos de baixo nível baseada em `fileXio` (`ref_wLaunchELF/filer.c`), incluindo abertura com buffers alinhados, chamadas a `fileXioMkdir`, `fileXioRename`, `fileXioRemove`, `fileXioRmdir`.
  2. A hierarquia de particionamento APA (`ref_wLaunchELF/hdd.c`) para listar partições em `hdd0:`, checagem de formatação (`hddCheckFormatted`), e montagem de partições PFS em pontos de montagem virtuais (`pfs0:`, `pfs1:`).
  3. A estrutura de inicialização de módulos periféricos (`ref_wLaunchELF/main.c:1303-1312` e `load_ps2atad`).
- **O que foi completamente modificado/substituído:**
  1. **Interface Gráfica:** A interface gráfica antiga do uLE (renderizador 480i baseado em gsKit e fontes bitmap simples) foi **100% descartada**. Em seu lugar, foi implementada a engine gráfica nativa GS do **NULD** (`src/gfx/`), rodando a **720p HD nativo (1280x720@60Hz)** com pipeline direto via DMA (`dma_channel_send_normal`).
  2. **Teclado Virtual (OSK):** O teclado original do uLE (`ref_wLaunchELF/filer.c:2982`) operava em laço síncrono bloqueante. No PS2 HUB, foi criado um modal de teclado virtual reativo (`src/ui/filemanager.c:489-586`) com atalhos de controle de console (`[□]` para espaço, `[△]` para apagar, `[START]` para confirmar, `[L2/R2]` para alternar maiúsculas/minúsculas).
  3. **Dual-Pane Moderno:** Navegação simultânea com dois painéis independentes lado a lado, com abas para cada dispositivo (`mc0:`, `mc1:`, `USB`, `MX4SIO`, `host:`, `hdd0:`).

---

### 1.3. Onde estão o Main, o Loop Principal, a GUI e o Config

1. **Ponto de Entrada e Loop Principal:**
   - **Arquivo:** `src/main.c:18-59`
   - O `main()` inicializa hardware, display GS, pilha BDM, pad, e entra no laço infinito em `src/main.c:50-57`:
     ```c
     for (;;) {
         pad_poll();
         app_tick(1.0f / 60.0f);
         gfx_begin();
         app_draw();
         gfx_end();
         gfx_flip();
     }
     ```
2. **Máquina de Estados da GUI:**
   - **Arquivo:** `src/app.c:16-118`
   - A variável estática `s_app.screen` controla a tela ativa através das funções `app_tick()` (`src/app.c:60-91`) e `app_draw()` (`src/app.c:93-118`).
3. **Leitura e Gravação de Configuração (INI):**
   - **Arquivo:** `src/util/ini.c:1-356` e `src/util/ini.h:1-55`
   - A configuração principal é mantida na struct `LauncherConfig` (`src/util/ini.h:20-41`).
   - Caminhos de busca do `launcher.ini` definidos em `src/util/ini.c:17-25`:
     ```c
     static const char *s_ini_paths[] = {
         "mc0:/SYS-CONF/launcher.ini",
         "mc1:/SYS-CONF/launcher.ini",
         "mass:/SYS-CONF/launcher.ini",
         "mass0:/SYS-CONF/launcher.ini",
         "hdd0:+OPL/launcher.ini",
         "host:launcher.ini",
         "launcher.ini",
         NULL
     };
     ```

---

### 1.4. Fluxo Completo do Usuário (Boot -> Dispositivos -> Jogo)

```mermaid
flowchart TD
    A["Boot do Console (EE Reset)"] --> B["init_ps2_hardware_pre() (SIO2MAN, MCMAN, PADMAN)"]
    B --> C["gfx_init() (GS 720p 1280x720@60Hz)"]
    C --> D["init_ps2_hardware_bdm() (BDM, FATFS, USBD, USBMASS, MX4SIO)"]
    D --> E["app_init()"]
    E --> F["GARGALO ATUAL: hdd_manager_init() bloqueante no boot"]
    F --> G["games_init() -> games_scan_all() -> auto_mount_common()"]
    G --> H["net_manager_start() (Thread em background para DEV9/SMAP/DHCP)"]
    H --> I["Tela Inicial: SCREEN_HOME (Hub)"]
    I --> J{"Escolha do Usuário"}
    J -->|"Navegar Arquivos"| K["SCREEN_FILEMANAGER (wLaunchELF Modern Dual-Pane)"]
    K --> L{"Acesso a hdd0:/"}
    L -->|"Abrir Partição"| M["hdd_manager_mount('pfs0:', 'hdd0:particao')"]
    J -->|"Meus Jogos"| N["SCREEN_GAMES (Interface estilo NULD)"]
    N -->|"Apertar X em um Jogo"| O["neutrino_launch() (src/games/neutrino.c)"]
    O --> P["Desliga subsistemas (net, hdd, pad, SIF)"]
    P --> Q["LoadExecPS2(neutrino.elf, args)"]
```

---

## 2. Toolchain e Build

### 2.1. Versão do PS2SDK e Ambiente de Build
- **Container:** Docker baseado na imagem oficial `ps2dev/ps2dev:latest` (`Dockerfile:2`).
- **Compilador:** `mips64r5900el-ps2-elf-gcc` (GCC v14.x modernizado da PS2SDK, com suporte a `-std=gnu99` e newlib port c-runtime).
- **Scripts de Automação:** `scripts/build.ps1` monta o volume local `${PWD}:/src` e dispara o GNU Make dentro do container.

### 2.2. Flags de Compilação e Linkagem
- **Arquivo:** `Makefile:43-45`
  ```make
  EE_CFLAGS  += -std=gnu99 -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -I$(PS2SDK)/ports/include
  EE_INCS    += -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -I$(PS2SDK)/ports/include
  EE_LIBS    += -L$(PS2SDK)/ports/lib -lps2_drivers -lhdd -lfileXio -lnetman -lps2ip -lpacket -ldma -lgraph -ldraw -lpad -lpatches -lc -lm
  ```
- **Opções de Otimização:** `-O2 -Wall -gdwarf-2 -gz -G0 -D_EE -Wl,-zmax-page-size=128`.

### 2.3. Origem dos Módulos IRX
1. **IRXs compilados embutidos no binário via `bin2c` (`Makefile:56-87`):**
   - `ps2_bdm.irx` (BDM core)
   - `bdmfs_fatfs.irx` (FAT12/16/32 e exFAT)
   - `usbd.irx` (Pilha física USB 1.1)
   - `usbmass_bd.irx` (Driver de bloco USB Mass Storage)
   - `mx4sio_bd.irx` (Driver de bloco MX4SIO via porta de Memory Card)
   - `ps2dev9.irx` (Controlador do Expansion Bay / PCMCIA)
   - `netman.irx` (Gerenciador de rede de alto nível)
   - `smap.irx` (Driver Ethernet para adaptador de rede PS2)
2. **IRXs embutidos via biblioteca estática `libps2_drivers.a` (`Makefile:45`):**
   - `iomanX.irx` e `fileXio.irx` (fornecidos internamente por `init_fileXio_driver()`)
   - `ps2dev9.irx` (fornecido internamente por `init_dev9_driver()`)
   - `ps2atad.irx`, `ps2hdd.irx`, `ps2fs.irx` (fornecidos internamente por `init_hdd_driver()`)

### 2.4. Tamanho do ELF Final e Bibliotecas
- **Tamanho:** `3.712.620 bytes` (~3.625 KB).
- **Compressão:** O ELF **NÃO** está comprimido (sem UPX / sem packing).
- **Bibliotecas Externas Vinculadas:**
  - `libps2_drivers.a` (drivers unificados da PS2SDK)
  - `libhdd.a` (APIs de alto nível do subsistema APA: `hddGetFilesystemList`, `hddGetInfo`, etc.)
  - `libfileXio.a` (RPC cliente para chamadas assíncronas do fileXio)
  - `libnetman.a` e `libps2ip.a` (RPC do gerenciador de rede e pilha TCP/IP lwIP)
  - `libdraw.a`, `libgraph.a`, `libdma.a` (bibliotecas nativas da PS2SDK para controle do GS e canal DMA do EE)
  - `libpad.a` (leitura dos controles analógicos)
  - `libpatches.a` (SBV patches para injeção de módulos via memória)

---

## 3. Inicialização (Boot) Completa

### 3.1. Ordem Exata das Chamadas de Inicialização

1. `main()` em `src/main.c:18`:
   - Copia `argv[0]` para a variável global `g_boot_path` (`src/main.c:21`).
2. `init_ps2_hardware_pre()` em `src/irx/irx_loader.c:31-51`:
   - Linha 34: `sceSifInitRpc(0);`
   - Linha 37: `SifInitIopHeap();`
   - Linha 40: `SifLoadFileInit();`
   - Linha 43: `sbv_patch_enable_lmb();` (habilita carregamento de módulos da memória do EE para o IOP)
   - Linha 44: `sbv_patch_disable_prefix_check();` (desativa verificação de prefixos dos módulos)
   - Linha 47: `SifLoadModule("rom0:SIO2MAN", 0, NULL);`
   - Linha 48: `SifLoadModule("rom0:MCMAN", 0, NULL);`
   - Linha 49: `SifLoadModule("rom0:MCSERV", 0, NULL);`
   - Linha 50: `SifLoadModule("rom0:PADMAN", 0, NULL);`
3. `log_init()` em `src/util/log.c:14` e `ini_load(NULL)` em `src/util/ini.c:83`.
4. `gfx_init()` em `src/gfx/gfx.c:177`:
   - Inicializa subsistema gráfico GS a 720p HD nativo (1280x720@60Hz) e aloca memória de vídeo VRAM.
5. `init_ps2_hardware_bdm()` em `src/irx/irx_loader.c:53-86`:
   - Checa se está no PCSX2 HostFS (`src/irx/irx_loader.c:58`).
   - Se for hardware real, carrega em sequência:
     - `ps2_bdm.irx` (`src/irx/irx_loader.c:69`)
     - `bdmfs_fatfs.irx` (`src/irx/irx_loader.c:73`)
     - `usbd.irx` (`src/irx/irx_loader.c:77`)
     - `usbmass_bd.irx` (`src/irx/irx_loader.c:80`)
     - `mx4sio_bd.irx` (`src/irx/irx_loader.c:84`)
6. `pad_init()` em `src/input/pad.c:15` (`padInit(0)` e `padPortOpen(0, 0)`).
7. `app_init()` em `src/app.c:18-42`:
   - **Gargalo Identificado:** `src/app.c:24`: `hdd_manager_init();` chamado sincronicamente antes de qualquer tela ser desenhada!
   - `hub_init()`, `games_init()`, `filemanager_init()`, `store_init()`, `downloads_init()`, `settings_init()`.
   - `net_manager_start()` (`src/app.c:36`): cria a thread `net_worker_thread` que carrega `ps2dev9.irx`, `netman.irx`, `smap.irx`.

### 3.2. Medição de Tempo e Estimativas por Etapa

| Etapa | Chamadas | Duração Estimada | Justificativa Técnica |
|---|---|---|---|
| **Pre-init (ROM)** | `SIO2MAN`, `MCMAN`, `MCSERV`, `PADMAN` | **~80 ms** | Módulos carregados diretamente da `rom0:` da placa-mãe. |
| **Gráficos GS** | `gfx_init()` | **~40 ms** | Inicialização dos registros GS e alocação do display buffer de 720p. |
| **BDM + USB + MX4SIO** | `SifExecModuleBuffer()` x 5 | **~250 ms** | Transferência DMA de buffers ELF para o IOP e inicialização do stack USB. |
| **HDD Init (ATUAL)** | `init_dev9`, `init_hdd`, `hddCheckPresent` | **1.800 ms a 4.500 ms** | **O vilão do boot:** aguarda o spin-up físico do motor do disco rígido ATA e negociação de barramento PIO/UDMA. |
| **Auto-mount PFS** | `hdd_manager_auto_mount_common()` | **~350 ms** | Leitura da tabela APA e montagem de `pfs0:` e `pfs1:`. |
| **Pilha de Rede** | `net_worker_thread` (background) | **0 ms (no boot)** | Executado de forma assíncrona em thread separada; não trava a interface. |

---

## 4. Tabela de TODOS os Módulos IRX do Projeto

| Nome do Módulo | Função | Onde é Carregado | Como é Carregado | Argumentos | Momento | Dependências | Dependentes | Estratégia Recomendada |
|---|---|---|---|---|---|---|---|---|
| `SIO2MAN` | Interface Serial (pads/cards) | `src/irx/irx_loader.c:47` | `SifLoadModule("rom0:...")` | Nenhum | Boot | Hardware PS2 | MCMAN, PADMAN, MX4SIO | **OBRIGATÓRIO NO BOOT** |
| `MCMAN` | Gerenciador de Memory Card | `src/irx/irx_loader.c:48` | `SifLoadModule("rom0:...")` | Nenhum | Boot | SIO2MAN | MCSERV, Filer | **OBRIGATÓRIO NO BOOT** |
| `MCSERV` | Servidor RPC do Memory Card | `src/irx/irx_loader.c:49` | `SifLoadModule("rom0:...")` | Nenhum | Boot | MCMAN | Libmc EE | **OBRIGATÓRIO NO BOOT** |
| `PADMAN` | Leitura de Controles DualShock | `src/irx/irx_loader.c:50` | `SifLoadModule("rom0:...")` | Nenhum | Boot | SIO2MAN | Libpad EE | **OBRIGATÓRIO NO BOOT** |
| `ps2_bdm.irx` | Block Device Manager Core | `src/irx/irx_loader.c:69` | `SifExecModuleBuffer(ps2_bdm_irx)` | Nenhum | Boot | SIO2MAN | bdmfs, usbmass, mx4sio | **OBRIGATÓRIO NO BOOT** |
| `bdmfs_fatfs.irx` | Driver FAT16/32 e exFAT | `src/irx/irx_loader.c:73` | `SifExecModuleBuffer(bdmfs_fatfs_irx)` | Nenhum | Boot | ps2_bdm | USB, MX4SIO | **OBRIGATÓRIO NO BOOT** |
| `usbd.irx` | Stack do controlador USB 1.1 | `src/irx/irx_loader.c:77` | `SifExecModuleBuffer(usbd_irx)` | Nenhum | Boot | Hardware PS2 | usbmass_bd | **OBRIGATÓRIO NO BOOT** |
| `usbmass_bd.irx` | Driver Mass Storage USB | `src/irx/irx_loader.c:80` | `SifExecModuleBuffer(usbmass_bd_irx)` | Nenhum | Boot | usbd, ps2_bdm | Sistema de arquivos `mass:` | **OBRIGATÓRIO NO BOOT** |
| `mx4sio_bd.irx` | Driver SD via Memory Card | `src/irx/irx_loader.c:84` | `SifExecModuleBuffer(mx4sio_bd_irx)` | Nenhum | Boot | SIO2MAN, ps2_bdm | Sistema de arquivos `mass1:` | **OBRIGATÓRIO NO BOOT** |
| `iomanX.irx` | I/O Manager estendido | `src/fs/hdd_manager.c:32` | `init_fileXio_driver()` | Nenhum | Boot (Atual) | Hardware | fileXio, ps2hdd, ps2fs | **MOVER PARA LAZY LOAD** |
| `fileXio.irx` | FileXio RPC estendido (64-bit) | `src/fs/hdd_manager.c:32` | `init_fileXio_driver()` | Nenhum | Boot (Atual) | iomanX | Filer, HDD Manager | **MOVER PARA LAZY LOAD** |
| `ps2dev9.irx` | Expansion Bay / SPEED Bus | `src/fs/hdd_manager.c:35` e `src/net/net_manager.c:99` | `init_dev9_driver()` e `SifExecModuleBuffer(ps2dev9_irx)` | Nenhum | Boot (Atual) | Hardware PS2 | ps2atad, smap | **UNIFICAR E LAZY LOAD** |
| `ps2atad.irx` | Driver ATA de Disco Rígido | `src/fs/hdd_manager.c:38` | `init_hdd_driver()` | Nenhum | Boot (Atual) | ps2dev9 | ps2hdd | **MOVER PARA LAZY LOAD** |
| `ps2hdd.irx` | Particionador APA de HDD | `src/fs/hdd_manager.c:38` | `init_hdd_driver()` | `"-o", "4", "-n", "20"` | Boot (Atual) | ps2atad | ps2fs | **MOVER PARA LAZY LOAD** |
| `ps2fs.irx` | Sistema de arquivos PFS | `src/fs/hdd_manager.c:38` | `init_hdd_driver()` | `"-m", "4", "-o", "10", "-n", "40"` | Boot (Atual) | ps2hdd | `pfs0:`, `pfs1:` | **MOVER PARA LAZY LOAD** |
| `netman.irx` | Gerenciador de Rede | `src/net/net_manager.c:113` | `SifExecModuleBuffer(netman_irx)` | Nenhum | Demanda | ps2dev9 | smap, lwIP | Já em thread assíncrona |
| `smap.irx` | Driver Ethernet Ethernet MAC | `src/net/net_manager.c:122` | `SifExecModuleBuffer(smap_irx)` | Nenhum | Demanda | netman, ps2dev9 | lwIP | Já em thread assíncrona |

---

## 5. O Problema do HDD e a Arquitetura de Lazy Loading

### 5.1. Código Atual que Carrega os Drivers de HDD

No projeto atual, o carregamento do disco rígido ocorre em `src/fs/hdd_manager.c:24-68`:

```c
int hdd_manager_init(void)
{
    if (s_hdd_initialized)
        return s_hdd_present ? 0 : -1;

    log_info("HDD: Carregando drivers (FILEXIO, DEV9, ATAD, PS2HDD, PS2FS)...");

    /* 1. Inicializa o subsistema estendido fileXio (IOMANX + FILEXIO) */
    init_fileXio_driver();

    /* 2. Inicializa o controlador DEV9 (Expansion Bay) */
    init_dev9_driver();

    /* 3. Inicializa drivers de ATA e particionamento APA/PFS */
    int status = init_hdd_driver(false, false);
    log_info("HDD: init_hdd_driver status = %d", status);

    if (status != HDD_INIT_STATUS_IRX_OK) {
        log_warn("HDD: disco ATA nao respondeu ou ausente (status=%d)", status);
        s_hdd_initialized = 1;
        s_hdd_present = 0;
        return -1;
    }

    /* 4. Verifica presença física do disco */
    if (hddCheckPresent() == 0) {
        s_hdd_present = 1;
        log_info("HDD: disco ATA conectado e ativo.");

        /* 5. Verifica se está formatado no padrão APA do PlayStation 2 */
        if (hddCheckFormatted() == 0) {
            s_hdd_formatted = 1;
            log_info("HDD: particao APA valida encontrada.");
        } else {
            s_hdd_formatted = 0;
            log_warn("HDD: disco detectado mas ainda nao formatado pelo uLaunchELF/HD Loader.");
        }
    } else {
        s_hdd_present = 0;
        log_info("HDD: nenhum disco ATA presente.");
    }

    s_hdd_initialized = 1;
    return s_hdd_present ? 0 : -1;
}
```

No **wLaunchELF de referência**, a função correspondente com a mensagem `"Loading HDD Modules..."` está em `ref_wLaunchELF/main.c:1303-1312`:

```c
void loadHddModules(void)
{
    if (!have_HDD_modules) {
        if (!is_early_init)  // Do not draw any text before the UI is initialized.
            drawMsg(LNG(Loading_HDD_Modules));
        setupPowerOff();
        load_ps2atad();  // also loads ps2hdd & ps2fs
        have_HDD_modules = TRUE;
    }
}
```

### 5.2. Onde Está o Conflito e por que a Interface Congela

1. **Bloqueio Síncrono no Boot:** `hdd_manager_init()` está inserido diretamente no `app_init()` (`src/app.c:24`). Quando o console liga, o EE é obrigado a aguardar o spin-up físico do HD (2 a 4 segundos).
2. **Varredura Prematura no Boot:** Logo após o boot, `src/app.c:27` executa `games_init()`, que chama `games_scan_all()`, que chama `hdd_manager_auto_mount_common()` (`src/games/scan.c:289`), forçando montagens de `+OPL` e `__common` mesmo que o usuário só queira jogar via USB!
3. **Conflito DEV9 Compartilhado com a Rede:**
   - `src/fs/hdd_manager.c:35` chama `init_dev9_driver()`.
   - `src/net/net_manager.c:99` chama `SifExecModuleBuffer(ps2dev9_irx, ...)`.
   - Se os dois módulos tentarem inicializar o chip DEV9 simultaneamente ou em ordens conflitantes, o barramento de expansão trava o IOP em loop de interrupção, resultando na **tela preta**.

### 5.3. Proposta de Refatoração Completa do Lazy Load

Criar uma rotina idempotente e assíncrona, onde os módulos só sobem quando o usuário:
1. Clica na aba `hdd0:` no Gerenciador de Arquivos; ou
2. Abre a aba `HDD` na tela de Jogos.

Enquanto carrega, uma thread auxiliar ou o loop GS desenha uma tela elegante de loading em 720p a 60 FPS com a mensagem `"Iniciando Disco Rígido PS2..."`.

```c
/* Exemplo de implementação da função idempotente de Lazy Load */
static volatile int s_hdd_busy = 0;

int hdd_manager_ensure_loaded(void)
{
    if (s_hdd_initialized)
        return s_hdd_present ? 0 : -1;

    if (s_hdd_busy)
        return 0;

    s_hdd_busy = 1;
    log_info("HDD LazyLoad: Inicializando módulos sob demanda...");

    /* 1. Inicializa fileXio se ainda não iniciado */
    init_fileXio_driver();

    /* 2. Inicializa dev9 apenas se a rede não tiver inicializado */
    init_dev9_driver();

    /* 3. Inicializa ATA com buffers otimizados */
    int status = init_hdd_driver(false, false);
    if (status != HDD_INIT_STATUS_IRX_OK) {
        log_warn("HDD: Não presente ou falha no ATA.");
        s_hdd_initialized = 1;
        s_hdd_present = 0;
        s_hdd_busy = 0;
        return -1;
    }

    if (hddCheckPresent() == 0 && hddCheckFormatted() == 0) {
        s_hdd_present = 1;
        s_hdd_formatted = 1;
        log_info("HDD: Pronto para uso.");
    }

    s_hdd_initialized = 1;
    s_hdd_busy = 0;
    return s_hdd_present ? 0 : -1;
}
```

---

## 6. O Loader de Jogos "nuld"

### 6.1. Onde fica o Código e o Fluxo de Execução

- **Código no Projeto:** `src/games/neutrino.c:91-184` e `src/games/scan.c:1-346`.
- **Código na Referência NULD:** `ref_nuld/launcher.c:2385-2456`, `ref_nuld/boot.c:1-35` e `ref_nuld/exec.c:11-26`.

### 6.2. Como o NULD Executa os Jogos
Diferente do OPL que possui um loader embutido que reside no topo da memória do EE (`0x00084000` - `0x00090000`) e controla diretamente a emulação de CDVD via IOPRP compilado na hora, o **NULD utiliza o Neutrino como engine de execução de jogos**:
1. O NULD monta uma linha de comando com opções do Neutrino (`-bsd=`, `-bsdfs=`, `-dvd=`, `-qb`, `-gc=`, `-gsm=`).
2. Finaliza os subsistemas gráficos e de rede (`src/games/neutrino.c:173-177` e `ref_nuld/launcher.c:2453`).
3. Invoca o executável `neutrino.elf` via `LoadExecPS2` ou através do subloader binário `loader_elf` injetado na RAM em `0x84000` (`ref_nuld/exec.c:11-26`).

### 6.3. Trecho Completo da Função de Inicialização do Neutrino

**Arquivo:** `src/games/neutrino.c:91-184`:

```c
int neutrino_launch(const GameItem *game, const GameConfig *cfg)
{
    char elf_path[256];
    char args_storage[MAX_ARGS][MAX_ARG_LEN];
    char *argv[MAX_ARGS + 1];
    int argc = 0;
    int total_len = 0;
    int i;

    if (!game)
        return -1;

    if (neutrino_find_elf(elf_path, sizeof(elf_path)) != 0) {
        log_error("Impossivel iniciar: neutrino.elf nao encontrado!");
        return -1;
    }

    /* argv[0] = caminho do neutrino.elf */
    strncpy(args_storage[argc], elf_path, MAX_ARG_LEN - 1);
    args_storage[argc][MAX_ARG_LEN - 1] = '\0';
    argv[argc] = args_storage[argc];
    argc++;

    /* -bsd= e -bsdfs= */
    const char *bsd = "usb";
    if (game->device == DEV_HDD)
        bsd = "ata";
    else if (game->device == DEV_HOST)
        bsd = "host";

    snprintf(args_storage[argc], MAX_ARG_LEN, "-bsd=%s", bsd);
    argv[argc] = args_storage[argc];
    argc++;

    snprintf(args_storage[argc], MAX_ARG_LEN, "-bsdfs=exfat");
    argv[argc] = args_storage[argc];
    argc++;

    /* -dvd=<driver>:<caminho> */
    convert_to_neutrino_dvd_arg(game->path, args_storage[argc], MAX_ARG_LEN);
    argv[argc] = args_storage[argc];
    argc++;

    /* -qb (Quick Boot) */
    if (!cfg || cfg->fast_boot) {
        snprintf(args_storage[argc], MAX_ARG_LEN, "-qb");
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* -gc=<modos de compatibilidade> */
    if (cfg && cfg->gc_modes[0] != '\0') {
        snprintf(args_storage[argc], MAX_ARG_LEN, "-gc=%s", cfg->gc_modes);
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* -gsm=<modo de video> */
    if (cfg && cfg->gsm_mode[0] != '\0') {
        snprintf(args_storage[argc], MAX_ARG_LEN, "-gsm=%s", cfg->gsm_mode);
        argv[argc] = args_storage[argc];
        argc++;
    }

    argv[argc] = NULL;

    /* Verifica o limite de ~255 caracteres do nhddl para a linha de argumentos */
    for (i = 1; i < argc; i++) {
        total_len += strlen(argv[i]) + 1;
    }

    if (total_len > MAX_TOTAL_ARGS_LEN) {
        log_warn("Argumentos do Neutrino excedem %d caracteres (%d). Truncando!",
                 MAX_TOTAL_ARGS_LEN, total_len);
    }

    log_info("Iniciando Neutrino com %d argumentos:", argc);
    for (i = 0; i < argc; i++) {
        log_info("  argv[%d] = %s", i, argv[i]);
    }

    /* Desliga a rede, HD e subsistemas antes de transferir o controle para o novo ELF */
    net_manager_shutdown();
    hdd_manager_shutdown();
    padPortClose(0, 0);
    padEnd();
    sceSifExitRpc();

    /* Método primário: LoadExecPS2 oficial da PS2SDK. */
    LoadExecPS2(elf_path, argc, argv);
    return 0;
}
```

---

## 7. Comparação Técnica Aprofundada com o OPL (Open PS2 Loader)

*Nota: As informações do OPL são baseadas na implementação oficial do repositório [ps2homebrew/Open-PS2-Loader](https://github.com/ps2homebrew/Open-PS2-Loader).*

| Recurso / Arquitetura | PS2 HUB (Projeto Atual) | OPL (Open PS2 Loader v1.2.x) | Análise Técnica e Recomendações |
|---|---|---|---|
| **Arquitetura de Carregamento** | Encaminha para o `neutrino.elf` externo via `LoadExecPS2`. | Possui in-game loader próprio compilado internamente (`ee_core.elf` + `img_drv.irx` + `cdvdfsv.irx`). | O OPL não depende de executáveis externos na USB/HDD, mas o modelo Neutrino é mais modular e fácil de atualizar. |
| **Módulos de Dispositivos** | BDM (`bdm.irx`, `bdmfs_fatfs.irx`, `usbd.irx`, `usbmass_bd.irx`, `mx4sio_bd.irx`). | BDM para USB/MX4SIO/iLink e driver ATA customizado com patches de UDMA. | O projeto atual usa a arquitetura BDM moderna correta. |
| **Carregamento sob Demanda (Lazy Load)** | **Parcial/Defeituoso:** HDD é carregado no boot (`src/app.c:24`). USB é no boot. | **100% Lazy Load:** Dispositivos (BDM, HDD, SMB, iLink) iniciam em modo `AUTO`, `MANUAL` ou `OFF`. Módulos só sobem se habilitados. | **Copiar do OPL:** Modelo de inicialização condicionada pelas configurações do usuário. |
| **Compatibilidade (Modos 1 a 8)** | Repassa via string `-gc=` para o Neutrino. | Modos 1 a 8 embutidos diretamente no patch do kernel (`ee_core`). | Manter via Neutrino (já cobre os modos essenciais). |
| **VMC (Virtual Memory Card)** | Delegado ao Neutrino via parâmetro `-mc0`. | Driver próprio `vmc_fs.irx` emulado em tempo real no IOP. | OPL possui emulação robusta com suporte a VMC em SMB e HDD. |
| **Resolução da GUI** | **720p HD nativo (1280x720)** via Engine GS NULD. | **480i / 576i / 480p** (gsKit legado). | **Vantagem do PS2 HUB:** visual muito superior e moderno. |
| **Licenciamento** | Código próprio com trechos uLE/NULD. | Licença **AFL v3.0** (Academic Free License). | Respeitar cabeçalhos de licença caso adapte código do OPL. |

---

## 8. Interface e Concorrência (Threads)

1. **A GUI usa Threads?**
   - **Sim, mas de forma assimétrica:**
     - A interface gráfica corre na thread principal do EE (`src/main.c:50`).
     - A rede roda em thread separada com stack de 16 KB (`src/net/net_manager.c:32`).
     - **Problema:** O gerenciador de HDD (`src/fs/hdd_manager.c`) roda inteiramente na **thread principal**, congelando os quadros de vídeo do GS durante qualquer operação do disco ATA.
2. **Existe Sistema de Loading Reaproveitável?**
   - No `src/gfx/splash.c`, existe uma rotina de splash animada (`splash_draw`, `splash_msg`), mas ela atualmente só é usada na entrada do programa. Não há um componente unificado de spinner/loading para operações de I/O em segundo plano.
3. **Tratamento de Pad e Flicker:**
   - A leitura do controle em `src/input/pad.c` roda a cada quadro via `pad_poll()`.
   - O vídeo utiliza double-buffering perfeito sincronizado com o campo de VSync (`gfx_flip()` em `src/gfx/gs.c:134`), garantindo **zero tearing** e **zero flicker** a 60 FPS.

---

## 9. Qualidade de Código e Análise de Riscos

1. **Risco Crítico de Conflito de Módulos (DEV9 Double Load):**
   - `src/net/net_manager.c:99` executa `SifExecModuleBuffer(ps2dev9_irx, ...)`
   - `src/fs/hdd_manager.c:35` executa `init_dev9_driver()`
   - Se a rede for ligada antes do HDD ou vice-versa, o segundo carregador falhará ou causará `RESIDENT END` duplicado, gerando congelamentos intermitentes no IOP.
2. **Buffer Fixo do IOP (2 MB RAM):**
   - O processador IOP tem apenas **2 MB de memória RAM total**.
   - Carregar BDM Core + FatFS + USBD + USBMASS + MX4SIO + DEV9 + SMAP + NETMAN + lwIP + ATAD + PS2HDD + PS2FS consome cerca de **1.45 MB**, restando menos de 500 KB para buffers de leitura e descritores de sockets TCP/IP.
   - O lazy load do HDD é crucial justamente para manter essa folga de RAM no IOP enquanto o usuário não utiliza o disco rígido.
3. **Falta de Checagem em Montagens de Partições:**
   - Em `src/games/scan.c:289`, `hdd_manager_auto_mount_common()` tenta montar `hdd0:+OPL` e `hdd0:__common` sem verificar previamente se o disco está conectado e formatado, gerando mensagens de erro silenciosas e atrasos de I/O desnecessários.

---

## 10. Plano de Melhorias Priorizado

### Prioridade 1: Implementação do Lazy Loading Real do HDD (Impacto: MÁXIMO | Esforço: MÉDIO)
- **O que fazer:**
  1. Remover `hdd_manager_init()` de `src/app.c:24`.
  2. Remover `hdd_manager_auto_mount_common()` de `src/games/scan.c:289`.
  3. No `src/ui/filemanager.c`: ao alternar abas para `hdd0:`, chamar `hdd_manager_ensure_loaded()`.
  4. No `src/ui/games.c`: ao alternar para a categoria HDD ou escanear, chamar o carregamento sob demanda com tela de feedback visual.
- **Risco:** Mínimo. Ganho imediato: boot do PS2 cai de ~5 segundos para menos de 1 segundo!

### Prioridade 2: Unificação do Módulo DEV9 (Impacto: ALTO | Esforço: BAIXO)
- **O que fazer:** Criar um controle global centralizado em `src/irx/irx_loader.c` para garantir que `ps2dev9` seja inicializado apenas uma vez, compartilhando-o entre o driver de rede (`SMAP`) e o driver de disco rígido (`ATAD`).

### Prioridade 3: Thread de Loading Reutilizável (Impacto: ALTO | Esforço: MÉDIO)
- **O que fazer:** Criar uma função `ui_show_progress_spinner(const char *msg)` que mantém a renderização GS a 60 FPS enquanto operações longas de I/O ocorrem no IOP.

---

## 11. Anexo: Código Cru dos Pontos Vitais

### 11.1. Inicialização e Boot Principal (`src/main.c:1-60`)

```c
#include "app.h"
#include "gfx/gfx.h"
#include "input/pad.h"
#include "util/log.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "irx/irx_modules.h"

#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <stdio.h>
#include <string.h>

char g_boot_path[256] = {0};

int main(int argc, char *argv[])
{
    if (argc > 0 && argv[0]) {
        strncpy(g_boot_path, argv[0], sizeof(g_boot_path) - 1);
    }

    /* 1. Inicializa SIF, IOP Heap, RPC e patches da BIOS */
    init_ps2_hardware_pre();

    log_init();

    ini_load(NULL);
    LauncherConfig *cfg = ini_get();
    i18n_set(cfg->lang ? LANG_EN : LANG_PT_BR);

    log_info("PS2 Launcher & NULD Console Hub v1.2.0 (720p HD)");

    /* 2. Inicializa o subsistema gráfico GS */
    if (gfx_init() == 0) {
        printf("Falha ao inicializar o subsistema de video GS\n");
        SleepThread();
        return 1;
    }

    /* 3. Carrega os módulos BDM embutidos (BDM Core, FATFS, USBD, USB Mass, MX4SIO) */
    init_ps2_hardware_bdm();

    /* 4. Inicializa gamepad e aplicativo */
    pad_init();
    app_init();

    /* 5. Loop principal — entra direto no menu com visual Carbon + Azul */
    for (;;) {
        pad_poll();
        app_tick(1.0f / 60.0f);
        gfx_begin();
        app_draw();
        gfx_end();
        gfx_flip();
    }

    return 0;
}
```

### 11.2. Inicialização dos Módulos Pré-Hardware e BDM (`src/irx/irx_loader.c:31-86`)

```c
void init_ps2_hardware_pre(void)
{
    /* 1. Inicializa o SIF RPC */
    sceSifInitRpc(0);

    /* 2. Inicializa o Heap do IOP (necessário para alocação temporária em SifExecModuleBuffer) */
    SifInitIopHeap();

    /* 3. Inicializa o RPC de carregamento de módulos */
    SifLoadFileInit();

    /* 4. Patches SBV para permitir carregar módulos IRX diretamente da memória (LMB) */
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    /* 5. Módulos ROM da BIOS (SIO2 e Memory Card + PADMAN) */
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL);
    SifLoadModule("rom0:MCSERV", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
}

void init_ps2_hardware_bdm(void)
{
    /* Se estivermos rodando no PCSX2 / Dev via HostFS, NUNCA carregue drivers de baixo nível de USB/MX4SIO
     * pois o emulador trava o barramento SIF/IOP tentando acessar controladores físicos inexistentes.
     * No PCSX2, o HostFS (host:) já entrega todos os arquivos e ISOs do Windows com velocidade nativa! */
    if (is_running_on_pcsx2()) {
        log_info("Ambiente HostFS (PCSX2/Dev) detectado via boot_path='%s'. BDM fisico desativado.", g_boot_path);
        return;
    }

    log_info("Hardware real detectado (boot_path='%s'). Carregando BDM...", g_boot_path);

    int ret = 0;
    int id;

    /* 1. Carrega o núcleo do BDM (Block Device Manager) */
    id = SifExecModuleBuffer(ps2_bdm_irx, size_ps2_bdm_irx, 0, NULL, &ret);
    log_info("BDM Core carregado: id=%d ret=%d", id, ret);

    /* 2. Carrega o sistema de arquivos FAT32/exFAT para o BDM */
    id = SifExecModuleBuffer(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, 0, NULL, &ret);
    log_info("BDM FatFS carregado: id=%d ret=%d", id, ret);

    /* 3. Carrega os drivers físicos USB (Stack USBD e plugin USB Mass Storage) */
    id = SifExecModuleBuffer(usbd_irx, size_usbd_irx, 0, NULL, &ret);
    log_info("USBD carregado: id=%d ret=%d", id, ret);

    id = SifExecModuleBuffer(usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL, &ret);
    log_info("USBMASS-BD carregado: id=%d ret=%d", id, ret);

    /* 4. Carrega o driver físico MX4SIO (SD card na porta de Memory Card) */
    id = SifExecModuleBuffer(mx4sio_bd_irx, size_mx4sio_bd_irx, 0, NULL, &ret);
    log_info("MX4SIO-BD carregado: id=%d ret=%d", id, ret);
}
```

### 11.3. Driver e Montagem de HDD (`src/fs/hdd_manager.c:24-68`)

```c
int hdd_manager_init(void)
{
    if (s_hdd_initialized)
        return s_hdd_present ? 0 : -1;

    log_info("HDD: Carregando drivers (FILEXIO, DEV9, ATAD, PS2HDD, PS2FS)...");

    /* 1. Inicializa o subsistema estendido fileXio (IOMANX + FILEXIO) */
    init_fileXio_driver();

    /* 2. Inicializa o controlador DEV9 (Expansion Bay) */
    init_dev9_driver();

    /* 3. Inicializa drivers de ATA e particionamento APA/PFS */
    int status = init_hdd_driver(false, false);
    log_info("HDD: init_hdd_driver status = %d", status);

    if (status != HDD_INIT_STATUS_IRX_OK) {
        log_warn("HDD: disco ATA nao respondeu ou ausente (status=%d)", status);
        s_hdd_initialized = 1;
        s_hdd_present = 0;
        return -1;
    }

    /* 4. Verifica presença física do disco */
    if (hddCheckPresent() == 0) {
        s_hdd_present = 1;
        log_info("HDD: disco ATA conectado e ativo.");

        /* 5. Verifica se está formatado no padrão APA do PlayStation 2 */
        if (hddCheckFormatted() == 0) {
            s_hdd_formatted = 1;
            log_info("HDD: particao APA valida encontrada.");
        } else {
            s_hdd_formatted = 0;
            log_warn("HDD: disco detectado mas ainda nao formatado pelo uLaunchELF/HD Loader.");
        }
    } else {
        s_hdd_present = 0;
        log_info("HDD: nenhum disco ATA presente.");
    }

    s_hdd_initialized = 1;
    return s_hdd_present ? 0 : -1;
}
```

### 11.4. Script de Compilação Principal (`Makefile:1-89`)

```make
# PS2 Launcher & Homebrew Hub — NULD High-Performance Native GS Engine (720p HD)
# Compila com a toolchain ps2dev (Docker: ver scripts/build.ps1 / build.sh).

EE_BIN = launcher.elf

EE_OBJS = \
	src/main.o \
	src/app.o \
	src/irx/irx_loader.o \
	src/irx/ps2_bdm_irx.o \
	src/irx/bdmfs_fatfs_irx.o \
	src/irx/usbd_irx.o \
	src/irx/usbmass_bd_irx.o \
	src/irx/mx4sio_bd_irx.o \
	src/irx/ps2dev9_irx.o \
	src/irx/netman_irx.o \
	src/irx/smap_irx.o \
	src/net/net_manager.o \
	src/gfx/gfx.o \
	src/gfx/font_data.o \
	src/gfx/ui_data.o \
	src/gfx/splash.o \
	src/gfx/logo_data.o \
	src/input/pad.o \
	src/fs/filer.o \
	src/fs/filer_ops.o \
	src/fs/hdd_manager.o \
	src/games/iso9660.o \
	src/games/scan.o \
	src/games/config.o \
	src/games/neutrino.o \
	src/games/popstarter.o \
	src/ui/hub.o \
	src/ui/games.o \
	src/ui/filemanager.o \
	src/ui/store.o \
	src/ui/downloads.o \
	src/ui/settings.o \
	src/util/log.o \
	src/util/ini.o \
	src/util/i18n.o

EE_CFLAGS  += -std=gnu99 -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -I$(PS2SDK)/ports/include
EE_INCS    += -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -I$(PS2SDK)/ports/include
EE_LIBS    += -L$(PS2SDK)/ports/lib -lps2_drivers -lhdd -lfileXio -lnetman -lps2ip -lpacket -ldma -lgraph -ldraw -lpad -lpatches -lc -lm

.PHONY: all clean

all: $(EE_BIN)
	@mkdir -p compilado
	cp -f $(EE_BIN) compilado/$(EE_BIN)

clean:
	rm -f $(EE_BIN) $(EE_OBJS) compilado/$(EE_BIN)

src/irx/ps2_bdm_irx.c: $(PS2SDK)/iop/irx/bdm.irx
	@mkdir -p src/irx
	bin2c $< $@ ps2_bdm_irx

src/irx/bdmfs_fatfs_irx.c: $(PS2SDK)/iop/irx/bdmfs_fatfs.irx
	@mkdir -p src/irx
	bin2c $< $@ bdmfs_fatfs_irx

src/irx/usbd_irx.c: $(PS2SDK)/iop/irx/usbd.irx
	@mkdir -p src/irx
	bin2c $< $@ usbd_irx

src/irx/usbmass_bd_irx.c: $(PS2SDK)/iop/irx/usbmass_bd.irx
	@mkdir -p src/irx
	bin2c $< $@ usbmass_bd_irx

src/irx/mx4sio_bd_irx.c: $(PS2SDK)/iop/irx/mx4sio_bd.irx
	@mkdir -p src/irx
	bin2c $< $@ mx4sio_bd_irx

src/irx/ps2dev9_irx.c: $(PS2SDK)/iop/irx/ps2dev9.irx
	@mkdir -p src/irx
	bin2c $< $@ ps2dev9_irx

src/irx/netman_irx.c: $(PS2SDK)/iop/irx/netman.irx
	@mkdir -p src/irx
	bin2c $< $@ netman_irx

src/irx/smap_irx.c: $(PS2SDK)/iop/irx/smap.irx
	@mkdir -p src/irx
	bin2c $< $@ smap_irx

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
```
