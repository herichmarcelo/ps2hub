# Relatório — Legibilidade de Texto e Artefatos Gráficos em SD/ED (v1.0.70)

## 1. Modo do Vídeo Original e Tamanhos de Fonte em Pixels Físicos

- **Modo provável do vídeo:** `video_mode=3` (**480i NTSC `640×448`**) ou `video_mode=6` (**Auto**, que em console NTSC seleciona `480i` `640×448`), conforme padrão em [Release/1.0.69/launcher.ini](file:///c:/Projects/PS2_HUB/Release/1.0.69/launcher.ini#L9) e [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L285).
- **Configuração real em `gfx_init_mode()` ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L422-L475)):**
  - Framebuffer duplo `1280 × 768` em `GS_PSM_16` (CT16), saída `640×448` (`480i`, `INTERLACED`, `FIELD`, `MAGH=2`).
  - Texto renderizado com `linear=0` (*nearest/point sampling*) a partir de atlas pré-rasterizado (`font_atlas` `512×384`, `GS_PSM_4` em `src/gfx/font_data.c`).

### Altura das fontes em pixels FÍSICOS por modo (`antes` vs `depois` na v1.0.70)

| Fonte ([gfx.h](file:///c:/Projects/PS2_HUB/src/gfx/gfx.h#L13-L14)) | Altura virtual (`1280×720`) | `480i` (`640×448`) Antes → Depois | `576i` (`640×512`) Antes → Depois | `480p` (`720×480`) Antes → Depois | `720p` (`1280×720`) |
|---|---|---|---|---|---|
| `gfx_font_mono` | `14 px` | `8,7 px` (ilegível) → `~11,8 px` (`1,35×`) | `9,9 px` (ilegível) → `~13,4 px` (`1,35×`) | `9,3 px` (ilegível) → `~12,6 px` (`1,35×`) | `14,0 px` |
| `gfx_font_ui` | `17 px` | `10,6 px` (ilegível) → `~12,7 px` (`1,20×`) | `12,1 px` (ilegível) → `~14,5 px` (`1,20×`) | `11,3 px` (ilegível) → `~13,6 px` (`1,20×`) | `17,0 px` |
| `gfx_font_title` | `38 px` | `23,6 px` (legível) | `27,0 px` (legível) | `25,3 px` (legível) | `38,0 px` |
| `gfx_font_logo` | `60 px` | `37,3 px` (legível) | `42,7 px` (legível) | `40,0 px` (legível) | `60,0 px` |

*(Nota: em `480i`/`576i`/`480p`, `sd_font_scale_pct()` amplia `gfx_font_mono` em `1,35×` e `gfx_font_ui` em `1,20×` mantendo `linear=0` e alinhamento ao pixel inteiro para não perder colunas de pixels sem estourar o layout das listas.)*

---

## 2. Causa de Cada Problema (com Arquivo e Linha)

1. **Textos pequenos deformados/ilegíveis em SD (`480i`/`576i`/`480p`):**
   - **Causa:** `xyz16()` em [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L510-L518) reduzia coordenadas `1280×720` para `640×448` (`0,50×` horizontal, `0,62×` vertical) sem ajustar o tamanho das fontes pequenas (`14 px` e `17 px`) e sem arredondamento ao pixel físico inteiro (`sx + 8 & ~15`), descartando colunas de pixels e gerando posições subpixel.
2. **Listras verticais coloridas e clarão branco/amarelo (canto superior direito / base):**
   - **Causa principal identificada no código:**
     1. Em `gfx_init_mode()` ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L439-L444)), a limpeza inicial usava `gfx_rect(0, 0, GFX_W, GFX_H, 0)` sob `GS_SET_SCISSOR(0, out_w - 1, 0, out_h - 1)`. Em SD (`640×448`), o restante do framebuffer (`1280×768`) **não era limpo**, deixando lixo de VRAM em `fb[0]`/`fb[1]`.
     2. Em `gfx_hstrip()` ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L903)), o destino usava `out_w << 4` em vez de `GFX_W << 4`: como `xyz16()` escala por `out_w / GFX_W`, temas que usam `gfx_hstrip()` (`Aurora`, `Onda`, `DragonBall` em [src/gfx/theme.c](file:///c:/Projects/PS2_HUB/src/gfx/theme.c#L738-L1190)) desenhavam apenas metade da largura (`320 px` em 480i), expondo lixo não limpo na metade direita.
     3. Em `set_mode_ex()` ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L389)), na v1.0.69 havia um ponteiro incorreto `q` em vez de `e` na escrita final de `GS_REG_TEX1` (corrigido nesta v1.0.70).
   - **Observação honesta:** caso ainda ocorra algum artefato pontual no console real após a limpeza integral de VRAM e correção de `gfx_hstrip()`, sua origem no hardware externo (cabo componente/conversor) **não pode ser confirmada** sem captura direta; a tela **Teste de Video (Padrao)** incluída nesta versão permite isolar isso em 10 segundos.

---

## 3. O que Mudou (ANTES / DEPOIS) e Como Reverter

| Item | ANTES (v1.0.69) | DEPOIS (v1.0.70) |
|---|---|---|
| Limpeza de VRAM ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L394-L418)) | Limpava apenas `0..out_w, 0..out_h` só no init. | `clear_full_framebuffers()` limpa `1280×768` completos em `fb[0]` e `fb[1]` no boot e em toda troca de modo (`GS_SET_SCISSOR(0, 1279, 0, 767)`). |
| `gfx_hstrip()` e `gfx_image_tiled()` ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L840-L915)) | `gfx_hstrip` usava `out_w << 4` (meia tela em SD); `gfx_image_tiled` forçava `linear=0`. | `gfx_hstrip` usa `GFX_W << 4`; `gfx_image_tiled` usa bilinear quando `out_w != GFX_W || out_h != GFX_H`. |
| Texto em SD e snapping ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L50-L72)) | Sem escala mínima para fontes pequenas e sem snap inteiro em `tquad16`. | `sd_font_scale_pct()` amplia `mono` (`1,35×`) e `ui` (`1,20×`) em SD/ED; `xyz16_snap()` alinha texto (`!linear`) ao pixel físico inteiro com `nearest`. |
| Checagem de VRAM ([src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c#L475-L481)) | Log simples de palavras livres. | Log `VRAM audit` com modo, `lo`, `hi`, `free_words` e bloqueio se `vram_lo > vram_hi`. |
| Tela **Teste de Video (Padrao)** ([src/ui/settings.c](file:///c:/Projects/PS2_HUB/src/ui/settings.c)) | Inexistente. | Nova opção em **Configurações → Geral → Teste de Video (Padrao)** com grade 64px, barras SMPTE + cinza, linhas alternadas 1px, textos em vários tamanhos e borda de overscan. |

### Como reverter
```powershell
git checkout -- src/gfx/gfx.c src/ui/settings.c VERSION
```

---

## 4. Orçamento de VRAM por Modo (4 MB = `1.048.576` palavras de 32 bits)

Em todos os modos (`0..19`), o motor reserva `fb[0]` + `fb[1]` em `1280 × 768` `GS_PSM_16` para permitir troca ao vivo sem realocar texturas:
- `fb[0]`: `0x00000 .. 0x78000` (`491.520` palavras = `1,875 MB`)
- `fb[1]`: `0x78000 .. 0xF0000` (`491.520` palavras = `1,875 MB`)
- `slot` (`256×128` CT16): `16.384` palavras (`64 KB`)
- `font_atlas` (`512×384` PSM_4) + CLUT: `24.576` + `64` palavras (`~96 KB`)
- `ui_atlas` (`256×256` PSM_4) + CLUT: `8.192` + `64` palavras (`~32 KB`)
- `hub_icons` (`256×128`) + CLUT: `8.192` + `256` palavras (`~33 KB`)
- `ui_glow` (`64×64` PSM_8) + CLUT: `2.048` + `256` palavras (`~9 KB`)
- `ui_orb56` (`56×56` PSM_8) + CLUT: `2.048` + `256` palavras (`~9 KB`)
- `mesh_fb` (`64×64` CT16): `2.048` palavras (`8 KB`)
- **Total usado:** `1.047.424` palavras — **zero sobreposição** (`vram_lo <= vram_hi`, sobra `1.152` palavras, insuficiente apenas para `mesh_z` de `2.048` palavras que fica desativado graciosamente com `mesh_z = -1`).

---

## 5. Checklist de Teste no PS2 Real (Release `1.0.70`)

1. Copie [Release/1.0.70/launcher.elf](file:///c:/Projects/PS2_HUB/Release/1.0.70/launcher.elf) para o MMCE.
2. No menu principal, verifique se as **listras verticais e clarões** no topo/base sumiram.
3. Entre em **Configurações → Geral → Teste de Video (Padrao)** e aperte **✕**:
   - Use **Esquerda / Direita** para alternar entre **`480i`**, **`480p` (`720×480`)**, **`576p` (`704×576`)** e **`720p`**.
   - Observe as **linhas alternadas de 1 px**: em `480i`/`576i` elas tremem (normal do entrelaçado + conversor); em `480p`/`576p`/`720p` devem ficar paradas.
   - Observe as **barras de cor** e os **textos `14px` / `17px` / `38px`**.
   - Se quiser salvar o modo exibido, aperte **✕** na própria tela de teste.
4. **Como registrar o resultado (se precisar reportar):** tire uma **foto parada** (não vídeo) da tela **Teste de Video (Padrao)** com a câmera perto da tela e foco travado no texto `Mono 14px` / `UI 17px`.

*(Compilação validada no Docker `ps2hub-builder` com `.\scripts\build.ps1 release` — código de saída `0`. Teste visual em hardware real PS2 + conversor ainda não verificado neste ambiente.)*
