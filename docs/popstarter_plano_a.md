# Execução de Jogos de PS1 via POPStarter — Plano A (Zero Cópias em Disco)

> **Correção de 2026-12-10 (1.0.87).** Três pontos deste documento estavam errados. As provas estão em
> `docs/sources.md`, "Abertura de jogos e programas", e no teste 16 de `docs/testes_1.0.87.md`.
>
> 1. **§1 e §6:** `LoadELFFromFile` não entrega o nome do jogo em `argv[0]`. Ela põe ali o caminho do arquivo, e o nome
>    do jogo vai para `argv[1]`. Por isso o POPStarter entrava no modo HDD e desistia. A 1.0.87 abre com `run_loader`
>    (`src/games/popstarter.c`), que entrega o nome em `argv[0]`.
> 2. **§2.1, passo 3:** o POPStarter não procura o jogo na pasta escrita em `argv[0]`. Ele procura em `mass:/POPS/` e em
>    `mass:/POPS0/` a `mass:/POPS9/`.
> 3. **§3:** os arquivos de suporte também são lidos de `mass:/POPS/`, e não de `SYS-LOAD/pops/`.
>
> Para um jogo de PS1 abrir, o `POPS.ELF` e o `POPS_IOX.PAK` precisam estar em `mass:/POPS/`, e o `.VCD` ali ou em
> `POPS0` a `POPS9`. Nenhum jogo de PS1 foi aberto de verdade nestes testes.

Este documento descreve a arquitetura, o fluxo de execução e a validação de jogos de PlayStation 1 (.VCD) na **Central de Emuladores** do PS2 HUB utilizando o **Plano A**.

---

## 1. Visão Geral e Motivação

Historicamente, o método padrão de uso do POPStarter em dispositivos USB exigia criar uma cópia física do executável `POPSTARTER.ELF` renomeada para `XX.<Nome_Do_Jogo>.ELF` para cada jogo presente no disco.

### Problemas do Método Legado (Clonagem de ELFs):
1. **Desgaste de memória flash/USB**: Gravações repetidas de arquivos de ~150 KB a cada novo jogo escaneado ou executado.
2. **Poluição do sistema de arquivos**: Dezenas ou centenas de arquivos executáveis espalhados nas pastas de ROMs.
3. **Falhas por fragmentação e latência de I/O**: Tempo de espera para cópia antes do primeiro boot.
4. **Risco de executar o binário errado**: O núcleo `POPS.ELF` (payload interno) era por vezes selecionado erroneamente por varreduras genéricas de `*.elf`, resultando em travamentos ou tela preta.

### Solução: O Plano A
O executável real carregado na memória EE é o **`POPSTARTER.ELF` original** (armazenado centralizadamente em `SYS-LOAD/pops/`). O HUB repassa a identificação do jogo através de um **`argv[0]` fictício**:
```c
LoadELFFromFile("mass:/SYS-LOAD/pops/POPSTARTER.ELF", 1, (char*[]){ "mass:/EMULADORES/POPS/XX.NomeDoJogo.ELF" });
```
Dessa forma, o POPStarter descobre o `.VCD` correspondente pelo nome contido em `argv[0]`, sem necessitar de **nenhuma cópia física do ELF no dispositivo de armazenamento**.

---

## 2. Mecanismo de Execução e Convenção de Nomes

### 2.1. O papel do `argv[0]`
Ao ser iniciado pelo kernel do PS2, a função de entrada `_start(int argc, char *argv[])` do POPStarter inspeciona `argv[0]`:
1. Identifica o prefixo do modo de operação:
   - `XX.` → Modo USB / Mass Storage.
   - `SB.` → Modo Rede SMB.
   - `__.` ou `IMAGE0.VCD` → Modo HDD interno.
2. Remove o prefixo `XX.` e a extensão `.ELF`, obtendo o título base do jogo.
3. Procura pelo arquivo `<Título>.VCD` no diretório informado em `argv[0]` ou, como fallback, na pasta raiz `POPS/` do dispositivo.

### 2.2. Construção do `argv[0]` Fictício
O PS2 HUB monta o argumento seguindo regras rigorosas:
- **Dispositivo e Pasta**: Utiliza a pasta real onde o `.VCD` reside (ex: `mass:/EMULADORES/POPS/`) ou o diretório especificado em `pops_vcd_dir` no `launcher.ini`.
- **Prefixo Oficial**: Adiciona `XX.` antes do nome base.
- **Nome Base Intacto**: Preserva a caixa original das letras (case-sensitive), acentuações e espaços, sem normalizações.
- **Extensão**: Substitui `.VCD` por `.ELF`.

**Exemplo Prático**:
- Arquivo no disco: `mass:/EMULADORES/POPS/Fighting Force.VCD`
- Arquivo carregado no EE: `mass:/SYS-LOAD/pops/POPSTARTER.ELF`
- Argumento passado (`argv[0]`): `mass:/EMULADORES/POPS/XX.Fighting Force.ELF`
- `argc`: `1`

---

## 3. Checklist e Validação dos Arquivos de Suporte

O POPStarter depende de quatro arquivos essenciais para inicializar o ambiente de emulação no PS2. O PS2 HUB realiza uma validação preventiva rigorosa antes de qualquer chamada ao loader:

| Arquivo | Função | Localização Padrão | Validação do HUB |
|---|---|---|---|
| **`POPSTARTER.ELF`** | Carregador e ponte entre o PS2 e o núcleo | `SYS-LOAD/pops/` | Se ausente, bloqueia o boot com mensagem clara. |
| **`POPS.ELF`** | Núcleo de emulação nativa do PlayStation 1 | `SYS-LOAD/pops/` | Nunca é executado diretamente; apenas verificado. |
| **`IOPRP252.IMG`** | Módulo de imagem de BIOS do IOP | `SYS-LOAD/pops/` | Se ausente, emite alerta preventivo. |
| **`POPS_IOX.PAK`** | Pacote de drivers IOX necessários ao POPStarter | `SYS-LOAD/pops/` | Se encontrar `POPS.PAK`, avisa para renomear. |
| **`<Jogo>.VCD`** | Imagem do disco convertida via CUE2POPS | `EMULADORES/POPS/` | Requer extensão `.VCD` (rejeita `.BIN`/`.CUE`). |

### 3.1. Mensagens de Erro Preventivas na Tela
Em vez de permitir travamentos com tela preta, o HUB valida os itens e exibe um modal amigável com diagnósticos específicos:
- `"POPSTARTER.ELF não encontrado"`
- `"POPS.ELF não encontrado"`
- `"IOPRP252.IMG ausente"`
- `"POPS_IOX.PAK ausente (encontrado POPS.PAK: renomeie)"`
- `"VCD não encontrado na pasta indicada"`
- `"arquivo não é VCD (converta BIN/CUE)"`

---

## 4. Configurações no `launcher.ini`

As opções de controle do POPS residem na seção `[Emulators]` do `launcher.ini`:

```ini
[Emulators]
last_console=POPS
last_game=Fighting Force.VCD
ps1_boxart_url=https://github.com/herichmarcelo/psx-Cover
pops_engine_dir=mass:/SYS-LOAD/pops
pops_vcd_dir=
debug_pops=0
```

### Parâmetros:
- **`pops_engine_dir`**: Caminho customizado onde residem `POPSTARTER.ELF`, `POPS.ELF`, `IOPRP252.IMG` e `POPS_IOX.PAK` (padrão: `mass:/SYS-LOAD/pops`).
- **`pops_vcd_dir`**: Permite forçar uma pasta de VCDs customizada para o `argv[0]`. Se deixado vazio, o HUB utiliza automaticamente o diretório onde o arquivo `.VCD` foi descoberto.
- **`debug_pops`**:
  - `0` (padrão): Lançamento instantâneo e transparente.
  - `1`: Ativa uma tela de diagnóstico na UI antes do boot, exibindo o caminho do ELF real, o `argv[0]` fictício e o status de cada arquivo de suporte, aguardando confirmação do jogador (`[X]` para iniciar, `[O]` para cancelar).
- **`ps1_boxart_url`**: Repositório GitHub com capas em formato quadrado (512x512) para os jogos de PS1.

---

## 5. Retorno ao Hub (In-Game Reset — IGR)

O POPStarter suporta nativamente o atalho de retorno ao pressionar simultaneamente no controle:
$$\text{L2} + \text{R2} + \text{START} + \text{SELECT}$$

### Mecanismo de Proteção:
1. Ao acionar o atalho, o POPStarter busca o executável `mc0:/BOOT/BOOT.ELF` para restaurar o sistema.
2. Antes de iniciar qualquer jogo pelo Plano A, a função `popstarter_launch` verifica `boot_installer_is_installed(0)`.
3. Se o stub do PS2 HUB ainda não estiver gravado no Memory Card do Slot 1, o HUB executa a instalação silenciosa automática em `mc0:/BOOT/BOOT.ELF`.
4. Isso garante que o jogador sempre retorne com segurança ao PS2 HUB sem cair na tela do navegador padrão do console.

---

## 6. Fluxo de Desligamento de Hardware

Antes de entregar o controle ao `POPSTARTER.ELF`, o HUB realiza o desligamento ordenado de todos os subsistemas para evitar conflitos na memória IOP e nos controladores de DMA:

```c
smb_manager_shutdown();
net_manager_shutdown();
if (hdd_manager_is_present() && hdd_manager_get_state() != HDD_STATE_IDLE) {
    hdd_manager_wait_idle(20000);
    hdd_manager_shutdown();
}
sound_shutdown();
pad_shutdown();
gfx_shutdown();
```

Em seguida, aplica o patch de bypass de prefixo do SBV e chama o carregador:
```c
sbv_patch_disable_prefix_check();
int ret = LoadELFFromFile(v.popstarter_elf_path, 1, argv_fake);
if (ret <= 0) {
    sceSifExitRpc();
    LoadExecPS2(v.popstarter_elf_path, 1, argv_fake);
}
```

---

## 7. Registro de Diagnóstico no Log (Exemplo)

```text
================ [POPSTARTER DIAGNOSTICO] ================
Jogo:                  Fighting Force
VCD Alvo:              mass:/EMULADORES/POPS/Fighting Force.VCD (Existe: SIM, Formato VCD: SIM)
POPSTARTER.ELF (Real): mass:/SYS-LOAD/pops/POPSTARTER.ELF (OK)
POPS.ELF:              mass:/SYS-LOAD/pops/POPS.ELF (OK)
IOPRP252.IMG:          mass:/SYS-LOAD/pops/IOPRP252.IMG (OK)
POPS_IOX.PAK:          mass:/SYS-LOAD/pops/POPS_IOX.PAK (OK)
Executavel real:       mass:/SYS-LOAD/pops/POPSTARTER.ELF
Plano A (argv ficticio): argc=1
  argv[0] = 'mass:/EMULADORES/POPS/XX.Fighting Force.ELF'
==========================================================
```

---

## 8. Fallback: Plano B (Cópia Automática e Transparente)

Caso a versão do `POPSTARTER.ELF` utilizada não herde o `argv[0]` repassado pelo loader e não inicie o jogo através do Plano A, consulte a especificação do **Plano B** documentada em:
- [docs/popstarter_plano_b.md](file:///c:/Projects/PS2_HUB/docs/popstarter_plano_b.md)

O Plano B automatiza a criação transparente da cópia renomeada `XX.<Jogo>.ELF` diretamente ao lado do `.VCD`, garantindo compatibilidade universal com todas as revisões legadas do POPStarter.

