<p align="center">
  <img src="docs/img/banner.svg" alt="PS2 HUB: central de jogos, apps e mídia para PlayStation 2" width="100%">
</p>

<p align="center">
  <a href="https://github.com/herichmarcelo/ps2hub/releases"><img alt="Versão" src="https://img.shields.io/github/v/release/herichmarcelo/ps2hub?include_prereleases&label=vers%C3%A3o&style=flat-square&color=C8FF2E&labelColor=0C0E12"></a>
  <img alt="PlayStation 2" src="https://img.shields.io/badge/PlayStation_2-EE_%2B_IOP-7CF5D6?style=flat-square&labelColor=0C0E12">
  <img alt="Feito em C" src="https://img.shields.io/badge/C-ps2sdk-A9B0BA?style=flat-square&labelColor=0C0E12">
  <img alt="Interface" src="https://img.shields.io/badge/interface-720p_%7C_480p-FFB454?style=flat-square&labelColor=0C0E12">
  <a href="LICENSE"><img alt="Licença" src="https://img.shields.io/badge/licen%C3%A7a-GPL--3.0-6BFF96?style=flat-square&labelColor=0C0E12"></a>
</p>

<p align="center">
  <b>Um só lugar para abrir jogos de PS2 e PS1, emuladores, arquivos e mídia, direto no console.</b><br>
  Motor gráfico próprio, direto no GS, sem gsKit. Interface em 720p, com opção de menu em 480p.
</p>

<p align="center">
  <a href="site/">Site</a> ·
  <a href="#telas">Telas</a> ·
  <a href="#recursos">Recursos</a> ·
  <a href="#instalação">Instalação</a> ·
  <a href="#controles">Controles</a> ·
  <a href="#compilar">Compilar</a> ·
  <a href="https://github.com/herichmarcelo/ps2hub/releases"><b>Baixar</b></a>
</p>

> [!IMPORTANT]
> **O que já foi confirmado em um PS2:** menu, jogos pelo Neutrino e pelo OPL, controle USB, Mega Drive, WonderSwan, FTP e
> atualização pela internet. **Ainda com problema ou sem teste no console:** PS1, player com MMCE e rede e conquistas. Veja a
> [lista completa no site](https://herichmarcelo.github.io/ps2hub/status.html).

> [!NOTE]
> O PS2 HUB não traz BIOS, jogos nem os arquivos do POPS da Sony (`POPS.ELF`, `POPS_IOX.PAK`, `IOPRP252.IMG`). Use só os
> seus próprios arquivos.

## Telas

<table>
  <tr>
    <td width="50%"><img src="https://github.com/user-attachments/assets/cebbe12f-10c8-4348-a2aa-77ddb07bd1e0" alt="Tela do PS2 HUB"></td>
    <td width="50%"><img src="https://github.com/user-attachments/assets/cff8d63b-a3a3-495b-9281-7e448556bb57" alt="Tela do PS2 HUB"></td>
  </tr>
  <tr>
    <td width="50%"><img src="https://github.com/user-attachments/assets/7f4697fc-c687-4eec-b6a0-66421b5d0172" alt="Tela do PS2 HUB"></td>
    <td width="50%"><img src="https://github.com/user-attachments/assets/2d5e1435-3134-4a0e-9876-9c54b00b5cda" alt="Tela do PS2 HUB"></td>
  </tr>
</table>

## Recursos

| | |
|---|---|
| **Jogos de PS2** | Pelo Neutrino ou pelo OPL. Lê ISO e ZSO do pendrive, do MMCE, do MX4SIO, do HD interno (APA/PFS) e da rede (SMB2/3, UDPBD). Modo de vídeo (GSM) geral ou por jogo, e memory card virtual (VMC) por jogo ou compartilhado. |
| **Jogos de PS1** | POPStarter (`.VCD`) e Ember (`.cue` e `.bin`, em `EMBER/games/<jogo>/`). |
| **Emuladores** | SNES, Mega Drive, WonderSwan e PS1 (POPStarter e Ember), com capas em `.c16`. O executável de cada console se escolhe com SELECT, e os núcleos do RetroArch para PS2 funcionam. Veja o [guia dos emuladores](docs/guia_emuladores.md). |
| **Controles USB** | Controle ou dongle USB no menu e nos jogos de PS2. **Nos jogos, só pelo motor OPL** (pendrive, MMCE e rede), não no Neutrino. Um assistente mapeia os botões. Veja [controles USB](docs/suporte_controles_usb_hid.md). |
| **Capas** | Baixa e converte para `.c16` na pasta `COVER/`. Para converter no PC, em lote: [`tools/c16_tool.py`](tools/c16_tool.py). |
| **Temas** | 12 temas próprios (NULD, Torres, Aurora, Cristal, Liquid, Onda, Orbit, Techstep, Wireframe, Neuro, Fósforo e Papel) e temas da comunidade em `THEMES/`. |
| **Arquivos** | Gerenciador em dois painéis, no estilo do wLaunchELF, para memory card, USB, MX4SIO, MMCE, `host:` e HD, com editor de texto e `.PSU`. |
| **Utilidades** | Memory Card Manager, HDD Manager (APA/PFS), VMC Manager e mapeador de controles USB (perfis em `PADS/`). |
| **Mídia** | HMS: MP3, OGG, WAV, playlists M3U e vídeo AVI (DivX/XviD) e MPEG-1/2, por USB, MX4SIO, MMCE, memory card, HD ou rede SMB. |
| **Atualização** | Com a rede ligada, avisa quando sai versão nova e mostra as novidades. Você escolhe se instala. |
| **FTP** | Copia arquivos entre o PC e o PS2 pela rede, em Configurações > Rede. |
| **Loja** | Apps homebrew baixados por HTTPS/HTTP. |
| **Saves em 3D** | Baixa os ícones `.i3d` e mostra o save girando ao lado da capa. |
| **Voltar ao HUB** | L1+L2+R1+R2+START+SELECT durante o jogo. **Em teste** no SCPH-90001. |

## Instalação

1. Baixe o `ps2hub-<versão>.zip` em [Releases](https://github.com/herichmarcelo/ps2hub/releases).
2. Extraia tudo na raiz do pendrive ou do cartão do MMCE.
3. Abra o `launcher.elf` pelo seu inicializador (FMCB, PS2BBL, wLaunchELF...). Na primeira vez de cada versão, o HUB grava
   o `mc0:/BOOT/BOOT.ELF`, que é usado na volta do jogo.
4. Coloque os jogos de PS2 em `DVD/` e `CD/`, e as capas em `COVER/`.

**Para atualizar**, aceite o aviso no próprio PS2 (a partir da 2.0, com a rede ligada) ou copie o zip por cima, menos o
`launcher.ini`. Só o zip leva o Ember 0.81 e o driver dos jogos da rede pelo Neutrino.

<details>
<summary><b>Pastas no pendrive</b></summary>

```text
mass:/
├── launcher.elf             # o PS2 HUB
├── BOOT/
│   └── BOOT.ELF             # inicializador: acha o HUB no MMCE, no USB ou no MX4SIO
├── SYS-CONF/
│   ├── launcher.ini         # configurações gerais, rede, GSM e ícones de save
│   ├── gsm.ini              # GSM por jogo (opcional)
│   └── lang_en.lng          # traduções
├── SYS-LOAD/
│   ├── neutrino/            # neutrino.elf, modules/ e config/
│   ├── opl/                 # RIPTOPL.ELF (unidades) e OPNPS2LD.ELF (rede)
│   ├── pops/                # arquivos do POPStarter (não vêm no pacote)
│   ├── snesticle/           # emulador de SNES
│   └── wonderswan/          # emulador de WonderSwan (núcleo do RetroArch)
├── DVD/                     # jogos de PS2 em DVD (ISO/ZSO)
├── CD/                      # jogos de PS2 em CD
├── COVER/                   # capas .c16 (<ID>.c16 e <ID>_s.c16)
├── ICONS/                   # ícones de save 3D (.i3d + index.txt)
├── THEMES/                  # temas da comunidade
├── PADS/                    # perfis de controles USB
└── VMC/                     # memory cards virtuais (.bin)
```
</details>

## Controles

| Botão | Hub | Meus Jogos | Arquivos (dois painéis) | Configurações / Loja |
|---|---|---|---|---|
| **Direcional** | Navegar no carrossel | Navegar nas capas ou na lista | Navegar no painel ativo | Navegar nas opções |
| **L1 / R1** | Navegar no carrossel | Filtrar (`ALL / PS2 / PS1 / APPS`) | Trocar de painel | Trocar de aba |
| **L2 / R2** | — | — | Trocar de dispositivo | — |
| **✕** | Abrir seção | Abrir o jogo | Abrir pasta ou `.ELF` | Selecionar / baixar |
| **△** | — | Opções do jogo (GSM, motor, capa) | Subir uma pasta | Ação secundária |
| **□** | — | Trocar a vista (carrossel, grade, lista) | Marcar itens | — |
| **○** | — | Voltar ao Hub | Menu de ações (copiar, mover, excluir) | Voltar ao Hub |
| **SELECT** | Log na tela | Log na tela | Log na tela | Log na tela |

## Compilar

O projeto compila no Docker, com a imagem `ps2hub-builder` (ps2dev / ps2sdk).

```powershell
.\scripts\build.ps1 debug     # debug/launcher.elf
.\scripts\build.ps1 release   # Release/<versão>/ com launcher.elf, BOOT/BOOT.ELF, SHA256SUMS.txt e o .zip
```

No Linux e no macOS: `./scripts/build.sh debug` ou `release`. Antes de gerar uma versão, atualize `VERSION` e
`CHANGELOG.md`.

<details>
<summary><b>Ferramentas de PC e documentação</b></summary>

**Ferramentas (`tools/`)**
- Capas PNG/JPG para `.c16`, em lote: `python tools/c16_tool.py batch C:\minhas_capas E:\COVER`
- Saves do PS2 (`icon.sys` + `.ico`/`.icn`) para `.i3d`: `python tools/build_save_icons.py C:\meus_saves C:\repo_icons`

**Documentação (`docs/`)**
- [`docs/ENGENHARIA_PS2_HUB.md`](docs/ENGENHARIA_PS2_HUB.md): **comece por aqui** para estudar o projeto por dentro.
- [`AGENTS.md`](AGENTS.md): regras, mapa e receitas para IAs e novos programadores.
- [`CHANGELOG.md`](CHANGELOG.md): o que muda em cada versão.
- [`docs/sources.md`](docs/sources.md): a fonte de cada fato usado nas correções.
- [`docs/conquistas.md`](docs/conquistas.md): conquistas (RetroAchievements) pelo app HUB Link no celular, em teste.
- [`docs/guia_capas_c16.md`](docs/guia_capas_c16.md): formato `.c16` e pasta `COVER/`.
- [`docs/guia_gsm_icones3d_c16.md`](docs/guia_gsm_icones3d_c16.md): GSM pelo Neutrino e ícones de save 3D.
- [`docs/manual_criacao_temas_e_icones.md`](docs/manual_criacao_temas_e_icones.md): como criar temas e ícones.
- [`docs/motores_neutrino_opl.md`](docs/motores_neutrino_opl.md): Neutrino e OPL, quando usar cada um e como funcionam.
- [`docs/suporte_controles_usb_hid.md`](docs/suporte_controles_usb_hid.md): controles USB, o mapeador e os dados do controle testado.
- [`docs/hms_player_v1_41.md`](docs/hms_player_v1_41.md): o HMS (Hub Media System).
- [`docs/OPL_SMB_LAUNCHER.md`](docs/OPL_SMB_LAUNCHER.md): o lançador OPL por SMB2.
</details>

## Créditos e licença

Feito sobre o trabalho da comunidade do PS2: **ps2homebrew / PS2SDK / wLaunchELF**, **Neutrino**, **OPL**, **RiptOPL
(NathanNeurotic)**, **higorhgon**, **NULD (danielnuld)** e **xlenore**.

O **Ember**, emulador de PS1, é de **Gageformer** e vai no pacote sem mudanças: https://github.com/Gageformer/Ember

Licença **GPL-3.0** ([LICENSE](LICENSE)). O `sysload-opl-launcher` mantém a licença original dele, **AFL-3.0**, e o
Neutrino segue a dele.

<p align="center">
  <img src="docs/img/rodape.svg" alt="PS2 HUB" width="100%">
</p>
