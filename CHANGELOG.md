# Changelog

Todas as alterações notáveis neste projeto serão documentadas neste arquivo.
O formato é baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.0.0/),
e este projeto adere ao [Versionamento Semântico](https://semver.org/lang/pt-BR/).

## [1.0.77] - 2026-12-08

### Corrigido
- **Jogos no MMCE (SD2PSX / MemCard PRO 2):** ao iniciar o HUB pelo `mmce0:`, os jogos encontrados eram marcados como **HOST** (PCSX2) e os arquivos eram procurados em `host:`, que não existe no console. Agora são **MMCE**, iniciados no Neutrino com `-bsd=mmce -dvd=mmce:...` (sem `-bsdfs`, conforme o README do Neutrino).
- **Assistente inicial em 480i/576i:** nome e valor de cada opção ficavam sobrepostos; agora o valor fica na linha de baixo. Rodapé com os ícones de botões PlayStation, como nas outras telas.
- **Assistente: "mmce0: ausente":** a mensagem escondia o motivo real da falha ao gravar `BOOT/BOOT.ELF`; agora mostra o erro verdadeiro e registra no log.
- **Gerenciador de Arquivos:** nova aba **MMCE** (antes o MMCE só aparecia em DEVS). Em telas estreitas as abas usam nomes curtos (MC0, MC1, USB, MX4, SMB, HDD, DEV, MMC) para não sobrepor.

### Adicionado
- **Log no console real:** o HUB grava `mass0:/launcher.log` no pendrive (ou na pasta do launcher, exceto Memory Card). O log do boot anterior fica em `launcher_prev.log`, para diagnosticar travamentos depois de reiniciar. Registra o dispositivo de boot, a entrada em Meus Jogos (rede, capas, SMB) e cada jogo selecionado.

## [1.0.76] - 2026-12-07

### Adicionado
- **Ajustar Tela (Configurações → Geral → Ajustar Tela):** corrige imagem cortada, grande demais ou deslocada pela TV/conversor (overscan), principalmente em **720p**. D-Pad move a imagem, L1/R1 mudam o tamanho (80% a 100%), Triângulo volta ao padrão, ✕ salva. O ajuste é salvo **para cada modo de vídeo** no `launcher.ini` (`screen_adj_<modo>=x,y,tamanho`) e aplicado já no boot. Quatro bordas amarelas mostram o limite da área visível. Em **720p** a posição é movida no próprio sinal de vídeo (registro `DISPLAY` DX/DY do GS), porque a calibração de fábrica (DX=300, DY=27) foi feita num SCPH-75001 com adaptador HDMI e outros consoles/adaptadores (ex.: SCPH-90001) deslocam a imagem.

### Corrigido
- **Modo seguro SELECT no boot (`main.c`, `pad.c`):** o controle era lido antes de ficar pronto (`padGetState` ainda não `STABLE`), então o atalho nunca funcionava. Agora espera o controle (até 1 s) e força **Auto (480i/576i)**, gravando o modo seguro no `launcher.ini`.
- **Rede de segurança de vídeo (`app.c`, `settings.c`):** a confirmação automática após 2 s não detectava tela preta (o programa continua rodando). Agora, em modos HD/VGA (no boot e ao trocar em Configurações), aparece um aviso pedindo **START ou ✕ para manter**; sem confirmação em **30 s** (tempo para adaptadores HDMI sincronizarem), volta sozinho para **Auto (480i/576i)** na mesma sessão.
- **`launcher.ini` lido de um lugar e gravado em outro (`ini.c`):** `ini_save()` grava no mesmo arquivo de onde a configuração foi lida (boot por `mc1:`, `hdd0:` ou `mass:/SYS-CONF` perdiam as alterações). Linha do ini ampliada para 512 caracteres.
- **Telas fora do lugar em 480i/576i (`utilities.c`, `popstarter.c`, `neutrino.c`, `emu_manager.c`, `opl_smb.c`):** modais e telas de inicialização usavam 1280×720 fixo; agora centralizam e limitam o tamanho pela resolução real.
- **Saída de vídeo do console (`gfx.c`):** a troca automática YPbPr/RGB feita para a UI é desfeita antes de iniciar jogos/apps (`gfx_shutdown`), evitando imagem verde/roxa em cabo RGB/SCART.
- **MX4SIO (`irx_loader.c`):** identificação pelo nome do driver BDM (`sdc`) em vez de "unidade nova", que confundia pendrive USB montado com atraso; driver que não fica residente não é recarregado a cada chamada.
- **Reset do IOP (`irx_loader.c`):** falhas de `sio2man`/`mcman`/`mcserv`/`padman` são registradas; se o `sio2man` embutido falhar, usa `rom0:XSIO2MAN/XMCMAN/XMCSERV/XPADMAN`.
- **`BOOT/BOOT.ELF` (`boot.c`):** removidos os caminhos `hdd0:` (o BOOT.ELF não carrega drivers de HDD e o formato do caminho era inválido).
- **Ícones de save (`ini.c`):** a URL de exemplo `SEU_USUARIO` (que sempre falhava) foi removida; o download fica inativo até `save_icons_url` ser configurado.

### Observação
- As versões 1.0.57 a 1.0.75 não foram registradas aqui; as mudanças de vídeo e fontes dessas versões estão em `RELATORIO-*.md`.

## [1.0.56] - 2026-12-07

### Adicionado
- **Suporte completo a MX4SIO e MMCE (SD2PSXTD / MemCard PRO 2):**
  - Reset limpo de IOP em hardware real (`SifIopReset`) com módulos `ps2sdk` (`sio2man.irx` / `freesio2`, `mcman.irx`, `mcserv.irx`, `padman.irx`), garantindo compatibilidade de `mx4sio_bd.irx` e `mmceman.irx` inclusive no **SCPH-90001**.
  - Embutido `mmceman_irx` com detecção de conflito mútuo de barramento SIO2 entre `mx4sio_bd` e `mmceman`, além de carregamento automático no boot quando iniciado via `mmce0:`/`mmce1:`.
  - Detecção dinâmica de unidade `mass0:`..`mass3:` para MX4SIO em `irx_loader.c`, `scan.c`, `neutrino.c` e `vmc.c` (gerando `-bsd=mx4sio`, `-dvd=mx4sio:...` e `-mc0=mx4sio:...` mesmo quando o MX4SIO monta em `mass0:` sem USB conectado).
- **Gerenciador de Arquivos (`filer.c`, `filemanager.c`):**
  - Nova aba dinâmica **`DEVS`** (`devs:/`) no estilo wLaunchELF/LaunchStation listando `mc0:/`, `mc1:/`, unidades `massN:/` montadas (rotulando o MX4SIO como `MX4SIO:/`), `mmce0:/`, `mmce1:/`, `smb:/`, `hdd0:/` e `host:/`, além das abas dedicadas `USB` e `MX4SIO`.
- **Inicializador `BOOT/BOOT.ELF` (`boot.c`) e Assistente (`wizard.c`, `boot_installer.c`):**
  - `BOOT/BOOT.ELF` agora reseta o IOP em hardware real, embute `freesio2` + `mx4sio_bd` + `mmceman` e busca `launcher.elf` em duas fases no SIO2 cobrindo **USB (`mass0:`..`mass2:`), MX4SIO, MMCE (`mmce0:`/`mmce1:`), Memory Card (`mc0:`/`mc1:`), HDD (`hdd0:`) e `host:`**.
  - Assistente inicial (`wizard.c`) com **pré-visualização de vídeo em tempo real** ao trocar a resolução, modo `576i PAL`, atalho de emergência `SELECT` para retornar a `480i` e instalação de `BOOT/BOOT.ELF` em `mc0:`, `mc1:`, `mass0:`, `mass1:`, `mmce0:` e `mmce1:`.
- **Modos de Vídeo e Compatibilidade AV/YPbPr (`gfx.c`, `settings.c`, `ini.c`, `main.c`):**
  - Padrão de boot seguro em `480i Nativo (NTSC)` (compatível com adaptadores AV-to-HDMI e CRTs), troca ao vivo entre `720p`, `1080i`, `480p`, `480i` e `576i`, configuração automática de `osd.videoOutput = 1` (YPbPr) para modos HD/progressivos e atalho `SELECT` no boot para forçar `480i`.

### Corrigido
- **Travamento no boot do SCPH-90001:** carga do `mx4sio_bd.irx` movida para após a inicialização do vídeo (`gfx_init_mode`) e sobre `sio2man.irx` (`freesio2`) em vez de `rom0:SIO2MAN`.
- **Reprodução OGG e playlists M3U no HMS Player (`1.0.50`):** removidos símbolos `.globl` conflitantes da libc em `SMS_Utils.S` e integrado `SMS_OGG.c` nativo em `hms_engine.c`.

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
