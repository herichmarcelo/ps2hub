# Relatório — Fontes Pré-Rasterizadas 1:1 em SD (v1.0.71)

## 1. Largura e Altura Física por Caractere (ANTES vs DEPOIS)

### Métricas medidas nos arquivos de fonte (`font_data.c` e `font_data_sd.c`)
- **Atlas HD (`src/gfx/font_data.c`, `512×384` `GS_PSM_4`):**
  - `gfx_font_title` (Archivo 38 px): `line_h = 42 px`, `avg_adv = 26,51 px`
  - `gfx_font_ui` (Archivo 17 px): `line_h = 19 px`, `avg_adv = 9,44 px`
  - `gfx_font_mono` (IBM Plex Mono 14 px): `line_h = 19 px`, `avg_adv = 8,00 px`
  - `gfx_font_logo` (Michroma 60 px): `line_h = 86 px`, `avg_adv = 52,20 px`
- **Atlas SD 1:1 (`src/gfx/font_data_sd.c`, `512×256` `GS_PSM_4`, gerado das TTFs em `ref_nuld/tools/fonts/` com anti-aliasing):**
  - `gfx_font_title_sd` (Archivo 24 px): `line_h = 28 px`, `asc = 22 px`, `avg_adv = 16,7 px`
  - `gfx_font_ui_sd` (Archivo 16 px): `line_h = 19 px`, `asc = 15 px`, `avg_adv = 8,9 px`
  - `gfx_font_mono_sd` (IBM Plex Mono 15 px): `line_h = 21 px`, `asc = 16 px`, `avg_adv = 9,0 px`
  - `gfx_font_logo_sd` (Michroma 38 px): `line_h = 55 px`, `asc = 44 px`, `avg_adv = 33,0 px`

### Tabela física por modo (Largura média × Altura `line_h` em pixels FÍSICOS)

| Fonte | `480i` (`640×448`) Antes → Depois | `576i` (`640×512`) Antes → Depois | `480p` (`720×480`) Antes → Depois | `576p` (`704×576`) Antes → Depois | `720p` (`1280×720`) |
|---|---|---|---|---|---|
| `gfx_font_mono` | `4,0 × 11,8 px` → **`9,0 × 21 px` (1:1)** | `4,0 × 13,5 px` → **`9,0 × 21 px` (1:1)** | `4,5 × 12,7 px` → **`9,0 × 21 px` (1:1)** | `4,4 × 15,2 px` → **`9,0 × 21 px` (1:1)** | `8,0 × 19 px` (1:1) |
| `gfx_font_ui` | `4,7 × 11,8 px` → **`8,9 × 19 px` (1:1)** | `4,7 × 13,5 px` → **`8,9 × 19 px` (1:1)** | `5,3 × 12,7 px` → **`8,9 × 19 px` (1:1)** | `5,2 × 15,2 px` → **`8,9 × 19 px` (1:1)** | `9,4 × 19 px` (1:1) |
| `gfx_font_title` | `13,3 × 26,1 px` → **`16,7 × 28 px` (1:1)** | `13,3 × 29,9 px` → **`16,7 × 28 px` (1:1)** | `14,9 × 28,0 px` → **`16,7 × 28 px` (1:1)** | `14,6 × 33,6 px` → **`16,7 × 28 px` (1:1)** | `26,5 × 42 px` (1:1) |
| `gfx_font_logo` | `26,1 × 53,5 px` → **`33,0 × 55 px` (1:1)** | `26,1 × 61,2 px` → **`33,0 × 55 px` (1:1)** | `29,4 × 57,3 px` → **`33,0 × 55 px` (1:1)** | `28,7 × 68,8 px` → **`33,0 × 55 px` (1:1)** | `52,2 × 86 px` (1:1) |

*(Antes da v1.0.71, em `480i` um caractere `mono` tinha apenas **4,0 px** de largura física, descartando metade das colunas do glifo. Na v1.0.71, ele tem **9,0 px** de largura física em desenho **1:1**, preservando 100% dos traços.)*

---

## 2. O que foi mudado (ANTES / DEPOIS)

| Arquivo | ANTES (v1.0.70) | DEPOIS (v1.0.71) |
|---|---|---|
| [src/gfx/font_data_sd.c](file:///c:/Projects/PS2_HUB/src/gfx/font_data_sd.c) | Não existia. | Atlas SD pré-rasterizado a partir das TTFs originais (`512×256` `GS_PSM_4`, `65.536` bytes) nos tamanhos físicos finais (`15/16/24/38 px`). |
| [Makefile](file:///c:/Projects/PS2_HUB/Makefile#L37) | Linkava só `font_data.o`. | Inclui `src/gfx/font_data_sd.o`. |
| [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L49-L1010) | `sd_font_scale_pct()` ampliava e reduzia o atlas HD em tempo real via `xyz16()`. | `upload_active_font_atlas()` carrega **somente o atlas do modo ativo** (`HD` ou `SD`) no mesmo slot de VRAM; `tquad16_phys()` desenha os glifos SD em **1:1 pixels físicos** com alinhamento inteiro e `nearest` (`linear=0`). `gfx_text_width()` converte a largura física para unidades virtuais `1280` para manter o alinhamento do layout. |

---

## 3. Contas de VRAM (Orçamento inalterado: `1.152` palavras livres)

- Total da VRAM do GS: `1.048.576` palavras (`4,0 MB`).
- `fb[0] + fb[1]` (`1280×768` `GS_PSM_16`): `983.040` palavras (`3,75 MB`).
- `slot` (`256×128` CT16): `16.384` palavras.
- **Slot único de fontes (`font_vram_ad`):** `24.576` palavras (`512×384` `GS_PSM_4` = `12` páginas) + `64` palavras CLUT.
  - Em modo HD (`720p`, `1080i`, `VGA 1024×768`): recebe `font_atlas` (`512×384` = `24.576` palavras).
  - Em modo SD/ED (`480i`, `576i`, `480p`, `576p`, `VGA 640×480`, `VGA 800×600`): recebe `font_sd_atlas` (`512×256` = `16.384` palavras) **no mesmo `font_vram_ad`**.
- Demais alocações (`ui_atlas`, `hub_icons`, `ui_glow`, `ui_orb56`, `mesh_fb` + CLUTs): `23.360` palavras.
- **Total alocado:** `1.047.424` palavras → **`1.152` palavras livres** (exatamente o mesmo orçamento de antes; **zero aumento de VRAM**).

---

## 4. Comparação `linear` vs `nearest` e Testes

- **Implementação atual:** texto pré-rasterizado com anti-aliasing na TTF e desenhado **1:1** com **`nearest` (`linear=0`)** e alinhamento ao pixel inteiro. Quando desenhado 1:1 (1 texel = 1 pixel físico), `nearest` preserva a nitidez máxima sem vazar texels vizinhos do atlas; `linear` só ajudaria se houvesse redução fracionária, mas borra bordas de glifos pequenos.
- **Status de verificação em hardware:**
  - Compilação **Release `1.0.71`** validada (`.\scripts\build.ps1 release`, código `0`): [launcher.elf](file:///c:/Projects/PS2_HUB/Release/1.0.71/launcher.elf), [BOOT.ELF](file:///c:/Projects/PS2_HUB/Release/1.0.71/BOOT/BOOT.ELF), [ps2hub-1.0.71.zip](file:///c:/Projects/PS2_HUB/Release/1.0.71/ps2hub-1.0.71.zip).
  - Comparação visual direta na tela **Teste de Video (Padrao)** no console real PS2 + conversor: **não verificada** neste ambiente sem hardware conectado.

---

## 5. Como Reverter

```powershell
git checkout -- Makefile src/gfx/gfx.c VERSION
Remove-Item src\gfx\font_data_sd.c
```
