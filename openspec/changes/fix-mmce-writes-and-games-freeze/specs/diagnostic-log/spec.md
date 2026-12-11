# Spec Delta

## Purpose

Mantém um registro em arquivo do que o PS2 HUB fez no console real, para que travamentos possam ser diagnosticados depois de reiniciar, mesmo quando o console trava sem fechar o arquivo.

## ADDED Requirements

### Requirement: Local do log
No console real, o log MUST ser gravado em `launcher.log` no pendrive USB (`mass0:/`) quando houver um. Sem pendrive, MUST ser gravado na pasta de onde o HUB foi iniciado, inclusive MMCE (`mmce0:`/`mmce1:`). O Memory Card fica de fora.

#### Scenario: Iniciado pelo MMCE sem pendrive
- **WHEN** o HUB é iniciado de `mmce0:/launcher.elf` e não há pendrive
- **THEN** o log é gravado em `mmce0:/launcher.log`

#### Scenario: Iniciado pelo Memory Card
- **WHEN** o HUB é iniciado de `mc0:` e não há pendrive
- **THEN** nenhum log é gravado em arquivo

### Requirement: Log sobrevive a travamento
Cada linha registrada MUST estar salva no dispositivo antes de a próxima ação do programa continuar, de modo que um travamento ou desligamento logo depois não apague as linhas anteriores.

#### Scenario: Console trava na tela de jogos
- **WHEN** o console trava ao entrar em "Meus Jogos" e o usuário desliga e liga de novo
- **THEN** o log da sessão que travou contém todas as linhas até a última etapa iniciada antes do travamento

### Requirement: Log da sessão anterior preservado
Ao iniciar, o HUB MUST preservar o log da sessão anterior como `launcher_prev.log` antes de começar um novo `launcher.log`.

#### Scenario: Reinício depois de travar
- **WHEN** o usuário liga o HUB de novo depois de um travamento
- **THEN** o log da sessão que travou está em `launcher_prev.log` e o novo log começa em `launcher.log`

### Requirement: Linhas grandes não se perdem
O log MUST continuar sendo gravado por inteiro depois de passar de 4 KB, em qualquer dispositivo.

#### Scenario: Log maior que 4 KB no MMCE
- **WHEN** a sessão gera mais de 4 KB de log no MMCE
- **THEN** o `launcher.log` no cartão SD contém todas as linhas, não só os primeiros 4 KB
