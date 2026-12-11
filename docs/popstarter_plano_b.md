# Execução de Jogos de PS1 via POPStarter — Plano B (Cópia Automática e Transparente)

Este documento especifica a arquitetura, o fluxo de execução, a gestão de arquivos e os procedimentos de validação e limpeza para a execução de jogos de PlayStation 1 (.VCD) na **Central de Emuladores** do PS2 HUB através do **Plano B**.

---

## 1. Contexto e Motivação do Plano B

### 1.1. Limitação do Plano A no POPStarter

> **Correção de 2026-12-10 (1.0.87).** A explicação abaixo era uma suposição e está errada: o POPStarter não confere de
> onde foi carregado. O Plano A falhava porque `LoadELFFromFile` põe o nome do jogo em `argv[1]`. Com o nome em
> `argv[0]` (1.0.87) o mesmo arquivo entra no modo USB, sem cópia (`docs/testes_1.0.87.md`, teste 16).

No **Plano A**, o PS2 HUB tentava carregar o binário `POPSTARTER.ELF` único localizado centralmente em `mass:/SYS-LOAD/pops/POPSTARTER.ELF` repassando um `argv[0]` fictício (`mass:/EMULADORES/POPS/XX.<NomeDoJogo>.ELF`). 
Contudo, determinadas revisões do POPStarter (notadamente builds USB/SMB baseadas em IOP RP252) inspecionam o seu próprio caminho físico de carregamento a partir de estruturas internas do SifLoadElf / contexto do kernel, ou não herdam o `argv[0]` repassado pelo loader quando inicializam o subsistema IOP. Como resultado, o jogo não abre e o emulador falha em localizar o respectivo `.VCD`.

### 1.2. O Objetivo do Plano B
O **Plano B** soluciona essa incompatibilidade delegando ao PS2 HUB a responsabilidade de gerenciar as cópias físicas do `POPSTARTER.ELF` de forma **totalmente automatizada, transparente e silenciosa**. O usuário apenas seleciona o jogo na interface do HUB:
- O Hub verifica se a cópia necessária já existe ao lado do `.VCD`.
- Se não existir ou estiver desatualizada, cria a cópia por baixo dos panos (com validação atômica via arquivo temporário `.tmp`).
- Lança a cópia física diretamente, garantindo 100% de compatibilidade com o mecanismo legado do POPStarter.
- Fornece utilitários de limpeza de disco para que o usuário possa remover todas as cópias geradas com um único clique.

---

## 2. Diagnóstico e Arquitetura de Execução

### 2.1. Onde o POPS é Lançado
A chamada de inicialização é centralizada no módulo de emuladores do HUB (`src/games/popstarter.c` integrado a `src/games/emu_manager.c`):
- O Hub **nunca** executa o arquivo `POPS.ELF` diretamente (trata-se do payload interno do kernel de emulação).
- O executável lançado é sempre a cópia nomeada do `POPSTARTER.ELF`.

### 2.2. Registro em Log do Lançamento
Ao iniciar um jogo, o HUB registra no terminal/log de depuração o diagnóstico completo do ambiente:
```text
[I] popstarter: iniciando diagnostico de lancamento (Plano B - Copy Mode)...
[I] popstarter: VCD selecionado = 'mass:/EMULADORES/POPS/Fighting Force.VCD'
[I] popstarter: POPSTARTER.ELF original = 'mass:/SYS-LOAD/pops/POPSTARTER.ELF' (tamanho: 153.248 bytes)
[I] popstarter: POPS.ELF payload = 'mass:/SYS-LOAD/pops/POPS.ELF' (OK)
[I] popstarter: IOPRP252.IMG BIOS = 'mass:/SYS-LOAD/pops/IOPRP252.IMG' (OK)
[I] popstarter: POPS_IOX.PAK drivers = 'mass:/SYS-LOAD/pops/POPS_IOX.PAK' (OK)
[I] popstarter: copia de execucao = 'mass:/EMULADORES/POPS/XX.Fighting Force.ELF'
[I] popstarter: argc = 1, argv[0] = 'mass:/EMULADORES/POPS/XX.Fighting Force.ELF'
```

---

## 3. Mecanismo de Lançamento (Plano B)

```
+-----------------------------------------------------------------------------------+
|                                  PS2 HUB (UI)                                     |
|             Usuario pressiona [X] em "Fighting Force (POPS)"                      |
+-----------------------------------------------------------------------------------+
                                          |
                                          v
+-----------------------------------------------------------------------------------+
|                            VALIDACAO PREVENTIVA                                   |
| - Verifica POPSTARTER.ELF, POPS.ELF, IOPRP252.IMG, POPS_IOX.PAK, <Jogo>.VCD       |
+-----------------------------------------------------------------------------------+
                                          |
                                          v
+-----------------------------------------------------------------------------------+
|                        VERIFICACAO DA COPIA DO ELF                                |
| Alvo: mass:/EMULADORES/POPS/XX.Fighting Force.ELF                                 |
|                                                                                   |
| [Existe e Tamanho == Original?]                                                   |
|   |                      |                                                        |
|  SIM                    NAO                                                       |
|   |                      |                                                        |
|   |                      v                                                        |
|   |             +---------------------------------------------------------------+ |
|   |             |           CRIACAO ATOMICA DA COPIA DO ELF                     | |
|   |             | 1. Checa espaco livre (> 200 KB)                              | |
|   |             | 2. Grava em mass:/EMULADORES/POPS/XX.Fighting Force.tmp       | |
|   |             | 3. Valida tamanho gravado vs tamanho original                 | |
|   |             | 4. Renomeia .tmp para XX.Fighting Force.ELF                   | |
|   |             | 5. Registra o caminho no log de controle (pops_copies.lst)    | |
|   |             +---------------------------------------------------------------+ |
|   +----------------------|                                                        |
|                          v                                                        |
+-----------------------------------------------------------------------------------+
|                       LANCAMENTO VIA LOADER                                       |
| - Desliga subsistemas (Audio, Rede, SMB, HDD, Video, Pad)                         |
| - Executa LoadELFFromFile("mass:/EMULADORES/POPS/XX.Fighting Force.ELF",          |
|                           1, ["mass:/EMULADORES/POPS/XX.Fighting Force.ELF"])     |
+-----------------------------------------------------------------------------------+
```

### 3.1. Convenção de Nomes
Para cada jogo selecionado:
- Caminho do VCD: `<pasta_vcd>/<NOME_DO_VCD>.VCD`
- Caminho da cópia: `<pasta_vcd>/XX.<NOME_DO_VCD>.ELF` (em dispositivos USB `mass:`) ou `<pasta_vcd>/<NOME_DO_VCD>.ELF`.
- O nome preserva rigorosamente maiúsculas, minúsculas, pontuação e espaços do arquivo `.VCD` original.

### 3.2. Ciclo de Vida da Cópia e Gravação Atômica
1. **Verificação de Espaço**: O HUB consulta os bytes livres do dispositivo (exigindo no mínimo 256 KB livres antes de iniciar a cópia).
2. **Gravação Temporária**: A leitura é feita do `POPSTARTER.ELF` mestre e gravada em um arquivo com extensão `.tmp` ao lado do jogo:
   `mass:/EMULADORES/POPS/XX.Fighting Force.tmp`
3. **Validação de Integridade**: Ao término da escrita, o tamanho do `.tmp` é comparado com o tamanho do `POPSTARTER.ELF` original. Se houver divergência, o `.tmp` é excluído e o boot é abortado com mensagem de erro.
4. **Renomeação**: O `.tmp` é renomeado para `.ELF` definitivo.
5. **Registro no Arquivo de Controle**: O caminho completo da cópia recém-criada é acrescentado ao arquivo `pops_copies.lst` na pasta do Hub (`mass:/SYS-CONF/pops_copies.lst`).
6. **Reaproveitamento**: Nas próximas execuções, se o `.ELF` já existir e possuir tamanho idêntico ao original, nenhuma operação de escrita no disco USB é executada, evitando desgaste desnecessário.
7. **Atualização do Motor**: Se o usuário substituir o `POPSTARTER.ELF` mestre por uma versão mais recente (com tamanho ou data diferentes), o HUB detecta a discrepância e recria automaticamente as cópias na próxima vez que cada jogo for lançado.

### 3.3. Tratamento de Localização das ROMs e Pastas Alternativas
Determinadas versões do POPStarter exigem que a pasta chamadora seja `mass:/POPS/` na raiz do pen drive.
- Se os arquivos estiverem em subpastas (como `mass:/EMULADORES/POPS/`) e o jogo apresentar erro de inicialização, o Hub disponibiliza a opção no painel do emulador para definir a pasta de trabalho:
  - `pops_vcd_dir`: diretório padrão onde residem os VCDs.
  - `pops_engine_dir`: diretório do motor original.
  - Se o usuário desejar migrar os VCDs para a raiz `mass:/POPS/`, o gerenciador de arquivos embutido do HUB realiza a criação da pasta e a transferência após confirmação explícita.

---

## 4. Validação Preventiva e Mensagens na Interface

O PS2 HUB intercepta ausências de arquivos essenciais antes de desligar os subsistemas de vídeo e som, evitando travamentos em tela preta:

| Condição de Falha | Mensagem Exibida na UI | Ação do HUB |
|---|---|---|
| `POPSTARTER.ELF` não encontrado no motor | `"POPSTARTER.ELF original nao encontrado na pasta do motor"` | Impede execução; solicita verificação no cartão/USB |
| `POPS.ELF` ausente | `"POPS.ELF ausente (nucleo de emulacao necessario)"` | Bloqueia inicialização |
| `IOPRP252.IMG` ausente | `"IOPRP252.IMG ausente (modulo BIOS de IOP)"` | Bloqueia inicialização |
| `POPS.PAK` detectado em vez de `POPS_IOX.PAK` | `"POPS_IOX.PAK ausente (encontrado POPS.PAK: renomeie o arquivo)"` | Alerta usuário sobre a nomenclatura correta |
| Extensão incorreta (ex: `.BIN`, `.CUE`, `.ISO`) | `"Arquivo nao e um VCD valido (converta via CUE2POPS)"` | Rejeita arquivo não suportado |
| Dispositivo sem espaço para criar cópia | `"Espaco insuficiente no dispositivo para criar a copia de inicializacao"` | Não grava e cancela operação |
| Dispositivo somente leitura ou erro de I/O | `"Falha de escrita no dispositivo (bloqueado contra gravacao ou corrompido)"` | Exibe erro amigável |

No **Painel de Detalhes do Sistema** (ao pressionar `△` ou `□` sobre o console PlayStation POPS), o HUB exibe o status de saúde de cada arquivo essencial (`[OK]` em verde ou `[FALTA]` em vermelho), além do total de cópias atualmente ativas gerenciadas pelo Hub.

---

## 5. Sistema de Limpeza Automática das Cópias

Para evitar que pen drives e HDs fiquem com dezenas de arquivos executáveis duplicados:

### 5.1. Arquivo de Rastreamento (`pops_copies.lst`)
Localizado em `SYS-CONF/pops_copies.lst`, armazena uma linha para cada cópia gerada pelo HUB:
```text
mass:/EMULADORES/POPS/XX.Fighting Force.ELF
mass:/EMULADORES/POPS/XX.Castlevania - Symphony of the Night.ELF
mass:/POPS/XX.Crash Bandicoot 3.ELF
```

### 5.2. Opção "Limpar Cópias do POPStarter"
- Disponível no menu de opções do sistema POPS.
- Quando acionada pelo usuário:
  1. Abre e lê `SYS-CONF/pops_copies.lst`.
  2. Para cada linha registrada, verifica se o arquivo existe e o remove do disco com segurança.
  3. **Nunca** apaga o `POPSTARTER.ELF` original nem arquivos criados manualmente pelo usuário que não constem na lista.
  4. Limpa o arquivo de lista e emite notificação: `"X cópia(s) do POPStarter removida(s) com sucesso!"`.

---

## 6. Configuração no `launcher.ini`

As preferências do Plano B são configuráveis na seção `[Emulators]`:

```ini
[Emulators]
last_console=POPS
last_game=Fighting Force.VCD
pops_launch_mode=copy
pops_engine_dir=mass:/SYS-LOAD/pops
pops_vcd_dir=mass:/EMULADORES/POPS
debug_pops=0
```

### Parâmetros:
- **`pops_launch_mode`**:
  - `copy` (Plano B, padrão recomendado para compatibilidade universal).
  - `argv` (Plano A, experimental com zero cópias).
- **`pops_engine_dir`**: Caminho onde residem os arquivos originais do motor (`POPSTARTER.ELF`, `POPS.ELF`, etc.). Padrão: `mass:/SYS-LOAD/pops`.
- **`pops_vcd_dir`**: Caminho padrão para busca de VCDs caso não seja informada pasta relativa.
- **`debug_pops`**:
  - `0`: Execução transparente direta.
  - `1`: Ativa tela de inspeção pré-lançamento mostrando caminho original, caminho da cópia, tamanho em bytes, status de espaço livre e argumentos repassados, exigindo `[X]` para confirmar o boot.

---

## 7. Retorno ao Hub (In-Game Reset — IGR)

O suporte ao retorno ao HUB funciona de forma idêntica tanto no Plano A quanto no Plano B:
1. Durante a execução do jogo no POPStarter, o atalho de hardware é:
   $$\text{L2} + \text{R2} + \text{START} + \text{SELECT}$$
2. Ao receber o comando, o POPStarter busca executar `mc0:/BOOT/BOOT.ELF`.
3. O PS2 HUB garante que o stub de retorno esteja previamente instalado no Memory Card 1 (`boot_installer_is_installed(0)`), restaurando instantaneamente a interface do PS2 HUB.

---

## 8. Roteiro de Testes e Validação de Campo

| Caso de Teste | Procedimento | Resultado Esperado |
|---|---|---|
| **1. Boot de 2 VCDs distintos** | Lançar `JogoA.VCD` e em seguida `JogoB.VCD`. | São criados `XX.JogoA.ELF` e `XX.JogoB.ELF`. Cada um inicializa o respectivo jogo. |
| **2. Persistência e Reaproveitamento** | Lançar `JogoA.VCD` uma segunda vez. | O HUB identifica que `XX.JogoA.ELF` já existe e tem o mesmo tamanho do mestre. Não há nova escrita em disco; o jogo inicia imediatamente. |
| **3. Atualização do Binário Mestre** | Substituir `mass:/SYS-LOAD/pops/POPSTARTER.ELF` por uma build diferente (outro tamanho). | Na próxima inicialização do jogo, o HUB detecta a diferença de tamanho, remove a cópia antiga e regrava a cópia atualizada. |
| **4. Proteção de Disco Cheio** | Simular pen drive com menos de 150 KB livres. | O HUB interrompe a rotina antes da escrita e alerta `"Espaco insuficiente no dispositivo"`, sem travar nem corromper arquivos. |
| **5. Limpeza de Cópias** | Executar a opção `"Limpar cópias do POPStarter"`. | Todas as cópias listadas em `pops_copies.lst` são apagadas. O arquivo mestre `POPSTARTER.ELF` e os VCDs permanecem intocados. |

---

## 9. Arquivos do Projeto Envolvidos na Implementação

Quando for realizada a implementação no código-fonte em C, os seguintes módulos serão adaptados:
- **`src/games/popstarter.c`**: Lógica de verificação, criação atômica via buffer de I/O em `.tmp`, registro em `pops_copies.lst` e lançamento de `copy_path`.
- **`src/games/popstarter.h`**: Definições das estruturas de configuração (`pops_launch_mode`), limpeza e status das cópias.
- **`src/ui/emulators.c`**: Opção no menu de sistema para "Limpar cópias do POPStarter" e exibição do contador de cópias ativas.
- **`src/util/ini.c`**: Leitura e escrita das chaves `pops_launch_mode`, `pops_vcd_dir` e `pops_engine_dir`.
- **`docs/popstarter_plano_b.md`**: Esta especificação técnica detalhada.
