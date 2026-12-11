# Guia de Capas `.c16` — PS2 HUB

Este guia documenta o funcionamento completo das capas no formato **`.c16` (GS CT16)** no **PS2 HUB**, incluindo pasta padrão, nomenclatura, estrutura binária, fluxo no console e conversão no PC.

---

## 1. Pasta única: `COVER/` no dispositivo de onde o HUB iniciou (desde a 1.0.85)

As capas dos jogos PS2 de Meus Jogos ficam num lugar só: a pasta **`COVER/`** ao lado do `launcher.elf`, no
mesmo lugar de `SYS-CONF/` e `SYS-LOAD/`. É o modelo do NULD, com a pasta chamada `COVER` (não `covers`).

```text
HUB em mmce0:/launcher.elf   ->  mmce0:/COVER/    (MMCE / SD2PSX)
HUB em mass0:/launcher.elf   ->  mass0:/COVER/    (pendrive USB)
HUB em mass1:/launcher.elf   ->  mass1:/COVER/    (MX4SIO)
HUB em host:                 ->  host:/COVER/     (HostFS / PCSX2)
HUB iniciado do memory card  ->  mass0:/COVER/    (o memory card nunca guarda capas)
```

O HUB não procura capas em outro dispositivo. Exemplo: com o HUB no MMCE, `mass0:/COVER` não é lido. Para usar
capas de outro dispositivo, copie a pasta `COVER` para o dispositivo do HUB.

---

## 2. Nomenclatura e Dimensões

Para cada jogo, existem dois arquivos:

| Arquivo | Uso na UI | PS2 (DVD/CD) | PS1 / Apps (`--square`) | Tamanho em disco |
|---|---|---|---|---|
| `<ID>.c16` | Capa grande (item em foco / lista) | `256 × 368` px | `256 × 256` px | `188.432 B` (PS2) / `131.088 B` (quadrada) |
| `<ID>_s.c16` | Miniatura do carrossel / grade | `184 × 264` px | `184 × 184` px | `97.168 B` (PS2) / `67.728 B` (quadrada) |

### Nome do `<ID>` (jogos PS2, desde a 1.0.85)
Cada jogo tem um nome só. A tela abre exatamente esse arquivo e nenhum outro:
1. **Jogo com serial:** o serial com traço, por exemplo `SLUS-21065.c16` e `SLUS-21065_s.c16`. O serial do OPL
   (`SLUS_210.65`) vira `SLUS-21065`.
2. **Jogo sem serial (ex.: HDD `HDL_0003`):** o nome do arquivo do jogo sem extensão, por exemplo
   `Nome do Jogo.c16`. Os caracteres `\ / : * ? " < > |` viram `_`.

Arquivos `.c16` com o nome no formato do OPL (`SLUS_210.65.c16`) não são mais lidos. Renomeie para
`SLUS-21065.c16` ou deixe o download baixar de novo.

O modo emulador (ROMs e PS1/POPS) continua com a busca antiga.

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

1. **Tela (1 arquivo por capa):**
   - Ao exibir um card, o HUB abre só `<casa>/COVER/<ID>[_s].c16`.
   - Sem esse arquivo aparece a capa genérica: a tela nunca decodifica JPEG/PNG nem procura em outras pastas.
2. **Conferência (tarefa de capas, aos 60 s de boot e a cada entrada em Meus Jogos):**
   - Para cada jogo abre só `<casa>/COVER/<ID>_s.c16`, com a trava do SIO2 quando a casa é MMCE ou MX4SIO.
   - O log grava o resultado: `covers_dl: conferencia em mmce0:/COVER: N jogos em X ms (...)`.
3. **Conversão única das imagens que você já tem (roda mesmo com o download desligado):**
   - Jogo sem `.c16` tem a imagem convertida uma vez para o par `.c16` em `<casa>/COVER/`. A imagem original fica
     onde está.
   - Lugares testados, cada um como `.png` e `.jpg`:
     - `<casa>/COVER/<ID>`;
     - `<casa>/ART/<SERIAL_OPL>_COV` (pasta ART do OPL);
     - `ART/<SERIAL_OPL>_COV` no dispositivo do jogo;
     - a pasta antiga `<casa>/covers/<ID>`.
4. **Download automático ou manual ("Buscar Capa"):**
   - A capa baixada (xlenore) ou lida do compartilhamento SMB é convertida na própria EE (`cover_from_image()`).
   - Só o par `<ID>.c16` / `<ID>_s.c16` é gravado em `<casa>/COVER/`.
   - Imagem que não decodifica entra no cache de falhas (`DECODE_FAIL`).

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
