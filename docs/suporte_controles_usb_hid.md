# Especificação Técnica e Manual de Implementação: Suporte a Controles USB HID no PSW PS2 Hub

> **Versão da Arquitetura:** 1.0 (Padrão `.pad` RIPPS2 / Bloco Binário de 180 Bytes)  
> **Status:** 100% Implementado, Testado e Integrado (Fases 1, 2, 3 e 4)  
> **Módulos Envolvidos:** `src/input/padfile.*`, `src/input/usb_pad_mgr.*`, `src/input/libds34usb.*`, `src/input/pad.c`, `src/ui/pad_art.*`, `src/ui/usb_pad_wizard.*`, `modules/ds34usb/`, `modules/pademu/`, `src/games/neutrino.c`.

---

## 1. Visão Geral e Motivação

O PlayStation 2 possui duas portas USB 1.1 frontais controladas pelo processador de I/O (IOP). Historicamente, homebrews como o Open PS2 Loader (OPL) suportavam apenas controles oficiais da Sony (DualShock 3 e DualShock 4) via módulos proprietários (`ds34usb` e `ds34bt`). Controles genéricos USB, gamepads padrão XInput/DirectInput, clones chineses (ex: ShanWan) e instrumentos musicais USB (guitarras Guitar Hero/Rock Band) permaneciam incompatíveis ou exigiam patches manuais específicos para cada dispositivo.

O **PSW PS2 Hub** adota a arquitetura de controles do **RIPPS2**, implementando uma camada universal e extensível que proporciona:
1. **Mapeamento em formato texto legível (`.pad`):** Facilidade de criação, compartilhamento e edição de perfis por identificadores USB de hardware (Vendor ID e Product ID).
2. **Navegação completa no Hub:** Os controles USB conectados navegam pelos menus, listas de jogos, utilitários e gerenciador de arquivos com o mesmo conforto de um DualShock 2 original.
3. **Mapeamento visual guiado (Wizard):** Assistente interativo com renderização vetorial de um DualShock 2 em 720p HD, calibração de ruído e gravação automática.
4. **Emulação em jogos (PADEMU):** Empacotamento dos perfis ativos em um bloco binário fixo de **180 bytes** transferido diretamente para os módulos do IOP e para o loader de jogos (OPL).
5. **Retrocompatibilidade estrita:** Se nenhum controle USB estiver conectado ou se a pasta `PADS/` não existir, o sistema consome zero ciclos extras e mantém 100% o comportamento original dos controles físicos nas portas 0 e 1.

---

## 2. Especificação do Formato de Arquivo `.pad`

Os arquivos de perfil são gravados em texto ASCII simples (`chave=valor`), sem necessidade de binários proprietários para definição.

### 2.1 Localização e Nomenclatura
- **Perfis Globais de Dispositivos:** `PADS/<VID>_<PID>.pad`  
  Onde `<VID>` e `<PID>` são o Vendor ID e Product ID do dispositivo USB em quatro dígitos hexadecimais maiúsculos.  
  *Exemplos:*
  - `PADS/045E_028E.pad` (Controle com fio padrão Xbox 360 / XInput genérico)
  - `PADS/2563_0575.pad` (Clone ShanWan PS3 em modo HID genérico)
  - `PADS/0810_0001.pad` (Gamepad USB Twin USB Joystick / DirectInput clássico)
- **Remapeamentos Específicos por Jogo:** `PADS/GAMES/<GAME_ID>.pad`  
  Permite inverter ou remapear botões para jogos específicos sem alterar a calibração global do controle.  
  *Exemplo:* `PADS/GAMES/SLUS_200.62.pad` (Remapeamento para Grand Theft Auto: San Andreas).

### 2.2 Chaves e Gramática

| Chave | Valores Permitidos | Descrição |
| :--- | :--- | :--- |
| `name` | String ASCII (até 31 chars) | Nome amigável do controle exibido na interface. |
| `decoder` | `generic`, `ds3`, `ds4`, `guitar_gh`, `guitar_rb` | Algoritmo decodificador base aplicado aos pacotes USB. |
| `report_id` | Número hexadecimal (`0x00` a `0xFF`) | ID do relatório HID esperado (se o dispositivo usar multi-report). |
| `offset` | Número inteiro (`0` a `63`) | Deslocamento inicial em bytes onde os dados úteis começam. |
| `cross`, `circle`, `square`, `triangle` | Token de mapeamento | Botões de ação frontais. |
| `l1`, `r1`, `l2`, `r2` | Token de mapeamento | Botões de ombro / gatilhos digitais. |
| `l3`, `r3` | Token de mapeamento | Pressionamento dos analógicos (L3 / R3). |
| `select`, `start` | Token de mapeamento | Botões de menu / opções. |
| `dpad` | `hat<byte>` ou `buttons` | Modo do direcional digital: `hat` (hat switch circular) ou botões discretos. |
| `up`, `down`, `left`, `right` | Token de mapeamento | Direções do D-Pad (obrigatório se `dpad=buttons`). |
| `lx`, `ly` | `[-]a<byte>[:deadzone]` | Eixos do analógico esquerdo (horizontal e vertical). |
| `rx`, `ry` | `[-]a<byte>[:deadzone]` | Eixos do analógico direito (horizontal e vertical). |
| `rumble` | `0` ou `1` | Suporte a vibração / força motora. |
| `led` | `0` ou `1` | Suporte a controle de LED de status. |
| `init` | Sequência hexadecimal | Sequência de inicialização enviada ao endpoint de controle USB. |

### 2.3 Sintaxe dos Tokens de Mapeamento
- **Bit Ativo-Alto (`b<byte>.<bit>`):** O botão está pressionado quando o bit for `1`.  
  *Exemplo:* `cross=b2.0` (byte 2, bit 0).
- **Bit Ativo-Baixo (`!b<byte>.<bit>`):** O botão está pressionado quando o bit for `0`.  
  *Exemplo:* `circle=!b2.1` (byte 2, bit 1 invertido).
- **Gatilho Analógico como Botão (`a<byte>`):** Considerado pressionado quando o valor analógico ultrapassar o limiar de pressão (> 127).  
  *Exemplo:* `l2=a4`.
- **Eixo Analógico com Inversão e Zona Morta (`[-]a<byte>[:deadzone]`):**  
  *Exemplo:* `ly=-a1:16` (analógico Y lido no byte 1, invertido no eixo vertical, com zona morta de 16 unidades).
- **Hat Switch Direcional (`hat<byte>`):** O byte do hat switch reporta valores de 0 a 7 no sentido horário (0=Cima, 1=Cima-Direita, ..., 7=Cima-Esquerda) e 8 ou superior para repouso/solto.

### 2.4 Exemplo de Arquivo de Perfil Real (`PADS/045E_028E.pad`)
```ini
name=Xbox 360 / XInput Pad
decoder=generic
offset=0
dpad=buttons
up=b2.0
down=b2.1
left=b2.2
right=b2.3
start=b2.4
select=b2.5
l3=b2.6
r3=b2.7
l1=b3.0
r1=b3.1
cross=b3.4
circle=b3.5
square=b3.6
triangle=b3.7
l2=a4
r2=a5
lx=a0:20
ly=-a1:20
rx=a2:20
ry=-a3:20
```

---

## 3. Protocolo Binário Empacotado (Bloco de 180 Bytes)

Para eliminar parsing textual e operações de string no IOP ou durante a transição do EE para os jogos, o Hub empacota os arquivos de texto em uma estrutura binária compacta de **180 bytes fixos** em *little-endian*:

```
+-------------------------------------------------------------------------------+
| Header (4B) | Perfil 0 (40B) | Perfil 1 (40B) | Perfil 2 (40B) | Perfil 3 (40B) | Game Map (16B) |
+-------------------------------------------------------------------------------+
0             4                44               84               124              164              180
```

### 3.1 Detalhamento dos Campos
1. **Cabeçalho (4 bytes):**
   - Byte 0: `'P'` (`0x50`)
   - Byte 1: `'D'` (`0x44`)
   - Byte 2: `Versão = 1` (`0x01`)
   - Byte 3: `Quantidade de Perfis Ativos = 0..4`
2. **Quatro Perfis de Controle (`pad_def_t`, 40 bytes cada = 160 bytes):**
   - `vid` (uint16_t, 2 bytes): Vendor ID USB.
   - `pid` (uint16_t, 2 bytes): Product ID USB.
   - `flags` (uint8_t, 1 byte): Modo do D-Pad (`PAD_FLAG_HAT` ou `PAD_FLAG_BUTTONS`) e decoder.
   - `hat_byte` (uint8_t, 1 byte): Posição do byte do hat switch.
   - `btn_map[16]` (16 bytes): Mapeamento codificado de cada botão digital (`byte << 3 | bit`).
   - `analog_map[4]` (4 bytes): Bytes correspondentes a LX, LY, RX e RY.
   - `analog_invert` (uint8_t, 1 byte): Bitmask de eixos invertidos.
   - `deadzone[4]` (4 bytes): Zona morta individual para cada um dos 4 eixos analógicos.
   - `offset` (uint8_t, 1 byte): Offset do relatório HID.
   - `reserved` (8 bytes): Alinhamento e expansão futura.
3. **Tabela de Remapeamento do Jogo (16 bytes):**
   - Vetor de 16 bytes indexado pelo botão nativo (`PAD_B_SELECT` até `PAD_B_SQUARE`). Se o jogo possuir um arquivo `PADS/GAMES/<ID>.pad`, cada entrada indica o botão remapeado correspondente; se não houver remapeamento, preenchido com `PAD_REMAP_SAME` (`0xFF`).

---

## 4. Arquitetura do Driver IOP (`modules/ds34usb/iop/`)

O módulo IOP `ds34usb.irx` é responsável pelo handshake de baixo nível com o stack USB (`usbd.irx`).

```mermaid
sequenceDiagram
    participant USB as Barramento USB (Dispositivo)
    participant IOP as ds34usb.irx (IOP)
    participant EE as usb_pad_mgr (EE)
    participant PAD as pad_read() / Hub GUI

    EE->>IOP: SIF RPC 10 (DS34USB_SET_PROFILES, bloco 180B, learn=0)
    Note over IOP: Perfis armazenados em memória estática
    USB->>IOP: Plug-in do Dispositivo USB
    IOP->>IOP: Match de VID/PID nos perfis carregados
    alt Perfil Encontrado
        IOP->>IOP: Marca tipo como GENERIC, aloca endpoints de interrupção
    else Modo Learn Ativo (Wizard aberto)
        IOP->>IOP: Aceita qualquer dispositivo HID (captura raw)
    end
    USB->>IOP: Interrupt In Transfer (Pacote HID Bruto)
    IOP->>IOP: Decodificação em tempo real (padProfileDecode)
    EE->>IOP: SIF RPC 7 / usb_pad_mgr_poll()
    IOP-->>EE: Retorna botões e analógicos decodificados
    EE->>PAD: Mescla com estado do DualShock 2 físico
```

### 4.1 Chamadas SIF RPC (`0x18E3878E`)
- **RPC 9 (`DS34USB_GET_RAW`):** Utilizada exclusivamente pelo assistente de configuração. Retorna um buffer alinhado com o estado da conexão, o VID/PID do controle conectado e até 64 bytes do payload HID bruto capturado no último frame.
- **RPC 10 (`DS34USB_SET_PROFILES`):** Transfere o bloco binário de 180 bytes para o IOP e atualiza a flag de modo de aprendizado (*learn*):
  - `learn = 1`: O driver passa a aceitar **qualquer** dispositivo USB HID conectado (exceto teclado e mouse boot), permitindo capturar os relatórios de um controle novo para calibração.
  - `learn = 0`: O driver atua em modo estrito, respondendo apenas aos controles que possuam perfil válido configurado.

### 4.2 Regra de Ouro: Zero Alocação Dinâmica
Em conformidade com as restrições da arquitetura do PlayStation 2, o código executado no IOP (`modules/ds34usb` e `modules/pademu`):
- Não realiza nenhuma chamada a `malloc()`, `realloc()` ou `free()`.
- Utiliza buffers estáticos fixos (`padProfiles[4]`).
- Ocupa footprint de memória insignificante, garantindo estabilidade máxima sem fragmentação da RAM do IOP (2 MB compartilhados).

---

## 5. Camada EE e Gestor de Entrada (`src/input/`)

No lado do Emotion Engine (EE), o gerenciamento dos controles é centralizado em dois componentes principais:

### 5.1 `padfile.c` / `padfile.h`
Fornece as primitivas de processamento:
- `padFileParse()`: Lê a sintaxe ASCII e preenche a estrutura `pad_def_t`.
- `padBlockPack()`: Valida e monta o bloco de 180 bytes.
- `padBlockUnpack()`: Descompacta o bloco binário para os perfis individuais.
- `padTranslate()`: Executa a decodificação em tempo real a partir de um pacote HID bruto.
- `padApplyMap()`: Aplica a tabela de remapeamento por jogo sobre o estado decodificado.

### 5.2 `usb_pad_mgr.c` / `usb_pad_mgr.h`
- **Autodetecção do Diretório de Perfis:** Varre os dispositivos de armazenamento disponíveis (`mass:/PADS`, `mc0:/PADS`, `host:PADS`) e carrega até 4 perfis simultâneos.
- **Polling de Entrada (`usb_pad_mgr_poll`):** Lê os dados dos controles USB através do cliente RPC `libds34usb` e traduz as leituras nos botões padrão do PS2SDK (`PAD_CROSS`, `PAD_CIRCLE`, `PAD_UP`, etc.).
- **Emulação de D-Pad por Analógico:** Permite que o analógico esquerdo dos controles USB navegue pelas listas e menus do Hub, gerando eventos direcionais suaves com limiar de 40% de deslocamento.
- **Integração Transparente em `pad.c`:** A função `pad_read()` consulta tanto a biblioteca oficial `libpad` (portas físicas 0 e 1) quanto o `usb_pad_mgr`. Os bits de botões pressionados sofrem operação bitwise OR (`|`), permitindo que um usuário utilize o controle USB e o controle DualShock 2 físico simultaneamente sem interrupção.

---

## 6. Interface Visual e Assistente de Mapeamento (`src/ui/`)

O assistente foi integrado como ferramenta oficial na aba **Utilidades** do PSW PS2 Hub, acessível na opção *"Mapeador de Controles USB (USB Pad Setup)"*.

```
[ Menu Principal ] -> [ Utilidades ] -> [ Mapeador de Controles USB ]
                                                   |
                         +-------------------------+-------------------------+
                         |                                                   |
              [ Passo 0: Calibração ]                             [ Passos 1 a 16: Mapeamento ]
            90 frames em repouso absoluto                       Detecção guiada com arte 720p
                         |                                                   |
                         +-------------------------+-------------------------+
                                                   |
                                       [ Modo de Teste Livre ]
                                     Verificação com Stencil HD
                                                   |
                                        [ Gravação em Disco ]
                                   PADS/<VID>_<PID>.pad + .bak seguro
```

### 6.1 Arte Vetorial Procedural HD 720p (`src/ui/pad_art.c`)
- Não depende de texturas PNG ou arquivos externos de imagem.
- Desenho procedural em tempo real com resolução nativa de 1280x720:
  - Curvas de contorno anatômicas geradas por interpolação **Catmull-Rom**.
  - Preenchimento sólido e côncavo do corpo do controle através de triangulação por *ear-clipping* (`gfx_strip`).
  - D-Pad em cruz, botões frontais com os símbolos clássicos ($\times, \bigcirc, \square, \triangle$) e botões de ombro/gatilhos com proporções fiéis ao DualShock 2 original.
  - Iluminação dinâmica e instantânea: cada botão pressionado no controle USB acende na cor correspondente do tema (azul elétrico, verde ácido, etc.).
  - Analógicos móveis com deslocamento visual em tempo real proporcional ao movimento dos sticks físicos.

### 6.2 Assistente Guiado em 20 Passos (`src/ui/usb_pad_wizard.c`)
1. **Passo 0 (Calibração de Ruído em Repouso):** O assistente exige que o usuário deixe o controle imóvel sobre a mesa durante 90 frames (1.5 segundos). Durante essa fase, o sistema armazena a matriz de repouso e calcula o ruído basal de cada byte. Isso elimina falsos disparos causados por gatilhos analógicos e potenciômetros flutuantes.
2. **Passos 1 a 16 (Captura de Botões):** O assistente solicita sequencialmente:
   - D-Pad Cima, Baixo, Esquerda, Direita
   - Cross ($\times$), Circle ($\bigcirc$), Square ($\square$), Triangle ($\triangle$)
   - L1, R1, L2, R2
   - L3, R3, Select, Start
   - Eixos Analógicos LX+, LY+, RX+, RY+
3. **Filtro Anti-Ruído (Debouncing):** Um botão só é aceito após 4 frames consecutivos de sinal estável e comprovadamente acima da linha de ruído da calibração.
4. **Pulo Inteligente com SELECT:** Caso o controle não possua algum botão (ex: controle retrô sem L3/R3 ou gatilhos analógicos), pressionar SELECT no controle físico ou no próprio controle USB pula o botão atual.
5. **Auto-Detecção XInput:** Identifica padrões de controles Xbox e preenche automaticamente o restante dos campos para acelerar a configuração.
6. **Tela de Teste e Validação:** Antes de gravar, o usuário pode testar livremente todos os eixos e botões na tela com feedback visual do stencil acendendo.
7. **Salvamento com Rotação de Backup:** Ao confirmar ($X$), o arquivo `PADS/<VID>_<PID>.pad` é gerado. Se já existir um arquivo anterior, é criado um backup seguro com extensão `.bak`. O gestor USB recarrega o novo perfil imediatamente sem necessidade de reiniciar o PS2.

---

## 7. Emulação In-Game com PADEMU e OPL

Ao iniciar um jogo, o PSW PS2 Hub realiza o handoff automático para que o controle USB continue operando dentro do jogo via emulação PADEMU:

```mermaid
flowchart LR
    A["Escolha do Jogo no Hub"] --> B{"Perfil USB ativo em PADS/?"}
    B -- Não --> C["Boot Padrão\n(Sem PADEMU)"]
    B -- Sim --> D["Gera Bloco 180B com mapa do jogo"]
    D --> E["Injeta em CFG/<ID>.cfg:\n$EnablePadEmu=1\n$PADEMUSource=1"]
    E --> F["Disponibiliza PADS/ no dispositivo de boot"]
    F --> G["Boot via OPL (OPNPS2LD.ELF)"]
    G --> H["ee_core carrega usb_pademu.irx"]
    H --> I["Jogo roda com Controle USB!"]
```

### 7.1 Handoff no Código de Boot (`src/games/neutrino.c`)
No método `opl_launch`:
```c
if (usb_pad_mgr_get_profile_count() > 0) {
    unsigned char pad_block[180];
    if (usb_pad_mgr_get_block(game->game_id, pad_block) == 0) {
        /* Garante pastas PADS e PADS/GAMES na raiz do armazenamento do jogo */
        char pads_dir[64];
        snprintf(pads_dir, sizeof(pads_dir), "%s/PADS", dev_prefix);
        mkdir(pads_dir, 0777);

        /* Escreve no arquivo de configuração CFG/<GAME_ID>.cfg */
        fprintf(out_cfg, "$EnablePadEmu=1\n");
        fprintf(out_cfg, "$PADEMUSource=1\n");
        fprintf(out_cfg, "$PadEmuSettings=1\n");
    }
}
```

### 7.2 Módulo `modules/pademu`
- O arquivo `include/ds34common.h` contém as estruturas oficiais `ds2report`, `ds3report`, `ds4report` e `translate_pad_shanwan`.
- O módulo `modules/pademu/padprofile.c` inclui diretamente o decodificador `src/input/padfile.c` compilado com `-DPADFILE_DECODE_ONLY`.
- Durante a carga pelo `ee_core`, o bloco de 180 bytes é lido uma única vez no início do jogo, decodificando pacotes USB diretamente nos registros virtuais do DualShock 2 sem impacto perceptível no framerate do jogo.

---

## 8. Guia Prático para o Usuário Final

### Como Usar um Controle USB Genérico no PS2 Hub

1. **Conectar o Controle:** Conecte qualquer controle USB em uma das portas frontais do PlayStation 2.
2. **Abrir o Assistente:**
   - No menu principal do PS2 Hub, navegue até a aba **Utilidades**.
   - Selecione a ferramenta **"Mapeador de Controles USB (USB Pad Setup)"** e pressione $\times$.
3. **Calibrar o Controle:**
   - Quando a mensagem *"Deixe o controle parado..."* surgir na tela, solte completamente o controle por 1.5 segundos para a calibração de ruído.
4. **Seguir as Instruções na Tela:**
   - Pressione cada botão que for solicitado na tela (o botão correspondente no stencil do controle piscará em destaque).
   - Para eixos analógicos, mova a alavanca totalmente na direção indicada (Direita ou Baixo) e solte.
   - Caso seu controle não tenha algum botão específico, pressione **SELECT** para pular.
5. **Testar o Mapeamento:**
   - Na tela final de teste, mexa os analógicos e aperte os botões para verificar se o desenho na tela responde fielmente ao seu controle físico.
6. **Salvar:**
   - Pressione $\times$ para gravar. O perfil será salvo automaticamente em `PADS/<VID>_<PID>.pad` e ativado imediatamente.
   - O controle já estará navegando pelo Hub e pronto para ser usado nos jogos com o motor OPL!

---

## 9. Troubleshooting (Resolução de Problemas)

| Sintoma | Causa Provável | Solução |
| :--- | :--- | :--- |
| O assistente detecta botões sozinhos durante a calibração. | O controle foi movido durante o Passo 0 (repouso) ou possui potenciômetro analógico com ruído excessivo. | Reinicie o assistente com $\triangle$ e mantenha o controle completamente imóvel sobre uma superfície plana durante os primeiros 1.5s. |
| O controle USB funciona no menu do Hub, mas não responde dentro do jogo. | O jogo foi iniciado pelo runner Neutrino, que possui drivers próprios e não possui suporte a PADEMU. | No menu de jogos, abra as opções do jogo ($\triangle$) e mude o **Runner / Motor** de *Neutrino* para *OPL*. |
| O analógico direito inverte os eixos vertical ou horizontal. | Polaridade padrão do hardware do controle invertida em relação ao DualShock. | No arquivo `PADS/<VID>_<PID>.pad`, altere o sinal do eixo correspondente (ex: de `ry=a3` para `ry=-a3` ou vice-versa). |
| Dispositivo USB não é reconhecido no Hub. | Cabo USB com defeito ou controle consumindo corrente além do limite da porta USB 1.1 do PS2 (500mA). | Teste em outra porta USB ou conecte através de um hub USB com alimentação externa própria. |
