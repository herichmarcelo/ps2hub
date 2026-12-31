# Documentação Técnica — GSM, Ícones de Save 3D e Capas `.c16` (PS2 HUB v1.0.40)

Este documento descreve a arquitetura, os arquivos modificados/criados, os formatos binários e os fluxos de uso das três novas funcionalidades implementadas no **PS2 HUB**.

---

## 1. Integração do GSM (via Neutrino `-gsm=<v>[:<c>]`)

### O que faz
Permite forçar o modo de saída de vídeo (`480p/576p`, `240p/288p`, `1080i x1/x2/x3`) e o ajuste de compatibilidade (`1`, `2`, `3`) para jogos de PS2 (no Neutrino e, desde a 2.1.4-teste, também no OPL), de forma global ou por jogo, sem alterar a resolução interna do jogo.

No Neutrino, quem faz isso durante o jogo é o `ee_core.elf`. A correção de travas da 2.1.5-teste está em `modules/ee_core_igr/ORIGIN.md`.

### Arquivos envolvidos
- `src/games/gsm.h` / `src/games/gsm.c` — modelo `GsmSetting`, parser seguro de `.ini`, formatação por tabela fixa (`gsm_format_arg`), resolução de prioridade (`gsm_resolve`) e persistência por jogo (`gsm.ini`).
- `src/util/ini.h` / `src/util/ini.c` — configuração global no `launcher.ini` (`[video]\ngsm=...`, padrão desligado).
- `src/games/config.c` — corrigido para não forçar `fp2` quando o valor padrão (`0`) está selecionado.
- `src/games/neutrino.h` / `src/games/neutrino.c` — verificação de suporte `-gsm=` no `neutrino.elf` (`neutrino_supports_gsm()`), montagem do argumento e proteção do limite de **255 caracteres** (`MAX_TOTAL_ARGS_LEN`).
- `src/ui/settings.c` — seletores **GSM (Saida de Video)** e **GSM Compatibilidade** na aba *Executores e Boot* (aplicação e salvamento imediatos).
- `src/ui/games.c` — opções por jogo no **Menu de Triângulo** (`Usar padrao` / `Desligado` / modos) + aviso de compatibilidade.
- `src/util/i18n.c` — strings em PT-BR e Inglês.

### Prioridade e Regras de Segurança
1. **Prioridade:** Override do jogo (`nuld/gsm.ini` ou `SYS-CONF/gsm.ini`) > Padrão global (`launcher.ini`) > Desligado (`OFF`).
2. **Segurança na linha de comando:** O texto enviado ao Neutrino é sempre gerado a partir de tabela fixa (`fp1`, `fp2`, `1080ix1`, `1080ix2`, `1080ix3`). Valores desconhecidos no `.ini` resultam em `OFF`.
3. **Limite de 255 caracteres:** Se a inclusão de `-gsm=...` ultrapassar `255` bytes, o launcher **não trunca** o argumento — registra aviso no log e inicia o jogo sem `-gsm=`.
4. **Isolamento:** Não é aplicado a apps de `APPS/`, POPStarter (PS1) nem emuladores.

### Exemplo de configuração em `.ini`
- Global (`launcher.ini`):
  ```ini
  [video]
  gsm=fp2:1
  ```
- Por jogo (`SYS-CONF/gsm.ini` ou `nuld/gsm.ini`):
  ```ini
  [SLUS_209.46]
  gsm = fp2

  [SLES_555.55]
  gsm = off
  ```

---

## 2. Ícones de Save 3D sob Demanda e Timeout de Rede (8 s)

### O que faz
Exibe o ícone 3D de save do jogo girando na GS (via `gfx_mesh()` em `64×64`) ao lado da capa no carrossel de **Meus Jogos**, baixando apenas ícones que constam no índice remoto e mantendo cache local em `ICONS/`.

### Arquivos envolvidos
- `src/games/save_icon.h` / `src/games/save_icon.c` — leitor de índice (`ICONS/index.txt`), cache em disco com limite de **64 arquivos / 4 MB**, cache em RAM (4 slots LRU), thread em segundo plano (`priority = 48`) e renderizador 3D.
- `src/net/http_client.c` — timeout estrito de **8 segundos** de silêncio em `tls_recv()` / leitura HTTP e `connect_with_timeout()` não-bloqueante (`fcntl` + `O_NONBLOCK` + `select()`).
- `src/util/ini.h` / `src/util/ini.c` — opções em `[SaveIcons]`: `save_icons_download=1` e `save_icons_url=...`.
- `src/app.c` — inicializa a thread no boot (`save_icon_init()`).
- `src/games/neutrino.c` — pausa downloads ao lançar jogos (`save_icon_set_paused(1)`).
- `src/ui/games.c` — solicita e desenha o ícone 3D no carrossel de jogos PS2.
- `tools/build_save_icons.py` — script PC para converter saves originais (`icon.sys` + `.ico`/`.icn`) para `.i3d` + `index.txt`.

### Estrutura do Repositório Remoto (`raw.githubusercontent.com`)
```text
<save_icons_url>/
├── index.txt              # Lista de IDs disponíveis (1 por linha, ex: SLUS_209.46)
└── icons/
    └── SLUS_209.46.i3d    # Ícone 3D compacto pré-processado
```

### Formato Binário `.i3d` (`I3D1`)
| Offset | Tamanho | Conteúdo |
|---|---|---|
| `0x00` | 4 B | Magic `"I3D1"` |
| `0x04` | 4 B | `uint16 nv`, `uint16 has_tex` |
| `0x08` | 16 B | `float cx, cy, cz, half` (centro e raio calculados no PC) |
| `0x18` | 84 B | `light_dir[3][3]`, `light_col[3][3]`, `ambient[3]` |
| `0x6C` | 32.768 B (se `has_tex=1`) | Textura `128×128` GS CT16 (`ABGR1555`, bit 15 = 1) |
| após tex | `nv × 20 B` | Vértices (`x,y,z, nx,ny,nz, u,v` em `int16` + `r,g,b,a` em `uint8`) |

### Como gerar os `.i3d` no PC
```powershell
python tools/build_save_icons.py <pasta_com_pastas_de_saves> <pasta_saida_github>
```
Depois suba `index.txt` e `icons/` para o repositório no GitHub e configure `save_icons_url` no `launcher.ini`.

---

## 3. Capas no Formato `.c16` (GS CT16)

### O que faz
Converte capas baixadas da rede (JPG/PNG) para o formato nativo `.c16` do NULD diretamente na EE, gravando o par `<ID>.c16` e `<ID>_s.c16` em `covers/`, e passa a carregar `.c16` direto do disco sem precisar decodificar/redimensionar a cada abertura.

### Arquivos envolvidos
- `src/games/covers_mgr.c`:
  - `covers_save_c16()` + `write_single_c16()`: grava cabeçalho de 16 bytes (`"C16\0"`, `w`, `h`, `0`) + pixels CT16 (`16 + w * h * 2` bytes) com I/O sem buffer (`setvbuf(..., _IONBF, 0)`).
  - `covers_save_downloaded_as_c16()`: converte o JPG/PNG baixado via `cover_from_image()` para os tamanhos grande (`256×368` ou `256×256`) e pequeno (`184×264` ou `184×184`), com fallback para `covers_save_png()` caso falhe.
  - `try_load_cached_c16()`: prioriza a leitura direta do `.c16` em `covers_load_c16_dim()` antes de recorrer a arquivos JPG/PNG.
- `tools/c16_tool.py` — ferramenta PC bidirecional `PNG/JPG <-> .c16`.

### Uso da Ferramenta PC (`tools/c16_tool.py`)
```powershell
# Converter uma pasta inteira em lote para <pasta>/covers/ (ou informe entrada e saida)
python tools/c16_tool.py batch C:\minhas_capas E:\covers

# Converter PNG/JPG avulso para par .c16 + _s.c16 (capa PS2 padrão)
python tools/c16_tool.py to-c16 capa.png saida/SLUS-20946

# Converter para capa quadrada (PS1 / Apps)
python tools/c16_tool.py to-c16 capa.png saida/SLUS-01234 --square

# Converter .c16 de volta para PNG
python tools/c16_tool.py to-png saida/SLUS-20946.c16 preview.png
```
