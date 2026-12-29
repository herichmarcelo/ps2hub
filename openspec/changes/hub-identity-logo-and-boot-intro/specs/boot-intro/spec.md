# Spec Delta

## Purpose

Define a tela de entrada do boot do PS2 HUB: mostra o logo e o que a varredura está achando em cada dispositivo,
sem deixar o boot mais lento.

## ADDED Requirements

### Requirement: Tela de entrada durante a varredura do boot
Logo depois que o vídeo e o tema estão prontos, o HUB SHALL mostrar uma tela de entrada com o logo H, o nome
"PS2 HUB", a versão e uma linha de estado, enquanto procura jogos e emuladores. A tela SHALL sumir assim que a
varredura termina, e o HUB SHALL seguir para a tela normal (Início ou o Assistente no primeiro boot).

#### Scenario: Boot com pendrive
- **WHEN** o HUB inicia com um pendrive que tem jogos em `DVD/`
- **THEN** a tela de entrada aparece com o logo e a contagem do USB sobe enquanto os jogos são achados

#### Scenario: Fim da varredura
- **WHEN** a varredura de jogos e a de emuladores terminam
- **THEN** a tela de entrada some e o HUB abre o Início sem esperar mais nada

### Requirement: Contagem por dispositivo ao vivo
A tela de entrada SHALL mostrar uma linha por dispositivo (USB, MX4SIO, MMCE, HD e SMB; PC só quando achar jogo
nele) com o número de jogos achados até aquele momento, o total, e o total de ROMs e de consoles dos emuladores.

#### Scenario: Sem jogos num dispositivo
- **WHEN** o pendrive USB não tem jogos
- **THEN** a linha do USB mostra 0

#### Scenario: Jogos aparecendo
- **WHEN** a varredura acha mais um jogo no USB
- **THEN** a linha do USB e o total sobem no quadro seguinte

### Requirement: Dispositivos que carregam depois do boot
HD, SMB e MX4SIO, que o HUB carrega depois do boot, SHALL aparecer como "depois" quando a configuração os usa e não
como zero; desligados na configuração, como "desligado". O MX4SIO SHALL aparecer como "ausente" se a última tentativa
não achou cartão, e o MMCE sem driver carregado também como "ausente".

#### Scenario: HD em modo automático
- **WHEN** o HD está em modo automático
- **THEN** a linha do HD diz "depois", em vez de mostrar 0

#### Scenario: SMB sem servidor
- **WHEN** o `launcher.ini` não tem servidor SMB
- **THEN** a linha do SMB diz "desligado"

### Requirement: A tela de entrada não atrasa o boot
A tela de entrada SHALL rodar só quando a varredura está esperando o disco ou o cartão, sem tempo mínimo na tela e
sem esperar animação. O log SHALL gravar o tempo da varredura e o tempo em que a tela ficou ligada, para comparar
com a versão sem tela.

#### Scenario: Medida no log
- **WHEN** o boot termina
- **THEN** o log tem uma linha com o tempo da varredura e o número de quadros que a tela de entrada desenhou

#### Scenario: Comparação com a versão anterior
- **WHEN** o mesmo pendrive é usado na versão com a tela e na versão sem a tela
- **THEN** o tempo de "Jogos: varredura" das duas fica na mesma faixa (diferença medida e anotada)
