# Documentação Técnica: Restauração de Saves .PSU (FilerOps)

Esta documentação detalha a especificação do formato **PSU** (EMS Production / uLaunchELF), o diagnóstico e as soluções implementadas para os subsistemas de leitura e gravação no **PS2 HUB**, além da arquitetura de segurança e restauração atômica.

---

## 1. O Formato de Arquivo .PSU

O formato `.psu` é um padrão de container não comprimido amplamente adotado no ecossistema PlayStation 2 (wLaunchELF, EMS Action Replay, mymc) para exportar e importar pastas inteiras de saves de Memory Card (`mc0:`, `mc1:`).

### Estrutura dos Registros
Cada entrada dentro do arquivo `.psu` possui um cabeçalho fixo de **512 bytes**:

```c
typedef struct {
    u16 mode;                       /* 0x00: Modo de arquivo / permissões (0x8427 = arquivo, 0x0020 = dir) */
    u16 unknown_1_u16;              /* 0x02 */
    u32 size;                       /* 0x04: Tamanho em bytes (ou nArquivos + 2 no cabeçalho raiz) */
    sceMcStDateTime cTime;          /* 0x08: Data e hora de criação (8 bytes) */
    sceMcStDateTime mTime;          /* 0x10: Data e hora de modificação (8 bytes) */
    u64 unknown_2_u64;              /* 0x18 */
    u32 attr;                       /* 0x20: Atributos do Memory Card */
    u8  padding_1[28];              /* 0x24: Padding */
    u8  name[32];                   /* 0x40: Nome do save ou arquivo */
    u8  unknown_4_416_bytes[0x1A0]; /* 0x60: Padding de 416 bytes totalizando 512 bytes */
} psu_header;
```

### Regras de Sequenciamento
1. **Cabeçalho Raiz (DIR):** 
   - Primeira entrada de 512 bytes no offset `0`.
   - `size`: Representa o número total de entradas filhas (`num_entries = length = nArquivos + 2`).
   - `name`: Nome da pasta do save no Memory Card (ex: `BISLPS-25675`, `BASLUS-21408`).
2. **Entradas Dummy:**
   - As duas primeiras entradas filhas são representadas por `.` e `..` (diretório atual e diretório pai), com atributo `0x0020` e `size = 0`.
3. **Arquivos de Conteúdo:**
   - Cada arquivo subsequente possui seu cabeçalho de 512 bytes seguido imediatamente por `child.size` bytes de dados.
   - **Alinhamento e Padding:** Os dados de cada arquivo são alinhados em múltiplos de **1024 bytes (0x400)**. Se `child.size & 0x3FF != 0`, haverá um padding de `0x400 - (child.size & 0x3FF)` bytes nulos antes do cabeçalho seguinte.

---

## 2. Diagnóstico das Falhas e Causa Raiz

Durante a implementação do restore no PS2 HUB, foram identificados dois problemas críticos decorrentes do modelo de I/O híbrido do PS2SDK:

### A. Falha na Leitura do Cabeçalho (`lidos=0`)
- **Causa Raiz:** O código tentava `fileXioOpen()` no arquivo `.psu` (localizado em `host:` no emulador ou `mass:` em pendrives BDM). Como `mass:` (BDM FATFS) e `host:` operam pela camada `fio` (IOMAN), `fileXioOpen` falhava. O código entrava no fallback de `open(real_psu, O_RDONLY)`, obtendo um descritor POSIX EE/libcglue. Em seguida, chamava `fileXioRead(fd)`. Como `fileXioRead` faz um RPC para o IOP solicitando leitura de um handle de `fileXio`, e o IOP não reconhece descritores do libcglue, retornava `0` determinístico.
- **Falha Concomitante (Dual Open):** Na verificação de diagnóstico, tentava-se abrir o arquivo com `open()` e depois com `fileXioOpen()`, causando vazamento de descritores e conflitos de handles.

### B. Falha na Gravação no Destino (`wr=0`)
- **Causa Raiz:** No sentido inverso, ao gravar arquivos em `mc0:`, o utilitário utilizava `fops_open_wo`, que priorizava `fileXioOpen(path, O_WRONLY | O_CREAT | O_TRUNC, 0666)`. O driver de Memory Card do PS2 (`rom0:MCMAN` e `rom0:MCSERV`) opera estritamente na interface `fio` clássica. O `fileXioOpen` conseguia alocar a entrada de 0 bytes na FAT do cartão, porém ao executar `fileXioWrite`, o driver retornava `0`, impedindo a transferência real dos dados (`wr=0, rd=992`).

---

## 3. Arquitetura da Solução: O Wrapper `FopsFile`

Para eliminar o risco de cruzamento de APIs entre `fio`/POSIX e `fileXio`, foi estabelecido o wrapper estático `FopsFile`:

```c
typedef struct {
    int fd;   /* Descritor de arquivo */
    int xio;  /* Flag: 0 = POSIX/fio (open/read/write), 1 = fileXio (fileXioOpen/etc) */
} FopsFile;
```

### Regras de Despacho
1. **Prioridade `open()` (libcglue / fio):**
   - Tanto `fops_open_ro` quanto `fops_open_wo` tentam primeiro `open()`.
   - Dispositivos como `mc0:`, `mc1:`, `host:` e `mass:` (BDM) são nativamente atendidos pelo libcglue.
   - Caso `open()` tenha sucesso, `f->xio = 0`, e todas as operações subsequentes (`read`, `write`, `lseek`, `close`) utilizam as chamadas padrão da libc.
2. **Fallback `fileXioOpen()`:**
   - Apenas se `open()` falhar, recorre-se ao `fileXioOpen()`.
   - Utilizado em partições PFS do HDD interno (`pfs0:`, `pfs2:`), onde o driver exige RPC fileXio exclusivo.
   - Nesses casos, `f->xio = 1`, despachando para `fileXioRead`, `fileXioWrite`, `fileXioLseek64` e `fileXioClose`.
3. **Ausência de Dual Open:** Se a primeira API responder, a segunda não é consultada, evitando qualquer colisão ou consumo indevido de canais IOP.

---

## 4. Pipeline de Restauração Segura (`filer_op_restore_psu`)

A função foi estruturada para seguir princípios rigorosos de segurança de dados e atomicidade:

```
[ Início ]
   │
   ├─► 1. Sanitização do Save: Validação de caracteres em save_dir (sem '/', '\', '..')
   │
   ├─► 2. Pré-validação do Container:
   │      - Bounds check de todas as entradas em relação ao psu_file_size
   │      - Sanitização dos nomes de todos os arquivos filhos
   │      - Cálculo do espaço em bytes total necessário (total_save_bytes)
   │
   ├─► 3. Verificação de Capacidade do MC:
   │      - Consulta de espaço livre via mcGetInfo() / mcSync()
   │      - Aborta antecipadamente se total_save_bytes > free_bytes
   │
   ├─► 4. Checagem de Conflito de Diretório:
   │      - Verifica se full_dst_dir já existia (dir_existed_before)
   │      - NÃO apaga pastas pré-existentes upfront (previne perda de dados)
   │
   ├─► 5. Gravação em Chunks (Loop Seguro):
   │      - Inicia gravação com fops_open_wo() e buffer de 64 KB
   │      - Laço interno total_wr < rd (evita escritas parciais)
   │      - Logs distintos para erro de I/O (< 0) e falta de progresso (== 0)
   │
   ├─► 6. Verificação Pós-Gravação:
   │      - Reabre cada arquivo gerado e verifica tamanho real via lseek(SEEK_END)
   │      - Aborta se tamanho real != child.size
   │
   ├─► 7. Preservação de Metadados:
   │      - Atualização de atributos e timestamps via mcSetFileInfo()
   │
   └─► 8. Conclusão & Rollback:
          - Se sucesso: Mantém o save íntegro
          - Se falha: Deleta a pasta APENAS se foi criada nesta execução (!dir_existed_before)
```

---

## 5. Referência das Funções

### `int filer_op_peek_psu(const char *psu_path, char *out_save_dir, int max_len)`
- **Objetivo:** Lê superficialmente o cabeçalho do arquivo `.psu` para extrair o identificador da pasta do save (ex: `BISLPS-25675`), exibindo-o na caixa de diálogo de confirmação do usuário.
- **Retornos:** `0` (sucesso), `-1` (falha ao abrir), `-2` (arquivo truncado ou erro de I/O), `-3` (nome inválido ou inseguro).

### `int filer_op_restore_psu(const char *psu_path, const char *dst_root, FilerProgressCallback cb)`
- **Objetivo:** Realiza a restauração completa do save para `dst_root` (`mc0:/` ou `mc1:/`), fornecendo callback contínuo de progresso visual (percentual e velocidade de transferência em KB/s).
- **Tratamento de Erros:**
  - `-1`: Argumentos inválidos ou falha na abertura da fonte.
  - `-2`: Cabeçalho raiz truncado ou erro de I/O.
  - `-3`: Violação de segurança de nome ou formato PSU malformado.
  - `-4`: Falha ao criar diretório no cartão de destino.
  - `-5`: Memória insuficiente para buffers de transferência.
  - `-6`: Leitura de cabeçalho filho corrompida.
  - `-7`: Falha ao criar arquivo de dados no destino.
  - `-8`: Erro de gravação de dados ou discrepância de tamanho verificado.
  - `-9`: Espaço insuficiente no Memory Card.
