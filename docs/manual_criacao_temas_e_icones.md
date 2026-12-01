# Manual de Criação de Temas e Ícones — PS2 HUB

Este guia detalha o funcionamento do sistema de temas e ícones do **PS2 HUB**, documenta a implementação do tema **Sly Cooper** e explica passo a passo como criar novos temas completos e customizar ícones para qualquer usuário ou desenvolvedor.

---

## 1. Estrutura do Tema Sly Cooper

O tema `slycooper` foi desenvolvido como uma personalização temática completa inspirada na franquia *Sly Cooper* (Sucker Punch / Sony), focando em uma estética stealth noturna com tons de azul meia-noite e acentos em amarelo néon / ouro.

### Arquivos do Tema (`THEMES/slycooper/`)

```
THEMES/slycooper/
├── theme.ini              # Configuração de cores, nome e comportamento visual
├── fondo.jpg              # Papel de parede noturno (Paris / telhados)
├── logo.png               # Emblema oficial da máscara do Sly Cooper
├── hub_icons.bin          # Atlas binário otimizado para o PS2 (33 KB)
├── 01_meus_jogos.png      # Imagem fonte do ícone Meus Jogos (Controle)
├── 02_emuladores.png      # Imagem fonte do ícone Emuladores (PlayStation 1)
├── 03_arquivos.png        # Imagem fonte do ícone Arquivos (Baú)
├── 04_utilidades.png      # Imagem fonte do ícone Utilidades (Caixa de Ferramentas)
├── 05_loja.png            # Imagem fonte do ícone Loja (Saco de Moedas do Sly)
└── 06_configuracoes.png   # Imagem fonte do ícone Configurações (Fita / Ferramentas)
```

### Configuração do `theme.ini` do Sly Cooper
```ini
# Sly Cooper - Master Thief: official PS2 HUB Edition
# Nocturnal high-contrast stealth theme with Cooper Blue & Neon accents.
nombre = Sly Cooper - Master Thief
base = nuld
hub_cards = 0
hub_icon_size = 80

[colores]
fondo = 040A18
panel = 08142C
fila = 0F2554
borde = 0077FF
tenue = 4A6080
texto = FFFFFF
texto2 = A0C4FF
etiqueta = 688BB5
acento = FFCC00
acero = 0A1B3A
inverso = 040A18
```

---

## 2. Como Criar um Novo Tema (Passo a Passo)

### Passo 1: Escolha o Identificador e Crie a Pasta
O nome da pasta define a chave (`key`) do tema. Crie a pasta em um dos seguintes locais suportados pelo console:
- **Pendrive / HD USB:** `mass:/THEMES/<seu_tema>/`
- **Host PCSX2:** `host:THEMES/<seu_tema>/` ou na pasta `debug/THEMES/<seu_tema>/`
- **Memory Card:** `mc0:/THEMES/<seu_tema>/`

> **Regra de nomenclatura:** Use letras minúsculas sem espaços ou acentos (ex: `cyberpunk`, `retro_green`, `god_of_war`).

---

### Passo 2: Crie o Arquivo `theme.ini`
Na raiz da pasta do seu tema, crie o arquivo `theme.ini`.

```ini
nombre = Meu Tema Personalizado
base = nuld
hub_cards = 0
hub_icon_size = 80

[colores]
fondo = 101014
panel = 181820
fila = 22222E
borde = 3A3A4C
tenue = 55556A
texto = EEEEEE
texto2 = AAAAAA
etiqueta = 777788
acento = 00E5FF
acero = 2A2A38
inverso = 101014
```

### Tabela de Configurações do `theme.ini`

| Chave | Tipo | Descrição |
|---|---|---|
| `nombre` ou `name` | Texto | Nome de exibição nas configurações e no seletor de temas |
| `base` | Texto | Tema nativo base para herdar fontes e estilo (`nuld`, `aurora`, `cristal`, `ocaso`, etc.) |
| `hub_cards` | `0` ou `1` | `0` = Menu Hub limpo (apenas ícones HD flutuantes)<br>`1` = Modo clássico com caixas/cartões de PS2 |
| `hub_icon_size` | Número | Tamanho do ícone central ativo em pixels (Padrão: `80`) |

### Tabela de Cores (Seção `[colores]`)
Todas as cores são informadas em formato Hexadecimal RGB (`RRGGBB`):

| Cor | Elementos Afetados no Sistema |
|---|---|
| `fondo` | Fundo principal da tela (usado caso não haja `fondo.jpg`) |
| `panel` | Fundo de janelas, caixas de diálogo, cards e listas |
| `fila` | Fundo de itens selecionados em tabelas e listas |
| `borde` | Linhas divisórias, contornos de janelas e bordas finas |
| `tenue` | Linhas inativas, itens desabilitados ou atenuados |
| `texto` | Títulos principais e textos de alto contraste |
| `texto2` | Subtítulos, descrições secundárias e cabeçalhos de coluna |
| `etiqueta` | Rodapés, seriais de jogos, relógio e contadores |
| `acento` | Cor principal de destaque, cursores ativos, seleções e neon |
| `acero` | Barras de rolagem, trilhos e preenchimentos neutros |
| `inverso` | Cor de texto quando desenhado em cima de um fundo com cor `acento` |

---

## 3. Como Funcionam os Ícones do Hub

O carrossel principal do PS2 HUB exibe **6 opções de navegação fixas**:

| Slot | Nome do Arquivo | Função no Sistema |
|:---:|---|---|
| **0** | `01_meus_jogos.png` | Iniciar jogos via OPL / Neutrino |
| **1** | `02_emuladores.png` | Emuladores retrô (SNES, Genesis, PS1) |
| **2** | `03_arquivos.png` | Gerenciador de Arquivos (Filer) |
| **3** | `04_utilidades.png` | Gerenciamento de MC, VMC e HDD |
| **4** | `05_loja.png` | Catálogo de Homebrews e Downloads |
| **5** | `06_configuracoes.png` | Configurações de Rede, Vídeo e Sistema |

### Arquitetura de Memória de Vídeo (GS / VRAM do PS2)

O PlayStation 2 possui apenas **4 MB de VRAM compartilhada**. Carregar 6 imagens PNG individuais descompactadas em RGBA32 exigiria centenas de kilobytes adicionais de alocação contínua de memória e causaria lentidão ou travamentos.

Para garantir **60 FPS cravados e estabilidade absoluta**, o sistema utiliza a tecnologia de **Texture Atlas Indexado (8bpp + CLUT)**:
- Todas as 6 imagens de ícones são agrupadas em um único arquivo de textura de **256×128 pixels**.
- O formato utilizado é o **GS_PSM_8 (8 bits por pixel)** acompanhado de uma paleta de 256 cores (**CLUT**).
- **Tamanho total do arquivo:** Exatamente **33.792 bytes (33 KB)**.
- O PS2 HUB faz o upload de todo o conjunto de ícones para a VRAM em uma única operação de DMA de frações de milissegundo.

### Estrutura do Texture Atlas (256×128)

```
       X: 0                 X: 64                X: 128               X: 192        X: 256
 Y: 0  +--------------------+--------------------+--------------------+---------------+
       | Slot 0: Meus Jogos | Slot 1: Emuladores | Slot 2: Arquivos   | Slot 3: Utils |
       | (64x64)            | (64x64)            | (64x64)            | (64x64)       |
 Y: 64 +--------------------+--------------------+--------------------+---------------+
       | Slot 4: Loja       | Slot 5: Config     | Emblema Logo Tema                  |
       | (64x64)            | (64x64)            | (x: 143, y: 65, w: 98, h: 62)      |
Y: 128 +--------------------+--------------------+------------------------------------+
```

### Como Gerar o Arquivo `hub_icons.bin` Automaticamente

Você não precisa criar o arquivo binário na mão. O projeto inclui o script automatizado `scripts/generate_sly_hub_icons.py`.

1. Coloque seus 6 ícones em formato PNG transparente (recomenda-se 256×256 ou 512×512) com os nomes:
   - `01_meus_jogos.png`
   - `02_emuladores.png`
   - `03_arquivos.png`
   - `04_utilidades.png`
   - `05_loja.png`
   - `06_configuracoes.png`
   - `logo.png` (opcional: emblema para o cabeçalho)
2. Execute o gerador:
   ```bash
   python scripts/generate_sly_hub_icons.py
   ```
3. O script criará o arquivo `hub_icons.bin` pronto e validado.
4. Copie o `hub_icons.bin` para a pasta do seu tema (`THEMES/<seu_tema>/hub_icons.bin`).
5. **Pronto!** O PS2 HUB detecta o arquivo automaticamente ao carregar o tema e aplica seus ícones na hora.

---

## 4. Tabela de Medidas e Modelos (Templates)

Para garantir máxima fidelidade visual em TVs CRT e monitores HD/4K via 720p, utilize as medidas abaixo:

| Item | Arquivo | Resolução Recomendada | Formato / Profundidade | Notas de Design |
|---|---|:---:|:---:|---|
| **Papel de Parede** | `fondo.jpg` | **1280×720** (16:9) | JPEG (Qualidade 85-90%) | Evite excesso de detalhes brilhantes no centro onde ficam os ícones |
| **Emblema do Cabeçalho** | `logo.png` | **196×124** ou proporcional | PNG Transparente | Ícone estilizado do tema que substitui a marca clássica no topo esquerdo |
| **Ícones do Hub (Fonte)** | `01_meus_jogos.png` ... | **256×256** até **512×512** | PNG Transparente (RGBA) | Desenhos centralizados, com bordas limpas e sem cortes nas bordas |
| **Atlas do Console** | `hub_icons.bin` | **256×128** | Binário 8bpp + CLUT | Gerado pelo script `generate_sly_hub_icons.py` (33.792 bytes) |

---

## 5. Como Ativar o Novo Tema no Console

Existem duas formas de ativar o seu tema:

### Método A: Pelo menu de Configurações
1. Abra o PS2 HUB no console ou PCSX2.
2. Navegue até o menu **Configurações**.
3. Selecione a opção **Tema**.
4. Seu tema aparecerá listado pelo nome configurado na diretiva `nombre = ...` do `theme.ini`.
5. Pressione **(X)** para aplicar. A preferência será salva automaticamente no seu Memory Card / USB.

### Método B: Pelo arquivo `launcher.ini`
Você pode definir o tema como padrão do sistema editando diretamente o `launcher.ini` na raiz do USB ou em `mc0:/SYS-CONF/launcher.ini`:

```ini
[System]
theme=nome_da_pasta_do_tema
```
*(Por exemplo: `theme=slycooper`)*
