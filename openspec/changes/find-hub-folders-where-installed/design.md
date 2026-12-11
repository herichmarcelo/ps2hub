# Design

## Context

Os motivos estão em `proposal.md` ("Why"). Estado do código na 1.0.87:

- `theme_init` roda em `app_init` (`src/app.c:54`), depois dos drivers e do `launcher.ini`. Quando ela roda, o MMCE já
  responde: o `launcher.ini` foi lido dele antes (86a:11, e o tema só em 86a:27).
- `theme_scan` abre cada pasta da lista e, para cada tema, tenta abrir `theme.ini`, `fondo.jpg` e `fondo.png`.
- A busca dos ícones (`theme_apply_hub_icons`) percorre a lista inteira de novo quando o tema não tem imagem.
- A troca de tema em Configurações (`src/ui/settings.c`, `theme_set_current_by_index`) roda com as tarefas de fundo
  ativas.
- Já existem duas cópias da função que diz a casa do HUB: `ini_get_boot_root` (`src/util/ini.c:16`) e
  `get_active_root` (`src/games/covers_mgr.c:30`).

## Goals / Non-Goals

**Goals:**
- Tema, perfil de controle e opção de jogo funcionam com o HUB no MMCE ou numa pasta qualquer.
- Quem já tem essas pastas no pendrive não percebe diferença.

**Non-Goals:**
- Juntar as duas funções da casa do HUB. A das capas tem regras próprias (memory card) e está em uso no console.
- Copiar pastas de um dispositivo para outro.

## Decisions

### 1. A casa vem de `ini_boot_root`
- `ini_get_boot_root` passa a ser pública, com o nome `ini_boot_root`. Ela já dá `mmce0:` ou `mass0:/PS2HUB`.
- Com o HUB aberto de um memory card ela devolve `mass:`, que é o primeiro lugar da lista antiga.

### 2. Ordem da busca dos temas
1. `<casa>/THEMES`, `<casa>/THEME`
2. `mmce0:/THEMES`, `mmce0:/THEME`, só com o driver do MMCE carregado
3. a lista da 1.0.87

- **Por que a casa primeiro:** é o que o usuário pediu e é a regra que ele já escolheu para as capas
  (`docs/sources.md`, "Decisões").
- **`mmce1:` fica de fora:** no console do usuário o slot 2 é do MX4SIO. Com o HUB instalado em `mmce1:`, a casa já é
  `mmce1:`.
- **Sem repetir:** `theme_scan` já ignora tema com chave repetida. Para não abrir o mesmo pendrive de novo, uma pasta
  da lista antiga é pulada quando é a própria casa. `mass:` e `mass0:` contam como o mesmo lugar.

### 3. O tema guarda a pasta onde foi achado
- Cada tema achado guarda a raiz (`dir`). Os ícones vêm de `<dir>/hub_icons.bin`, com uma abertura só.
- Tema que já vem no programa e não foi personalizado não tem pasta: a busca dos ícones nas raízes continua para ele,
  para quem só colocou `THEMES/<tema>/hub_icons.bin`.

### 4. Trava do barramento
- `sio2_lock` não é recursiva (`docs/sources.md`, "Travas e tarefas no EE"). Por isso a trava fica em funções que só
  abrem, leem e fecham: listar uma pasta, testar um arquivo e ler um arquivo inteiro para a memória.
- A lista da pasta é lida inteira com a trava e fechada antes de abrir os temas.
- A decodificação da imagem roda sem a trava.

### 5. Leitura da imagem
- Bloco a bloco de 32 KB, sem o buffer do C (`setvbuf` sem buffer), e avisando o vigia a cada bloco.
- **Por quê:** a maior imagem do pacote tem 2.858.711 bytes (`THEMES/dragonballz/fondo.png`). O vigia acusa travamento
  quando a tarefa principal para. O tempo dessa leitura no MMCE não foi medido; o log passa a mostrar.

### 6. `juegos.ini`: o que existe vale
- A 1.0.87 lia do primeiro que existisse e gravava sempre em `mass:`. Com as opções num lugar e a gravação em outro,
  as dos outros jogos se perderiam de vista.
- Agora leitura e gravação usam a mesma função para escolher o arquivo.
- A casa entra por último na leitura: quem já tem o arquivo no pendrive continua com ele.
- **Gravar no MMCE:** do mesmo jeito que o `launcher.ini`, que já fica guardado lá (`proposal.md`, "Fatos").

## Risks / Trade-offs

- **Boot um pouco mais longo no MMCE:** abrir um arquivo no MMCE custou perto de 24 ms na conferência de capas
  (1654 ms para 69 jogos, 86a:275). Com 4 temas são até 12 aberturas, cerca de 0,3 s (E). O log vai mostrar o tempo.
- **PCSX2 não imita o MMCE:** a regra "onde o HUB está instalado" é testada com o HUB numa pasta do pendrive. A
  leitura no MMCE de verdade só o console prova.
