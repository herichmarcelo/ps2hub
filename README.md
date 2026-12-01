# PS2 HUB

![Versão](https://img.shields.io/badge/versão-1.0.42-C8FF2E?style=flat-square&labelColor=0C0E12)
![Plataforma](https://img.shields.io/badge/PlayStation_2-EE_%2F_IOP-29B6F6?style=flat-square&labelColor=0C0E12)
![Resolução](https://img.shields.io/badge/UI-720p_HD_(1280×720)-00E5FF?style=flat-square&labelColor=0C0E12)
![Licença](https://img.shields.io/badge/licença-GPL--3.0-4ADE80?style=flat-square&labelColor=0C0E12)

**PS2 HUB** é um frontend homebrew completo em C (`ps2sdk`) para PlayStation 2 com interface **720p HD** inspirada no conceito visual **NULD**, reunindo inicialização de jogos PS2 (**Neutrino** / **OPL**), PS1 (**POPStarter** / **Ember**), emuladores retro, gerenciador de arquivos Dual-Pane (**wLaunchELF Modern**), loja homebrew via HTTPS/HTTP e gerenciador de Memory Card / VMC / HDD.

> **Aviso Legal:** Este projeto **não** inclui BIOS, ISOs comerciais, `neutrino.elf`, `POPSTARTER.ELF` ou `POPS_IOX.PAK`. O usuário deve fornecer seus próprios arquivos legais.

---

## Principais Recursos

- **Interface 720p HD (1280×720) com Motor Gráfico Próprio:** renderização direta via GS (`CT16`, PATH3 DMA) sem dependência de `gsKit`, com carrossel fluido, grade de capas e lista detalhada.
- **Sistema de Temas (12 nativos + customizados):** inclui `NULD`, `Torres`, `Aurora` (fundo procedural animado), `Cristal`, `Liquid`, `Onda`, `Orbit`, `Techstep`, `Wireframe`, `Neuro`, `Fosforo`, `Papel` e suporte a temas em `THEMES/` (incluindo o tema **Sly Cooper** com ícones HD dedicados).
- **Jogos PS2 via Neutrino & OPL:**
  - Leitura de ISOs/ZSOs em USB (`mass:`/`mass0:`), MX4SIO (`mass1:`), HDD interno (`APA/PFS/+OPL`) e rede (`SMB2/3` / `UDPBD`).
  - **SYS-LOAD OPL SMB Launcher (`SYS-LOAD/opl/OPNPS2LD.ELF`):** lançador headless minimalista baseado em **RiptOPL** (AFL 3.0) dedicado ao boot direto por argumento via **SMB2** (com fallback para SMBv1). O `PS2 HUB` sincroniza `conf_network.cfg` já com o IP estático ativo obtido pelo HUB para subida instantânea sem renegociar DHCP. *(Nota: ISOs em `mass:` via OPL ainda requerem verificação/implementação.)*
  - **GSM integrado via Neutrino (`-gsm=<v>[:<c>]`):** escolha modos de saída (`480p/576p fp2`, `240p/288p fp1`, `1080i x1/x2/x3`) e compatibilidade (`1/2/3`) globalmente em *Configurações* ou por jogo no *Menu de Triângulo* (`nuld/gsm.ini` / `SYS-CONF/gsm.ini`).
  - **VMC (Virtual Memory Card):** criação e gerenciamento automático por jogo ou compartilhado.
  - **IGR + Menu In-Game:** atalho `L1+L2+R1+R2+START+SELECT` com retorno direto ao PS2 HUB via `mc0:/BOOT/BOOT.ELF`.
- **Capas no Formato `.c16` (`COVER/`):**
  - Download automático ou manual (Menu de Triângulo) com conversão direta para `.c16` (`256×368` + `_s.c16` `184×264`) na pasta `COVER/`.
  - Ferramenta PC em lote incluída: [`tools/c16_tool.py`](tools/c16_tool.py).
- **Ícones de Save 3D sob Demanda (`ICONS/`):**
  - Baixa índice (`index.txt`) e modelos compactos `.i3d` do GitHub em segundo plano (timeout estrito de 8 s, cache limitado a 64 arquivos / 4 MB) e renderiza em 3D na GS ao lado da capa.
  - Conversor PC incluído: [`tools/build_save_icons.py`](tools/build_save_icons.py).
- **Emuladores & PS1:** suporte a **POPStarter** / **Ember** (`.VCD`), **SNESticle** (SNES) e Mega Drive com boxarts.
- **wLaunchELF Modern (Dual-Pane):** gerenciador de arquivos para `mc0:`, `mc1:`, USB, MX4SIO, `host:` e `hdd0:`, com editor de texto integrado e restaurador/extrator `.PSU`.
- **Utilidades & Controles USB HID:** Central de ferramentas nativas acessível pelo Hub (`Utilidades`):
  - **Memory Card Manager (Annihilator):** formatação rápida e completa (zero-fill/bad blocks, 8 MB a 128 MB), desformatação (unformat) de fábrica, criação/restauração de imagens `.raw` via USB e diagnóstico de MagicGate, páginas e clusters.
  - **PS2 HDD Manager (APA / PFS):** diagnóstico ATA/DEV9, inspeção, criação, renomeação e expansão de partições APA (`__common`, `+OPL`, etc.), verificação de integridade (`fsck` PFS) e formatação de MBR APA.
  - **VMC Manager (Virtual Memory Card):** detecção de VMCs Raw/ECC/PS1 (8 MB a 64 MB) no USB (`mass:`) e rede SMB, contagem/auditoria de saves, transferência bidirecional `VMC <-> MC Físico` e importação/exportação `.PSU`.
  - **Mapeador de Controles USB (`USB Pad Setup`):** calibração automática de ruído e deadzone, mapeamento visual guiado dos 20 botões/eixos, pré-configuração XInput/Xbox e gravação de perfis em `PADS/*.pad`.
  - **HMS — Hub Media System:** player multimídia nativo para áudio (`MP3`, `OGG Vorbis`, `WAV`, playlists `M3U`, tags ID3 e espectro de 16 bandas) e vídeo (`MPEG-1 / MPEG-2` `.mpg`/`.vob` via IPU por hardware).

---

## Estrutura de Pastas no Pendrive (`mass:/`)

```text
mass:/
├── launcher.elf             # Executável principal do PS2 HUB
├── BOOT/
│   └── BOOT.ELF             # Forwarder leve para mc0:/BOOT/BOOT.ELF (IGR / FMCB)
├── SYS-CONF/
│   ├── launcher.ini         # Configurações gerais, rede, GSM global e SaveIcons
│   ├── gsm.ini              # Overrides GSM por jogo (opcional)
│   └── lang_en.lng          # Traduções adicionais
├── SYS-LOAD/
│   ├── neutrino/            # neutrino.elf + modules/ + config/
│   ├── opl/                 # OPNPS2LD.ELF (opcional, motor alternativo)
│   ├── pops/                # POPSTARTER.ELF, POPS.ELF, IOPRP252.IMG, POPS_IOX.PAK
│   └── snesticle/           # Emulador SNES (.ELF)
├── DVD/                     # ISOs/ZSOs de PS2 (>700MB)
├── CD/                      # ISOs de PS2 (CD)
├── COVER/                   # Capas .c16 (<ID>.c16 e <ID>_s.c16)
├── ICONS/                   # Cache de ícones de save 3D (.i3d + index.txt)
├── THEMES/                  # Temas customizados da comunidade (ex: THEMES/slycooper/)
├── PADS/                    # Perfis de controles USB HID
└── VMC/                     # Memory Cards Virtuais (.bin)
```

---

## Controles Principais

| Botão | Hub Principal | Meus Jogos | Gerenciador de Arquivos (Dual-Pane) | Configurações / Loja |
|---|---|---|---|---|
| **D-Pad** | Navegar no carrossel | Navegar capas/lista | Navegar arquivos do painel ativo | Navegar opções / itens |
| **L1 / R1** | Navegar no carrossel | Filtrar (`ALL / PS2 / PS1 / APPS`) | Alternar painel Esquerdo / Direito | Trocar aba / categoria |
| **L2 / R2** | — | — | Trocar dispositivo (`mc0:`, `USB`, `hdd0:`, etc.) | — |
| **✕ (Cruz)** | Abrir seção | Iniciar jogo | Abrir pasta / Executar `.ELF` | Selecionar / Editar / Baixar |
| **△ (Triângulo)** | — | **Opções do jogo (GSM, Motor, GC, Capa)** | Subir diretório | Sincronizar / Ação secundária |
| **□ (Quadrado)** | — | Alternar vista (Carrossel / Grade / Lista) | Marcar / Desmarcar itens | — |
| **○ (Círculo)** | — | Voltar ao Hub | Abrir Menu de Ações (Copiar, Mover, Excluir) | Voltar ao Hub |
| **SELECT** | Overlay de log | Overlay de log | Overlay de log | Overlay de log |

---

## Compilação (Docker `ps2dev`)

O projeto compila dentro do container Docker `ps2hub-builder` (`ps2dev/ps2sdk`):

### Debug (`debug/launcher.elf`)
```powershell
# Windows (PowerShell)
.\scripts\build.ps1 debug
```
```bash
# Linux / macOS
./scripts/build.sh debug
```

### Release (`Release/<VERSION>/ps2hub-<VERSION>.zip`)
1. Defina a versão em `VERSION` (ex: `1.0.42`) e atualize `CHANGELOG.md`.
2. Execute:
   ```powershell
   .\scripts\build.ps1 release
   ```
   Gera `launcher.elf` e `BOOT/BOOT.ELF` otimizados (`-O2 --strip-all`), `SHA256SUMS.txt` e o pacote `.zip` pronto para USB.

---

## Ferramentas de PC (`tools/`)

- **Converter capas PNG/JPG para `.c16` em lote (`COVER/`):**
  ```powershell
  python tools/c16_tool.py batch C:\minhas_capas E:\COVER
  ```
- **Converter saves PS2 (`icon.sys` + `.ico`/`.icn`) para `.i3d` + `index.txt`:**
  ```powershell
  python tools/build_save_icons.py C:\meus_saves C:\repo_github_icons
  ```

---

## Documentação Adicional

- [`docs/guia_capas_c16.md`](docs/guia_capas_c16.md) — Especificação do formato `.c16`, nomenclatura em `COVER/` e uso do `c16_tool.py`.
- [`docs/guia_gsm_icones3d_c16.md`](docs/guia_gsm_icones3d_c16.md) — Arquitetura do GSM via Neutrino, Ícones de Save 3D (`.i3d`) e timeout de rede.
- [`docs/manual_criacao_temas_e_icones.md`](docs/manual_criacao_temas_e_icones.md) — Como criar temas customizados e atlas de ícones para o Hub.
- [`docs/suporte_controles_usb_hid.md`](docs/suporte_controles_usb_hid.md) — Suporte a controles USB HID e mapeador visual.
- [`docs/hms_player_v1_41.md`](docs/hms_player_v1_41.md) — Documentação do HMS (Hub Media System).
- [`docs/OPL_SMB_LAUNCHER.md`](docs/OPL_SMB_LAUNCHER.md) — Arquitetura, contrato `argv`, fluxo EE/IOP/`ee_core` e histórico de depuração do lançador OPL SMB2 (`sysload-opl-launcher`).
- [`docs/relatorio_correcoes_auditoria.md`](docs/relatorio_correcoes_auditoria.md) — Histórico de auditoria e correções técnicas.

---
<img width="1911" height="1045" alt="image" src="https://github.com/user-attachments/assets/cebbe12f-10c8-4348-a2aa-77ddb07bd1e0" />
<img width="1902" height="1046" alt="image" src="https://github.com/user-attachments/assets/cff8d63b-a3a3-495b-9281-7e448556bb57" />
<img width="1903" height="1041" alt="image" src="https://github.com/user-attachments/assets/7f4697fc-c687-4eec-b6a0-66421b5d0172" />
<img width="1908" height="1047" alt="image" src="https://github.com/user-attachments/assets/2d5e1435-3134-4a0e-9876-9c54b00b5cda" />




## Créditos e Licença

Baseado em ideias, drivers e referências da comunidade PS2: **ps2homebrew / PS2SDK / wLaunchELF**, **Neutrino**, **OPL**, **RiptOPL (`NathanNeurotic`)**, **higorhgon**, **NULD (`danielnuld`)** e **xlenore**.

Distribuído sob a licença **GNU General Public License v3.0 (GPL-3.0)** (o submódulo/fork `sysload-opl-launcher` mantém sua licença original **AFL 3.0**).
