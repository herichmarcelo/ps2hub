# Análise Técnica: Suporte a HD Interno (ATA, APA, PFS) no PS2 HUB

## 1. O Problema Reportado
O usuário configurou e formatou um HD virtual no PCSX2 usando o **uLaunchELF**, criando pastas e verificando seu funcionamento. Porém, ao iniciar o **PS2 HUB (NEXUS OS)**, o sistema conseguia acessar os Memory Cards (`mc0:`, `mc1:`), mas o HD (`hdd0:`) não abria nada ou ficava inacessível. O usuário questionou se faltavam drivers para o HD.

---

## 2. Diagnóstico & Causa Raiz

Existiam **duas causas fundamentais** para o HD não abrir:

### Causa 1: Falta de Drivers Físicos de HDD e Pilha de I/O no IOP
No PS2, os Memory Cards utilizam módulos da BIOS (`rom0:MCMAN` e `rom0:MCSERV`) que são carregados diretamente pelo kernel.
No entanto, o **HD Interno (ATA/IDE)** requer uma pilha completa de controladores proprietários no IOP que **não existiam no binário**:
1. `iomanX.irx`: Gerenciador de I/O estendido (o `ioman` padrão da Sony não suporta partições APA/PFS).
2. `fileXio.irx`: Servidor RPC de I/O em bloco e montagem de partições.
3. `ps2dev9.irx`: Controlador do barramento da Expansion Bay (onde fica conectado o Adaptador de Rede / placa ATA).
4. `ps2atad.irx`: Driver do controlador ATA de disco rígido.
5. `ps2hdd.irx`: Gerenciador de partição APA (Adaptive Partition Architecture).
6. `ps2fs.irx`: Sistema de arquivos PFS (PlayStation File System).

Sem esses módulos carregados no IOP, o dispositivo `hdd0:` sequer existia para o sistema operacional, e qualquer chamada `opendir("hdd0:/")` retornava `NULL`.

### Causa 2: A Arquitetura APA / PFS do PlayStation 2
Mesmo com o driver carregado, o HD do PS2 **não é um sistema FAT32 comum**. Ele é dividido em:
- **Tabela de Partições APA (`hdd0:`)**: Contém partições como `__common`, `+OPL`, `__system`, `__sysconf`, `PP.HDL.<jogo>`, etc.
- **Sistema de Arquivos PFS (`pfs0:`, `pfs1:`)**: As pastas e arquivos reais ficam **dentro** de cada partição formatada com PFS.

Para abrir pastas e arquivos criados pelo usuário (ou pelo uLaunchELF), uma partição do `hdd0:` precisa ser **montada** em um ponto de montagem virtual (`fileXioMount("pfs0:", "hdd0:__common", ...)`). O uLaunchELF faz isso de forma transparente. O nosso sistema tentava abrir `opendir("hdd0:/")` ou `opendir("hdd0:+OPL/DVD")` diretamente, o que na PS2SDK sempre falha.

---

## 3. Solução Implementada

### A. Módulo Centralizado `hdd_manager` (`src/fs/hdd_manager.c` & `hdd_manager.h`)
- Inicializa a pilha completa: `init_fileXio_driver()`, `init_dev9_driver()`, `init_hdd_driver(false, false)`.
- Valida hardware via `hddCheckPresent()`.
- Valida formatação via `hddCheckFormatted()`.
- Permite ler capacidade total e espaço livre via `hddGetInfo()`.
- Lista partições APA via `hddGetFilesystemList()`.
- Monta e desmonta partições dinamicamente (`hdd_manager_mount("pfs0:", ...)`).
- Função `hdd_manager_auto_mount_common()` para auto-montar `+OPL` em `pfs1:` e `__common` em `pfs0:`.

### B. Navegação Fluida no Gerenciador de Arquivos (`src/fs/filer.c`)
- Ao entrar em `hdd0:/`, o sistema agora exibe todas as partições criadas no uLaunchELF como pastas (`__common/`, `+OPL/`, etc.).
- Ao clicar em uma partição (ex: `__common/`), o sistema monta automaticamente essa partição como `pfs0:` e exibe seu conteúdo real (pastas e arquivos criados pelo usuário).
- Ao pressionar $\bigtriangleup$ (Voltar) na raiz da partição, o sistema desmonta `pfs0:` e retorna suavemente à lista de partições do `hdd0:`.

### C. Varredura Automática de Jogos no HD (`src/games/scan.c`)
- Escaneia as partições montadas do HD: `pfs1:/DVD`, `pfs1:/CD`, `pfs0:/DVD`, `pfs0:/CD`, `pfs0:/POPS`.
- Escaneia partições diretas do HD Loader / WinHIIP (`PP.HDL.*`) e as adiciona automaticamente à lista de jogos.

### D. Integração na Interface de Hardware (`src/ui/settings.c`)
- Aba 4 (Hardware PS2) agora exibe o status real do HD, capacidade total em GB e espaço livre.

### E. Desligamento Limpo antes do Boot dos Jogos
- Chamada `hdd_manager_shutdown()` incluída em `neutrino.c` e `popstarter.c` para desmontar partições e liberar o canal ATA antes de transferir o controle aos jogos.
