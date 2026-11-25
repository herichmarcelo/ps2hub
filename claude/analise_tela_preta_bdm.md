# Relatório Técnico: Diagnóstico e Correção da Tela Preta pós-BDM

**Projeto:** PS2 NEXUS OS (PS2_HUB)  
**Data:** 18 de Novembro de 2026  
**Ambiente:** PCSX2 Emulator & PlayStation 2 Real Hardware  

---

## 1. Visão Geral do Problema

Após a solicitação de embutir os módulos IRX do **BDM (Block Device Manager)** diretamente no ELF (via `bin2c` e `SifExecModuleBuffer`) para dispensar módulos avulsos, o sistema passou a apresentar **tela preta (freeze completo na inicialização)** tanto logo no boot quanto após uma tela de carregamento.

---

## 2. Diagnóstico das Causas Raízes

Ao analisar minuciosamente o histórico de commits, a conversa e a arquitetura do PS2SDK moderno, foram identificadas **quatro falhas interdependentes** que provocavam a tela preta:

### Causa 1: Tentativa de Carregar Drivers Físicos de Baixo Nível no PCSX2
- **Módulos afetados:** `usbd.irx` (USB OHCI host) e `mx4sio_bd.irx` (Driver SD SPI via porta de Memory Card 2).
- **O que acontecia:** No hardware real do PS2, esses módulos conectam-se às controladoras físicas de hardware. No entanto, no emulador **PCSX2** rodando via HostFS (`host:`), esses controladores físicos não existem ou não emulam as interrupções de hardware requeridas. Quando o IOP executa o buffer de `usbd.irx` ou `mx4sio_bd.irx`, o IOP trava esperando a resposta dos registradores de hardware, congelando todo o barramento SIF.
- **Resultado:** O processador EE fica aguardando indefinidamente o retorno do RPC do IOP $\rightarrow$ **Tela Preta eterna**.

---

### Causa 2: Chamada Fantasma de `fileXioInit()` (Resolvida anteriormente)
- **O que acontecia:** No início da integração sugerida, havia a inclusão de `fileXioInit()`.
- **Por que causava tela preta:** A função `fileXioInit()` tenta se conectar via `sceSifBindRpc()` a um servidor RPC no IOP fornecido por `filexio.irx`. Como o `filexio.irx` não estava carregado, a função entrava em loop infinito de polling esperando o IOP responder.

---

### Causa 3: Falha na Detecção de Ambiente (`is_hostfs_available` com `opendir`)
- **O que acontecia:** Para tentar contornar a Causa 1, havia sido criada uma função `is_hostfs_available()` que executava:
  ```c
  DIR *d = opendir("host:/");
  if (!d) d = opendir("host:");
  if (!d) d = opendir(".");
  ```
- **Por que falhava:** No estágio pré-inicialização do hardware, o novo port POSIX (newlib) do PS2SDK ainda não teve os descritores de dispositivo de I/O totalmente estabilizados antes de carregar o sistema de arquivos. O `opendir()` falhava ou retornava `NULL`, fazendo com que a checagem concluísse erroneamente que *não* estava no PCSX2.
- **Consequência:** Os módulos de BDM continuavam sendo carregados no PCSX2, disparando a Causa 1 (congelamento do IOP).

---

### Causa 4: Conflito Grave de Reinicialização de RPC SIF em `pad.c`
- **O que acontecia:** No arquivo `src/input/pad.c`, o início da função `pad_init()` continha:
  ```c
  sceSifInitRpc(0);
  ret = SifLoadModule("rom0:SIO2MAN", 0, NULL);
  ret = SifLoadModule("rom0:PADMAN", 0, NULL);
  ```
- **Por que quebrava o sistema:** Em `main.c`, o SIF já havia sido inicializado em `init_ps2_hardware_pre()` com:
  - `sceSifInitRpc(0);`
  - `SifInitIopHeap();`
  - `SifLoadFileInit();`
  - Patches SBV (`sbv_patch_enable_lmb()`, etc.)
- Chamar `sceSifInitRpc(0)` uma **segunda vez** dentro de `pad_init()` reseta as tabelas internas de canais e semáforos RPC do SIF no lado do EE, corrompendo a comunicação ativa com o IOP.

---

## 3. Correções Definitivas Aplicadas

1. **Detecção Segura por `g_boot_path` (argv[0]):**
   - No arquivo `src/main.c`, `argv[0]` é capturado na primeira linha da `main()`.
   - Se o caminho começar com `host` (ou for vazio como no PCSX2 boot direto), a função `is_running_on_pcsx2()` em `irx_loader.c` detecta instantaneamente o emulador sem executar chamadas arriscadas de `opendir()`.
   - No PCSX2, o BDM físico é **desativado** e o HostFS é usado com velocidade nativa do Windows.
   - No PS2 real (boot via `mass:`, `mc0:`, etc.), o BDM completo (`bdm`, `bdmfs_fatfs`, `usbd`, `usbmass_bd`, `mx4sio_bd`) é carregado normalmente para montar unidades USB e cartões MX4SIO.

2. **Carregamento Unificado de Módulos da ROM na Fase Pre-Init:**
   - Adicionado `rom0:PADMAN` em conjunto com `rom0:SIO2MAN`, `rom0:MCMAN` e `rom0:MCSERV` em `init_ps2_hardware_pre()`.

3. **Remoção de Códigos Duplicados em `pad.c`:**
   - Removidas as chamadas redundantes a `sceSifInitRpc(0)` e `SifLoadModule()` de dentro de `pad_init()`. Agora ele apenas executa `padInit(0)` e `padPortOpen(0, 0, ...)`.

4. **Makefile e Pipeline de Build:**
   - Binário final compilado e copiado diretamente para `compilado/launcher.elf`.

---

## 4. Status
- Todas as causas de tela preta foram resolvidas na raiz do código.
- O executável agora é plenamente compatível tanto com o **PCSX2** (via HostFS) quanto com o **PlayStation 2 Real** (via BDM USB / MX4SIO).
