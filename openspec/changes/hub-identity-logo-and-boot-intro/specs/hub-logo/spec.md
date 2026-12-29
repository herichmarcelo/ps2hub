# Spec Delta

## Purpose

Define o símbolo próprio do PS2 HUB (o "H" no octógono) e como ele aparece nas telas, seguindo as cores do tema
ativo em qualquer modo de vídeo.

## ADDED Requirements

### Requirement: Logo H no lugar do logo do NULD
O HUB SHALL mostrar o logo H do HUB em todo lugar onde antes mostrava o "Ø" do NULD: os cabeçalhos de Início,
Meus Jogos, Emuladores, Configurações, Loja, Downloads, Mídia e HUB Link, e a tela de entrada do boot. O logo
SHALL ter: um H com a barra do meio cortada na diagonal, um octógono interno fino, um octógono externo em quatro
pedaços (um em cada canto), quatro miras nos pontos cardeais e quatro cantoneiras finas nos cantos.

#### Scenario: Cabeçalho do Início
- **WHEN** o HUB abre a tela Início em qualquer tema que não seja o Sly Cooper
- **THEN** o cabeçalho mostra o logo H ao lado do título "PS2 HUB" e não mostra mais o círculo cortado

#### Scenario: Tema Sly Cooper
- **WHEN** o tema ativo é o Sly Cooper
- **THEN** o cabeçalho continua mostrando a máscara do Sly, como antes

### Requirement: Logo segue as cores do tema
As partes claras do logo (H, octógono externo, cantoneiras) SHALL usar a cor de texto do tema ativo e as partes de
destaque (octógono interno, miras) SHALL usar a cor de destaque do tema ativo. Trocar de tema SHALL mudar as cores
do logo no mesmo quadro, sem reiniciar.

#### Scenario: Troca de tema
- **WHEN** o usuário troca o tema em Configurações
- **THEN** o logo do cabeçalho passa a usar o texto e o destaque do tema novo

#### Scenario: Tema da pasta THEMES
- **WHEN** um tema de `THEMES/<nome>/theme.ini` define `texto` e `acento`
- **THEN** o logo usa essas duas cores, sem nenhuma chave nova no `theme.ini`

### Requirement: Logo nítido em todos os modos de vídeo
O logo SHALL ser desenhado em vetor, na escala da tela, em 720p, 1080i, 480p e nos modos SD, sem imagem nova no
pacote. Linhas finas SHALL ter pelo menos 1 ponto de espessura para não sumir no cabeçalho pequeno.

#### Scenario: Cabeçalho compacto em SD
- **WHEN** o HUB está em 480i e mostra o cabeçalho compacto
- **THEN** o logo aparece inteiro, com H, octógonos, miras e cantoneiras visíveis
