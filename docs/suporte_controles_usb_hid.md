# Controles USB no PS2 HUB

Vale para a versão 2.0.6. Explica quais controles funcionam, como mapear, os dados do controle já testado e como o
controle USB chega ao jogo. Para a diferença entre os motores, veja [`motores_neutrino_opl.md`](motores_neutrino_opl.md).

## 1. Onde o controle USB funciona

| Lugar | Funciona? | Prova |
|---|---|---|
| Menu do HUB | Sim | Dongle `20BC:5500` no console |
| Jogo pelo **OPL**, no pendrive ou no MMCE | Sim, na porta 1 | Metal Slug no console, com o mesmo dongle |
| Jogo pela **rede** (SMB) | Sim, na porta 1 | Console, com o mesmo dongle |
| Jogo pelo OPL, no **MX4SIO** | Não. O HUB avisa e segue com o controle original | O cartão e a emulação usam a mesma ligação (SIO2) |
| Jogo pelo **Neutrino** | Não | O Neutrino não tem emulação de controle |
| Jogos de PS1, emuladores e apps | Não: o HUB não passa o controle USB para eles | Código |

O console foi testado só com o dongle `20BC:5500`. Outros controles devem funcionar depois de mapeados, mas ainda não têm
prova.

## 2. Como usar

1. Ligue o controle, ou o receptor (dongle) dele, numa porta USB do PS2.
2. Se o controle não responder no menu, abra **Utilidades > Mapeador de Controles USB** usando o controle original.
3. Aperte um botão para o HUB achar o controle. Depois solte tudo: ele mede o repouso.
4. Siga os 20 passos: 12 botões, 4 direções e 4 movimentos das alavancas. **SELECT** no controle original pula o que o
   seu controle não tem.
5. Na tela de teste, confira os botões. **X** salva, **△** recomeça e **○** cancela.
6. Para jogar, escolha o motor **OPL** (△ no jogo, opção **Motor**) e abra com o controle **já ligado**. Jogo da rede não
   precisa dessa escolha.

Durante o jogo:
- O controle USB ocupa a **porta 1**. O original dessa porta para de responder enquanto o USB estiver ativo.
- Se o controle USB for tirado, o original volta sozinho. Ao ligar de novo, o USB reassume.
- Não há vibração nos controles mapeados pelo assistente.

## 3. Quais controles são aceitos

| Tipo | No menu | No jogo (OPL e rede) |
|---|---|---|
| Controle ou dongle USB comum (HID), com perfil `.pad` | Sim | Sim |
| Estilo Xbox com fio (XInput) ou Xbox One/Series (GIP), com perfil `.pad` | O driver aceita, sem prova no console | Sem prova |
| DualShock 3 `054C:0268`, DualShock 4 `054C:05C4` e `054C:09CC` | O driver tem decodificador próprio, sem prova | **Não:** o HUB só liga a emulação para controle com perfil |
| Clone ShanWan de PS3 `2563:0575` | Idem | **Não**, pelo mesmo motivo |
| Teclado e mouse | Não | Não |
| Controle por Bluetooth, com adaptador | Não | Não |

Limites: até **2** controles USB no menu, **1** no jogo e **4** perfis carregados. Com mais de 4 arquivos, entram os
4 primeiros válidos.

**Dongle 2,4 GHz e dongle Bluetooth são diferentes.** O 2,4 GHz já vem com o controle e aparece para o PS2 como um
controle com fio. Um adaptador Bluetooth genérico (como o TP-Link UB5A) precisaria de um driver próprio, que o HUB não usa.

## 4. Dados do controle testado: `20BC:5500`

Receptor 2,4 GHz que se apresenta como "Twin USB Joystick". Lido no PC (`tools/pad_teste/leitura_20BC.txt`) e
confirmado no PS2.

| Dado | Valor |
|---|---|
| VID / PID | `20BC` / `5500` |
| Interfaces | 3, todas HID: controle 1, controle 2 e controles de mídia |
| Relatório do controle | 9 bytes, sem *report ID*, na primeira interface |
| Saída (vibração) | Existe no aparelho, não usada pelo HUB |
| Particularidade | O driver precisa ler **as três** interfaces, senão o controle pode parar de responder |

Significado de cada byte:

| Byte | Conteúdo | Em repouso |
|---|---|---|
| 0 | Bits: 0 = A, 1 = B, 3 = X, 4 = Y, 6 = L1, 7 = R1 | `00` |
| 1 | Bits: 0 = L2, 1 = R2, 2 = SELECT, 3 = START, 5 = L3, 6 = R3 | `00` |
| 2 | Direcional: 0 = cima, 2 = direita, 4 = baixo, 6 = esquerda; os ímpares são as diagonais | `0F` |
| 3 e 4 | Alavanca esquerda: horizontal e vertical | `80 80` |
| 5 e 6 | Alavanca direita: horizontal e vertical | `80 80` |
| 7 e 8 | Não usados no perfil | `00 00` |

No jogo: A = ✕, B = ○, X = □, Y = △. O perfil pronto vai no pacote, em
[`PADS/20BC_5500.pad`](../PADS/20BC_5500.pad).

## 5. O arquivo `.pad`

É texto simples. O nome diz qual é o controle: `PADS/<VID>_<PID>.pad`, com quatro dígitos hexadecimais cada.

O HUB procura primeiro a pasta `PADS` ao lado dele, e depois `mass:/PADS`, `mc0:/PADS` e `mc1:/PADS`. Vale a primeira
pasta que tiver um perfil. Ao salvar por cima, o assistente guarda o anterior com a extensão `.bak`.

```ini
[Device]
format=1
name=USB pad 20BC:5500
decoder=generic
[Buttons]
cross=b0.0
circle=b0.1
square=b0.3
triangle=b0.4
l1=b0.6
r1=b0.7
l2=b1.0
r2=b1.1
select=b1.2
start=b1.3
l3=b1.5
r3=b1.6
[Axes]
dpad=hat2
lx=a3
ly=a4
rx=a5
ry=a6
deadzone=12
[Rumble]
rumble=off
led=off
init=off
```

| Chave | Valores | Significado |
|---|---|---|
| `format` | `1` | Versão do formato |
| `name` | texto | Só para quem lê o arquivo |
| `decoder` | `generic`, `ds3`, `ds4`, `guitar_gh`, `guitar_rb` | Como ler os dados. O assistente usa `generic` |
| `report_id` | `none` ou um byte (`0x01`) | Número do relatório, se o controle usar |
| `offset` | `0` a `255` | Bytes pulados antes do byte 0 do mapa |
| Botões: `cross`, `circle`, `square`, `triangle`, `l1`…`r3`, `select`, `start` | `b0.4`, `!b0.4`, `a7`, `none` | Ver abaixo |
| `dpad` | `hat2`, `buttons`, `none` | Direcional num byte só, ou em quatro botões (`up`, `down`, `left`, `right`) |
| `lx`, `ly`, `rx`, `ry` | `a3`, `a3-`, `none` | Alavancas |
| `deadzone` | `0` a `127` | Folga no centro das alavancas |
| `sticks` | `unsigned`, `signed` | `signed` para controles estilo Xbox |
| `rumble`, `led` | `off`, `ds3`, `ds4` | Vibração e luz |
| `init` | `off`, `ds3` | Comando para ligar o controle |

- `b0.4`: byte 0, bit 4, apertado quando o bit vale 1. Com `!`, apertado quando vale 0.
- `a7` num botão: gatilho analógico, conta como apertado depois da metade.
- `a3-` numa alavanca: **o sinal de menos no fim inverte o sentido.**
- `#` começa um comentário. Uma linha com erro faz o perfil inteiro ser ignorado, com o motivo no log.

### Trocar botões num jogo só

`PADS/GAMES/<ID do jogo>.pad`. À esquerda o botão apertado, à direita o que o jogo recebe:

```ini
format=1
cross=circle
circle=cross
l3=none
```

Vale nos jogos pelo OPL e pela rede, para controles com perfil.

## 6. Como funciona por dentro

```mermaid
flowchart LR
    P["PADS/*.pad"] --> G["HUB: usb_pad_mgr"]
    G -- "bloco de 180 bytes" --> M["ds34usb.irx: menu"]
    G -- "CFG/ID.pad" --> R["RIPTOPL.ELF"]
    G -- "conf_network.cfg" --> S["OPNPS2LD.ELF"]
    R --> E["ee_core carrega usbd e usb_pademu"]
    S --> E
    E --> J["Jogo lê a porta 1"]
```

**O bloco de 180 bytes.** O HUB converte os textos num formato fixo, para o PS2 não precisar interpretar texto durante o
jogo: 4 bytes de cabeçalho (`P`, `D`, versão, quantidade), 4 perfis de 40 bytes e 16 bytes com as trocas do jogo. A
estrutura exata é a `pad_def_t`, em `src/input/padfile.h`.

**No menu.** O `ds34usb.irx` (`modules/ds34usb`) lê o controle, e o `src/input/usb_pad_mgr.c` soma os botões aos do
controle original. A alavanca esquerda também navega.

**No jogo pelo OPL** (`src/games/neutrino.c`, `opl_launch`). Com um controle com perfil ligado, o HUB grava:
- `CFG/<ID>.pad`, com os 180 bytes, na unidade do jogo;
- no `CFG/<ID>.cfg`: `$EnablePadEmu=1`, `$PADEMUSource=1` e `$PadEmuSettings=256` (modo USB, porta 1).

Sem controle ligado, essas três chaves saem do arquivo e o jogo abre como antes.

**No jogo pela rede** (`src/games/opl_smb.c`). Os mesmos 180 bytes vão em hexadecimal nas chaves `hub_pad0`, `hub_pad1` e
`hub_pad2` do `conf_network.cfg`. Sem controle, as chaves são retiradas.

**Dentro do jogo.** O `ee_core` carrega o `usbd` (USB) e o `usb_pademu.irx` (`modules/pademu`). Este responde ao jogo no
lugar do controle da porta 1. Enquanto nenhum controle USB responde, ele deixa o original passar. Na troca, a porta
aparece vazia por um instante, para o jogo reconhecer o controle novo.

**Todas as interfaces.** `modules/pademu/usbextra.h`, usado no menu e no jogo, lê as outras interfaces do dongle e joga
fora os dados. Sem isso, o `20BC:5500` parava em "Passo 1/20" no assistente e não funcionava nos jogos.

**Exige os arquivos do pacote.** Um `RIPTOPL.ELF` ou `OPNPS2LD.ELF` de outra origem, ou anterior à 2.0.6, não lê os
perfis. As mudanças feitas neles estão em [`modules/opl_patches`](../modules/opl_patches).

## 7. Problemas comuns

| Sintoma | O que fazer |
|---|---|
| Funciona no menu e não no jogo | Veja se o motor é o **OPL**, se o jogo não está no MX4SIO e se `SYS-LOAD/opl/` tem os dois arquivos da 2.0.6 |
| O assistente não anda | Depois de uns 5 segundos sem achar botão, ele mostra os dados que chegam. Fotografe e anexe num pedido de ajuda |
| Assistente reconhece botão sozinho | **△** para recomeçar, sem tocar no controle durante a medição |
| Alavanca ao contrário | No `.pad`, ponha ou tire o `-` no fim: `ry=a6` ou `ry=a6-` |
| Um jogo só abre sem o controle USB | A emulação ocupa memória do PS2. Use o controle original nesse jogo |
| Na rede, conferir se ligou | A tela de texto antes do jogo mostra "Controle USB no jogo: ligado" |

## 8. Testes e origem

- `sh tools/pad_teste/rodar.sh` (com o Docker aberto) testa sem PS2: o assistente, o driver do menu e o do jogo com um
  dongle simulado, e a entrega dos perfis pela rede.
- `python tools/pad_teste/ler_controle.py` mostra, no PC, os dados que um controle manda.
- O formato `.pad` e a base do `usb_pademu` vêm do **RIPPS2**. O PADEMU é do **Open PS2 Loader**. O decodificador do
  ShanWan é de **freergam3r**.
