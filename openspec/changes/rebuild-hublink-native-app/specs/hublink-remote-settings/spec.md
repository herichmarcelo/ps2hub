# Spec: configurações do HUB pelo celular

## Purpose

Mudar pelo celular o tema, o idioma e a resolução do HUB, sem risco de deixar a TV sem imagem.

## ADDED Requirements

### Requirement: Tema e idioma
O app SHALL mostrar os temas instalados no HUB e os idiomas que ele tem, e SHALL aplicar a escolha no HUB, gravada no
`launcher.ini` como se fosse feita no controle.

#### Scenario: Trocar o tema
- **WHEN** o usuário escolhe outro tema no app
- **THEN** o HUB troca o tema na TV e o app mostra o tema novo como atual

### Requirement: Resolução com confirmação e volta automática
Uma resolução escolhida no app SHALL passar pela mesma confirmação "manter este modo?" que o HUB mostra na TV, com o
mesmo tempo de espera do HUB. Sem confirmação nesse tempo, o HUB MUST voltar ao modo anterior. Para gravar o modo
novo, o HUB usa o mesmo caminho do controle (`video_ok`).

#### Scenario: Imagem boa
- **WHEN** a TV mostra o modo novo e o usuário confirma no controle ou no botão "Manter" do app
- **THEN** o HUB grava o modo novo

#### Scenario: TV sem imagem
- **WHEN** ninguém confirma dentro do tempo
- **THEN** o HUB volta ao modo anterior e o app avisa "voltou para <modo anterior>"

### Requirement: Só com o celular pareado
As configurações MUST exigir o token de pareamento, como as outras rotas que mudam o HUB.

#### Scenario: Sem token
- **WHEN** um pedido de mudança chega sem token válido
- **THEN** o HUB recusa com 401 e não muda nada
