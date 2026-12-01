# Guia de Capas `.c16` — PS2 HUB

Este guia documenta o funcionamento completo das capas no formato **`.c16` (GS CT16)** no **PS2 HUB**, incluindo pasta padrão, nomenclatura, estrutura binária, fluxo no console e conversão no PC.

---

## 1. Pasta Padrão no Pendrive / Dispositivo

Todas as capas `.c16` ficam padronizadas exclusivamente na pasta **`COVER/`** na raiz do dispositivo:

```text
mass:/COVER/       (Pendrive USB)
mass0:/COVER/      (USB porta 0)
mass1:/COVER/      (MX4SIO)
host:COVER/        (HostFS / PCSX2)
```

---

## 2. Nomenclatura e Dimensões

Para cada jogo, existem dois arquivos:

| Arquivo | Uso na UI | PS2 (DVD/CD) | PS1 / Apps (`--square`) | Tamanho em disco |
|---|---|---|---|---|
| `<ID>.c16` | Capa grande (item em foco / lista) | `256 × 368` px | `256 × 256` px | `188.432 B` (PS2) / `131.088 B` (quadrada) |
| `<ID>_s.c16` | Miniatura do carrossel / grade | `184 × 264` px | `184 × 184` px | `97.168 B` (PS2) / `67.728 B` (quadrada) |

### Formatos de `<ID>` aceitos na busca (`try_load_cached_c16`)
O leitor separa automaticamente chaves compostas (`"ID|Nome do Jogo"`) e busca em `COVER/` nesta ordem:
1. **Dash (padrão principal):** `SLUS-21065.c16` / `MALL-02604.c16`
2. **OPL:** `SLUS_210.65.c16` / `MALL_026.04.c16`
3. **Serial bruto ou nome do arquivo (sem extensão):** `SLUS_210.65.c16` ou `Nome do Jogo.c16`

---

## 3. Especificação Binária do Formato `.c16`

| Offset | Tamanho | Tipo (Little-Endian) | Descrição |
|---|---|---|---|
| `0x00` | 4 bytes | `char[4]` | Magic `"C16\0"` (`43 31 36 00`) |
| `0x04` | 4 bytes | `uint32` | Largura (`w`) |
| `0x08` | 4 bytes | `uint32` | Altura (`h`) |
| `0x0C` | 4 bytes | `uint32` | Reservado (`0`) |
| `0x10` | `w × h × 2` | `uint16[]` | Pixels **GS CT16 (`ABGR1555`)** sem compressão |

- **Bit layout de cada pixel (`uint16`):**
  `(R5) | (G5 << 5) | (B5 << 10) | 0x8000` (5 bits por canal + bit 15 de alpha = `1`).
- **Alinhamento em RAM:** carregado em buffer alinhado a `64 bytes` (`memalign(64, sz)`) + `SyncDCache()`, enviado direto para a GS via DMA (`gfx_image`).

---

## 4. Fluxo no PS2 HUB (`src/games/covers_mgr.c`)

1. **Leitura rápida (Cache `.c16`):**
   - Ao exibir um card, `covers_load_c16_dim()` chama `try_load_cached_c16()`, que abre diretamente `<root>/COVER/<ID>[_s].c16` sem precisar decodificar JPEG/PNG na CPU.
2. **Fallback para JPG/PNG antigos:**
   - Se não houver `.c16` em `COVER/`, o launcher procura `.png`/`.jpg` existentes em disco e converte em memória em tempo real (sem apagar nem regravar seus arquivos antigos).
3. **Download automático ou manual ("Buscar Capa"):**
   - Quando uma capa nova é baixada da rede, `covers_save_downloaded_as_c16()` converte na própria EE (Lanczos linear + Floyd-Steinberg dither via `cover_from_image()`) e grava `<ID>.c16` e `<ID>_s.c16` automaticamente em `<root>/COVER/`.

---

## 5. Conversão no PC (`tools/c16_tool.py`)

O script `tools/c16_tool.py` usa apenas **Python + Pillow** (não requer `numpy`).

### Modo em lote (pasta inteira)
- **Colocando os `.png`/`.jpg` dentro de `tools/`:**
  ```powershell
  python tools/c16_tool.py
  ```
  Gera todos os pares `.c16` e `_s.c16` dentro de `tools/COVER/`.

- **Informando pasta de entrada e saída (ex.: direto para o pendrive):**
  ```powershell
  python tools/c16_tool.py batch C:\minhas_capas E:\COVER
  ```

### Conversão individual e extração
```powershell
# Converter 1 imagem para .c16 + _s.c16 (PS2 padrão)
python tools/c16_tool.py to-c16 SLUS-21065.png E:\COVER\SLUS-21065

# Converter para capa quadrada (PS1 / Apps)
python tools/c16_tool.py to-c16 SCUS-94163.png E:\COVER\SCUS-94163 --square

# Converter sem dithering
python tools/c16_tool.py batch C:\minhas_capas E:\COVER --no-dither

# Extrair .c16 de volta para PNG
python tools/c16_tool.py to-png E:\COVER\MALL-02604.c16 preview.png
```
