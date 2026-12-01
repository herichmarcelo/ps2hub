# Changelog

Todas as alterações notáveis neste projeto serão documentadas neste arquivo.
O formato é baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.0.0/),
e este projeto adere ao [Versionamento Semântico](https://semver.org/lang/pt-BR/).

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
