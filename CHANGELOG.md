# Changelog

Todas as alterações notáveis neste projeto serão documentadas neste arquivo.
O formato é baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.0.0/),
e este projeto adere ao [Versionamento Semântico](https://semver.org/lang/pt-BR/).

## [1.0.43] - 2026-12-02

### Adicionado
- **Tema Dragon Ball Z (`dragonballz`) e coleção de temas em `nuld/themes/`** (`dragonballz`, `crash_tropical`, `sly_midnight`, `spartan_red`, `black_neon`).
- **Visualização e HUD Dragon Ball Z:** tags inclinadas em paralelogramo (`SLUS`, `PS2`, `USB`/`SMB`, `480P`), card inclinado do Memory Card Virtual com leitura real de saves/KB via `vmc_fs`, aura dourada na capa selecionada, indicador `SEL XX / NN` e ticker inferior com bordas `#FFD60A`.
- **Ícones dos botões PlayStation (`theme_draw_ps_hint_icon`)** replicados de forma uniforme em todas as telas do HUB (`hub.c`, `games.c`, `emulators.c`, `filemanager.c`, `downloads.c`, `store.c`, `settings.c`, `utilities.c`, `hms.c`, `text_editor.c`).
- **Extração nativa de ícones 3D de saves (`save_icon.c`):** leitura de `icon.sys` e modelo 3D diretamente de VMCs (`mass:/`, `mass0:/`, `host:`) e Memory Cards físicos (`mc0:`, `mc1:`), exibidos no canto inferior esquerdo da capa nas vistas Carrossel, Grade e Lista.
- **Site de documentação em `site/` e deploy automático via GitHub Actions** (`.github/workflows/pages.yml` + `scripts/check_site.py`).

### Corrigido
- **Ícones 3D de save invisíveis na tela (`gfx.c`):** corrigido `gfx_mesh()` quando `mesh_z < 0` por limite de VRAM, mantendo renderização no `mesh_fb` com ordenação back-to-front.
- **Re-download repetido e lentidão nas capas (`covers_mgr.c`):** `covers_has_cover()` agora reconhece `.c16` existentes, o downloader usa chave `game_id|filename`, `covers_load_c16_dim()` prioriza o cache rápido `.c16` e `covers_find_file()` pula pastas inexistentes.
- **Legibilidade da vista em Lista no tema Dragon Ball Z (`games.c`):** caixas não selecionadas em laranja (`#C84E00`) e selecionada em azul (`#0E3B8C`) com borda `#FFD60A`.
- **Travamento ao abrir a Loja (`store.c`):** tela substituída por aviso *"EM DESENVOLVIMENTO"* sem chamadas bloqueantes, com retorno pelo botão `X` (ou `O`).

## [1.0.18] - 2026-11-27

### Adicionado
- **Mapeador Visual Interativo de Controles USB HID** (`SCREEN_WIZARD`):
  - Calibração automática de ruído de centro e repouso de eixos.
  - Mapeamento passo a passo guiado para os 20 botões e direcionais do DualShock 2.
  - Modo de teste ao vivo interativo com visualização vetorial em tempo real.
  - Gravação automática de perfis `.pad` em `PADS/` com recarga dinâmica no driver de controle USB.
  - Rodapé padronizado com atalhos PlayStation e cabeçalho perfeitamente alinhado com o layout NULD.
- **Tema Sly Cooper — Master Thief Edition**:
  - Nova paleta exclusiva noturna (azul Cooper, dourado furtivo e sombras urbanas).
  - Papel de parede temático de Paris com lua cheia e silhueta clássica de Sly Cooper.
  - Emblemas HUD e molduras neon com estabilidade nativa no Graphics Synthesizer.

### Corrigido
- **Correção de travamento no Graphics Synthesizer (PCSX2 e console real)**:
  - Eliminação de sobrecarga de primitivas de linha de tela inteira (`GS_PRIM_LINE` AA1) nas telas de Jogos e Configurações.
  - Desativação do modo curvado em temas com base `nuld`, prevenindo halos excessivos e retenção de estado de blend.
  - Otimização da renderização vetorial de cartões sem capa e barras de rodapé, mantendo 60 FPS sólidos.

## [1.0.0] - 2026-11-25

### Adicionado
- Divisão de compilação em dois modos: **Debug** (`debug/`) e **Release** (`Release/<VERSION>/`).
- Versionamento Semântico oficial (`VERSION`) e contador de build automático incremental em `debug/.build_number`.
- Sistema de proteção de Release que impede a sobrescrita acidental de releases já geradas.
- Geração automática de somas de verificação SHA-256 (`SHA256SUMS.txt`) e pacote ZIP pronto para cópia em pendrive USB (`ps2hub-<VERSION>.zip`).
- Exibição da versão na tela de Configurações / Sobre e na primeira linha do log de execução.
- Suporte a SMB2 / SMB3 moderno via `libsmb2` com leitura de cabeçalhos ISO9660 por blocos para extração de Game ID em rede.
- Suporte a controle remoto USB HID com mapeamento por arquivos `.pad`.
- Suporte a emuladores (SNES, Mega Drive, PS1 POPS) e interface NULD fluida a 60 FPS em 720p HD.

### Modificado
- Saída de desenvolvimento renomeada de `compilado/` para `debug/`.
- Todos os caminhos de busca HostFS e caminhos de assets atualizados para `debug/`.
