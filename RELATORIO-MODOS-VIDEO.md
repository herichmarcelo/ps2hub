# Relatório — Expansão dos Modos de Vídeo do PS2 HUB (v1.0.67)

> **Atualização (v1.0.76):** a partir da v1.0.71 o desenho passou a ser feito em pixels reais da saída (`gfx_w()`/`gfx_h()` = `out_w × out_h`), sem a escala virtual `1280×720` via `xyz16()` descrita abaixo. A rede de segurança de boot também mudou: veja `CHANGELOG.md` (1.0.76).


## 1. Tabela de Todos os Modos Oferecidos (v1.0.67)

No motor gráfico do PS2 HUB ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c)), a VRAM do GS (`4 MB` = `1.048.576` palavras de 32 bits em `graph_vram.h`) reserva **2 framebuffers `1280 × 768` em `GS_PSM_16` (CT16, 16 bits)**:
- `fb[0] + fb[1]` = `2 × (1280 × 768 / 2)` = **`983.040` palavras (`3,75 MB`)**
- VRAM restante para fontes, atlas UI, slot de capas e `mesh_fb`/`mesh_z`: **`65.536` palavras (`256 KB`)**
- Toda a UI continua desenhando em coordenadas virtuais **`1280 × 720`**, escaladas via `xyz16()` e `gfx_scissor()` para a saída ativa (`out_w × out_h`).

### Grupo 1: Componente / HDMI (recomendados)

| ID | Nome na UI | Resolução de Saída (`out_w × out_h`) | Hz / Varredura | Sinal / Sync | Orçamento de VRAM | Observações |
|---:|---|---|---|---|---|---|
| `0` | `720p HD (1280x720 @ 60Hz)` | `1280 × 720` | 60 Hz Progressivo | YPbPr (`osd.videoOutput=1`) | `3,75 MB` (2× CT16) + `256 KB` livre | Nativo `1:1` (`MAGH=MAGV=x1`). |
| `1` | `1080i Full HD (1920x1080i @ 60Hz)` | `960 × 540` (campo) | 60 Hz Entrelaçado | YPbPr (`osd.videoOutput=1`) | Cabe nos `3,75 MB` (campo 540 linhas) | `MAGH x2` no GS preenche 1920 px horizontais. |
| `2` | `480p Progressive (720x480 @ 60Hz)` | `720 × 480` | 60 Hz Progressivo | YPbPr (`osd.videoOutput=1`) | Cabe nos `3,75 MB` | Ideal para conversores que aceitam EDTV. |
| `3` | `480i Nativo NTSC (640x448 @ 60Hz)` | `640 × 448` | 60 Hz Entrelaçado | YPbPr / Composto / RGB | Cabe nos `3,75 MB` | Modo seguro de fallback (`SELECT` no boot). |
| `4` | `576i Nativo PAL (640x512 @ 50Hz)` | `640 × 512` | 50 Hz Entrelaçado | YPbPr / Composto / RGB | Cabe nos `3,75 MB` | Padrão para consoles PAL 50 Hz. |
| `5` | `576p Progressive (704x576 @ 50Hz)` | `704 × 576` | 50 Hz Progressivo | YPbPr (`osd.videoOutput=1`) | Cabe nos `3,75 MB` | Timings 576p aplicados sobre 480p em NTSC. |
| `6` | `Auto (NTSC 480i / PAL 576i - 16:9)` | `640 × 448` ou `640 × 512` | 60 Hz / 50 Hz | YPbPr / Composto / RGB | Cabe nos `3,75 MB` | Detecta região via `graph_get_region()`, mantendo proporção `1280×720`. |

### Grupo 2: VGA / Avançado (exigem cabo VGA ou Sync-on-Green)

Todos os modos abaixo forçam `osd.videoOutput = 0` (**RGB / Sync-on-Green — RGsB**). Monitores/conversores sem suporte a Sync-on-Green **não exibirão imagem**.

| ID | Nome na UI | Constante `ps2sdk` (`graph.h`) | Resolução | Hz | Orçamento de VRAM |
|---:|---|---|---|---:|---|
| `7` | `VGA 640x480 @ 60Hz (SoG/RGB)` | `GRAPH_MODE_VGA_640_60` | `640 × 480` | 60 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `8` | `VGA 640x480 @ 72Hz (SoG/RGB)` | `GRAPH_MODE_VGA_640_72` | `640 × 480` | 72 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `9` | `VGA 640x480 @ 75Hz (SoG/RGB)` | `GRAPH_MODE_VGA_640_75` | `640 × 480` | 75 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `10` | `VGA 640x480 @ 85Hz (SoG/RGB)` | `GRAPH_MODE_VGA_640_85` | `640 × 480` | 85 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `11` | `VGA 800x600 @ 56Hz (SoG/RGB)` | `GRAPH_MODE_VGA_800_56` | `800 × 600` | 56 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `12` | `VGA 800x600 @ 60Hz (SoG/RGB)` | `GRAPH_MODE_VGA_800_60` | `800 × 600` | 60 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `13` | `VGA 800x600 @ 72Hz (SoG/RGB)` | `GRAPH_MODE_VGA_800_72` | `800 × 600` | 72 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `14` | `VGA 800x600 @ 75Hz (SoG/RGB)` | `GRAPH_MODE_VGA_800_75` | `800 × 600` | 75 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `15` | `VGA 800x600 @ 85Hz (SoG/RGB)` | `GRAPH_MODE_VGA_800_85` | `800 × 600` | 85 Hz | Cabe nos `3,75 MB` (2× CT16) |
| `16` | `VGA 1024x768 @ 60Hz (SoG/RGB)` | `GRAPH_MODE_VGA_1024_60` | `1024 × 768` | 60 Hz | Cabe exatamente em `1280 × 768` CT16 |
| `17` | `VGA 1024x768 @ 70Hz (SoG/RGB)` | `GRAPH_MODE_VGA_1024_70` | `1024 × 768` | 70 Hz | Cabe exatamente em `1280 × 768` CT16 |
| `18` | `VGA 1024x768 @ 75Hz (SoG/RGB)` | `GRAPH_MODE_VGA_1024_75` | `1024 × 768` | 75 Hz | Cabe exatamente em `1280 × 768` CT16 |
| `19` | `VGA 1024x768 @ 85Hz (SoG/RGB)` | `GRAPH_MODE_VGA_1024_85` | `1024 × 768` | 85 Hz | Cabe exatamente em `1280 × 768` CT16 |

---

## 2. Modos do `ps2sdk` que NÃO foram oferecidos (e por quê)

- **`GRAPH_MODE_VGA_1280_60` (`1280 × 1024 @ 60Hz`) e `GRAPH_MODE_VGA_1280_75` (`1280 × 1024 @ 75Hz`):**
  - **Motivo (VRAM):** Um único framebuffer `1280 × 1024` em `CT16` consome `655.360` palavras (`2,5 MB`); em double-buffering seriam `5,0 MB`, excedendo o limite físico de **`4,0 MB` (`1.048.576` palavras)** da VRAM do GS. Além disso, o pool de texturas (`256 KB`) e os buffers pré-alocados do motor gráfico são dimensionados para `1280 × 768`.
- **Modos em 32 bits (`GS_PSM_32` / `PSMCT32`) em `1280×720` ou `1024×768`:**
  - **Motivo (VRAM):** `1280 × 768` em 32 bits usa `3,75 MB` para **apenas 1 buffer** (`7,5 MB` em double-buffering). Por isso, todo o motor gráfico do PS2 HUB opera em `GS_PSM_16` (16 bits com dithering Floyd-Steinberg pré-aplicado nos fundos).
- **240p / 288p na UI:**
  - Não existe constante dedicada no `graph.h` para a UI do HUB (e a maioria dos conversores Componente→HDMI baratos rejeita 240p); o suporte a `240p`/`288p` permanece exclusivo para jogos via **GSM** (`fp1` no Neutrino).

---

## 3. O que foi mudado e como reverter

| Arquivo | ANTES | DEPOIS (v1.0.67) |
|---|---|---|
| [src/gfx/gfx.h](file:///c:/Projects/PS2_HUB/src/gfx/gfx.h) | Comentário 0..5, sem contagem global | `GFX_VIDEO_MODE_COUNT 20`, `GFX_VIDEO_IS_VGA(m)`, `GFX_VIDEO_IS_SD(m)`, `gfx_video_mode_name()` |
| [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c) | `switch/if` com 7 modos e só `ensure_ypbpr_for_hd()` | Tabela `s_gfx_modes[20]` cobrindo Componente/HDMI (`0..6`) e VGA (`7..19`), `ensure_sync_for_mode()` (YPbPr para HD, RGB/SoG para VGA) |
| [src/util/ini.h](file:///c:/Projects/PS2_HUB/src/util/ini.h) / [src/util/ini.c](file:///c:/Projects/PS2_HUB/src/util/ini.c) | `video_mode` limitado a SD no boot (`3/4/6`) | Aceita `0..19` no boot e adiciona `boot_video_pending` no `launcher.ini` |
| [src/main.c](file:///c:/Projects/PS2_HUB/src/main.c) / [src/app.c](file:///c:/Projects/PS2_HUB/src/app.c) | Sem confirmação automática pós-boot | Grava `boot_video_pending=1` antes de subir modos HD/VGA e limpa para `0` após 2 s de UI estável; se falhar antes disso, próximo boot cai em `Auto` (`6`). `SELECT` no boot continua forçando `480i` (`3`) |
| [src/ui/settings.c](file:///c:/Projects/PS2_HUB/src/ui/settings.c) | Lista plana com 7 modos | Separado em **Grupo de Video** (`Componente/HDMI` vs `VGA/Avancado`), **Resolucao de Video** filtrada pelo grupo e **Maior Resolucao Possivel** (teste guiado de 10 s) |
| [src/ui/wizard.c](file:///c:/Projects/PS2_HUB/src/ui/wizard.c) | Array fixo de 7 nomes | Usa `gfx_video_mode_name()` com tag `[Comp/HDMI]` ou `[VGA/SoG]` para todos os 20 modos |

*(Nota: O **GSM** por jogo/global para Neutrino em [src/games/gsm.c](file:///c:/Projects/PS2_HUB/src/games/gsm.c) permanece intacto e independente da resolução da UI. E lembrete honesto: aumentar a resolução da UI no PS2 HUB **não** aumenta a nitidez nativa de jogos que rodam em `480i`.)*

### Como reverter
```powershell
git checkout -- src/gfx/gfx.h src/gfx/gfx.c src/util/ini.h src/util/ini.c src/main.c src/app.c src/ui/settings.c src/ui/wizard.c VERSION
```

---

## 4. Como funciona o teste "Maior resolução possível" e a Rede de Segurança

1. **Teste guiado (`Configurações → Geral → Maior Resolucao Possivel`):**
   - Ao pressionar **✕**, o HUB testa sequencialmente: **`1080i` (`1`) → `720p` (`0`) → `576p` (`5`) → `480p` (`2`) → `480i` (`3`) → `576i` (`4`)**.
   - Cada modo fica ativo por **10 segundos** com um modal exibindo contagem regressiva:
     - **`[✕]` Confirmar e Salvar como Padrão:** salva imediatamente em `launcher.ini` e encerra o teste.
     - **`[○]` Não vejo / Próximo menor (ou fim dos 10 s):** avança automaticamente para o próximo modo menor. Se nenhum for confirmado, restaura o modo anterior.
2. **Rede de segurança no boot:**
   - Ao iniciar em qualquer modo não-SD (`720p`, `1080i`, `480p`, `576p` ou `VGA`), [src/main.c](file:///c:/Projects/PS2_HUB/src/main.c) grava `boot_video_pending=1` em `launcher.ini` **antes** de inicializar o GS.
   - Após **2 segundos** de renderização estável no loop principal, [src/app.c](file:///c:/Projects/PS2_HUB/src/app.c) limpa `boot_video_pending=0`.
   - Se o PS2 travar ou ficar em tela preta e você reiniciar o console, o próximo boot detecta `boot_video_pending=1` e retorna sozinho para **`Auto` (`480i`/`576i`)**.
   - **Atalho manual:** segurar **`SELECT`** ao ligar força **`480i`** imediatamente.

---

## 5. Comparação com OPL e uLaunchELF

| Recurso | uLaunchELF (`ref_wLaunchELF/draw.c`) | OPL (`gsKit`) | PS2 HUB (`v1.0.67`) |
|---|---|---|---|
| **Auto / NTSC 480i / PAL 576i** | Sim (`AUTO`, `NTSC`, `PAL`) | Sim | Sim (`Auto`, `480i`, `576i`) |
| **EDTV / HDTV (`480p`, `576p`, `720p`, `1080i`)** | `480p` (e `DTV` em builds novos) | Sim (`480p`, `576p`, `720p`, `1080i`) | Sim (`480p`, `576p`, `720p`, `1080i`) |
| **Modos VGA (`640×480` a `1024×768`)** | Apenas `VGA 640×480 @ 60Hz` em `ref_wLaunchELF` | Sim (via `gsKit`) | Sim (13 modos `640×480`, `800×600`, `1024×768`) |
| **VGA `1280×1024` (`60/75 Hz`)** | Não | Opcional em alguns builds | Não (excede `4 MB` VRAM em 2× CT16) |
| **Proporção fixa `1280×720` em SD/ED/HD/VGA** | Não (muda resolução lógica) | Parcial (depende de tema) | Sim (escalonamento virtual `1280×720`) |
| **Teste guiado 10s + Rede de segurança no boot** | Não | Confirmação simples ao trocar | Sim (teste 10s decrescente + `boot_video_pending` + `SELECT`) |

---

## 6. Referências

- `ps2sdk` instalado no container `ps2hub-builder`:
  - `/usr/local/ps2dev/ps2sdk/ee/include/graph.h` (constantes `GRAPH_MODE_*`, `GRAPH_MODE_HDTV_*`, `GRAPH_MODE_VGA_*`)
  - `/usr/local/ps2dev/ps2sdk/ee/include/graph_vram.h` (`GRAPH_VRAM_MAX_WORDS = 1048576`)
- Código local do `wLaunchELF` no repositório: [ref_wLaunchELF/draw.c](file:///c:/Projects/PS2_HUB/ref_wLaunchELF/draw.c#L566-L615) e [ref_wLaunchELF/config.c](file:///c:/Projects/PS2_HUB/ref_wLaunchELF/config.c)
- Open PS2 Loader / `gsKit`: https://github.com/ps2homebrew/Open-PS2-Loader
- wLaunchELF: https://github.com/ps2homebrew/wLaunchELF

---

## 7. Testes e Checklist no Hardware Real

### O que foi testado agora
- **Compilação Release (`v1.0.67`):** `.\scripts\build.ps1 release` executado com sucesso (código `0`), gerando [Release/1.0.67/launcher.elf](file:///c:/Projects/PS2_HUB/Release/1.0.67/launcher.elf), [Release/1.0.67/BOOT/BOOT.ELF](file:///c:/Projects/PS2_HUB/Release/1.0.67/BOOT/BOOT.ELF) e [Release/1.0.67/ps2hub-1.0.67.zip](file:///c:/Projects/PS2_HUB/Release/1.0.67/ps2hub-1.0.67.zip).
- **Saída visual no PS2 + conversor Componente→HDMI + TV:** *não verificado neste ambiente (sem hardware físico conectado).*

### Checklist para testar no seu console
1. **Pré-requisito no PS2:** No menu original do PS2 (OSDSYS), deixe **Component Video Out = Y Cb/Pb Cr/Pr**.
2. **Teste inicial (`Auto`):** Copie [Release/1.0.67/launcher.elf](file:///c:/Projects/PS2_HUB/Release/1.0.67/launcher.elf) para o MMCE. Deve abrir em `480i`/`576i` com a proporção correta da UI `1280×720`.
3. **Teste "Maior resolução possível":** Vá em **Configurações → Geral → Maior Resolucao Possivel** e aperte **✕**:
   - **1080i:** Se a TV/conversor mostrar imagem nítida, aperte **✕** para salvar. Se ficar tela preta, aguarde 10 s (ou aperte **○**) para cair para **720p**.
   - **720p:** Melhor equilíbrio para a UI (`1280×720` nativo 1:1). Se aparecer nítido, aperte **✕** para salvar.
   - **576p / 480p:** Se 720p não der imagem no conversor, teste `480p` (`720×480` progressivo sem tremor).
   - **480i / 576i:** Fallback garantido.
4. **Teste da Rede de Segurança:** Salve um modo HD que dê imagem (ou teste um que dê tela preta):
   - Se der tela preta no boot, apenas **reinicie o PS2** — o próximo boot deve cair sozinho em `Auto` (`480i`/`576i`).
   - Alternativamente, segure **`SELECT`** durante o boot para forçar `480i` na hora.
5. **Modos VGA (opcional):** Só teste o grupo **VGA/Avancado** se estiver usando cabo VGA ou monitor com Sync-on-Green; em conversor Componente→HDMI comum tende a dar tela preta (reinicie para acionar a rede de segurança).
