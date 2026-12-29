# Spec: biblioteca no HUB Link

## Purpose

Mostrar no celular todos os jogos que o HUB conhece, de todas as plataformas, com capas, e as conquistas de cada
um para consulta.

## ADDED Requirements

### Requirement: Jogos de todas as plataformas do HUB
O app SHALL listar os jogos de PS2, de PS1 (POPS e Ember) e de cada emulador que o HUB conhece (hoje SNES, Mega Drive
e WonderSwan, `src/games/emu_manager.c:57-112`), separados por plataforma, com a capa que o HUB usa. O PS1 SHALL ficar
dentro de Emuladores, como "PlayStation (POPS)", sem uma aba própria.

#### Scenario: Biblioteca aberta
- **WHEN** o celular pareado abre a biblioteca
- **THEN** vê as plataformas que têm jogos e, em cada uma, os jogos com capa ou com o desenho padrão

#### Scenario: Plataforma sem jogos
- **WHEN** um emulador não tem jogos
- **THEN** a plataforma não aparece

### Requirement: Conquistas de PS1 e dos emuladores só para consulta
Para jogos de PS1 e dos emuladores, o app SHALL mostrar a lista de conquistas do RetroAchievements e o progresso da
conta, e MUST NOT dizer que elas desbloqueiam no PS2.

#### Scenario: Jogo de SNES com conjunto
- **WHEN** o usuário abre um jogo de SNES que tem conjunto no RetroAchievements
- **THEN** vê as conquistas com a marca "só consulta: ainda não desbloqueiam no PS2"

#### Scenario: Jogo sem conjunto
- **WHEN** o RetroAchievements não reconhece o jogo
- **THEN** o app diz "sem conquistas no RetroAchievements" e não mostra erro

### Requirement: Abrir pelo celular
O app SHALL abrir qualquer jogo da biblioteca no PS2 pela rota que o HUB já tem para isso.

#### Scenario: Abrir jogo de PS1
- **WHEN** o usuário toca em Jogar num jogo de PS1
- **THEN** o HUB abre o jogo pelo mesmo motor que usaria com o controle

### Requirement: Jogos separados por mídia
O app SHALL agrupar os jogos pela mídia onde estão (MMCE, MX4SIO, USB, HD, SMB) e SHALL mostrar de cada um: nome, ID,
tamanho e capa. Uma mídia sem jogos ou ausente não aparece. Esses campos já vêm de `/api/jogos`
(`src/net/hublink_server.c:686-698`: `unidade`, `id`, `tamanho_mb`, `tem_capa`).

#### Scenario: Pendrive e MMCE com jogos
- **WHEN** o PS2 tem jogos no pendrive e no MMCE
- **THEN** o app mostra dois grupos, "USB" e "MMCE", cada um com os seus jogos

### Requirement: Lista vista com o PS2 desligado
O app SHALL guardar a última lista recebida e SHALL mostrá-la quando o PS2 não responder, com a marca
"visto em <data e hora>" do celular. Nessa lista guardada, as ações que precisam do PS2 (Jogar, apagar, renomear) MUST
ficar desligadas.

#### Scenario: PS2 desligado
- **WHEN** o app abre a biblioteca e o PS2 não responde
- **THEN** o app mostra a última lista com "visto em <data>" e o botão Jogar desligado

#### Scenario: PS2 volta
- **WHEN** o PS2 responde de novo
- **THEN** o app troca a lista guardada pela atual e tira a marca

### Requirement: Ícone de cada plataforma
Cada plataforma SHALL ter um ícone desenhado pelo próprio app nas abas e nos filtros. O app MUST NOT usar logos de
marcas de console nem baixar imagens sem o ok do usuário.

#### Scenario: Filtros de Emuladores
- **WHEN** o usuário abre a aba Emuladores
- **THEN** cada filtro mostra o ícone da plataforma ao lado do nome e da contagem

### Requirement: Capas guardadas no celular
Toda capa recebida do PS2 SHALL ficar guardada no disco do app e aparecer dali na hora nas próximas aberturas. O app
SHALL conferir cada capa guardada com o PS2 no máximo uma vez por abertura, em segundo plano, e trocar só se mudou.

#### Scenario: Segunda abertura do app
- **WHEN** o app abre de novo com o PS2 ligado
- **THEN** as capas já vistas aparecem sem esperar o PS2, e uma capa trocada no PS2 aparece nova depois da conferência

#### Scenario: Capa trocada pelo celular
- **WHEN** o usuário troca ou apaga uma capa pelo app
- **THEN** a cópia guardada daquela capa é descartada

### Requirement: Conquistas na biblioteca
Com a conta do RetroAchievements ligada, o card de cada jogo com conjunto SHALL mostrar o selo "RA x/y" (ganhas / total)
ou "RA" quando o progresso ainda não é conhecido, e a página do jogo SHALL mostrar a lista de conquistas direto, numa
seção abaixo do cartão de estatísticas, sem abrir outra tela.

#### Scenario: Jogo de PS2 com conjunto
- **WHEN** o usuário vê a biblioteca de PS2 com a conta entrada
- **THEN** os jogos com conjunto mostram o selo e a página do jogo mostra "x / y" com barra e a lista, ganhas primeiro

#### Scenario: Jogo sem conjunto
- **WHEN** o RetroAchievements não conhece o jogo
- **THEN** a seção mostra só a linha "Sem conquistas no RetroAchievements"

