# Integração dos Algoritmos do wLaunchELF no PS2 HUB

## 1. Contexto e Objetivo
A pasta `ref_wLaunchELF` contém o código-fonte oficial do **wLaunchELF v4.43x**. O objetivo desta implementação foi extrair a lógica de manipulação e gerenciamento de arquivos do wLaunchELF (cópia de arquivos/pastas, movimentação, exclusão recursiva, renomeação e criação de pastas) e integrá-la nativamente no **PS2 HUB**, mantendo **100% de fidelidade ao nosso design visual moderno** (Engine Gráfica GS nativa a 720p HD, tema Carbon/OLED, navegação dual-pane e controles por gamepad).

---

## 2. Análise do Código de Referência (`ref_wLaunchELF`)

### 2.1. Manipulação de Arquivos e Pastas (`filer.c`)
- **Cópia em Blocos (`copy`)**: O wLaunchELF utiliza chamadas de baixo nível (`fileXioOpen`, `fileXioRead`, `fileXioWrite`, `fileXioClose`) com buffers alinhados em múltiplos de 4KB. Para dispositivos mais lentos ou propensos a desincronia de DMA (como Memory Cards e USB Mass Storage), buffers excessivamente grandes causam travamento de interrupção no IOP. No nosso projeto, implementamos um buffer equilibrado de 256 KB (`CHUNK_BUFFER_SIZE`) com cálculo em tempo real de throughput via `clock()`.
- **Criação de Pastas (`action_newdir`)**: `fileXioMkdir(path, 0777)` com fallback para `mkdir()`.
- **Renomeação (`action_rename`)**: No wLaunchELF, o comando utiliza `fileXioRename()`. Se a operação ocorrer entre dispositivos diferentes (ex: de USB para Memory Card), o wLaunchELF faz fallback automático: Cópia profunda da origem para o destino seguida da exclusão da origem. Adotamos exatamente essa arquitetura em `filer_op_move`.
- **Exclusão Recursiva (`action_delete`)**: No PS2, um diretório não pode ser excluído por `rmdir` se não estiver vazio. O wLaunchELF itera recursivamente pelo diretório, apagando arquivos filhos primeiro e depois o diretório pai. Implementamos essa mesma lógica em `filer_op_delete`.
- **Teclado Virtual (`keyboard`)**: No wLaunchELF original, a função `keyboard()` em `ref_wLaunchELF/filer.c` (linha 2982) exibe uma matriz de caracteres com navegação por D-Pad e atalhos (`Square` para espaço, `Cross`/`Circle` para backspace/digitação, `Triangle` para cancelar). Reimplementamos um Teclado Virtual (OSK) exclusivo para o PS2 HUB, perfeitamente integrado ao design HUD 720p com suporte a botões rápidos, cursor piscante e teclas de atalho.

---

## 3. Componentes Implementados

### 3.1. Módulo de Operações de Baixo Nível: `src/fs/filer_ops.h` e `src/fs/filer_ops.c`
- `filer_op_mkdir(path)`: Cria diretório compatível com `mc0:`, `mc1:`, `mass:`, `mass1:`, `pfs0:` e `host:`.
- `filer_op_rename(old_path, new_path)`: Renomeia arquivo ou pasta via `fileXioRename`.
- `filer_op_delete(path)`: Varredura recursiva e remoção limpa de pastas e arquivos.
- `filer_op_copy(src_path, dst_path, cb)`: Cópia recursiva de arquivos e diretórios em blocos de 256 KB, disparando callback de progresso (`FilerProgressCallback`) com nome do arquivo, bytes copiados, total e taxa de transferência calculada dinamicamente.
- `filer_op_move(src_path, dst_path, cb)`: Movimentação atômica ou fallback seguro (cópia com verificação de sucesso e remoção posterior da origem).

### 3.2. Gerenciador de Arquivos Dual-Pane: `src/fs/filer.h` e `src/fs/filer.c`
- Suporte a seleção individual ou marcação múltipla de arquivos (`filer_toggle_mark`, `filer_toggle_mark_all`, `filer_count_marked`).
- Métodos de alto nível:
  - `filer_copy(src, dst, cb)`: Processa todos os arquivos marcados (ou o item ativo) copiando para o caminho do painel oposto.
  - `filer_move(src, dst, cb)`: Processa movimentação com callback de progresso.
  - `filer_delete(pane)`: Exclui itens marcados ou o item selecionado.
  - `filer_create_folder(pane, folder_name)`: Cria nova pasta no diretório do painel.
  - `filer_rename_selected(pane, new_name)`: Renomeia o item ativo.

### 3.3. Interface de Usuário Fiel ao Design: `src/ui/filemanager.c`
O design mantém toda a estética elegante do NEXUS OS / NULD Console Hub:
1. **Menu de Ações wLaunchELF (`[○] Ações`)**:
   - `1. Copiar para o outro lado`
   - `2. Mover para o outro lado`
   - `3. Criar Nova Pasta`
   - `4. Renomear selecionado`
   - `5. Excluir selecionado(s)`
   - `6. Marcar / Desmarcar todos`
   - `7. Cancelar`
2. **Teclado Virtual na Tela (OSK)**:
   - Acionado ao selecionar "Criar Nova Pasta" ou "Renomear selecionado".
   - Matriz 13x4 de caracteres (alfanumérico, pontuação e símbolos) em caixa alta e caixa baixa.
   - Barra de atalhos inferiores: `[Espaço]`, `[CAPS]`, `[Apagar]`, `[Limpar]`, `[OK]`, `[Cancelar]`.
   - Atalhos de controle rápido:
     - `D-Pad`: Navega na grade de teclas
     - `[X]`: Digita a tecla / Aciona botão
     - `[START]`: Confirmação direta (OK)
     - `[□]`: Inserção rápida de espaço
     - `[△]`: Backspace rápido
     - `[L1] / [R1]`: Move o cursor do texto para esquerda/direita
     - `[L2] / [R2]`: Alterna Maiúsculas/Minúsculas (Shift)
     - `[○]`: Cancela e fecha o teclado
3. **Modal de Confirmação de Exclusão**:
   - Alerta visual com destaque vermelho/laranja.
   - Informa o nome do arquivo ou a quantidade de itens marcados para exclusão.
   - Opções `[ Não, Cancelar ]` (selecionado por padrão para segurança) e `[ Sim, Excluir ]`.
4. **Modal de Progresso de Cópia/Movimentação em Tempo Real**:
   - Exibição de cabeçalho dinâmico ("Copiando Arquivos..." / "Movendo Arquivos...").
   - Nome do arquivo atualmente em transferência.
   - Barra de progresso visual fluida (0 a 100%).
   - Estatísticas em tempo real: bytes transferidos / total formatado (ex: `12.5 MB / 45.0 MB (27%)`).
   - Velocidade de transferência medida em KB/s e MB/s.

---

## 4. Compilação e Verificação
- O código foi compilado através do ambiente Docker PS2SDK oficial (`scripts/build.ps1`).
- Resultado: **0 erros e 0 warnings**.
- Binário gerado: `compilado/launcher.elf` (3625.6 KB).
