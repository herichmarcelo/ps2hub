# Relatório Técnico — Qualidade de Vídeo do PS2 no PS2 HUB

> **Atualização (v1.0.76):** a partir da v1.0.71 o desenho passou a ser feito em pixels reais da saída (`gfx_w()`/`gfx_h()` = `out_w × out_h`), sem a escala virtual `1280×720` via `xyz16()` descrita abaixo. A rede de segurança de boot também mudou: veja `CHANGELOG.md` (1.0.76).


## Contexto Identificado
- **O que é o "hub":** **PS2 HUB** (`c:\Projects\PS2_HUB`), frontend homebrew nativo em C (`ps2sdk`) para PlayStation 2 com motor gráfico próprio via Graphics Synthesizer (`GS`) em [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c) e suporte a **GSM** por jogo/global via **Neutrino** em [src/games/gsm.c](file:///c:/Projects/PS2_HUB/src/games/gsm.c).
- **Região/padrão do PS2:** Detectado automaticamente em runtime via `graph_get_region()` (`GRAPH_MODE_NTSC` 60 Hz / `GRAPH_MODE_PAL` 50 Hz); padrão histórico do repositório em NTSC 60 Hz (`480i`).
- **Modelo do conversor Componente→HDMI:** *Não identificado no repositório/logs (hardware externo).*
- **Tela final (TV/monitor e resolução nativa):** *Não identificado no repositório/logs (hardware externo).*

---

## 1. Diagnóstico

### Causa provável da definição ruim (borrada e/ou tremida)
A degradação visual decorre da combinação de **dois fatores**:

1. **Gargalo de hardware no conversor Componente→HDMI genérico (causa principal em jogos e vídeo 480i/576i):**
   - A maioria dos jogos de PS2 sai em **480i (NTSC)** ou **576i (PAL)** entrelaçado.
   - Conversores Componente→HDMI baratos costumam aplicar desentrelaçamento simples (**bob** ou **blend**) e escalonamento bilinear genérico. O método *bob* gera tremor vertical constante (*flicker*), enquanto *blend* e interpolação barata geram borrão e perda de nitidez.
   - Além disso, o PS2 precisa estar configurado no menu de sistema (OSDSYS) para saída **YPbPr** (em vez de RGB) para que modos progressivos (`480p`) e HD (`720p`/`1080i`) funcionem corretamente. *(Nota técnica: o cabo Componente YPbPr **consegue** transportar sinal 240p no PS2/PS1, porém a maioria dos conversores HDMI baratos e TVs modernas rejeita 240p ou o interpreta erroneamente como 480i, gerando artefatos.)*

2. **Escalonamento ausente na UI do PS2 HUB antes da versão 1.0.66 (causa de layout desproporcional em SD):**
   - Em [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c), a UI foi desenhada para `1280×720`, mas até a v1.0.65 `gfx_w()`/`gfx_h()` retornavam `640×448` (`480i`) ou `640×512` (`576i`) com `xyz16()` desenhando 1:1 sem escalonamento virtual, fazendo ícones e fontes ficarem desproporcionais em SD.
   - Quando a saída da UI está em `480i`/`576i` e passa por um conversor genérico, além da resolução menor do framebuffer de saída (`640×448`), o conversor ainda aplica bob/blend e upscale ruim por cima.

---

## 2. O que foi mapeado e mudado

### Arquivos do pipeline de vídeo mapeados
- [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c): modos do GS (`set_mode_ex`, `ensure_ypbpr_for_hd`, `gfx_init_mode`, `gfx_set_video_mode`), coordenadas `xyz16()` e recorte `gfx_scissor()`.
- [src/util/ini.c](file:///c:/Projects/PS2_HUB/src/util/ini.c): padrão e leitura de `video_mode=` em `launcher.ini` e `gsm_global`.
- [src/ui/settings.c](file:///c:/Projects/PS2_HUB/src/ui/settings.c) e [src/ui/wizard.c](file:///c:/Projects/PS2_HUB/src/ui/wizard.c): seleção interativa de modo de vídeo.
- [src/games/gsm.c](file:///c:/Projects/PS2_HUB/src/games/gsm.c): seleção de modo GSM (`fp1`, `fp2` = 480p/576p, `1080ix1/x2/x3`) para jogos via Neutrino.

### Alterações aplicadas (ANTES → DEPOIS)

| Arquivo | ANTES | DEPOIS (v1.0.66) | Motivo |
|---|---|---|---|
| [src/gfx/gfx.c](file:///c:/Projects/PS2_HUB/src/gfx/gfx.c) | `gfx_w()`/`gfx_h()` retornavam `out_w`/`out_h` (`640×448` em 480i) e `xyz16()`/`gfx_scissor()` desenhavam 1:1 sem escala. Modos `0..5`. | `gfx_w()`/`gfx_h()` mantêm espaço virtual `1280×720`; `xyz16()` e `gfx_scissor()` escalonam proporcionalmente para `out_w × out_h`. Adicionado modo `6` (`Auto`: NTSC `480i` / PAL `576i` via `graph_get_region()`). `ensure_ypbpr_for_hd()` força OSD YPbPr em modos progressivos/HD. | Preserva a proporção `16:9` e o layout original da UI em qualquer resolução SD/ED/HD sem distorção. |
| [src/ui/settings.c](file:///c:/Projects/PS2_HUB/src/ui/settings.c) | Lista com 6 modos (`0..5`). | Adicionada opção `Auto (NTSC/PAL - Proporcao 16:9)` (`val_count = 7`, padrão `6`). | Permite alternar ao vivo entre `Auto`, `720p`, `1080i`, `480p`, `480i`, `576i`, `576p`. |
| [src/ui/wizard.c](file:///c:/Projects/PS2_HUB/src/ui/wizard.c) | Lista com 6 modos (`0..5`). | Adicionada opção `Auto (NTSC/PAL - Proporcao 16:9)` (`VIDEO_COUNT = 7`). | Mantém consistência com as Configurações e o atalho `SELECT` para `480i`. |
| [src/util/ini.c](file:///c:/Projects/PS2_HUB/src/util/ini.c) | Padrão `video_mode = 3` (`480i`), sem suporte ao modo `6`. | Padrão `video_mode = 6` (`Auto`). Na carga do `.ini`, modos HD ficam desabilitados por padrão no boot (usa `3`, `4` ou `6`), evitando tela preta em cabos/conversores incompatíveis. | Evita boot em tela preta no primeiro uso e garante proporção correta automaticamente. |

---

## 3. Como reverter

Para voltar exatamente ao estado anterior no repositório Git:
```powershell
git checkout -- src/gfx/gfx.c src/ui/settings.c src/ui/wizard.c src/util/ini.c VERSION
```
Ou, para usar o binário anterior já empacotado, copie os arquivos de `Release/1.0.63/` em vez de `Release/1.0.66/`.

---

## 4. Resultado dos testes

- **Compilação (verificado):** `.\scripts\build.ps1 release` executado com sucesso (código de saída `0`), gerando [Release/1.0.66/launcher.elf](file:///c:/Projects/PS2_HUB/Release/1.0.66/launcher.elf), [Release/1.0.66/BOOT/BOOT.ELF](file:///c:/Projects/PS2_HUB/Release/1.0.66/BOOT/BOOT.ELF) e [Release/1.0.66/ps2hub-1.0.66.zip](file:///c:/Projects/PS2_HUB/Release/1.0.66/ps2hub-1.0.66.zip).
- **Qualidade visual em hardware real PS2 + conversor Componente→HDMI (não verificado):** não há console PS2, conversor ou placa de captura conectados a este ambiente para captura de tela ou medição de nitidez/latência antes e depois.
- **O que melhora de fato na v1.0.66:**
  - Na **UI do PS2 HUB**: estabilidade de layout e proporção `16:9` preservada em `480i`/`576i` (fim dos ícones gigantes). Se o conversor aceitar `720p` via **Configurações → Resolução de Vídeo → 720p HD** (com PS2 em **YPbPr**), a UI passa a rodar em `1280×720` nativo sem passar pelo desentrelaçador do conversor.
  - Nos **jogos**: uma saída `720p` vinda de `480i` **não cria resolução real extra**; o ganho possível por software é forçar **480p (`fp2`)** via **GSM** (no Neutrino) em jogos compatíveis, evitando o desentrelaçamento `480i` do conversor.

---

## 5. Limitações (o que não se resolve por software)

1. **Desentrelaçamento do conversor:** o PS2 não possui desentrelaçador *motion-adaptive* por hardware. Em jogos `480i`/`576i` que não aceitam `480p` via GSM, a nitidez e a ausência de tremor dependem integralmente da qualidade do desentrelaçador do conversor externo.
2. **Upscaling de `480i` para `720p`:** escalonar `480i` para `720p` não adiciona detalhes reais — apenas reduz tremor e melhora a estabilidade se feito com *motion-adaptive deinterlacing* adequado.
3. **Jogos PAL:** em títulos PAL, o modo progressivo padrão é **480p** (não `576p`), e muitos jogos PAL removeram a opção progressiva presente nas versões NTSC.
4. **Cabo e configuração do PS2:** cabos Componente genéricos sem blindagem causam fantasmas e sangramento de cor; o PS2 precisa estar em **YPbPr** (não RGB) nas configurações do sistema.

---

## 6. Referências

- **RetroRGB — Motion Adaptive Deinterlacing, Bob vs. Weave, RetroTINK-5X, GBS-Control, OSSC e cabos Componente PS2:**
  - RetroTINK / Motion-Adaptive Deinterlacing: https://www.retrotink.com/
  - Discussões técnicas e comparações RetroRGB / comunidade (OSSC vs. GBS-C vs. RetroTINK-5X, cabos HD RetroVision e conversores baratos):
    - https://www.retrorgb.com/playstation2.html
    - https://www.retrorgb.com/upscalers.html
- **ConsoleMods Wiki / PS2 Alternative Display Modes (YPbPr, 480p, 1080i, GSM, PAL 480p, Triângulo + Cruz):**
  - https://consolemods.org/wiki/PS2:Games_with_Alternative_Display_Modes
- **Comparação RetroTINK-2X Pro vs. Framemeister XRGB-Mini (480i, bob vs. motion-adaptive, integer vs. interpolated scaling):**
  - https://www.firebrandx.com/framemeisterprofiles.html
  - https://junkerhq.net/xrgb/index.php?title=XRGB-mini_Framemeister

---

## 7. Próximos passos recomendados (ordenados por custo)

1. **Custo R\$ 0 — Ajustes de configuração atuais:**
   - Confirme no menu original do PS2 (OSDSYS) que **Component Video Out** está em **Y Cb/Pb Cr/Pr** (YPbPr).
   - No PS2 HUB (`v1.0.66`), teste em **Configurações → Resolução de Vídeo** se o seu conversor aceita **720p HD** ou **480p** sem tela preta (para a UI).
   - Nos jogos, teste ativar **GSM → 480p (`fp2`)** no menu de Triângulo do jogo (ou segurar **△ + ✕** no logo do PS2 nos jogos com suporte nativo a 480p) para evitar que o conversor receba `480i`.
2. **Baixo custo — GBS-Control (GBS-C):**
   - Melhor custo-benefício para PS2: possui **desentrelaçamento adaptativo ao movimento (motion-adaptive)** real para `480i`/`576i`, baixíssima latência, aceita `240p`/`480i`/`480p` sem quedas longas de sinal e faz upscale limpo para `720p`/`1080p`.
3. **Custo intermediário — RetroTINK-2X Pro:**
   - *Line-doubler* sem lag (`480i → 480p` via **bob**), ideal para `240p` e plug-and-play, mas mantém o tremor característico de *bob* em `480i` e depende da TV para escalar `480p → 720p/1080p`.
4. **Custo intermediário/alto — OSSC (Open Source Scan Converter):**
   - Excelente nitidez para `240p`/`480p` com multiplicação inteira, porém **não possui desentrelaçamento adaptativo ao movimento** (apenas *bob* em `480i`/`576i`), não sendo o ideal para bibliotecas predominantemente `480i` como a do PS2.
5. **Alto custo — RetroTINK-5X Pro (ou Framemeister XRGB-Mini usado):**
   - Referência para PS2: desentrelaçamento *motion-adaptive* dedicado por FPGA para `480i`/`576i` com baixa latência, controle fino de escala/aspecto `4:3`/`16:9` e saída limpa em `720p`/`1080p`/`1440p`. Se usar cabos Componente genéricos com ruído/fantasmas, recomenda-se também trocar por cabo blindado (**HD RetroVision** ou original Sony).
