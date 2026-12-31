#ifndef PS2L_HDD_MANAGER_H
#define PS2L_HDD_MANAGER_H

#include <tamtypes.h>

#define MAX_HDD_PARTITIONS 64
#define PARTITION_NAME_LEN 36

/* Estados do subsistema de Disco Rígido (HDD) */
typedef enum {
    HDD_STATE_IDLE = 0,         /* Não iniciado ou modo 'off' */
    HDD_STATE_LOADING,          /* Thread em execução carregando drivers e detectando */
    HDD_STATE_READY,            /* Disco ativo, particionado e pronto */
    HDD_STATE_NO_DISK,          /* Drivers carregados, mas nenhum disco ATA conectado */
    HDD_STATE_UNFORMATTED,      /* Disco detectado, mas não formatado APA */
    HDD_STATE_ERROR             /* Falha crítica nos módulos ou DEV9 */
} HddState;

/* Tipos de partição APA (alinhado ao wLaunchELF hdd.c) */
typedef enum {
    PART_TYPE_SYSTEM = 0,       /* Partição de sistema reservada (__mbr, __net, __system, __sysconf) */
    PART_TYPE_PFS,              /* Partição PFS formatada (+OPL, __common, partições de dados) */
    PART_TYPE_HDL,              /* Partição de jogo HDLoader (0x1337 ou PP.) */
    PART_TYPE_OTHER             /* Outros tipos / desconhecido */
} HddPartType;

typedef struct {
    char        name[PARTITION_NAME_LEN];      /* Nome da partição (ex: "__mbr", "__common", "+OPL") */
    char        full_path[48];                 /* Caminho completo (ex: "hdd0:__mbr") */
    u32         size_mb;                       /* Tamanho total/alocado em MB */
    u32         free_mb;                       /* Espaço livre em MB (PFS) */
    u32         used_mb;                       /* Espaço ocupado em MB (PFS) */
    int         formatted;                     /* 1 se formatado com PFS */
    HddPartType type;                          /* PART_TYPE_* */
    int         is_protected;                  /* 1 se for protegida contra exclusão/renomeação */
} HddPartition;

typedef struct {
    int connected;    /* 1 se o disco ATA estiver fisicamente conectado */
    int formatted;    /* 1 se formatado no padrão APA */
    u32 total_mb;     /* Capacidade total do HD em MB */
    u32 used_mb;      /* Espaço total alocado por partições em MB */
    u32 free_mb;      /* Espaço livre bruto não alocado em MB */
    int free_pct;     /* Porcentagem de espaço livre útil */
    int part_count;   /* Quantidade total de partições encontradas */
} HddGlobalInfo;

/* Inicia a carga assíncrona do HDD em segundo plano (não trava a interface) */
void hdd_manager_request_load(void);

/* Retorna o estado atual do HDD */
HddState hdd_manager_get_state(void);

/* Retorna texto descritivo do estado atual do HDD */
const char *hdd_manager_get_state_str(void);

/* Aguarda a finalização da thread de carga do HDD com limite máximo de timeout_ms */
int hdd_manager_wait_idle(int timeout_ms);

/* Retorna 1 se o disco ATA estiver fisicamente conectado */
int hdd_manager_is_present(void);

/* Retorna 1 se o disco estiver particionado no formato APA */
int hdd_manager_is_formatted(void);

/* Obtém o tamanho total e livre do HD em Megabytes (somente se READY) */
void hdd_manager_get_capacity(u32 *total_mb, u32 *free_mb);

/* Lista apenas partições PFS navegáveis (para Filer e Game Scanner) */
int hdd_manager_get_partitions(HddPartition *out_list, int max_entries);

/* Varredura completa no padrão wLaunchELF: traz partições de sistema (__mbr), PFS e HDL com cálculo de espaço */
int hdd_manager_scan_full(HddPartition *out_list, int max_entries, HddGlobalInfo *out_info);

/* Cria uma nova partição PFS no disco (adiciona '+' automaticamente se necessário) */
int hdd_manager_create_partition(const char *name, u32 size_mb);

/* Remove uma partição do disco (impede remoção de partições de sistema protegidas) */
int hdd_manager_remove_partition(const char *name);

/* Renomeia uma partição existente no disco */
int hdd_manager_rename_partition(const char *old_name, const char *new_name);

/* Expande o tamanho de uma partição PFS existente */
int hdd_manager_expand_partition(const char *name, u32 extra_mb);

/* Formata todo o disco rígido no padrão APA (Criação de MBR e partições base) */
int hdd_manager_format_disk(void);

/* Monta uma partição específica no ponto de montagem (somente se READY) */
int hdd_manager_mount(const char *mountpoint, const char *partition_path);

/* Particao montada em "pfsN:" (ex: "hdd0:__common"), ou "" */
const char *hdd_manager_mounted_at(const char *mountpoint);

/* Desmonta o ponto de montagem especificado (ex: "pfs0:") */
int hdd_manager_umount(const char *mountpoint);

/* Finaliza e desmonta os drivers de HD antes de lançar outro ELF */
void hdd_manager_shutdown(void);

#endif /* PS2L_HDD_MANAGER_H */
