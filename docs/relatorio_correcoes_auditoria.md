# Relatório Técnico de Auditoria e Correções — PS2 HUB (v1.0.40)

Este documento detalha cada bug, problema de alinhamento/UI e não conformidade identificados na auditoria do código-fonte do **PS2 HUB**, explicando exatamente **o que foi corrigido**, **o que ganhamos com a implementação** e **o que perderíamos se o problema fosse mantido**.

---

## 1. Bugs Críticos e Funcionais

### 1.1. Loop de Reinicialização ao Procurar o Open PS2 Loader (`OPNPS2LD.ELF`)
- **Arquivo:** `src/games/neutrino.c` (`s_opl_search_paths[]`)
- **O que estava errado:** A tabela de busca do executável do OPL continha `"mc0:/BOOT/BOOT.ELF"` e `"mc1:/BOOT/BOOT.ELF"` como caminhos de fallback, além de repetir duas vezes `"hdd0:+OPL/APPS/OPNPS2LD.ELF"`.
- **O que foi feito:** Removidas as entradas `mc0:/BOOT/BOOT.ELF` e `mc1:/BOOT/BOOT.ELF` de `s_opl_search_paths[]` e eliminada a linha duplicada.
- **O que ganhamos:** Quando o usuário escolhe o motor OPL e não possui `OPNPS2LD.ELF`, o sistema exibe corretamente a mensagem de erro informando que o OPL não foi encontrado, sem executar por engano o stub de boot do próprio PS2 HUB (`mc0:/BOOT/BOOT.ELF`).
- **O que perderíamos se deixássemos:** Qualquer usuário com o stub IGR do PS2 HUB instalado no Memory Card cairia em um **loop infinito de reinicialização** ao tentar abrir um jogo via OPL sem o binário do OPL presente.

### 1.2. Mistura Incompatível de Descritores `open()` (newlib) e `fileXio*`
- **Arquivo:** `src/fs/filer_ops.c` (`copy_single_file()`)
- **O que estava errado:** Quando `fileXioOpen()` falhava e havia fallback para `open()` (descritor POSIX da libc/newlib), a função continuava chamando `fileXioLseek64()`, `fileXioRead()`, `fileXioWrite()`, `fileXioClose()` e `fileXioRemove()` sobre esse descritor.
- **O que foi feito:** Adicionadas flags `in_is_fio` e `out_is_fio` para rastrear a origem de cada descritor e despachar exatamente para a API correspondente (`fileXio*` ou `lseek`/`read`/`write`/`close`/`remove`).
- **O que ganhamos:** Cópias e movimentações de arquivos em dispositivos que dependem do fallback `open()` (como `host:` no PCSX2 ou drivers específicos) passam a funcionar de forma íntegra, sem corrupção silenciosa ou vazamento de descritores.
- **O que perderíamos se deixássemos:** Falhas intermitentes de leitura/escrita ao copiar arquivos entre mídias diferentes, arquivos de destino truncados/corrompidos e descritores de arquivo abertos indefinidamente no IOP/EE.

### 1.3. Vazamento de ~1,93 MB de Memória RAM ao Trocar de Tema
- **Arquivo:** `src/gfx/theme.c` (`theme_unload_bg_image()`, `theme_set_current_by_index()`)
- **O que estava errado:** Os buffers `s_theme_bg_img` (1280×720×2 ≈ **1,84 MB**) e `s_aurora_pic` (64×720×2 ≈ **90 KB**), alocados com `memalign()`, nunca eram liberados com `free()` quando o usuário trocava para um tema sem imagem de fundo ou sem Aurora. Além disso, `theme_scan()` sobrescrevia `s_themes[0..11]` caso existisse uma pasta homônima em `THEMES/`.
- **O que foi feito:** `theme_unload_bg_image()` agora libera `s_theme_bg_img` quando não há imagem; `theme_set_current_by_index()` libera `s_aurora_pic` quando o tema ativo não usa Aurora; e `theme_scan()` restaura `s_builtin_themes[0..11]` antes de re-escanear.
- **O que ganhamos:** Quase **2 MB de RAM** recuperados dinamicamente nos 32 MB totais do PS2, evitando `Out of Memory (OOM)` ao navegar por listas grandes de jogos, capas ou emuladores após testar temas visuais.
- **O que perderíamos se deixássemos:** Consumo permanente de RAM desperdiçada após abrir qualquer tema com imagem de fundo ou Aurora, aumentando o risco de travamentos e falhas de alocação em sessões longas.

### 1.4. Detecção Excessivamente Ampla do Tema Sly Cooper
- **Arquivo:** `src/gfx/theme.c` (`theme_is_sly_cooper()`)
- **O que estava errado:** A função retornava verdadeiro usando `strstr(name, "Sly")` e `strstr(key, "sly")`, capturando qualquer tema da comunidade que contivesse a substring `"sly"` (além de ser case-sensitive na chave).
- **O que foi feito:** Restringida a detecção por `strcasecmp()` apenas às chaves canônicas/toleradas do tema (`slycooper`, `slycopper`, `sly_cooper`, `sly-cooper`, `sly_copper`, `sly-copper`).
- **O que ganhamos:** Temas de terceiros com nomes parecidos não têm mais seus ícones, bordas, barra inferior e logo substituídos involuntariamente pelos assets do Sly Cooper.
- **O que perderíamos se deixássemos:** Quebra visual silenciosa para criadores de temas da comunidade que usassem a palavra "Sly" no nome ou pasta do tema.

### 1.5. Quebra de Títulos no Meio da Palavra e de Sequências UTF-8 na Loja
- **Arquivo:** `src/ui/store.c` (`store_draw()`)
- **O que estava errado:** O título dos cards da Loja era fatiado rigidamente em `%.14s` e `item->title + 14`, cortando palavras no meio e podendo partir um caractere multibyte UTF-8 ao meio.
- **O que foi feito:** Implementada quebra inteligente recuando até o último espaço disponível antes do limite e respeitando bytes de continuação UTF-8 (`(c & 0xC0) == 0x80`).
- **O que ganhamos:** Títulos legíveis nos cards da Loja e ausência de glifos corrompidos por corte de bytes UTF-8.
- **O que perderíamos se deixássemos:** Aparência amadora nos cards com palavras cortadas (`"Super Ninten" / "do"`) e caracteres inválidos em títulos acentuados.

---

## 2. Alinhamento, Layout Visual e Correções de UI

### 2.1. Relógio e Frequência no Cabeçalho Hardcoded (`"16:10:41"`)
- **Arquivos:** `src/ui/hub.c` e `src/ui/filemanager.c`
- **O que estava errado:** Ambos exibiam a string estática `"16:10:41   IOP: 36.8MHz"`.
- **O que foi feito:** Substituída por leitura real do relógio do sistema via `time(NULL)` e `localtime()`, formatando `HH:MM:SS   IOP: 36.8MHz` (com fallback seguro exibindo `v<APP_VERSION>` caso o RTC não esteja ajustado).
- **O que ganhamos:** Cabeçalho funcional com hora real do console/emulador.
- **O que perderíamos se deixássemos:** Relógio congelado permanentemente em `"16:10:41"`, passando impressão de interface inacabada ou travada.

### 2.2. Offset Mágico (`-18px`) no Logo do Sly Cooper
- **Arquivo:** `src/gfx/theme.c` (`theme_draw_sly_mask()`)
- **O que estava errado:** `float target_cy = (cy > 60.0f) ? (cy - 18.0f) : cy;` aplicava um deslocamento vertical arbitrário baseado no valor mágico `60.0f`.
- **O que foi feito:** Removido o offset mágico; o logo agora é centralizado exatamente na coordenada `(cx, cy)` recebida.
- **O que ganhamos:** Posicionamento previsível e consistente do emblema em todas as telas, alinhado ao centro geométrico do cabeçalho (`cy = 73.0f`).
- **O que perderíamos se deixássemos:** Desalinhamentos imprevisíveis sempre que `splash_mark()` fosse chamada em coordenadas Y diferentes.

### 2.3. Vazamento e Sobreposição de Textos nos Painéis
- **`src/ui/filemanager.c`:** Adicionado `gfx_scissor()` ao redor de `pane->current_path` para impedir que caminhos longos invadam o painel vizinho; mensagens de status do HDD foram ajustadas para caber dentro da largura útil do painel (~568 px).
- **`src/ui/settings.c`:** Aplicado `gfx_scissor()` na área de rótulo e descrição (`max_text_x = val_x - 28`) para que opções longas à direita nunca colidam com o texto à esquerda.
- **`src/ui/text_editor.c`:** O indicador `"SALVO"` / `"* MODIFICADO"` agora é centralizado dinamicamente com `gfx_text_width()` dentro da caixa de 136 px (antes `"SALVO"` ficava deslocado à esquerda).
- **`src/ui/games.c`:** A dica de re-escanear quando a lista está vazia agora usa o ícone real `UI_TRIANGLE_14` em vez de `"/\\"` em texto ASCII e é centralizada dinamicamente com `gfx_text_width()`.
- **O que ganhamos:** Interface limpa, sem texto vazando de caixas, sem sobreposição e com alinhamento preciso independentemente do idioma ou comprimento do texto.
- **O que perderíamos se deixássemos:** Textos atropelando valores à direita em Configurações, caminhos invadindo a coluna oposta no Gerenciador de Arquivos e botões visualmente desalinhados.

### 2.4. Assistente Inicial (`wizard.c`) Fora do Padrão de Temas e Bordas Quebradas
- **Arquivo:** `src/ui/wizard.c`
- **O que estava errado:** Ignorava completamente o sistema de temas (`NULD_BG`, `NULD_PANEL`, `NULD_EDGE` hardcoded), sobrepunha 4 linhas retas em cima de cantos arredondados `gfx_rrect(..., 8, ...)` (com 1 px fora do retângulo), e usava offsets fixos `-420` / `-460` para os valores à direita.
- **O que foi feito:** Migrado para as macros dinâmicas de tema (`BG`, `PANEL`, `EDGE`, `ROW`, `TEXT`, `LABEL`, `ACID`) e `splash_floor()`; bordas diferenciadas corretamente entre modo curvo (`theme_is_curved()`) e modo reto; valores alinhados dinamicamente à direita com `gfx_text_width()`.
- **O que ganhamos:** O Assistente Inicial respeita o tema ativo, tem bordas nítidas sem artefatos nos cantos e valores perfeitamente alinhados à direita.
- **O que perderíamos se deixássemos:** Tela de primeiro boot visualmente quebrada nos cantos dos cards e desconectada da identidade visual do tema escolhido.

---

## 3. Não Conformidades de Sistema, Build e Internacionalização

### 3.1. Tamanho dos Jogos Hardcoded (`2048 MB`) no Scanner
- **Arquivo:** `src/games/scan.c` (`scan_directory()`)
- **O que estava errado:** Toda ISO/ZSO recebia `size_mb = 2048` fixo.
- **O que foi feito:** Leitura do tamanho real via `stat()` com fallback `fileXioOpen()` + `fileXioLseek64()` (suportando ISOs maiores que 2 GB), convertendo para MB reais.
- **O que ganhamos:** Informação fiel do tamanho de cada jogo em disco.
- **O que perderíamos se deixássemos:** Todos os jogos exibindo sempre 2048 MB, mesmo jogos de 400 MB ou 4.3 GB.

### 3.2. Caminhos `debug/` Expostos em Builds Release
- **Arquivos:** `src/boot/boot.c`, `src/games/scan.c`, `src/games/neutrino.c`, `src/games/popstarter.c`, `src/games/emu_manager.c`, `src/input/usb_pad_mgr.c`, `src/util/i18n.c`
- **O que estava errado:** Buscavam caminhos `debug/` e `host:debug/` mesmo na compilação final (Release).
- **O que foi feito:** Todos esses caminhos foram isolados dentro de `#ifdef DEBUG_BUILD ... #endif`.
- **O que ganhamos:** Menos I/O desnecessário durante o boot e varredura no PS2 real em Release, além de separação limpa entre ambiente de desenvolvimento e distribuição final.
- **O que perderíamos se deixássemos:** Tentativas extras de abertura de pastas inexistentes em pendrives/HDDs de usuários finais, deixando o boot e o scan mais lentos.

### 3.3. Textos Hardcoded em Inglês/Português no Menu de Jogos e Falta de Chaves `i18n`
- **Arquivos:** `src/util/i18n.c` e `src/ui/games.c`
- **O que estava errado:** O card de VMC em `games.c` exibia `"Virtual memory card"` / `"CREATED ON FIRST PLAY (8 MB)"` hardcoded em inglês mesmo com o sistema em português, além de labels fixos no modal de PS1.
- **O que foi feito:** Adicionadas as chaves `games.vmc_title`, `games.vmc_sub`, `games.emu_save_title`, `games.rescan_hint`, `game_opt.ps1_runner`, `game_opt.ps1_status`, `game_opt.search_btn` em `i18n.c` (PT-BR e EN) e conectadas em `games.c`.
- **O que ganhamos:** Consistência linguística no card do jogo e suporte imediato à tradução dinâmica.
- **O que perderíamos se deixássemos:** Interface bilíngue improvisada ("Meus Jogos" misturado com "Virtual memory card / CREATED ON FIRST PLAY").

### 3.4. Warnings `-Waddress` na Macro `PUSH_CAND` e Log de Versão Desatualizado
- **Arquivos:** `src/games/covers_mgr.c` e `src/main.c`
- **O que estava errado:** `PUSH_CAND(str)` gerava 16 warnings `-Waddress` ao testar endereço de array local; `main.c` logava `"v1.2.0"` hardcoded em vez de `APP_VERSION`.
- **O que foi feito:** Introduzida variável local `const char *_s = (str);` na macro `PUSH_CAND` (zerando os 16 warnings) e corrigido `main.c` para usar `APP_VERSION`.
- **O que ganhamos:** Compilação limpa sem ruído de warnings em `covers_mgr.c` e logs consistentes com a versão real compilada (`1.0.40`).
- **O que perderíamos se deixássemos:** Logs enganosos relatando versão errada e warnings recorrentes mascarando problemas reais no build.

---

## 4. Limpeza de Código Morto, Arquivos Órfãos e Resíduos

- **O que foi removido:**
  - **Arquivos C/H órfãos** (fora do `Makefile`, que dependiam do antigo `gsKit.h` e não compilavam): `src/games/covers.c/.h`, `src/gfx/gs.c/.h`, `src/gfx/icons.c/.h`, `src/gfx/shapes.c/.h`, `src/gfx/text.c/.h`, `src/ui/apps.c`, `src/ui/home.c/.h`, `src/util/lru.c/.h`.
  - **Backups manuais:** `src/ui/hub.c.bak` e `src/ui/hub.c.bak2`.
  - **Pastas duplicadas de desenvolvimento na raiz:** `slycopper/` e `sly_cooper/`.
  - **Artefatos temporários de teste:** `scripts/test_*.png` e `tools/test_padfile`.
- **O que ganhamos:** Árvore de código-fonte enxuta, sem arquivos quebrados confundindo futuras manutenções ou ferramentas de análise estática.
- **O que perderíamos se deixássemos:** Acúmulo de código morto incompatível com o motor gráfico atual, risco de edição acidental em arquivos não compilados (como `home.c` ou `covers.c`) e repositório poluído.
