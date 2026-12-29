# Spec: motor de conquistas do HUB Link

## Purpose

Motor de conquistas próprio do app HUB Link. Ele conversa com o agente do PS2 e com o RetroAchievements sem
programa nem página de terceiros dentro do app.

## ADDED Requirements

### Requirement: Compatível com o agente do PS2 do pacote
O app SHALL responder ao agente `raagent.irx` do pacote no protocolo UDP da porta 18194 descrito em
`HUB APK/xerabora/protocol/PROTOCOL.md`: descoberta, identificação do jogo, entrega da lista de endereços em pedaços,
fotos da memória, aviso de desbloqueio e reinício. O lado do PS2 MUST continuar sem mudança.

#### Scenario: Jogo com conjunto de conquistas
- **WHEN** o PS2 abre um jogo com conquistas ligadas e o app está logado e na mesma rede
- **THEN** o app identifica o jogo pelo hash, entrega a lista de endereços e passa a receber as fotos da memória

#### Scenario: Agente de versão desconhecida
- **WHEN** chega um pacote com marca ou versão que o app não conhece
- **THEN** o app ignora o pacote, escreve no registro do app e não fecha

### Requirement: Avaliação e desbloqueio pelo rcheevos
O app SHALL avaliar as conquistas com a biblioteca rcheevos e SHALL registrar cada desbloqueio no RetroAchievements
pela API web, em modo softcore.

#### Scenario: Conquista alcançada
- **WHEN** as fotos da memória cumprem as condições de uma conquista
- **THEN** o app registra o desbloqueio na conta, mostra o aviso no celular e manda o aviso ao PS2 (RAU1)

#### Scenario: Sem internet no meio da partida
- **WHEN** o registro do desbloqueio falha por falta de internet
- **THEN** o app guarda o desbloqueio e tenta de novo depois, sem perder o desbloqueio

### Requirement: Sem nome nem visual de terceiros
O app MUST NOT abrir página, tela ou programa do xeRAbora, e MUST NOT mostrar o nome dele fora da tela "Licenças".
O visual SHALL ser o tema próprio do app.

#### Scenario: Aba Conquistas
- **WHEN** o usuário abre a aba Conquistas
- **THEN** ele vê só telas do próprio app; nenhuma página da web local abre

#### Scenario: Tela de licenças
- **WHEN** o usuário abre "Licenças"
- **THEN** ele vê o aviso MIT do rcheevos e do xeRAbora (o protocolo e trechos portados) e as licenças das outras peças

### Requirement: O PS2 funciona sem o celular
Sem o app, o HUB e os jogos MUST abrir normalmente. Só as conquistas da partida ficam desligadas.

#### Scenario: Celular desligado
- **WHEN** as conquistas estão ligadas no HUB e o app não responde
- **THEN** o jogo abre sem conquistas e o HUB mostra o aviso que já mostra hoje

### Requirement: Funciona com a tela do celular apagada
O motor SHALL continuar recebendo as fotos e registrando desbloqueios com a tela do celular apagada durante a partida.

#### Scenario: Tela apagada durante a partida
- **WHEN** a tela do celular apaga durante a partida
- **THEN** os desbloqueios dessa partida chegam à conta e o aviso aparece quando a tela volta

### Requirement: Aba Conquistas com a conta, o jogo ao vivo e os recentes
A aba Conquistas SHALL ter a conta do RetroAchievements (entrar e sair), o estado do núcleo (ligar e desligar), o jogo
ao vivo e os desbloqueios recentes, no visual do app. A lista de jogos com conquistas MUST NOT ficar nessa aba: ela fica
na biblioteca.

#### Scenario: Sem jogo rodando
- **WHEN** o usuário abre a aba sem jogo no PS2
- **THEN** vê a conta, o núcleo e os desbloqueios recentes; nenhuma lista de jogos

### Requirement: Núcleo próprio como padrão
O núcleo próprio SHALL ser o motor padrão. O xeRAbora MAY ficar só como reserva na opção escondida até os testes no
console, e mesmo ligado MUST NOT mostrar a página dele.

#### Scenario: App instalado do zero
- **WHEN** o usuário liga o cliente pela primeira vez
- **THEN** quem roda é o núcleo próprio

