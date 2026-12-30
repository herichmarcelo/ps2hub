# Documentação Técnica — HMS Player (v1.0.41)

O **HMS (Hub Media System)** é o reprodutor multimídia nativo do **PS2 HUB / SYS-LOAD**, projetado para reproduzir áudio e vídeo diretamente no Emotion Engine (EE) e Graphics Synthesizer (GS) do PlayStation 2 a partir de armazenamento local (`mass:/`, `mc0:/`, `mc1:/`, `pfs0:/`) e rede (`smb:/`).

> **Mudou na 2.0 (2026-12-30).** O que vale agora está nesta lista; o resto do texto descreve a 1.0.41.
>
> - **Leitura:** `src/media/hms_file.c` substitui o `HmsFile` do `hms_engine.c`. Uma tarefa própria lê adiantado (8 blocos de
>   32 KB). No MMCE lê de 2 em 2 KB, com buffer alinhado e a trava do SIO2.
> - **Dispositivos:** USB, MX4 (só com o driver carregado), MMCE, MC0, MC1 (some com o MX4SIO), HDD e REDE.
> - **Som dos vídeos:** `src/media/hms_pcm.c`, fila de 256 KB, para AVI e MPG (MP2/MP3).
> - **AVI:** o SMS precisa das opções de compilação do bloco `SMS_VIDEO_OBJS` do Makefile. Sem elas o HUB cai ou a imagem
>   sai corrompida.
> - **OGG:** o decodificador é o `SMS_OGG.c`, com a transformada de `src/media/hms_mdct.c`. A do SMS (`DSP_IMDCT`) devolvia
>   zeros. A `libvorbis` do ps2sdk foi testada no PCSX2 e recusou o cabeçalho dos arquivos de teste.
> - **Rede:** o acesso ao SMB tem trava. Se a rede cai, o player reconecta sozinho.

---

## 1. Arquitetura e Arquivos

| Camada | Arquivo(s) | Responsabilidade |
|---|---|---|
| **Interface NULD** | [hms.h](file:///c:/Projects/PS2_HUB/src/ui/hms.h), [hms.c](file:///c:/Projects/PS2_HUB/src/ui/hms.c) | Navegador de dispositivos/pastas, playlists `.m3u`/`.m3u8`, player direito dinâmico (Áudio/Vídeo), visualizador de espectro, modo Tela Cheia e OSD. |
| **Motor de Mídia** | [hms_engine.h](file:///c:/Projects/PS2_HUB/src/media/hms_engine.h), [hms_engine.c](file:///c:/Projects/PS2_HUB/src/media/hms_engine.c) | Camada de I/O unificada (`HmsFile`), thread dedicada de áudio, decodificação MP3/OGG/WAV/MPEG, controle de estado (`HmsStatus`) e renderização proporcional de vídeo. |
| **Container & Codecs AVI** | [hms_avi.h](file:///c:/Projects/PS2_HUB/src/media/hms_avi.h), [hms_avi.c](file:///c:/Projects/PS2_HUB/src/media/hms_avi.c) | Adaptador `FileContext` + `SMS_ContainerAVI` + codecs `MPEG4`/`MSMPEG4V3` do **Simple Media System (SMS 3.0)** em `ref_SMS3.0/` e decodificação de áudio MP3/MP2/PCM16LE do AVI. |
| **Build** | [Makefile](file:///c:/Projects/PS2_HUB/Makefile#L65-L82) | Compila `hms_engine.o`, `hms_avi.o` e os módulos de `ref_SMS3.0/src/` (`SMS_ContainerAVI`, `SMS_MPEG4`, `SMS_MSMPEG4`, `SMS_H263`, `SMS_MPEG`, `SMS_DSP*`, `SMS_DMA_0`, `SMS_IPU_0`, `SMS_RingBuffer`, `SMS_VideoBuffer`, etc.). |

---

## 2. Formatos Suportados

Detectados por extensão em `hms_detect_format()` ([hms_engine.c](file:///c:/Projects/PS2_HUB/src/media/hms_engine.c#L183-L199)):

| Categoria | Extensões | Enum `HmsFormat` | Decodificador / Pipeline |
|---|---|---|---|
| **Áudio** | `.mp3` | `HMS_FMT_MP3` | `libmad` + metadados ID3 (`libid3tag`) + `audsrv` |
| **Áudio** | `.ogg` | `HMS_FMT_OGG` | `libvorbisfile` (`vorbisfile`/`vorbis`/`ogg`) + `audsrv` |
| **Áudio** | `.wav` | `HMS_FMT_WAV` | Parser RIFF/WAVE PCM16LE + `audsrv` |
| **Vídeo** | `.avi` | `HMS_FMT_AVI` | Demuxer `SMS_GetContainerAVI` + vídeo `MPEG4` (`DIVX`, `DX50`, `XVID`, `MP4S`, `M4S2`, `FMP4`, `mp4v`, etc.) / `MSMPEG4V3` (`DIV3`, `MP43`, `MPG3`, `DIV4/5/6`) + áudio `MP3`/`MP2` (`libmad`) ou `PCM16LE` |
| **Vídeo** | `.mpg`, `.mpeg`, `.m2v`, `.mpv`, `.vob` | `HMS_FMT_MPEG_VIDEO` | `libmpeg` (`MPEG_Initialize` / `MPEG_Picture`) com suporte a Program Stream (`0x000001BA`) e Elementary Stream |
| **Playlist** | `.m3u`, `.m3u8` | `hms_is_playlist_file()` | Parser de linhas em `load_m3u_playlist()` até `HMS_MAX_PLAYLIST` (`256`) itens |

---

## 3. Camada de I/O Unificada (`HmsFile` e `FileContext`)

### 3.1 `HmsFile` ([hms_engine.c](file:///c:/Projects/PS2_HUB/src/media/hms_engine.c#L40-L139))
Abstrai acesso transparente entre arquivos locais (`FILE *`) e rede SMB2/SMB3 (`SmbStreamFile *` via `smb_manager_stream_*`):
- Se o caminho começa com `"smb:"`, abre via `smb_manager_stream_open()`.
- Caso contrário, utiliza `fopen(path, "rb")` padrão da PS2SDK (`mass:/`, `mc0:/`, `mc1:/`, `pfs0:/`).
- Mantém buffer local de 512 bytes (`getc_buf`) para otimizar `hms_fgetc()` em streams SMB, consumido antes de novas leituras em `hms_fread()` e compensado em `hms_fseek()`/`hms_ftell()`.

### 3.2 `FileContext` do AVI ([hms_avi.c](file:///c:/Projects/PS2_HUB/src/media/hms_avi.c#L260-L338))
O módulo `hms_avi.c` expõe a interface `HmsAviIo` (`read`, `seek`, `tell`, `size`) e a encapsula num `FileContext` do SMS 3.0 com buffer alinhado a 64 bytes de **64 KB** (`HMS_FC_BUFSIZE = 64 * 1024`):
- `fc_seek()` verifica primeiro se o offset alvo já está dentro da janela em RAM (`[m_Pos, m_Pos + m_CurBufSize)`), evitando round-trips de rede SMB em seeks curtos do demuxer AVI.

---

## 4. Pipeline de Áudio e Espectro

- **Thread dedicada:** para `HMS_FMT_MP3`, `HMS_FMT_OGG` e `HMS_FMT_WAV`, `hms_engine_play()` cria uma thread no EE (`CreateThread`, prioridade `44`, stack de `32 KB` em `s_audio_stack`) executando `audio_thread_entry()`.
- **Sincronização:** estado compartilhado `s_st` (`HmsStatus`) protegido por semáforo `s_sema` (`WaitSema`/`SignalSema`), com flags atômicas `s_stop_req`, `s_pause_req` e `s_seek_req_sec`.
- **Saída:** `audsrv_set_format()` + `audsrv_play_audio()` com volume escalado de `0..100` para `0..MAX_VOLUME`.
- **Analisador de espectro:** `update_spectrum_from_pcm()` calcula energia em **16 bandas** (`s_st.spectrum[16]`, normalizadas entre `0.0f` e `1.0f`), com decaimento suave (`*= 0.85f`) em `hms_engine_tick()` quando pausado ou parado.

---

## 5. Pipeline de Vídeo (AVI / MPEG) e Renderização GS

```text
  [Arquivo Local / SMB]
          │
          ▼
   HmsFile / HmsAviIo
     ├──► HMS_FMT_AVI  ──► SMS_GetContainerAVI() ──► MPEG4 / MSMPEG4V3 (IPU + CSC) ──► s_avi_rgba (PSMCT32 MB32)
     │                                            └──► Áudio MP3/MP2 (libmad) ou PCM16LE ──► audsrv_play_audio()
     │
     └──► HMS_FMT_MPEG_VIDEO ──► libmpeg (MPEG_Picture) ──► s_vid_frame (RGBA32 MB32)
                                                                    │
                                                                    ▼
                                                    hms_engine_draw_video(x, y, w, h)
                                                                    │
                                                                    ▼
                                                    gfx_mb32(frame, s_vid_w, s_vid_h, dx, dy, dw, dh)
```

### Detalhes de `hms_avi.c`
- **Resolução e Macroblocos:** calcula `mb_w = (w + 15) & ~15` e `mb_h = (h + 15) & ~15`, configurando `g_IPUCtx.m_TexFmt = GSPixelFormat_PSMCT32` antes de `SMS_CodecOpen()` e `vc->HWCtl(vc, SMS_HWC_Init)`.
- **Ring Buffers:** cada stream do container recebe um `SMS_RingBuffer` de `256 KB` (`pkt_mem[i]`) e a saída de vídeo usa `v_out_rb` (`4096` bytes).
- **Decodificação e sincronismo:** `hms_avi_step_video(p, dt, &s_avi_rgba, &el)` acumula `dt` frente a `1.0f / p->fps` (padrão `24.0f` se fora de `5..60` fps), lê pacotes via `ReadPacket()`, decodifica frames de vídeo (`SMS_CSCSync()`) e alimenta o áudio inline na mesma passagem (`audsrv_play_audio()`).
- **Renderização no GS:** `hms_engine_draw_video()` preserva a proporção original (`src_w` × `src_h`) centralizando dentro do retângulo destino `(x, y, w, h)` e envia os dados diretamente por `gfx_mb32()`.

---

## 6. Interface NULD e Comportamento Dinâmico ([hms.c](file:///c:/Projects/PS2_HUB/src/ui/hms.c))

A tela do HMS é dividida em duas colunas principais no layout NULD (`1280×720`):

- **Cabeçalho e Seletor de Dispositivos (`L1` / `R1`):** alterna entre `USB` (`mass:/`), `MC0` (`mc0:/`), `MC1` (`mc1:/`), `HDD` (`pfs0:/`) e `REDE` (`smb:/`). Quando em `smb:/`, aguarda conexão SMB2/SMB3 automática e atualiza a listagem via `hms_smb_list_cb()`.
- **Coluna Esquerda (Navegador):** exibe até `12` linhas visíveis (`HMS_VISIBLE_ROWS`) com limite de `256` itens (`HMS_MAX_ENTRIES`), filtrando diretórios, arquivos de mídia (`hms_is_media_file`) e playlists (`hms_is_playlist_file`).
- **Coluna Direita (Player Dinâmico):**
  - Quando `st.active && st.is_video`: exibe o título **"Player de Video"** (ou **"Player de Video (Pausado)"**) e renderiza o vídeo em tempo real no quadro `rx + 20, ry + 50, rw - 40, 308` via `hms_engine_draw_video()`, além de resolução e dica `START: Tela Cheia`.
  - Quando áudio ou ocioso: exibe **"Player de Audio"** (ou **"Pronto para Reproduzir"**), metadados (`title`, `artist`, `album`, taxa em Hz, canais, bitrate em kbps) e o gráfico de **16 barras** do espectro em tempo real.
- **Modo Tela Cheia (`START`):**
  - Para vídeo: desenha em tela cheia `(0, 0, GFX_W, GFX_H)`.
  - Para áudio: exibe visualizador em tela cheia com título, artista e barras de espectro ampliadas.
  - Barra OSD inferior temporizada (`3.5s` ou fixa enquanto pausado) com tempo decorrido/total e barra de progresso.

### Controles (DualShock 2)

| Botão | Modo Janela (Navegador + Mini-Player) | Modo Tela Cheia |
|---|---|---|
| **D-Pad ↑ / ↓** | Move seleção na lista (com auto-repeat) | Reexibe OSD (`3.5s`) |
| **D-Pad ← / →** | Seek `-10s` / `+10s` (somente áudio) | Seek `-10s` / `+10s` (somente áudio) + OSD |
| **✕ (Cross)** | Abre pasta / carrega `.m3u` / inicia mídia | Alterna Play / Pause |
| **□ (Square)** | Alterna Play / Pause | Alterna Play / Pause |
| **△ (Triangle)** | Sobe para diretório pai (`..`) | — |
| **○ (Circle)** | Sobe diretório pai ou volta para `SCREEN_UTILITIES` (parando o motor) | Sai da Tela Cheia |
| **L1 / R1** | Troca dispositivo (`USB`, `MC0`, `MC1`, `HDD`, `REDE`) | — |
| **L2 / R2** | Faixa anterior / próxima da playlist | Faixa anterior / próxima da playlist |
| **SELECT** | Alterna modo Repeat (`REP: ALL` / `REP: 1` / `REP: OFF`) | — |
| **START** | Entra em Tela Cheia (se ativo) | Sai da Tela Cheia |

---

## 7. Limitações Conhecidas (v1.0.41)

- **Seek em vídeo:** `hms_engine_seek_delta()` ignora requisições quando `s_st.is_video == 1` ([hms_engine.c](file:///c:/Projects/PS2_HUB/src/media/hms_engine.c#L1192-L1195)).
- **Áudio em AVI:** `SMS_CodecGetID()` reconhece `AC3` (`0x2000`), porém `hms_avi_step_video()` decodifica apenas áudio `PCM16LE` (`0x01`) e `MP3`/`MP2` (`0x55`/`0x50` via `libmad`).
- **Áudio em MPEG:** desde a 2.0, só MP2/MP3. Faixa AC3 de `.vob` fica sem som.
- **Legendas:** `SMS_DXSB_Decode()` em `hms_avi.c` é um stub (`return 0`), sem renderização de legendas embutidas/externas nesta versão.
