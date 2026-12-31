# Os dois motores: Neutrino e OPL

Vale para a versão 2.0.6. O que mudou na 2.1.1-teste está marcado. O **motor** é o programa que o HUB usa para rodar um jogo de PS2 a partir de um arquivo, no
lugar do disco. O HUB tem dois. Depois que o jogo começa, o HUB já saiu da memória: quem trabalha é o motor.

## 1. Qual usar

| Situação | Motor |
|---|---|
| Uso normal | **Neutrino**, que é o padrão |
| Jogar com **controle USB** | **OPL** |
| Trapaças (cheats) | **OPL** |
| Arquivo **`.zso`** | **OPL**, escolhido pelo HUB |
| Jogo pela **rede** (SMB) | O motor escolhido (**2.1.1-teste**). Até a 2.0.8, sempre o OPL de rede |
| Modo de vídeo (GSM) definido no HUB | Os dois, desde a **2.1.4-teste**. Antes, só o Neutrino |
| Conquistas (em teste) | **Neutrino** |
| Voltar ao HUB pelos botões | **Neutrino** |
| Um jogo não abre ou trava num motor | Tente o outro |

**Onde escolher**
- Num jogo: **△ > Motor**.
- Para todos: **Configurações**, opção **Motor de Boot PS2**. Vale para os jogos que não têm motor próprio escolhido.

## 2. Comparação

| | Neutrino | OPL (RiptOPL) |
|---|---|---|
| Arquivo | `SYS-LOAD/neutrino/neutrino.elf` | `SYS-LOAD/opl/RIPTOPL.ELF` e `OPNPS2LD.ELF` (rede) |
| Pendrive, MX4SIO e MMCE | Sim | Sim |
| Rede SMB | Sim, pelo `neutrino-smb.elf` (**2.1.1-teste**, falta testar no console) | Sim, pelo `OPNPS2LD.ELF` |
| HD interno | O HUB passa o jogo ao Neutrino | O HUB só abre o menu do OPL |
| ISO | Sim | Sim |
| ZSO | Não pelo HUB | Sim |
| Memory card virtual (VMC) | Sim: o HUB cria o arquivo. Só em pendrive e MX4SIO | O HUB passa o nome em `$VMC_0`. O arquivo precisa existir. Não vale na rede |
| Modo de vídeo do HUB (GSM) | Sim | Sim, desde a **2.1.4-teste** |
| Trapaças | Não | Sim, com `CHT/<ID>.cht`. Não vale na rede |
| Controle USB no jogo | Não | Sim, menos no MX4SIO |
| Voltar ao HUB com L1+L2+R1+R2+START+SELECT | Sim, **em teste** no SCPH-90001 | O HUB não configura |
| Arquivo fragmentado | Até 64 pedaços em pendrive e MX4SIO, somando jogo e VMC | O HUB não confere |
| Conquistas pelo celular | Em teste | Não |

"Sim" quer dizer que o recurso existe no código. O que já foi provado no console está no [`CHANGELOG.md`](../CHANGELOG.md)
e em [`sources.md`](sources.md).

### Jogos da rede desde a 2.1.1-teste

O jogo segue o motor escolhido. O HUB troca para o OPL, e diz por quê na tela, quando:
- o arquivo é `.zso`;
- a rede está em SMB1, ou o servidor está por nome em vez de IP;
- há um controle USB com perfil ligado e o jogo não tem motor próprio escolhido;
- falta o `SYS-LOAD/neutrino/neutrino-smb.elf`.

Antes de abrir, o HUB confere se o PC responde. Se não responder, ou se recusar o usuário e a senha, o jogo não abre e a
tela diz o motivo. Memory card virtual e conquistas não valem na rede pelo Neutrino.

## 3. Neutrino

Programa pequeno, sem menu, feito para ser chamado por outro. Emula o leitor de disco e carrega só os módulos que o jogo
precisa, escolhidos pelos arquivos `.toml` da pasta `config/`. O HUB traz a versão do **NULD**, que aceita a volta pelos
botões, o modo de vídeo e as conquistas.

### Caminho até o jogo (`src/games/neutrino.c`, `neutrino_launch`)

1. O HUB acha o `neutrino.elf`: primeiro em `SYS-LOAD`, no MMCE, no pendrive e no memory card.
2. Em pendrive e MX4SIO, conta em quantos pedaços o arquivo está. Acima de 64, para e explica o que fazer.
3. Para as tarefas de fundo e prepara a volta ao HUB. Na primeira vez de cada versão, atualiza o `ee_core.elf`.
4. Prepara o memory card virtual, se estiver ligado.
5. Monta os argumentos, desliga rede, som e vídeo, e entrega o console ao Neutrino.
6. O Neutrino reinicia o processador de entrada e saída já com os módulos dele, e abre o jogo.

### Argumentos que o HUB usa

| Argumento | Para que serve |
|---|---|
| `-bsd=usb`, `mx4sio`, `mmce`, `ata` | Onde está o jogo |
| `-bsdfs=exfat` | Sistema de arquivos. Não é usado no MMCE |
| `-dvd=usb:DVD/Jogo.iso` | O arquivo do jogo |
| `-mc0=usb:VMC/<arquivo>` | Memory card virtual no slot 1 |
| `-qb` | Início rápido, com os módulos que o HUB já carregou. No MX4SIO vale sempre |
| `-gc=<números>` | Modos de compatibilidade |
| `-gsm=<modo>` | Modo de vídeo |
| `-igr=0x0f09` e `-igrexit=<programa>` | Volta ao HUB pelos botões |
| `-igroff=0x0f06` | L1+L2+R1+R2+L3+R3 desliga o console |
| `-ra=…` | Conquistas, só com a opção ligada |

O total é limitado a 255 letras. Se o modo de vídeo não couber, o jogo abre sem ele, e o log avisa.

### Modos de compatibilidade (△ no jogo)

| Opção | Número |
|---|---|
| Leitura rápida | 0 |
| Leitura síncrona | 2 |
| Sem hooks de syscalls | 3 |
| Emular DVD-DL | 5 |
| Corrigir buffer overrun | 7 |

Ligue um de cada vez, e só se o jogo der problema.

## 4. OPL

O pacote traz dois programas, porque nenhum faz tudo do jeito que o HUB precisa:

| Arquivo | O que é | Usado para |
|---|---|---|
| `RIPTOPL.ELF` | O OPL completo, com menu. RiptOPL, na versão do **higorhgon** | Pendrive, MX4SIO e MMCE |
| `OPNPS2LD.ELF` | Só o lançador de rede, sem menu. Feito para o HUB sobre o RiptOPL do **NathanNeurotic** | Jogos por SMB |

**Não troque o `OPNPS2LD.ELF` por um OPL comum com o mesmo nome:** o HUB conta com os argumentos deste.

### Pendrive, MX4SIO e MMCE (`src/games/neutrino.c`, `opl_launch`)

1. O HUB acha o `RIPTOPL.ELF`, começando pela pasta de onde ele abriu.
2. Atualiza `CFG/<ID>.cfg` na unidade do jogo. As linhas que não são do HUB ficam, e a primeira alteração guarda uma
   cópia `.bak`.
3. Com um controle USB mapeado ligado, grava também `CFG/<ID>.pad`. Veja [Controles USB](suporte_controles_usb_hid.md).
4. Desliga rede, som e vídeo, e abre o OPL dizendo qual é o jogo:
   - `RIPTOPL.ELF <arquivo> <ID> <CD|DVD> bdm` para pendrive e MX4SIO;
   - `RIPTOPL.ELF <arquivo> <ID> <CD|DVD> mmce <0|1>` para o MMCE.
5. O OPL reinicia o console, procura o jogo em cada unidade e abre.

O jogo precisa estar **direto** em `DVD/` ou `CD/`. Numa subpasta, o HUB abre o menu do OPL.

| Chave no `CFG/<ID>.cfg` | Significado |
|---|---|
| `$EnableCheat`, `$CheatMode` | Trapaças |
| `$VMC_0` | Nome do memory card virtual |
| `$GSMSource`, `$EnableGSM`, `$GSMVMode`, `$GSMFIELDFix` | Saída de vídeo, só quando escolhida no HUB |
| `$EnablePadEmu`, `$PADEMUSource`, `$PadEmuSettings` | Controle USB, só quando há um ligado |

### Rede (`src/games/opl_smb.c`)

1. O HUB grava no `conf_network.cfg`, ao lado do `OPNPS2LD.ELF`, a rede e o compartilhamento já configurados nele, e os
   perfis do controle USB, se houver um ligado. O arquivo só é gravado quando muda.
2. Abre `OPNPS2LD.ELF <arquivo> <ID> <CD|DVD> smb`, mais `gsm=<modo>` quando há uma saída de vídeo escolhida.
3. O lançador mostra uma tela de texto, conecta, confere o arquivo e abre o jogo.

**Atenção:** o `conf_network.cfg` guarda o usuário e a senha do compartilhamento em texto. Apague-o antes de passar o
pendrive para outra pessoa.

Detalhes do lançador, dos passos e dos erros: [`OPL_SMB_LAUNCHER.md`](OPL_SMB_LAUNCHER.md).

## 5. Quando o jogo não abre

| Mensagem ou sintoma | Motivo e saída |
|---|---|
| "Jogo em muitos pedaços" | Limite do Neutrino. No PC, copie o jogo, apague e copie de volta. Ou use o OPL |
| "Memory Card em pedaços" | Jogo e VMC passam de 64 pedaços. Refaça o VMC, ou escolha o cartão físico |
| "OPL não encontrado" ou "OPL Requerido (ZSO)" | Falta `SYS-LOAD/opl/RIPTOPL.ELF`. Copie do pacote |
| Abriu o menu do OPL em vez do jogo | O jogo está numa subpasta ou no HD |
| `[ERRO …]` na tela de texto da rede | Veja a tabela de erros em [`OPL_SMB_LAUNCHER.md`](OPL_SMB_LAUNCHER.md) |
| Vídeo engasgando | Pendrive e cartão são mais lentos que o DVD do PS2. Teste outra unidade ou a rede |
| Tela preta só num jogo | Tente o outro motor; depois os modos de compatibilidade |

## 6. Código-fonte e licenças

- **Neutrino:** projeto de Maximus32 (rickgaiser), na versão do NULD. A licença está em `SYS-LOAD/neutrino/LICENSE`.
- **OPL:** Open PS2 Loader, RiptOPL (NathanNeurotic) e o ramo do higorhgon. Licença AFL 3.0.
- As mudanças do PS2 HUB nos dois programas do OPL, com a versão exata de origem, estão em
  [`modules/opl_patches`](../modules/opl_patches).
