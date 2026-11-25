# PS2 Launcher

Frontend homebrew para PlayStation 2: jogos PS2 via **Neutrino**, PS1 via **POPStarter**, gestor de ficheiros e loja de homebrew legal.

Fase actual: **Concluída (v1.0.0)** — Todas as 6 fases implementadas e compiladas (`launcher.elf` com 2.06 MB).

Não inclui BIOS, ISOs comerciais, `neutrino.elf`, `POPSTARTER.ELF` nem `POPS_IOX.PAK`. O utilizador fornece esses ficheiros.

## Compilar

Precisa de [Docker](https://docs.docker.com/get-docker/). A imagem `ps2dev/ps2dev` traz ee-gcc, PS2SDK e gsKit.

**Windows (PowerShell), na raiz do repositório:**

```powershell
docker pull ps2dev/ps2dev:latest
.\scripts\build.ps1
```

**Linux / macOS:**

```bash
docker pull ps2dev/ps2dev:latest
chmod +x scripts/build.sh
./scripts/build.sh
```

Equivalente directo:

```bash
docker run --rm -v "${PWD}:/src" -w /src ps2dev/ps2dev:latest make
```

Saída: `launcher.elf` na raiz.

Limpar: `.\scripts\build.ps1 clean` ou `./scripts/build.sh clean`.

## Correr no PCSX2

1. Instale o [PCSX2](https://pcsx2.net/) e configure uma BIOS de PS2 (dump da sua consola).
2. **System → Boot ELF** (ou arraste `launcher.elf` para a janela).
3. Controle: DualShock no emulador (teclado: setas, X, O).
4. Resolução interna do ELF é 640×448 (NTSC) ou 640×512 (PAL), autodetectada.

No hardware: copie `launcher.elf` para USB/MC e abra com wLaunchELF / FreeMcBoot.

### Controlos Gerais

| Botão | Tela Inicial | Tela Meus Jogos | Gerenciador de Arquivos (Dual-Pane) | Loja / Apps / Downloads / Config |
|-------|--------------|-----------------|--------------------------------------|-----------------------------------|
| D-Pad | Navegar blocos e novidades | Navegar na grade de capas (5 cols) | Navegar nos arquivos do painel ativo | Navegar lista ou itens |
| L1 / R1 | — | Alternar abas: Todos / PS2 / PS1 | **Alternar entre painel Esquerdo e Direito** | Alternar abas (Categorias ou Configurações) |
| L2 / R2 | — | — | Alternar unidade (mc0:, mc1:, USB, MX4SIO, hdd0:) | — |
| ✕ | Abrir tela | Iniciar jogo selecionado | **Abrir pasta ou Executar .ELF** | Selecionar / Baixar / Salvar Config |
| △ | — | Menu de compatibilidade / opções | **Subir nível de diretório (Voltar)** | Ação secundária |
| □ | — | — | **Marcar / Desmarcar múltiplos arquivos** | — |
| ○ | — | Voltar para a Tela Inicial | **Abrir Menu de Ações (Copiar, Mover, etc.)** | Voltar para a Tela Inicial |
| START | — | — | **Sair e voltar para a Tela Inicial** | — |
| SELECT | Ligar/desligar overlay de log | Ligar/desligar overlay de log | Ligar/desligar overlay de log | Ligar/desligar overlay de log |

### Arquivo de Configuração (`launcher.ini`)

O launcher salva e lê automaticamente suas preferências de `mc0:/SYS-CONF/launcher.ini` (com fallback para `mass:/launcher.ini`):
- **Geral**: Cor de destaque (Azul #4C8DFF, Verde #3DD6A5, Laranja #FF9F43, Roxo #B78CFF), Idioma (Português / Inglês).
- **Caminhos**: Diretórios padrão de jogos (`mass:/DVD`, `mass:/CD`, `mass:/POPS`), aplicativos e `neutrino.elf`.
- **Rede & Armazenamento**: Suporte a HDD interno (APA/PFS/+OPL) e servidor SMB (`\\192.168.1.100\PS2SMB`).

### Onde colocar o Neutrino e o POPStarter

- **Jogos de PS2 (Neutrino):**
  Coloque o executável `neutrino.elf` (junto com suas pastas `modules/` e `config/`) em qualquer um dos seguintes locais:
  - Na mesma pasta do `launcher.elf`
  - `mass:/neutrino/neutrino.elf`
  - `mc0:/APPS/neutrino/neutrino.elf` ou `mc0:/NEUTRINO/neutrino.elf`
  - `hdd0:+OPL/neutrino/neutrino.elf`

- **Jogos de PS1 (POPStarter):**
  No pendrive USB (FAT32):
  - Na raiz crie a pasta `POPS/` contendo o `POPS_IOX.PAK` e seus jogos `.VCD`.
  - Coloque uma cópia do executável base `POPSTARTER.ELF` em `mass:/POPS/POPSTARTER.ELF` (ou `mass:/APPS/POPSTARTER.ELF`). O launcher gerará automaticamente a cópia `XX.<jogo>.ELF` para cada jogo quando iniciado.

## Estrutura

Ver `docs/arquitetura.md` (Neutrino, POPStarter, memória) e `docs/catalogo.md`.

## Fases do Projeto

1. Base visual (gsKit, pad, tela inicial, NULD styling) — **Concluída**
2. Meus Jogos (USB, ISO9660 PVD reader, LRU de capas em EE RAM) — **Concluída**
3. Arranque Neutrino + POPStarter e Menu de Opções — **Concluída**
4. Meus Apps e Gerenciador de Arquivos wLaunchELF Modern (Dual-Pane) — **Concluída**
5. Rede e Loja Homebrew (Catálogo, SHA-256 e Downloads) — **Concluída**
6. Configurações (`launcher.ini`), idiomas completos, HDD/SMB e polimento final — **Concluída**
