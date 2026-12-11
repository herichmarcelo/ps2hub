# Spec Delta

## Purpose

Define onde ficam as capas dos jogos PS2 da tela Meus Jogos e como o HUB as lê, confere, converte e baixa:
uma pasta só, `COVER`, no dispositivo de onde o HUB iniciou, como no NULD.

## ADDED Requirements

### Requirement: Pasta única de capas no dispositivo do HUB
O HUB MUST guardar e ler as capas dos jogos PS2 de Meus Jogos só em `<casa>/COVER`. `<casa>` é a pasta de onde o
`launcher.elf` foi carregado, a mesma de `SYS-CONF` e `SYS-LOAD`. Quando essa pasta é um memory card (`mc0:` ou
`mc1:`), `<casa>` MUST ser `mass0:`.

#### Scenario: HUB iniciado do MMCE
- **WHEN** o HUB inicia de `mmce0:/launcher.elf`
- **THEN** as capas são lidas e gravadas em `mmce0:/COVER`

#### Scenario: HUB iniciado do pendrive
- **WHEN** o HUB inicia de `mass0:/launcher.elf`
- **THEN** as capas são lidas e gravadas em `mass0:/COVER`

#### Scenario: HUB iniciado do memory card
- **WHEN** o caminho de boot do HUB começa com `mc0:` ou `mc1:`
- **THEN** as capas são lidas e gravadas em `mass0:/COVER`, nunca no memory card

#### Scenario: Capa em outro dispositivo
- **WHEN** existe `mass0:/COVER/SLUS-20624.c16`, mas o HUB iniciou de `mmce0:/launcher.elf`
- **THEN** a tela não abre nenhum arquivo em `mass0:` para mostrar essa capa

### Requirement: Nome do arquivo da capa
A capa de um jogo com serial MUST se chamar `<SERIAL>.c16` (256×368) e `<SERIAL>_s.c16` (184×264), com o serial no
formato `SLUS-20624`. Jogo sem serial MUST usar o nome que a tela usa para o jogo (o nome do arquivo do jogo, sem
extensão), trocando por `_` os caracteres que a FAT não aceita.

#### Scenario: Serial no formato do OPL
- **WHEN** o jogo tem o id `SLUS_206.24`
- **THEN** a capa é `<casa>/COVER/SLUS-20624.c16` e `<casa>/COVER/SLUS-20624_s.c16`

#### Scenario: Jogo de HDD sem serial
- **WHEN** o jogo tem o id `HDL_0003`, que não é serial
- **THEN** o nome do arquivo da capa vem do nome do jogo, nunca de `HDL_0003`

### Requirement: A tela lê só o arquivo .c16
Para mostrar a capa de um jogo PS2, o HUB MUST abrir só `<casa>/COVER/<id>.c16` (card central) ou
`<casa>/COVER/<id>_s.c16` (cards laterais). Sem esse arquivo, ou com tamanho diferente no cabeçalho, MUST mostrar a
capa genérica, sem procurar imagens em outras pastas ou em outros dispositivos.

#### Scenario: Capa existe
- **WHEN** a tela pede a capa de um jogo que tem `<id>_s.c16` em `<casa>/COVER`
- **THEN** o HUB abre só esse arquivo e mostra a capa

#### Scenario: Capa não existe
- **WHEN** a tela pede a capa de um jogo sem `.c16` em `<casa>/COVER`
- **THEN** aparece a capa genérica, e nenhuma pasta `ART`, `covers` ou outro dispositivo é lido para isso

### Requirement: Conferência com um arquivo por jogo
A conferência das capas MUST abrir no máximo 1 arquivo por jogo (`<id>_s.c16`). Quando `<casa>` fica num
dispositivo do SIO2 (MMCE, memory card ou MX4SIO), cada abertura MUST ser feita com a trava do SIO2. Ao terminar,
MUST gravar no log quantos jogos conferiu, em quantos milissegundos, quantos tinham capa, quantos foram convertidos
de imagem e quantos faltam baixar.

#### Scenario: Conferência com o HUB no MMCE
- **WHEN** a conferência roda com o HUB iniciado de `mmce0:/launcher.elf`
- **THEN** cada jogo custa 1 abertura de arquivo em `mmce0:/COVER`, feita com a trava do SIO2
- **AND** o log mostra uma linha `covers_dl: conferencia em mmce0:/COVER: <N> jogos em <ms> ms (...)`

### Requirement: Uma conferência por entrada
Entrar na tela de jogos MUST pedir a conferência das capas uma vez só, depois do teste do L1. Quando a rede conecta
durante a conferência, a tarefa MUST seguir para o download sem conferir de novo. A conferência pode recomeçar
quando entram jogos novos na lista, quando o compartilhamento SMB conecta ou quando a rede volta no meio dos
downloads.

#### Scenario: Entrar em Meus Jogos com o download ligado
- **WHEN** o usuário entra em Meus Jogos com o download de capas ligado, sem jogos novos e sem o SMB conectar nessa hora
- **THEN** o log mostra uma linha `covers_dl: conferencia em` para essa entrada

#### Scenario: A rede conecta durante a conferência
- **WHEN** a rede conecta enquanto a conferência roda
- **THEN** a tarefa termina a conferência e começa a baixar, sem conferir de novo

#### Scenario: A rede cai e volta no meio dos downloads
- **WHEN** a rede cai e volta enquanto as capas são baixadas
- **THEN** a tarefa confere de novo e baixa as capas que ficaram para trás

#### Scenario: Entrada com L1
- **WHEN** o usuário entra em Meus Jogos segurando L1
- **THEN** essa entrada não pede a conferência de capas

### Requirement: Conversão única das imagens que o usuário já tem
Quando um jogo não tem `.c16`, o HUB MUST converter uma vez a imagem que encontrar para o par `.c16` em
`<casa>/COVER`, deixando a imagem original como está. A conferência e a conversão MUST rodar mesmo com o download
de capas desligado.

#### Scenario: Imagem antiga na pasta covers
- **WHEN** existe `mmce0:/covers/SLES-55605.jpg`, não existe `mmce0:/COVER/SLES-55605_s.c16` e o HUB iniciou do MMCE
- **THEN** o HUB grava `mmce0:/COVER/SLES-55605.c16` e `mmce0:/COVER/SLES-55605_s.c16`
- **AND** `mmce0:/covers/SLES-55605.jpg` continua no lugar

#### Scenario: Download desligado
- **WHEN** o download de capas está desligado nas Configurações
- **THEN** a conferência e a conversão rodam do mesmo jeito, e nenhuma conexão de rede é feita para capas

### Requirement: Lugares lidos na conversão
A conversão MUST testar no máximo 8 arquivos por jogo sem capa, cada lugar como `.png` e `.jpg`, nesta ordem:
`<casa>/COVER/<id>`, `<casa>/ART/<SERIAL_OPL>_COV`, `<dispositivo do jogo>/ART/<SERIAL_OPL>_COV` (só quando for
outra pasta) e `<casa>/covers/<id>`. Jogo sem serial MUST testar só `<casa>/COVER/<id>` e `<casa>/ART/<id>_COV`.

#### Scenario: Imagem na pasta ART do OPL
- **WHEN** existe `<casa>/ART/SLUS_209.46_COV.jpg` e o jogo `SLUS-20946` não tem `.c16`
- **THEN** o HUB grava o par `SLUS-20946.c16` e `SLUS-20946_s.c16` em `<casa>/COVER`

#### Scenario: Jogo sem serial
- **WHEN** um jogo sem serial não tem `.c16`
- **THEN** o HUB testa só `<casa>/COVER/<id>.png|jpg` e `<casa>/ART/<id>_COV.png|jpg`

### Requirement: O download grava só o .c16
Capa baixada da internet (xlenore) ou importada do compartilhamento SMB MUST ser gravada só como o par `.c16` em
`<casa>/COVER`. Imagem baixada que não pode ser decodificada MUST entrar no cache de falhas, para não ser baixada de
novo a cada boot.

#### Scenario: Download com sucesso
- **WHEN** o download de `SLES-50472.jpg` termina com HTTP 200
- **THEN** o HUB grava `<casa>/COVER/SLES-50472.c16` e `<casa>/COVER/SLES-50472_s.c16`, sem gravar o `.jpg`

#### Scenario: Imagem que não decodifica
- **WHEN** a imagem baixada não pode ser decodificada
- **THEN** o serial entra no cache de falhas com o motivo `DECODE_FAIL`, e não é baixado de novo no próximo boot

### Requirement: Uma tarefa em sequência, abaixo da tela
Conferir, converter e baixar MUST rodar em sequência, numa tarefa só, com prioridade abaixo da tarefa que carrega
as capas da tela. Ao abrir um jogo, essa tarefa MUST parar entre um arquivo e outro, sem ser derrubada no meio de
um acesso a arquivo.

#### Scenario: Abrir um jogo durante a conversão
- **WHEN** o usuário abre um jogo enquanto a tarefa converte imagens
- **THEN** a tarefa para entre um arquivo e outro, e o jogo inicia pelo Neutrino

### Requirement: Recarregar só o card do jogo
Quando a capa de um jogo é gravada (conversão, download ou busca manual), o HUB MUST recarregar só o card desse jogo.

#### Scenario: Capa nova enquanto a tela está aberta
- **WHEN** a capa de um jogo é gravada enquanto Meus Jogos mostra vários cards
- **THEN** só o card desse jogo lê o arquivo de novo; os outros cards não releem nada
