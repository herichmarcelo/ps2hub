# Spec Delta

## Purpose

Define onde o HUB procura as pastas e os arquivos que acompanham a instalação (temas, perfis de controle USB e opções
de cada jogo), para que funcionem igual no pendrive, no MMCE e em qualquer pasta.

## ADDED Requirements

### Requirement: Temas na pasta de onde o HUB foi aberto
O HUB MUST procurar os temas primeiro em `<casa>/THEMES` e depois em `<casa>/THEME`, onde `<casa>` é a pasta de onde
o `launcher.elf` foi carregado. Depois MUST procurar nos lugares que a 1.0.87 já usava. Quando o mesmo tema existe em
dois lugares, MUST valer o da casa.

#### Scenario: HUB no MMCE
- **WHEN** o HUB inicia de `mmce0:/launcher.elf` e existe `mmce0:/THEMES/slycooper/theme.ini`
- **THEN** o tema `slycooper` aparece em Configurações e pode ser aplicado

#### Scenario: HUB numa pasta
- **WHEN** o HUB inicia de `mass0:/PS2HUB/launcher.elf` e existe `mass0:/PS2HUB/THEMES/ocaso/theme.ini`
- **THEN** o tema `ocaso` aparece em Configurações

#### Scenario: Temas no pendrive, HUB no MMCE
- **WHEN** o HUB inicia do MMCE, não há `THEMES` no MMCE e o pendrive tem `mass0:/THEMES`
- **THEN** os temas do pendrive aparecem, como na 1.0.87

#### Scenario: Temas no MMCE, HUB em outro lugar
- **WHEN** o driver do MMCE está carregado, o HUB foi aberto do pendrive e só o MMCE tem `THEMES`
- **THEN** os temas do MMCE aparecem

### Requirement: Arquivos do tema junto com o tema
A imagem de fundo e os ícones (`hub_icons.bin`) de um tema MUST vir da mesma pasta onde o `theme.ini` foi achado.

#### Scenario: Tema do MMCE com imagem e ícones
- **WHEN** o usuário aplica o tema `slycooper` achado em `mmce0:/THEMES`
- **THEN** o fundo vem de `mmce0:/THEMES/slycooper/fondo.jpg` e os ícones de `mmce0:/THEMES/slycooper/hub_icons.bin`

### Requirement: Leitura dos temas com a trava do barramento
Toda abertura e leitura de arquivo de tema em dispositivo do SIO2 (MMCE, MX4SIO, memory card) MUST ser feita com a
trava do SIO2, sem segurá-la durante a decodificação da imagem.

#### Scenario: Trocar de tema com as capas carregando
- **WHEN** o usuário troca para um tema do MMCE enquanto a tarefa de capas lê o MMCE
- **THEN** as duas leituras se revezam pela trava e o HUB não trava

### Requirement: Registro da busca de temas
O HUB MUST gravar no log uma linha para cada pasta de temas achada, com o número de temas e o tempo em
milissegundos. Quando nenhuma é achada, MUST gravar uma linha dizendo qual é a casa do HUB.

#### Scenario: Pasta achada
- **WHEN** `mmce0:/THEMES` tem 4 temas
- **THEN** o log mostra a pasta, `4` e o tempo

#### Scenario: Pasta não achada
- **WHEN** não há pasta de temas em lugar nenhum
- **THEN** o log diz que nenhuma foi achada e mostra a casa onde o HUB procurou primeiro

### Requirement: Perfis de controle USB na casa do HUB
O HUB MUST procurar a pasta `PADS` primeiro em `<casa>/PADS` e depois nos lugares que a 1.0.87 já usava.

#### Scenario: PADS no MMCE
- **WHEN** o HUB inicia do MMCE e existe `mmce0:/PADS`
- **THEN** os perfis são lidos de `mmce0:/PADS`

### Requirement: Opções de cada jogo
O HUB MUST ler e gravar as opções de cada jogo no `juegos.ini` que já existe, procurando nos lugares que a 1.0.87 já
usava e depois em `<casa>/juegos.ini`. Quando nenhum existe, MUST criar em `<casa>/juegos.ini`; se não conseguir,
MUST tentar `mass:/juegos.ini`.

#### Scenario: Quem já usa o pendrive
- **WHEN** existe `mass:/juegos.ini` e o usuário muda uma opção
- **THEN** a opção é gravada em `mass:/juegos.ini` e as dos outros jogos continuam lá

#### Scenario: HUB no MMCE sem pendrive
- **WHEN** o HUB inicia do MMCE, sem pendrive e sem `juegos.ini`, e o usuário muda uma opção
- **THEN** o arquivo `mmce0:/juegos.ini` é criado e a opção vale na próxima abertura do HUB
