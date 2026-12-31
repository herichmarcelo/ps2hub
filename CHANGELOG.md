# Changelog

Todas as alterações notáveis neste projeto serão documentadas neste arquivo.
O formato é baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.0.0/),
e este projeto adere ao [Versionamento Semântico](https://semver.org/lang/pt-BR/).

## [2.1.5] - 2026-12-30

Jogos da rede pelo Neutrino, emuladores em qualquer unidade e vídeo forçado (GSM) mais estável. Reúne tudo desde a 2.0.6.

Confirmado em um PS2 (SCPH-90001): menu em 480i, controle USB, Mega Drive com o jogo no MMCE, WonderSwan, lista da rede e
FTP. O resto foi conferido só no PC e no emulador PCSX2, que não tem MMCE nem MX4SIO.

### Atenção
- A atualização pelo PS2 troca o HUB e os motores que você já tem. Para o Ember 0.81 e os jogos da rede pelo Neutrino, copie
  também a pasta SYS-LOAD/ember e a SYS-LOAD/neutrino do zip. Sem elas, o jogo da rede abre pelo OPL, como antes.

### Novo
- Emuladores em qualquer unidade: MMCE, pendrive, MX4SIO, HD e rede, em uma lista só.
- Mega Drive e WonderSwan abrem direto no jogo. Do MMCE ou da rede, o HUB copia antes para um pendrive, MX4SIO ou HD.
- Jogos da rede também pelo Neutrino, escolhido em △ > Motor.
- Vídeo forçado (GSM) também no OPL, com nomes e ajuda mais claros. Continua desligado de fábrica.
- Ember 0.81, de Gageformer. Os jogos ficam em EMBER/games/<nome do jogo>/, com o .cue e o .bin.
- O HUB guarda a lista das ISOs lidas, para ligar mais rápido a partir da segunda vez.
- partidas.txt guarda o registro de cada jogo aberto, para achar defeitos.

### Corrigido
- Neutrino com GSM parava em uma tela piscando em alguns jogos.
- Tela preta ao voltar de um modo HD para 480i com o console em RGB.
- Rede ligada podia atropelar a leitura do pendrive, do cartão ou do controle.
- Capas de Mega Drive, SNES e outros emuladores não baixavam.
- Tela travada em listas com muitos jogos sem capa.
- PC desligado ou senha recusada agora mostram um aviso, em vez de tela preta.

### Falta corrigir
- PS1: o POPStarter só abre jogos do pendrive, e o Ember 0.81 ainda não foi testado no console.
- Alguns jogos dão tela preta: Top Gun europeu pela rede e The Thing no Neutrino.
- Depois da volta do jogo pelos seis botões, o MX4SIO pode sumir da lista. Desligar e ligar o PS2 resolve.
- 480p, 720p e 1080i não têm imagem com o console e o adaptador em RGB. Use 480i.

## [2.1.5-teste] - 2026-12-30

Versão de teste, com tudo da 2.1.4-teste. Conferida só no PCSX2, que não simula as paradas de vídeo que o GSM usa num PS2.

### Corrigido
- **Neutrino com vídeo forçado (GSM):** o jogo parava numa tela piscando se mexesse no vídeo com uma instrução que o
  Neutrino não conhecia. Vale para pendrive, MX4SIO, MMCE e rede. A correção vem do NULD 1.6, de danielnuld. O HUB troca o
  arquivo do cartão sozinho ao abrir o primeiro jogo.
- Em 480i, a ajuda do GSM saía da tela no △ e não aparecia nas Configurações.

### Mudou
- Nomes mais claros no GSM: `480p/576p (mais nitido)`, `1080i x2 (4:3)`, `1080i x3 (tela larga)`, `Tipo 1 (tente primeiro)`.
- A ajuda diz o que fazer se a tela ficar preta, tremer ou mostrar metade da imagem. O GSM continua desligado de fábrica.

## [2.1.4-teste] - 2026-12-30

Versão de teste, com tudo da 2.1.3-teste. Conferida só no PCSX2, que não tem MMCE.

### Novo
- **Ember 0.81**, de Gageformer, sem nenhuma mudança: https://github.com/Gageformer/Ember. Até a 2.1.3 o HUB trocava
  bytes do `ember.elf`, o que a licença dele não permite.
- **Os jogos do Ember ficam em `EMBER/games/<nome do jogo>/`**, no pendrive, MMCE ou MX4SIO, com o `.cue` e o `.bin`. É a
  organização que o Ember exige. Um jogo em outra pasta mostra na tela para onde mover.
- O HUB cria o `settings.txt` do Ember se ele não existir: 480p se o menu do HUB estiver em modo progressivo, e a opção
  **Exit Game** voltando ao HUB.
- **A Saída de Vídeo (GSM) do HUB vale também no OPL**, inclusive pela rede. Antes só valia no Neutrino.
- `partidas.txt`, ao lado do `launcher.log`: guarda o registro de cada jogo aberto, mesmo depois de religar o console.

### Corrigido
- Tela travada em consoles com muitos jogos sem capa: a procura abria centenas de nomes de arquivo por jogo. Agora lê a
  lista de cada pasta uma vez.

## [2.1.3-teste] - 2026-12-30

Versão de teste, com tudo da 2.1.2-teste. Conferida só no PCSX2: o ganho de tempo no console ainda não foi medido.

### Mudou
- **O HUB guarda o código das ISOs já lidas** em `jogos_lidos.txt`, na pasta dele. A partir da segunda vez, só abre as
  ISOs novas ou trocadas. Pode apagar o arquivo: ele lê tudo de novo.
- O Gerenciador de arquivos e as Configurações carregam na primeira vez que são abertos, e não mais ao ligar.
- A mesma pasta de jogos não é mais lida duas vezes por ter dois nomes (`mass0:DVD` e `mass:/DVD`).

## [2.1.2-teste] - 2026-12-30

Versão de teste, com tudo da 2.1.1-teste. Conferida só no PCSX2, com um programa que imita o núcleo do RetroArch.

### Novo
- **Emuladores em qualquer unidade.** O HUB junta os jogos de `EMULADORES/` do MMCE, pendrive, MX4SIO, HD interno
  (partições `+OPL` e `__common`) e rede. A tela mostra de onde vem cada jogo.
- **Mega Drive e WonderSwan abrem direto de qualquer lugar.** O núcleo do RetroArch não lê o MMCE nem a rede: nesses
  casos o HUB copia o jogo para `SYS-LOAD/hub_tmp`, no pendrive, MX4SIO ou HD, e abre de lá.

### Corrigido
- Com uma pasta `EMULADORES/` no MMCE, o HUB ignorava os jogos do pendrive.
- Cópia de arquivo da rede com o disco cheio era dada como concluída.

### Falta
- PS1 no HD e na rede: aparece na lista, mas ainda não abre (o HUB avisa).

## [2.1.1-teste] - 2026-12-30

Versão de teste, com tudo da 2.0.8. Conferida só no PCSX2, com um servidor de teste que exige senha e assinatura.

### Novo
- **Jogos da rede (SMB) também pelo Neutrino.** Antes o HUB mandava todos para o OPL. Agora vale o motor escolhido em
  △ > Motor ou nas Configurações. Usa o Neutrino de sempre, com o driver de rede ao lado (`neutrino-smb.elf`).
- O HUB ainda usa o OPL para `.zso`, SMB1, servidor por nome e controle USB, e diz o motivo na tela.

### Corrigido
- **Tela preta quando o PC não responde:** o HUB confere o PC antes de abrir o jogo e mostra um aviso.
- **Senha recusada:** o jogo não é aberto, para não gastar tentativas e bloquear a conta do Windows.
- **Porta da rede:** a lista de jogos usava sempre a 445, mesmo com outra configurada.

### Mudou
- O Neutrino novo (NULD 1.6) saiu do pacote: não abriu jogos no console de teste.

## [2.1.0-teste] - 2026-12-30

Versão de teste, com tudo da 2.0.8. Não substitui a versão normal.

### Novo
- **Neutrino novo (o do NULD 1.6), opcional:** Configurações > Executores & Boot > Versão do Neutrino > Novo (teste).
  Vem desligado. Fica na pasta `SYS-LOAD/neutrino16`; se ela faltar, o HUB usa o Neutrino atual.
- Os seis botões voltam ao HUB também no motor novo. No PCSX2 a volta leva cerca de 2 segundos a mais que no atual.

## [2.0.8] - 2026-12-30

Capas dos emuladores e uma falha de memória no carregador de capas. Inclui tudo da 2.0.7, que não foi publicada.

Conferido no PC (`tools/capas_teste`) e no PCSX2, com capas baixadas do GitHub. Falta usar no console.

### Corrigido
- **Capas de Mega Drive, SNES e outros emuladores não baixavam:** o HUB lia o link do `launcher.ini`, mas adivinhava o
  nome do arquivo e só tentava alguns. Agora ele lê a lista de capas da pasta do link e acha o jogo pelo título, sem se
  importar com maiúsculas, acentos, região ou marcas como `(U) [!]`.
- **Console sem link** não procura mais nas capas do SNES.
- **Pasta "MEGA DRIVE", com espaço,** usa o mesmo link de "MEGADRIVE".
- **"Buscar Capa" no PS1 dos emuladores** procurava como jogo de PS2. Agora usa o link do PS1.
- **Memória estragada ao carregar uma capa:** a busca do arquivo usava cerca de 35 KB numa área de 32 KB e gravava por
  cima da memória vizinha. No PCSX2 isso derrubava a tarefa das capas ou a rede. A falha já existia na 2.0.6.

### Novo
- `capas=` no `sistema.ini` de um emulador define o link das capas daquele console (`docs/guia_emuladores.md`).

## [2.0.7] - 2026-12-30

Correções da rede e da volta para 480i.

### Corrigido
- **Tela preta depois de testar um modo HD com o console em RGB:** ao voltar para 480i o HUB continuava em YPbPr. Agora
  volta para a saída escolhida no console. O atalho L2+R2+SELECT também passa a voltar para 480i nesse caso: 480p, 720p
  e 1080i saem em YPbPr e ficam sem imagem com o console e o adaptador em RGB.
- **Rede ligada e arquivos ao mesmo tempo:** um dado da rede que chegava junto com uma resposta do pendrive, do cartão
  ou do controle podia atropelar essa resposta. Agora a resposta é lida primeiro. A falha está na biblioteca de rede do
  PS2SDK, e a correção segue a do NULD 1.6. Conferida com um modelo no PC
  (`tools/sif0_teste`) e no PCSX2, onde agiu 29 vezes enquanto 12 capas eram baixadas. Falta usar no console.

## [2.0.6] - 2026-12-30

Controle USB, com fio ou por dongle, no menu e dentro dos jogos.

Conferido no PC com controles simulados (`tools/pad_teste`). No console, o usuário confirmou o dongle `20BC:5500` no menu, no Metal Slug pelo OPL e em jogo da rede.

### Corrigido
- **Mapeador de Controles USB parava em "Passo 1/20":** o botão apertado para o HUB achar o controle entrava na
  calibração como ruído, e até 8 botões ligados a ele deixavam de ser vistos. Agora a calibração espera o controle ficar
  solto, e só é ignorado o que se mexe sozinho.
- **Dongle sem fio com mais de uma parte (como o `20BC:5500`):** o driver lia só a primeira e o controle podia parar de
  responder. Agora lê todas, como um PC faz.
- Se nenhum botão for reconhecido por uns 5 segundos, a tela do mapeador mostra os dados que o controle está mandando.
- **Controle USB mapeado dentro dos jogos, pelo OPL:** o controle vale como o da porta 1, em
  jogos do pendrive ou do MMCE. Precisa estar ligado ao abrir o jogo; se for tirado, o original volta a valer. Não vale
  no MX4SIO nem no Neutrino. Exige o `RIPTOPL.ELF` novo em `SYS-LOAD/opl`.
- **O mesmo nos jogos da rede:** exige o `OPNPS2LD.ELF` novo em `SYS-LOAD/opl`.

### Adicionado
- Perfil pronto do dongle `20BC:5500`, em `PADS/`.
- A atualização pela internet também troca o `OPNPS2LD.ELF`, usado nos jogos da rede.
- Documentação dos [controles USB](docs/suporte_controles_usb_hid.md) e dos motores
  [Neutrino e OPL](docs/motores_neutrino_opl.md).

## [2.0.1] - 2026-12-30

Feita para testar a atualização pela internet no PS2. O HUB funciona igual ao da 2.0: só muda o número da versão.

## [2.0] - 2026-12-30

Inclui tudo das versões de teste 1.0.93, 1.0.94 e 1.0.95. Conferida no PC e no PCSX2; falta o console.

### Adicionado
- **Atualização pela internet:** ao ligar a rede, o HUB procura versão nova no GitHub e avisa no Início. SELECT mostra as
  novidades, e você escolhe: atualizar, pular a versão ou deixar para depois. Cada arquivo é conferido antes da troca, e o
  `launcher.elf` anterior fica guardado como `launcher.elf.old`. Vale com o HUB no pendrive, no MX4SIO ou no MMCE. O aviso
  pode ser desligado em Configurações > Geral.
- **Servidor FTP (Configurações > Rede):** copia arquivos entre o PC e o PS2 pela rede, por programas como o FileZilla. A
  tela mostra o endereço, o usuário e a senha. Ele só fica ligado enquanto a tela está aberta.
- **Tela inicial nova:** o último jogo fica em destaque com a capa, e □ abre ele de novo. Ao lado aparecem os jogados há
  pouco, e os seis menus ficam sempre à vista.

### Corrigido
- **Tela preta ao abrir um jogo logo depois de ligar o console:** com adaptador de rede e sem HD, a procura do HD ainda
  estava em andamento e o jogo não abria. Agora o HUB espera e mostra o tempo na tela.
- **Downloads do GitHub:** endereços longos eram cortados e o arquivo não baixava.
- **Player HMS, cartão MMCE:** o player não tinha a opção MMCE. Agora ela aparece, e o MX4SIO também, quando o driver dele
  está carregado. Se o cartão não for achado, X procura de novo.
- **Player HMS, vídeo AVI:** todo AVI derrubava o HUB. Agora toca, com imagem e som, inclusive pela rede.
- **Player HMS, vídeo MPG:** não tinha som, congelava no fim e pela rede rodava devagar. Agora tem som, mostra a duração e
  passa para o próximo.
- **Player HMS, música OGG:** a barra andava, mas saía silêncio.
- **Player HMS pela rede (SMB):** o arquivo é lido adiantado, abrir pastas não interrompe o que está tocando, e o player
  reconecta sozinho quando a rede cai.
- **HUB Link enviando para o cartão MMCE:** o app dizia "Concluído", mas o arquivo não ficava pronto e o antigo, de mesmo
  nome, era apagado. Arquivo de até 8 MB só troca o antigo depois de chegar inteiro; os maiores são gravados direto.
- **Rede "conectada" sem endereço:** o HUB só mostra a rede como conectada quando o roteador já deu o endereço.
- **Letras trocadas em 480i:** À, Ã, Ç, õ, ç e outras saíam no lugar umas das outras.
- **Motor padrão ignorado:** com "OPL" escolhido, todo jogo de PS2 abria pelo Neutrino.
- **RiptOPL:** procura o jogo na unidade certa quando há mais de uma, e não carrega o driver do MMCE quando o jogo está
  no pendrive ou no MX4SIO.
- **Jogo da rede com o HUB no MMCE:** o HUB cria `mc0:/OPL` para guardar os dados da rede.

## [1.0.95] - 2026-12-29

Versão de teste. Inclui tudo da 1.0.94. Conferida no PCSX2; falta o console.

### Mudado
- **Tela inicial nova:** o último jogo fica em destaque com a capa, e □ abre ele de novo. Ao lado aparecem os jogados há
  pouco (para cima e X abre). Os seis menus ficam sempre à vista, com o escolhido todo colorido. No alto ficam as unidades
  ligadas e o relógio. Quem ainda não jogou nada vê um convite para abrir Meus Jogos.

### Corrigido
- **Letras trocadas em 480i:** À, Â, Ã, Ç, Ê, Ô, Õ, ã, õ, ç, â, ê, ô, à e outras saíam no lugar umas das outras
  ("Configuraßòes"), porque a tabela dessa fonte estava em outra ordem.

## [1.0.94] - 2026-12-29

Versão de teste. Inclui tudo da 1.0.93.

### Corrigido
- **RiptOPL com o HUB no cartão MMCE:** para abrir um jogo do pendrive ou do MX4SIO, ele carregava também o driver do MMCE,
  só para ler as próprias configurações, e os dois drivers usavam o mesmo barramento ao mesmo tempo. Agora ele não carrega
  o do MMCE nesse caso e usa as configurações de fábrica do OPL. As do jogo continuam valendo. Falta o console.

## [1.0.93] - 2026-12-29

Versão de teste. O RiptOPL foi conferido no PCSX2 com um jogo real; falta o console.

### Corrigido
- **Motor padrão ignorado:** com "OPL" escolhido nas Configurações, todo jogo de PS2 abria pelo Neutrino. Agora o motor
  padrão vale para os jogos que não têm um motor próprio escolhido no Triângulo.
- **RiptOPL com mais de uma unidade:** ele usava a primeira unidade que respondesse. Com pendrive e MX4SIO juntos, podia
  procurar o jogo na unidade errada. Agora usa a que tem o arquivo do jogo.
- **RiptOPL com tela preta no PCSX2:** o núcleo parava em `file 'host0:' can't open`, porque o emulador responde pelo
  `host:`. O nome interno mudou para `img0:`, como já era no lançador SMB.
- **Jogo da rede com o HUB no MMCE:** o HUB agora cria `mc0:/OPL` para guardar os dados da rede, que o lançador só
  consegue ler do memory card nesse caso.

## [1.0.92] - 2026-12-29

Versão de teste. Junta tudo o que estava no pacote `1.0.91-teste` (lista completa na seção 1.0.91 do `CHANGELOG.md` do
projeto) e as correções abaixo. Imagem conferida no PCSX2 em 480i, 480p e 720p. Falta conferir a imagem na TV e o
MX4SIO no console.

### Adicionado
- **Formato da TV (Configurações > Geral).** 16:9, que já vem escolhido, ou 4:3. Deixa as capas na proporção certa em
  480i, 480p, 576i e 576p. Fica no `launcher.ini` como `tv_wide`.

### Corrigido
- **Capas largas em 480i e 576i.** Numa TV 16:9 elas saíam até 24% mais largas em 480i. Agora capa, moldura e a imagem
  da Loja saem na proporção certa. Textos e painéis continuam ocupando a tela toda.
- **Capas serrilhadas.** Ao diminuir a capa, a maior parte dos pontos era pulada. Agora todos entram na conta, na lista
  de jogos e nas capas baixadas ou convertidas pelo HUB. As capas já gravadas ficam como estão até serem baixadas de novo.
- **MX4SIO depois da volta do jogo.** Três correções: soltar o SELECT por último não liga mais o modo seguro, que pulava
  o MX4SIO e trocava a imagem para 480i; uma falha só não marca mais o console como "sem cartão"; e o driver tira o
  cartão de uma leitura interrompida antes de iniciá-lo.

## [1.0.91] - em teste

Pacote de teste `1.0.91-teste`. O que já foi testado e o que falta está em `docs/guia_emuladores.md` (seção 7) e em
`docs/itens_correcao_1.0.90.md`.

### Adicionado
- **Logo próprio do HUB.** O círculo cortado do NULD saiu do cabeçalho de todas as telas (Início, Meus Jogos,
  Emuladores, Configurações, Loja, Downloads, Mídia e HUB Link). No lugar entra o "H" do HUB num octógono, com miras
  e cantoneiras, desenhado em vetor: fica nítido em 480p, 720p e 1080i e usa as cores do tema (texto e destaque),
  inclusive nos temas da pasta `THEMES`. O tema Sly Cooper continua com a máscara do Sly.
- **Tela de entrada no boot.** Enquanto o HUB procura jogos e emuladores aparece o logo, quantos jogos já achou no
  USB, MX4SIO, MMCE e PC, se HD e SMB carregam depois, e o total de ROMs dos emuladores. Ela só desenha quando a
  procura está esperando o disco e some assim que a procura termina, sem tempo mínimo. O `launcher.log` ganhou o
  tempo da procura de jogos, o da de emuladores e quantos quadros a tela de entrada desenhou.
- **Estatísticas por jogo.** O HUB conta quantas vezes cada jogo foi aberto e quanto tempo foi jogado, e guarda a nota
  dada no celular, em `estatisticas.txt` (ao lado do `favoritos.txt`). O tempo só conta as partidas que voltam ao HUB
  pelo atalho do controle; desligar o PS2 no meio perde o tempo daquela partida. A lista mostra `3X  NOTA 4/5` no jogo
  selecionado.
- **HUB Link: biblioteca, notas e configurações pelo celular (app 0.4.0).** O app mostra os jogos separados por mídia
  (MMCE, MX4SIO, USB, HD, SMB) e os dos emuladores, guarda a última lista para ver com o PS2 desligado ("visto em"),
  muda tema, idioma e resolução (a resolução passa pela mesma confirmação da TV e volta sozinha em 30 s) e abre ROMs de
  emulador. Conquistas de SNES, Mega Drive e WonderSwan aparecem só para consulta.
  Conquistas de PS1 em `.VCD` também aparecem só para consulta: o PS2 calcula o hash do jogo e o app mostra a lista.
  ROMs em subpastas dos emuladores agora abrem pelo celular.
- **Capas dos emuladores no HUB Link (app 0.5.2).** O app pedia a capa da ROM na pasta de capas do HUB, mas as
  dos emuladores ficam em `EMULADORES/<console>/COVER`; todas vinham vazias. O HUB agora entrega pelo console e pelo
  nome da ROM, o card usa a proporção da capa (SNES deitada) e ROM sem capa mostra "sem capa".
- **HUB Link 0.5.1: conquistas junto do jogo e visual próprio.** A lista de conquistas fica na página de cada jogo,
  abaixo das estatísticas, e o card mostra o selo `RA x/y`. A aba Conquistas tem só a conta, o cliente, o jogo ao vivo
  e os desbloqueios recentes; a página do xeRAbora saiu da tela e o núcleo próprio passou a ser o padrão. O PS1 fica em
  Emuladores (sem aba própria), cada plataforma tem um ícone desenhado pelo app e as capas ficam guardadas no celular,
  aparecendo na hora e trocadas só se mudaram no PS2.
- **HUB Link 0.5.0: núcleo de conquistas próprio, em teste.** Fica ao lado do xeRAbora, ligado por uma opção escondida
  na aba Conquistas. No PC ele dá o mesmo resultado que o xeRAbora; no console ainda não foi testado. Desbloqueios
  feitos sem internet ficam guardados e são enviados quando o app abre de novo. Nova tela Licenças.
- **L2 muda a ordem da lista de jogos:** por unidade (como antes: MX4SIO, MMCE e USB agrupados), A-Z e Z-A. Vale para
  Todos, Favoritos e PT-BR, e para as ROMs dos emuladores; Últimos jogados fica na ordem em que foram jogados. A escolha
  fica no `launcher.ini` (`games_sort`). A troca acontece ao soltar o L2, para não atrapalhar o atalho L2+R2+SELECT.
- **WonderSwan na Central de Emuladores.** Pasta `EMULADORES/WONDERSWAN` (ROMs `ws`, `wsc`, `pc2`, `zip`) e executável em
  `SYS-LOAD/wonderswan/`. As capas vêm de `wonderswan_boxart_url` no `launcher.ini`.
- **SELECT na Central de Emuladores escolhe o executável do console.** A escolha fica no `launcher.ini` como
  `emu_motor_<ID>`. No PS1 dá para escolher o POPStarter e o Ember; na lista de jogos, o triângulo escolhe qual usar.
- **Núcleos do RetroArch para PS2 (`*_libretro*.elf`) recebem a ROM em argv[1].**
- **Conquistas (RetroAchievements) pelo celular, em teste.** Com Configurações > Conquistas ligada, o app HUB Link
  (cliente xeRAbora 2.2.0 dentro dele) faz o papel do PC. Jogos ISO do pendrive, MMCE e MX4SIO mostram o selo
  CONQUISTAS, R2 abre a lista e o Neutrino abre com o agente de memória. Só softcore. Testes no PC e o que falta em
  `docs/testes_conquistas.md`.
- **Controle remoto pelo HUB Link.** Botões, tela atual e "Jogar no PS2" pelo celular; a opção "HUB Link sempre ligado"
  deixa o servidor aberto nos menus.
- **O celular continua pareado depois do jogo.** O código e o token ficam em `<casa>/HUBLINK/pareamento.txt`; o
  quadrado na tela HUB Link gera um código novo e tira o acesso do celular. Enquanto o jogo roda, o app mostra
  "Jogando" e volta sozinho quando o HUB responde.
- **Conquistas: lista dos seus jogos no app.** `GET /api/conquistas` entrega o hash (rcheevos) de cada jogo de PS2
  que pode ter conquistas; o PS2 calcula em segundo plano o que falta. A aba Conquistas do app abre em "Meus jogos".
- **App HUB Link 0.3.0: login e conquistas do RetroAchievements sem a página do xeRAbora.** Entra com usuário e
  senha (só o token fica guardado, no arquivo do cliente embutido), mostra quais jogos têm conquistas, o progresso e,
  tocando no jogo, cada conquista com selo e pontos. A aba "Ao vivo" acompanha o jogo rodando no PS2: presença,
  pontos, conquistas em andamento e as desbloqueadas.

### Mudado
- **As capas dos emuladores são baixadas e gravadas em `.c16`.** Mega Drive e WonderSwan ficam no formato de capa de PS2,
  e o SNES fica deitado. O cartão "DISC" não aparece mais nos emuladores.

## [1.0.90] - 2026-12-11

Versão de teste da saída do jogo. Na 1.0.89 o console ainda parou na tela verde, com um jogo do MMCE. Esta versão mostra
na TV cada passo da saída, para uma foto dizer onde parou. Os testes feitos no PC estão em `docs/testes_1.0.90.md`, e a
fonte de cada fato em `docs/sources.md`.

### Mudado
- **Os seis botões agora mostram uma tela de texto com os passos da saída**, no lugar das cores da 1.0.89. Cada passo tem
  uma linha, e ao lado dela corre o tempo do passo. No título aparece `VOLTA R3`, a revisão do arquivo novo. Na volta
  normal essa tela fica menos de 1 segundo. Se a saída parar, a foto diz em que passo parou e há quanto tempo.
- **Antes de pedir o reinício do IOP, o HUB espera meio segundo e desliga o USB.** O meio segundo é para o IOP terminar o
  que estava fazendo, como uma leitura do MMCE. O USB continua ligado durante um jogo do MMCE porque o HUB o ligou antes;
  no PCSX2 isso fez o emulador acusar `ohci_die: DMA error` quando o jogo abriu. As duas mudanças são precauções: não se
  sabe se alguma delas causa a tela verde.
- **O reinício à força começa mais cedo.** A 1.0.89 copiava a memória do IOP (2 MB) antes da primeira tentativa. Agora a
  primeira tentativa vem logo depois dos 4 segundos de espera, e a cópia tem limite de 3 segundos.
- **Se nada funcionar, o PS2 desliga sozinho.** A tela com os dados da falha fica 60 segundos, com a contagem na segunda
  linha, para dar tempo da foto. Depois o HUB manda o mesmo comando de desligar que o NULD usa. Se o PS2 não desligar, a
  tela pede para desligar pelo botão.
- **O pacote não leva mais arquivos da Sony.** Antes do zip, o `make release` tira do `Release/` os arquivos do POPS
  (`POPS.ELF`, `POPS.PAK`, `POPS_IOX.PAK` e `IOPRP252.IMG`) e as BIOS do PS1. O zip da 1.0.90 no GitHub foi trocado em
  2026-12-11 por um sem eles.

### Adicionado
- **O `launcher.log` conta mais sobre a volta:** `Volta do jogo: antes do pedido de reinicio, pausa de 501 ms; USB ligado,
  foi desligado (HcControl=000000bf, quadro 7673 e 7676)`. Se os dois números do quadro forem iguais, o USB estava ligado
  mas parado. No reinício à força, o log diz também quanto da memória do IOP foi copiado e em quanto tempo.

### Falta provar no console
- Tudo desta versão no SCPH-90001: a tela de texto, o USB desligado, o reinício à força e o desligamento sozinho.
- O que já faltava na 1.0.89: os `PADS` e o `juegos.ini` lidos do MMCE, a letra do 480p na TV, MMCE e MX4SIO juntos,
  Copiar e Mover com o MMCE e o MX4SIO, e um jogo de PS1 pelo POPStarter.

## [1.0.89] - 2026-12-11

Corrige a tela verde parada ao sair do jogo com L1+L2+R1+R2+START+SELECT. Os testes feitos no PC estão em
`docs/testes_1.0.89.md`, e a fonte de cada fato em `docs/sources.md`.

### Corrigido
- **Sair do jogo pelos seis botões não fica mais preso na tela verde.** A tela fica verde enquanto o Neutrino espera o
  segundo processador do PS2 (o IOP, que cuida de controles, cartões e USB) reiniciar. O arquivo original esperava para
  sempre. Agora:
  - o reinício normal tem 4 segundos para começar. No PCSX2 ele leva 0,1 segundo;
  - se não começar, o HUB reinicia esse processador à força e volta ao menu do mesmo jeito. São três tentativas, cada
    uma com uma cor: azul-claro, laranja e cinza;
  - se nada funcionar, aparece uma tela de texto com os dados da falha, para fotografar.
- **Copiar só o `launcher.elf` agora basta.** Esta correção fica em outro arquivo,
  `SYS-LOAD/neutrino/modules/ee_core.elf`. O HUB leva esse arquivo dentro dele e troca o antigo na primeira vez em que um
  jogo é aberto pelo Neutrino. A tela mostra "ATUALIZANDO O NEUTRINO...". Antes de trocar, o HUB grava e confere uma cópia;
  se o cartão não aceitar a gravação, o arquivo antigo fica como estava e o jogo abre.
- **Os botões ficam desligados quando o arquivo do Neutrino não é conhecido.** Até a 1.0.88 o HUB só avisava na tela, e
  apertar os botões podia travar o jogo. Um arquivo de outro projeto ou mais novo que o do HUB não é trocado.
- **Uma gravação demorada antes de abrir um jogo não conta mais como travamento.** Pelo código, o vigia anotava no
  `vigia.txt` qualquer parada de 3 segundos, mesmo com o cartão só gravando devagar. Isso não chegou a ser visto nos testes.

### Adicionado
- **O `launcher.log` conta como foi a volta do jogo.** Na volta normal: `Volta do jogo: o IOP reiniciou pelo pedido normal
  em 97 ms`. Se foi à força, o log diz qual tentativa funcionou e em que programa do jogo o IOP estava parado.

### Falta provar no console
- O reinício à força no SCPH-90001. Nesse modelo o IOP é feito por outro chip, e o PCSX2 não imita isso.
- A troca do `ee_core.elf` no cartão do MMCE. O PCSX2 não emula o MMCE.
- O que já faltava na 1.0.88: os temas, os `PADS` e o `juegos.ini` lidos do MMCE, a letra do 480p na TV, MMCE e MX4SIO
  juntos, Copiar e Mover com o MMCE e o MX4SIO, e um jogo de PS1 pelo POPStarter.

## [1.0.88] - 2026-12-11

Atende aos dois pedidos feitos depois da 1.0.87: o menu inteiro em 480p (720x480) e a pasta `THEMES` achada onde o HUB
está instalado. Corrige também um travamento antigo, achado nos testes. Os testes feitos no PC estão em
`docs/testes_1.0.88.md`, e a fonte de cada fato em `docs/sources.md`.

### Adicionado
- **Menu inteiro em 480p.** As telas mostram em 720x480 o mesmo que em 1280x720: todas as abas, o painel da direita e as
  dicas dos botões. A letra foi feita para esse tamanho, e não é a do 720p encolhida. Só três listas mostram menos linhas
  que em 720p: Arquivos (8 em vez de 10), HMS Media (9 em vez de 12) e Editor de Texto (9 em vez de 13).
- **"Menu em 480p", em Configurações → Geral e Idioma:** "Inteiro" (padrão) ou "Letra grande", que é o tamanho da 1.0.87.
  A troca vale na hora.

### Corrigido
- **A pasta `THEMES` é achada onde o HUB estiver**, no MMCE, no pendrive ou numa pasta qualquer. Até a 1.0.87 o HUB só
  procurava temas no pendrive, no HD, no memory card e no PC. Agora procura primeiro ao lado do `launcher.elf`, depois na
  raiz do MMCE e depois nos lugares de antes. O log mostra a pasta achada e o número de temas.
- **A pasta `PADS` e o `juegos.ini` tinham a mesma falha.** Com o HUB no MMCE e sem pendrive, as opções escolhidas para um
  jogo não ficavam guardadas. Agora o `juegos.ini` é criado ao lado do `launcher.elf`. Quem já tem esse arquivo no pendrive
  continua usando o mesmo.
- **O HUB não trava mais com "•", "—" ou "…" na tela.** Um erro na leitura desses caracteres deixava o programa num laço
  sem fim, sem aviso do vigia. Na 1.0.87 isso travava o HMS Media ao abrir e, com o tema Sly Cooper em 720p, travava Meus
  Jogos.
- **START no teclado confirma o texto.** A dica dizia "START Salvar", mas o HUB voltava ao início e perdia o que foi
  digitado. Vale para os teclados de Configurações, do HDD e do VMC Manager.
- **O VMC Manager mostrava cada cartão virtual duas vezes.**
- **As dicas dos botões em Configurações** dizem o que [X] faz em cada linha. Antes diziam "Editar Octetos" em todas.
- **O log só diz que o `launcher.ini` foi salvo depois de conferir a gravação.**
- **Telas que não cabiam em 480p, 480i e 1080i:**
  - os selos do cabeçalho ficavam embaixo das capas e das listas;
  - a janela de opções do jogo cortava as últimas linhas, e "Buscar Capa" não aparecia;
  - nomes compridos cobriam os códigos nas listas de jogos e de ROMs;
  - o teclado do Editor de Texto saía pela direita, e o painel do VMC Manager também;
  - em Configurações e Utilidades, a aba escolhida podia ficar fora da tela. Agora a fila de abas anda;
  - o Início não mostrava as dicas dos botões, e o logo cobria o texto da Loja.
- **Nos temas Aurora, Sly Cooper e Ocaso**, os nomes e os códigos da lista de jogos têm um fundo escuro. Antes sumiam nas
  partes claras da imagem de trás. No Sly Cooper, a faixa dourada não passa mais por cima do código do jogo.
- **O que muda também em 720p:**
  - as descrições aparecem inteiras e não quebram mais palavras no meio ("Me / mory Cards");
  - títulos e avisos compridos terminam em "..." em vez de sair da caixa ou passar por baixo de outra;
  - o Editor de Texto mostra os números das linhas, e as listas compridas têm barra de rolagem;
  - o nome do jogo cabe na etiqueta do cartucho e na capa vazia, e o disco não cobre mais "PlayStation.2";
  - o título das janelas, como "Configurar IP do Servidor SMB", não encosta mais na linha de baixo;
  - na tela de teste de vídeo, a frase "Tela apagou? Segure L2+R2+SELECT" não fica mais em cima da moldura.

### Falta provar no console
- Os temas, os `PADS` e o `juegos.ini` lidos do MMCE. O PCSX2 não emula o MMCE. O log mostra a pasta e o tempo, por
  exemplo `4 tema(s) em 'mmce0:/THEMES' (... ms)`.
- Se a letra do 480p é confortável na TV. Se não for, troque "Menu em 480p" para "Letra grande".
- O que já faltava na 1.0.87: MMCE e MX4SIO juntos, os seis botões com o BIOS 2.30, Copiar e Mover com o MMCE e o MX4SIO,
  e um jogo de PS1 pelo POPStarter.

## [1.0.87] - 2026-12-10

Corrige os quatro problemas do teste da 1.0.86 no console (os seis botões, o 720p, o jogo do pendrive que não abre e o
MX4SIO), as formas de abrir jogos que não paravam as tarefas de fundo e um defeito antigo que perdia arquivos na tela
Arquivos. Os testes feitos no PC estão em `docs/testes_1.0.87.md`, e a fonte de cada fato em `docs/sources.md`.

### Corrigido
- **Copiar e Mover, na tela Arquivos, não perdem mais o arquivo.** Na 1.0.86, copiar do pendrive para o memory card
  criava um arquivo vazio, sem erro, e Mover ainda apagava o original. O HUB abria o arquivo com o código errado. Agora:
  - o HUB confere o tamanho de cada cópia e a quantidade de arquivos da pasta antes de apagar o original;
  - se a cópia falhar ou não couber, ele apaga o pedaço, mantém o original e diz o motivo na tela;
  - copiar para a mesma pasta é recusado. Na 1.0.86 isso zerava o arquivo;
  - nomes com mais de 32 letras não vão para o memory card, que cortaria o nome.
- **O 720p fica salvo.** Na 1.0.86, passar para outro modo na lista e não confirmar gravava "Auto (SD)" por cima do
  720p já confirmado. Agora:
  - na lista de vídeo as setas só escolhem, [X] aplica e START confirma;
  - sem resposta em 30 s, ou com [O], o HUB volta para o último modo confirmado e não muda o arquivo;
  - no boot, o modo confirmado abre direto, sem pergunta.
- **L1+L2+R1+R2+START+SELECT volta do jogo para o HUB**, nos jogos abertos pelo Neutrino.
  - O `ee_core.elf` do pacote parava na tela verde ao sair do jogo. Depois disso ele ainda pedia à BIOS um programa do
    memory card, que ela não consegue abrir. O `ee_core.elf` novo corrige os dois passos.
  - O HUB aberto por essa volta travava ao carregar os drivers, porque o USB continuava ligado desde o programa
    anterior. Agora o driver de USB entra primeiro.
  - Na primeira partida de cada versão, o HUB atualiza o `mc0:/BOOT/BOOT.ELF` e mostra a porcentagem na tela.
  - Sem memory card no slot 1, os seis botões levam ao menu do PS2.
  - Segurar os seis botões até o HUB abrir não muda o vídeo: com START, L1 ou R1 junto, o HUB não os confunde com o
    SELECT do modo seguro nem com o atalho L2+R2+SELECT.
- **MX4SIO no slot 2 junto com o MMCE no slot 1.**
  - O próprio HUB recusava o MX4SIO quando o MMCE estava ativo. O driver original do MX4SIO usa uma trava diferente da
    do MMCE, e os dois mandariam ao mesmo tempo no chip que atende os dois slots. Agora os dois usam a mesma trava.
  - O HUB desistia do cartão antes de o driver olhar para ele. Agora o driver entra sozinho depois do boot, e o HUB
    procura o cartão por 15 s e mostra os jogos quando ele aparece.
- **Jogo gravado em muitos pedaços é explicado na tela.** No pendrive e no MX4SIO, o Neutrino aceita no máximo 64 pedaços
  por jogo. Acima disso, o console caía no menu do PS2 sem dizer o motivo. Agora o HUB mostra quantos pedaços são e como
  corrigir.
- **Todas as formas de abrir um jogo ou programa param as tarefas de fundo antes**, e não só o Neutrino: OPL, OPL pela
  rede, POPStarter, Ember, emuladores e `.ELF` pela tela Arquivos.
- **O motor OPL não trava mais** em "INICIANDO COM OPL...". O HUB desligava a comunicação com o processador de entrada e
  saída (IOP) e em seguida pedia a ele o arquivo do OPL.
- **O POPStarter recebe o nome do jogo no lugar certo** (`argv[0]`). Antes ele entrava no modo HDD e desistia.
- **Um `.ELF` que não abre mostra "ESTE PROGRAMA NAO ABRIU"**, e as capas voltam a carregar.
- **Telas cortadas em 480i:** a criação do memory card virtual, o aviso de carregamento pela rede e a lista de Arquivos,
  em que o item escolhido saía do painel e o nome comprido cobria o tamanho do arquivo.
- **A tela Arquivos não mostra mais "0 B livres"** onde o HUB não mede o espaço. Só o HD é medido.

### Atenção
- **Copie também a pasta `SYS-LOAD/neutrino`.** Com a pasta antiga os jogos abrem, mas os seis botões levam ao menu do PS2,
  e a tela avisa.
- **Escolha o 720p uma vez:** Configurações → Resolução de Vídeo → 720p → [X] → START.
- **MMCE e MX4SIO juntos pedem o HUB aberto pelo MMCE.** Aberto pelo pendrive, o HUB carrega o MX4SIO e não carrega o MMCE.
  A tela explica.
- Com o MX4SIO carregado, o memory card do slot 2 (`mc1:`) não responde até reiniciar. Se há um memory card nesse slot no
  boot, o driver do MX4SIO não entra.
- Se o console travar duas vezes seguidas na carga do MX4SIO, o HUB para de carregar o driver sozinho. Segurar só SELECT
  no boot também pula, mas volta o vídeo para 480i: o 720p precisa ser escolhido de novo.

### Falta provar no console
- MMCE e MX4SIO juntos, com um cartão de verdade. O PCSX2 não emula o MX4SIO, e o NULD recusa esse par.
- Os seis botões com o BIOS 2.30 e o memory card virtual do MMCE.
- Copiar e Mover com o MMCE e com o MX4SIO. No PC foram testados o pendrive e o memory card.
- Um jogo de PS1 pelo POPStarter. Ele só procura os arquivos em `mass:/POPS/`, e o HUB os guarda em outras pastas.

## [1.0.86] - 2026-12-09

### Corrigido
- **A tela não espera mais o arquivo do OPL ao mudar a rede.** Na 1.0.85, cada mudança na aba Rede das
  Configurações gravava também o `conf_network.cfg` do OPL, inclusive em `mc0:/OPL/`. No console de teste a tela
  parou 7 s. Agora a mudança salva só o `launcher.ini`.
  - O arquivo do OPL é atualizado ao abrir um jogo pela rede, com "INICIANDO VIA OPL (SMB)..." já na tela.
  - Ele só é gravado se o conteúdo mudou. O log mostra `gravado` ou `ja estava em dia` e o tempo em ms.
- **A conferência de capas roda uma vez por entrada em Meus Jogos.** Com o download ligado, a 1.0.85 conferia duas
  vezes (6145 ms e mais 1603 ms). Ela também não recomeça mais quando a rede conecta no meio, nem confere de novo
  ao abrir um console em Emuladores.
- **L1 ao entrar em Meus Jogos volta a pular as capas.** Na 1.0.85 a conferência começava antes de o HUB olhar o L1.
- **O pacote da release leva as capas em `COVER/`**, e não mais numa pasta `covers/`.

### Atenção
- Se você usa um OPL próprio com a pasta `mc0:/OPL`, a rede dele não acompanha mais cada mudança feita nas
  Configurações do HUB. Ela é atualizada quando um jogo é aberto pela rede no HUB.

## [1.0.85] - 2026-12-09

Inclui a correção da 1.0.84 (parada segura das tarefas ao iniciar um jogo).

### Alterado
- **Capas dos jogos PS2 num lugar só, como no NULD.** Cada jogo de Meus Jogos tem a capa em `COVER/` no
  dispositivo de onde o HUB iniciou: `<SERIAL>.c16` e `<SERIAL>_s.c16`, por exemplo `SLUS-21065.c16`.
  - HUB no MMCE (`mmce0:/launcher.elf`) → `mmce0:/COVER`; HUB no pendrive → `mass0:/COVER`.
  - O memory card nunca guarda capas: nesse caso vale `mass0:/COVER`.
- **A tela lê um arquivo por capa.** Ela só abre o `.c16` do jogo e não procura mais imagens em outras pastas ou
  em outros dispositivos. Até a 1.0.84, cada capa ausente fazia testar até 47 nomes × 6 extensões em até 11 pastas
  de até 5 dispositivos.
- **A conferência de capas abre um arquivo por jogo**, com a trava do SIO2 quando a pasta fica no MMCE ou no
  MX4SIO. Antes, ela fazia a busca de imagens inteira para cada jogo, sem essa trava. O log mostra quanto tempo
  levou: `covers_dl: conferencia em mmce0:/COVER: N jogos em X ms (...)`.
- **Imagens que você já tem são convertidas uma vez.** Um jogo sem `.c16` tem a imagem convertida para o par
  `.c16` em `COVER/`, uma vez só, com no máximo 8 tentativas por jogo. A imagem original não é apagada. Os lugares
  lidos são:
  - `COVER/<SERIAL>.png|jpg`;
  - a pasta `ART` do OPL (`<SERIAL_OPL>_COV.png|jpg`) no dispositivo do HUB e no do jogo;
  - a pasta antiga `covers/`.

  A conferência e a conversão rodam também com o download de capas desligado.
- **Download e compartilhamento SMB gravam só o `.c16`.** Imagem baixada que não decodifica entra no cache de
  falhas (`DECODE_FAIL`) e não é baixada de novo a cada boot. A capa no SMB é lida direto para a memória: antes,
  cada nome procurado e inexistente criava e apagava um arquivo em `COVER/`.
- **Capa nova recarrega só o card do jogo**, e não mais todas as capas da tela.
- **Uma tarefa de capas em sequência:** conferir, converter e baixar, com prioridade abaixo do carregador da tela.
  A busca nos PNGs de emulador saiu da partida do HUB e passou para essa tarefa.
- **"Buscar Capa" no menu do jogo PS2** usa o mesmo caminho: confere, converte a imagem local e baixa.

### Atenção
- Capas que estão em outro dispositivo não aparecem mais. Exemplo: `mass0:/COVER` com o HUB no MMCE. Copie a
  pasta `COVER` para o dispositivo do HUB.
- Arquivos `.c16` com nome no formato do OPL (`SLUS_210.65.c16`) não são mais lidos. Renomeie para
  `SLUS-21065.c16` ou deixe o download baixar de novo.
- O modo emulador (ROMs e PS1/POPS) continua com a busca antiga de capas.

## [1.0.84] - 2026-12-08

### Corrigido
- **Travamento ao iniciar um jogo pelo Neutrino.** Antes de iniciar o jogo, o HUB derrubava à força (`TerminateThread`) as tarefas de capas e de ícones de save. Quando uma delas estava no meio de um acesso a arquivo, morria segurando duas travas: a do barramento SIO2 e a trava única de acesso a arquivos (fileXio). A partir daí, nenhuma leitura ou gravação terminava, nem a do log, e o HUB parava em "INICIANDO COM NEUTRINO...". A foto da tela do vigia na 1.0.83 comprovou isso:
  - a tarefa de capas não existia mais, mas o SIO2 continuava preso por ela;
  - a tarefa principal e o vigia esperavam pela mesma trava de arquivos havia quase 1 minuto.
- Agora o HUB **pede** que as tarefas de capas, de download de capas e de ícones parem. Cada uma confere o pedido entre um arquivo e outro, inclusive no meio da busca de nomes de capa. Quando vê o pedido, solta as travas e fica parada. Só então o HUB a apaga.
- O HUB espera no máximo 10 segundos por tarefa. Se uma tarefa não parar nesse tempo, ela não é derrubada e o log avisa qual foi.
- O log registra quanto tempo cada tarefa levou para parar, nas linhas que começam com `Partida:`.

O vigia da 1.0.83 continua ativo: o travamento em Meus Jogos com o download de capas ligado ainda está em investigação.

## [1.0.83] - 2026-12-08

Versão só de diagnóstico: nada foi corrigido. Substitui a 1.0.82 no teste.

### Alterado
- **Retrato na tela quando o acesso a arquivos trava:** todo acesso a arquivo do PS2 (pendrive, MMCE, Memory Card) passa por uma fila única no IOP. Se ela parar, nem o log nem o `vigia.txt` conseguem ser gravados. Agora o vigia pede a gravação a uma tarefa separada. Se depois de 8 segundos a gravação não terminou e o programa principal continua parado, ele **mostra o retrato na TV** com a tela de texto do ps2sdk, que escreve direto no chip gráfico, sem passar pelo IOP. A tela se atualiza a cada 10 segundos.
- **Operação de arquivo de cada tarefa:** o retrato mostra, para cada tarefa, o que ela está fazendo com arquivos (`open`, `read`, `write`, `close` ou `stat`), em qual arquivo e há quanto tempo. Isso vale para tudo que passa pela biblioteca C: `fopen`/`fread` das capas e ícones, o log e o `printf`.
- `vigia.txt` agora fica na mesma pasta do `launcher.log` (na 1.0.82 ia para o outro dispositivo). Como a fila do IOP é única, trocar de dispositivo não ajudava.
- O vigia só começa a contar depois do primeiro quadro desenhado. Os avisos falsos durante o boot (13 s carregando a lista de jogos) deixam de aparecer.
- O vigia para de agir antes de passar o controle para um jogo ou ELF (Neutrino, OPL, emuladores, ELF pelo Gerenciador).
- A compilação gera `launcher.map`, que traduz os endereços `f=...` do retrato em nomes de função.

## [1.0.82] - 2026-12-08

Versão só de diagnóstico: nada foi corrigido.

### Alterado
- **O vigia não fica mais preso junto com o log:** no travamento da 1.0.81, o log parou de vez sem nenhum aviso do vigia. Dois motivos foram confirmados no código e no log:
  - toda linha de log passa por uma única trava, então uma gravação emperrada no pendrive prende todas as tarefas que tentam registrar algo, inclusive o vigia;
  - a tarefa principal roda com prioridade 1 e o vigia rodava com prioridade 2, mais baixa. Se a tarefa principal ficasse num laço sem pausa, o vigia não chegava a rodar.

  Agora o vigia roda com prioridade 0 e, quando detecta um problema, grava um **retrato completo** direto em `vigia.txt`, sem passar pela trava do log e no outro dispositivo: `mmce0:/vigia.txt` se o log está no pendrive, e `mass0:/vigia.txt` se está no MMCE.
- **O retrato inclui:**
  - o último passo da tarefa principal e da verificação de capas;
  - quem está gravando no log, em que fase (`open`/`write`/`close`) e há quanto tempo;
  - quem segura o barramento SIO2;
  - o **estado de cada tarefa do sistema**: rodando, pronta, esperando trava (e qual) ou dormindo, com a prioridade de cada uma.
- O vigia também dispara quando uma gravação de log fica presa por 3 segundos ou mais, mesmo que a tarefa principal ainda esteja andando.

## [1.0.81] - 2026-12-08

Versão só de diagnóstico: nada foi corrigido, só se registra mais coisa no log.

### Adicionado
- **Vigia (`watchdog.c`):** uma tarefa separada confere a cada segundo se o programa principal está andando. Se ele parar por 3 segundos ou mais, grava `Vigia: ... PARADA ha Ns | passo='...' | capas_dl='...' | SIO2 dono=...`, mostrando o último passo do programa, o último passo da verificação de capas e qual tarefa segura o barramento do MMCE/MX4SIO/Memory Card.
- **Gerenciador de Arquivos:** `inicio`/`fim` da rede e do SMB na entrada, os caminhos dos dois painéis, os 3 primeiros quadros desenhados e cada pasta listada (`Filer: listar ... inicio/fim`).
- **Verificação de capas:** uma linha `covers_dl: verificar N/total SERIAL inicio/fim` por jogo.
- **Sistema:** no boot, a versão e a região da BIOS (`rom0:ROMVER`), a prioridade da tarefa principal e a memória do EE. A linha `Vida:` passou a mostrar também o dono do barramento SIO2 e a memória do EE.

### Observação
- **Temperatura:** o ps2sdk só lê o sensor de temperatura do Mechacon pelo lado do IOP (`cdvdman` exportação 152, firmware ≥ 5.04, só nas BIOS mais novas). O programa principal roda no EE e não tem essa chamada. Ler a temperatura exige um módulo IOP próprio, que fica para depois.

## [1.0.80] - 2026-12-08

### Adicionado
- **Atalho de emergência de vídeo (`app.c`):** segure **L2+R2+SELECT por 2 segundos** em qualquer tela para voltar a 480p. O modo fica gravado no `launcher.ini`. Serve para quando a TV perde a imagem no meio do uso (relato em 720p no SCPH-90001 com adaptador HDMI), situação em que as saídas do boot não ajudam. A dica aparece na tela de padrão de vídeo das Configurações.
- **Pulso de vida no log:** a cada 10 s o log recebe uma linha `Vida: t=... tela=... quadros=... modo=...`. Se essas linhas continuarem depois que a TV apagar, o programa está vivo e o problema é de sinal. Se pararem, é travamento.
- **Registro do vídeo no log (`gfx.c`):** cada troca de modo grava o modo e a posição e o tamanho da imagem no sinal (DX, DY, DW, DH).

### Observação
- Testar a imagem 720p na posição do SMS (DX 302 / DY 24) não resolveu o apagamento, então a posição padrão continua a mesma.

## [1.0.79] - 2026-12-08

### Corrigido
- **BOOT.ELF no MMCE ainda falhava (`boot_installer.c`):** o teste da 1.0.78 mostrou que o MMCE recusa gravar dados direto da memória do programa (nada era gravado, errno=1) e recusa `O_TRUNC` em arquivo existente. Agora cada bloco é copiado para um buffer alinhado antes de gravar, e o arquivo antigo é apagado antes. O log mostra em que byte e com qual erro a gravação parou, se parar.
- **Travamento ao buscar ícone de save (`save_icon.c`):** o log da 1.0.78 mostrou o console travando na busca de ícone de um jogo. Com o MMCE ativo, a busca não lê mais nenhum Memory Card. A tarefa de ícones também passou a ter prioridade menor que a tela, para não congelá-la. Cada passo da busca vai para o log.
- **Log no MMCE (`log.c`):** as linhas também são gravadas a partir de um buffer alinhado.

## [1.0.78] - 2026-12-08

### Corrigido
- **BOOT/BOOT.ELF de 4 KB no MMCE (`boot_installer.c`):** o instalador gravava o arquivo de uma vez e o MMCE (SD2PSX) guardava só os primeiros 4096 bytes, mas o assistente dizia "sucesso" e o BOOT.ELF não subia. Agora grava em blocos de 2 KB, primeiro em `BOOT.TMP`, relê e compara byte a byte antes de trocar. Se não conferir, apaga o arquivo incompleto e mostra quantos bytes ficaram gravados.
- **Log não aparecia no cartão SD do MMCE (`log.c`):** o arquivo ficava aberto e o MMCE só grava no SD ao fechar, então um travamento apagava tudo. Agora cada linha abre, acrescenta e fecha o `launcher.log`. A primeira linha diz onde o log está sendo gravado.
- **Travamento em Meus Jogos com MMCE (`save_icon.c`, `scan.c`, `covers_mgr.c`, `irx_loader.c`):** a busca de ícones de save lia o Memory Card no mesmo slot do MMCE enquanto a varredura e as capas também usavam o barramento SIO2. Agora o slot do MMCE não é lido como Memory Card, e MMCE, MX4SIO e Memory Card são acessados por uma tarefa de cada vez.

### Adicionado
- **Modo diagnóstico:** segure **L1** ao entrar em Meus Jogos para abrir a tela sem rede, capas, SMB e ícones de save. Se assim não travar, o culpado é uma dessas partes.
- **Log por etapas:** a entrada em Meus Jogos registra `inicio` e `fim` de cada etapa (varredura, rede, capas, SMB, primeiras capas e ícones). Depois de um travamento, a última linha `inicio` sem `fim` mostra onde parou.

### Observação
- Downloads de capas também gravam arquivos maiores que 4 KB e, no MMCE, podem ficar cortados da mesma forma. Isso será corrigido à parte, depois de confirmado.

## [1.0.77] - 2026-12-08

### Corrigido
- **Jogos no MMCE (SD2PSX / MemCard PRO 2):** ao iniciar o HUB pelo `mmce0:`, os jogos encontrados eram marcados como **HOST** (PCSX2) e os arquivos eram procurados em `host:`, que não existe no console. Agora são **MMCE**, iniciados no Neutrino com `-bsd=mmce -dvd=mmce:...` (sem `-bsdfs`, conforme o README do Neutrino).
- **Assistente inicial em 480i/576i:** nome e valor de cada opção ficavam sobrepostos; agora o valor fica na linha de baixo. Rodapé com os ícones de botões PlayStation, como nas outras telas.
- **Assistente: "mmce0: ausente":** a mensagem escondia o motivo real da falha ao gravar `BOOT/BOOT.ELF`; agora mostra o erro verdadeiro e registra no log.
- **Gerenciador de Arquivos:** nova aba **MMCE** (antes o MMCE só aparecia em DEVS). Em telas estreitas as abas usam nomes curtos (MC0, MC1, USB, MX4, SMB, HDD, DEV, MMC) para não sobrepor.

### Adicionado
- **Log no console real:** o HUB grava `mass0:/launcher.log` no pendrive (ou na pasta do launcher, exceto Memory Card). O log do boot anterior fica em `launcher_prev.log`, para diagnosticar travamentos depois de reiniciar. Registra o dispositivo de boot, a entrada em Meus Jogos (rede, capas, SMB) e cada jogo selecionado.

## [1.0.76] - 2026-12-07

### Adicionado
- **Ajustar Tela (Configurações → Geral → Ajustar Tela):** corrige imagem cortada, grande demais ou deslocada pela TV/conversor (overscan), principalmente em **720p**. D-Pad move a imagem, L1/R1 mudam o tamanho (80% a 100%), Triângulo volta ao padrão, ✕ salva. O ajuste é salvo **para cada modo de vídeo** no `launcher.ini` (`screen_adj_<modo>=x,y,tamanho`) e aplicado já no boot. Quatro bordas amarelas mostram o limite da área visível. Em **720p** a posição é movida no próprio sinal de vídeo (registro `DISPLAY` DX/DY do GS), porque a calibração de fábrica (DX=300, DY=27) foi feita num SCPH-75001 com adaptador HDMI e outros consoles/adaptadores (ex.: SCPH-90001) deslocam a imagem.

### Corrigido
- **Modo seguro SELECT no boot (`main.c`, `pad.c`):** o controle era lido antes de ficar pronto (`padGetState` ainda não `STABLE`), então o atalho nunca funcionava. Agora espera o controle (até 1 s) e força **Auto (480i/576i)**, gravando o modo seguro no `launcher.ini`.
- **Rede de segurança de vídeo (`app.c`, `settings.c`):** a confirmação automática após 2 s não detectava tela preta (o programa continua rodando). Agora, em modos HD/VGA (no boot e ao trocar em Configurações), aparece um aviso pedindo **START ou ✕ para manter**; sem confirmação em **30 s** (tempo para adaptadores HDMI sincronizarem), volta sozinho para **Auto (480i/576i)** na mesma sessão.
- **`launcher.ini` lido de um lugar e gravado em outro (`ini.c`):** `ini_save()` grava no mesmo arquivo de onde a configuração foi lida (boot por `mc1:`, `hdd0:` ou `mass:/SYS-CONF` perdiam as alterações). Linha do ini ampliada para 512 caracteres.
- **Telas fora do lugar em 480i/576i (`utilities.c`, `popstarter.c`, `neutrino.c`, `emu_manager.c`, `opl_smb.c`):** modais e telas de inicialização usavam 1280×720 fixo; agora centralizam e limitam o tamanho pela resolução real.
- **Saída de vídeo do console (`gfx.c`):** a troca automática YPbPr/RGB feita para a UI é desfeita antes de iniciar jogos/apps (`gfx_shutdown`), evitando imagem verde/roxa em cabo RGB/SCART.
- **MX4SIO (`irx_loader.c`):** identificação pelo nome do driver BDM (`sdc`) em vez de "unidade nova", que confundia pendrive USB montado com atraso; driver que não fica residente não é recarregado a cada chamada.
- **Reset do IOP (`irx_loader.c`):** falhas de `sio2man`/`mcman`/`mcserv`/`padman` são registradas; se o `sio2man` embutido falhar, usa `rom0:XSIO2MAN/XMCMAN/XMCSERV/XPADMAN`.
- **`BOOT/BOOT.ELF` (`boot.c`):** removidos os caminhos `hdd0:` (o BOOT.ELF não carrega drivers de HDD e o formato do caminho era inválido).
- **Ícones de save (`ini.c`):** a URL de exemplo `SEU_USUARIO` (que sempre falhava) foi removida; o download fica inativo até `save_icons_url` ser configurado.

### Observação
- As versões 1.0.57 a 1.0.75 não foram registradas aqui; as mudanças de vídeo e fontes dessas versões estão em `RELATORIO-*.md`.

## [1.0.56] - 2026-12-07

### Adicionado
- **Suporte completo a MX4SIO e MMCE (SD2PSXTD / MemCard PRO 2):**
  - Reset limpo de IOP em hardware real (`SifIopReset`) com módulos `ps2sdk` (`sio2man.irx` / `freesio2`, `mcman.irx`, `mcserv.irx`, `padman.irx`), garantindo compatibilidade de `mx4sio_bd.irx` e `mmceman.irx` inclusive no **SCPH-90001**.
  - Embutido `mmceman_irx` com detecção de conflito mútuo de barramento SIO2 entre `mx4sio_bd` e `mmceman`, além de carregamento automático no boot quando iniciado via `mmce0:`/`mmce1:`.
  - Detecção dinâmica de unidade `mass0:`..`mass3:` para MX4SIO em `irx_loader.c`, `scan.c`, `neutrino.c` e `vmc.c` (gerando `-bsd=mx4sio`, `-dvd=mx4sio:...` e `-mc0=mx4sio:...` mesmo quando o MX4SIO monta em `mass0:` sem USB conectado).
- **Gerenciador de Arquivos (`filer.c`, `filemanager.c`):**
  - Nova aba dinâmica **`DEVS`** (`devs:/`) no estilo wLaunchELF/LaunchStation listando `mc0:/`, `mc1:/`, unidades `massN:/` montadas (rotulando o MX4SIO como `MX4SIO:/`), `mmce0:/`, `mmce1:/`, `smb:/`, `hdd0:/` e `host:/`, além das abas dedicadas `USB` e `MX4SIO`.
- **Inicializador `BOOT/BOOT.ELF` (`boot.c`) e Assistente (`wizard.c`, `boot_installer.c`):**
  - `BOOT/BOOT.ELF` agora reseta o IOP em hardware real, embute `freesio2` + `mx4sio_bd` + `mmceman` e busca `launcher.elf` em duas fases no SIO2 cobrindo **USB (`mass0:`..`mass2:`), MX4SIO, MMCE (`mmce0:`/`mmce1:`), Memory Card (`mc0:`/`mc1:`), HDD (`hdd0:`) e `host:`**.
  - Assistente inicial (`wizard.c`) com **pré-visualização de vídeo em tempo real** ao trocar a resolução, modo `576i PAL`, atalho de emergência `SELECT` para retornar a `480i` e instalação de `BOOT/BOOT.ELF` em `mc0:`, `mc1:`, `mass0:`, `mass1:`, `mmce0:` e `mmce1:`.
- **Modos de Vídeo e Compatibilidade AV/YPbPr (`gfx.c`, `settings.c`, `ini.c`, `main.c`):**
  - Padrão de boot seguro em `480i Nativo (NTSC)` (compatível com adaptadores AV-to-HDMI e CRTs), troca ao vivo entre `720p`, `1080i`, `480p`, `480i` e `576i`, configuração automática de `osd.videoOutput = 1` (YPbPr) para modos HD/progressivos e atalho `SELECT` no boot para forçar `480i`.

### Corrigido
- **Travamento no boot do SCPH-90001:** carga do `mx4sio_bd.irx` movida para após a inicialização do vídeo (`gfx_init_mode`) e sobre `sio2man.irx` (`freesio2`) em vez de `rom0:SIO2MAN`.
- **Reprodução OGG e playlists M3U no HMS Player (`1.0.50`):** removidos símbolos `.globl` conflitantes da libc em `SMS_Utils.S` e integrado `SMS_OGG.c` nativo em `hms_engine.c`.

## [1.0.43] - 2026-12-02

### Adicionado
- **Tema Dragon Ball Z (`dragonballz`) e coleção de temas em `nuld/themes/`** (`dragonballz`, `crash_tropical`, `sly_midnight`, `spartan_red`, `black_neon`).
- **Visualização e HUD Dragon Ball Z:** tags inclinadas em paralelogramo (`SLUS`, `PS2`, `USB`/`SMB`, `480P`), card inclinado do Memory Card Virtual com leitura real de saves/KB via `vmc_fs`, aura dourada na capa selecionada, indicador `SEL XX / NN` e ticker inferior com bordas `#FFD60A`.
- **Ícones dos botões PlayStation (`theme_draw_ps_hint_icon`)** replicados de forma uniforme em todas as telas do HUB (`hub.c`, `games.c`, `emulators.c`, `filemanager.c`, `downloads.c`, `store.c`, `settings.c`, `utilities.c`, `hms.c`, `text_editor.c`).
- **Extração nativa de ícones 3D de saves (`save_icon.c`):** leitura de `icon.sys` e modelo 3D diretamente de VMCs (`mass:/`, `mass0:/`, `host:`) e Memory Cards físicos (`mc0:`, `mc1:`), exibidos no canto inferior esquerdo da capa nas vistas Carrossel, Grade e Lista.
- **Site de documentação em `site/` e deploy automático via GitHub Actions** (`.github/workflows/pages.yml` + `scripts/check_site.py`).

### Corrigido
- **Ícones 3D de save invisíveis na tela (`gfx.c`):** corrigido `gfx_mesh()` quando `mesh_z < 0` por limite de VRAM, mantendo renderização no `mesh_fb` com ordenação back-to-front.
- **Re-download repetido e lentidão nas capas (`covers_mgr.c`):** `covers_has_cover()` agora reconhece `.c16` existentes, o downloader usa chave `game_id|filename`, `covers_load_c16_dim()` prioriza o cache rápido `.c16` e `covers_find_file()` pula pastas inexistentes.
- **Legibilidade da vista em Lista no tema Dragon Ball Z (`games.c`):** caixas não selecionadas em laranja (`#C84E00`) e selecionada em azul (`#0E3B8C`) com borda `#FFD60A`.
- **Travamento ao abrir a Loja (`store.c`):** tela substituída por aviso *"EM DESENVOLVIMENTO"* sem chamadas bloqueantes, com retorno pelo botão `X` (ou `O`).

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
