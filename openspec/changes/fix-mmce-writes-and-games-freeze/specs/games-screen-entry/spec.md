# Spec Delta

## Purpose

Define como o PS2 HUB entra na tela "Meus Jogos" no console real sem travar quando usa dispositivos do barramento SIO2 (MMCE, MX4SIO e Memory Card), e como diagnosticar um travamento.

## ADDED Requirements

### Requirement: Entrar em Meus Jogos sem travar com MMCE
Com o HUB iniciado pelo MMCE, entrar em "Meus Jogos" MUST mostrar a lista de jogos e responder ao controle, sem travar o console.

#### Scenario: SCPH-90001 iniciado pelo MMCE
- **WHEN** o usuário entra em "Meus Jogos" num SCPH-90001 com o HUB iniciado de `mmce0:`
- **THEN** a tela de jogos aparece, lista os jogos de `mmce0:/DVD` e `mmce0:/CD`, e o controle continua funcionando

### Requirement: Memory Card não é lido no slot do MMCE
Tarefas em segundo plano (ícones de save, capas) MUST NOT acessar como Memory Card (`mcN:`) o slot que está em uso pelo MMCE (`mmceN:`).

#### Scenario: Ícone de save com MMCE no slot 1
- **WHEN** o MMCE está ativo em `mmce0:` e o usuário seleciona um jogo
- **THEN** a busca de ícone de save não lê `mc0:` e continua usando as outras fontes de ícones

### Requirement: Um acesso por vez ao SIO2
MMCE, MX4SIO e Memory Card MUST ser acessados por uma tarefa de cada vez. A varredura de jogos e as tarefas em segundo plano MUST NOT usar o barramento SIO2 ao mesmo tempo.

#### Scenario: Varredura e ícones ao mesmo tempo
- **WHEN** a varredura de jogos está lendo o MMCE e a tarefa de ícones de save quer ler um dispositivo SIO2
- **THEN** a tarefa de ícones espera a varredura terminar o acesso antes de começar o seu

### Requirement: Etapas da entrada registradas no log
Cada etapa da entrada em "Meus Jogos" (rede, varredura de jogos, capas, SMB, ícones) MUST registrar no log uma linha de início e uma de fim.

#### Scenario: Travamento numa etapa
- **WHEN** o console trava durante uma etapa
- **THEN** o log termina com a linha de início dessa etapa, sem a linha de fim correspondente

### Requirement: Modo de diagnóstico com L1
Segurar L1 ao entrar em "Meus Jogos" MUST pular rede, capas, SMB e ícones de save nessa entrada, mostrando só os jogos locais. O modo usado MUST ser registrado no log.

#### Scenario: Entrada com L1 pressionado
- **WHEN** o usuário segura L1 ao confirmar a entrada em "Meus Jogos"
- **THEN** a tela de jogos abre sem iniciar rede, download de capas, SMB nem busca de ícones, e o log registra "modo diagnostico"

#### Scenario: Entrada normal
- **WHEN** o usuário entra em "Meus Jogos" sem segurar L1
- **THEN** a tela de jogos funciona como antes, com rede, capas, SMB e ícones
