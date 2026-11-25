/*
 * vmc_manager.h — Gerenciador Nativo de Virtual Memory Cards (VMC) do PS2 HUB
 *
 * Módulo nativo para localização, inspeção, importação/exportação e transferência
 * de saves entre VMCs (USB e Rede SMB) e Memory Cards físicos (mc0:/mc1:).
 */

#ifndef PS2L_VMC_MANAGER_H
#define PS2L_VMC_MANAGER_H

#include <tamtypes.h>
#include <stdint.h>
#include "fs/vmc_fs.h"

#define VMC_MAX_CARDS 64

typedef enum {
    VMC_STORAGE_USB = 0,
    VMC_STORAGE_NETWORK,
    VMC_STORAGE_HDD
} VmcStorageSource;

typedef enum {
    VMC_FORMAT_RAW = 0,    /* Raw sem ECC (8MB = 8.388.608 B, 16MB, 32MB, 64MB, etc.) */
    VMC_FORMAT_ECC,        /* Dump com ECC / Spare area (528 B/página, 8.65MB para 8MB) */
    VMC_FORMAT_PS1,        /* PS1 Memory Card (128 KB) */
    VMC_FORMAT_UNKNOWN     /* Não formatado ou corrompido */
} VmcFormat;

typedef struct {
    char path[256];            /* Caminho completo de acesso (ex: "mass:/VMC/SLUS_213.76.bin") */
    char filename[64];         /* Nome do arquivo (ex: "SLUS_213.76.bin") */
    VmcStorageSource source;   /* Origem: USB, Rede SMB ou HDD */
    VmcFormat format;          /* Formato da imagem */
    uint64_t file_size;        /* Tamanho real em disco em bytes */
    uint32_t card_capacity;    /* Capacidade nominal do cartão em bytes (ex: 8 MB) */
    uint32_t page_len;         /* Tamanho da página (512 ou 1024) */
    uint32_t pages_per_cluster;/* Páginas por cluster (geralmente 2) */
    uint32_t cluster_size;     /* Tamanho do cluster (ex: 1024) */
    uint32_t total_clusters;   /* Total de clusters da imagem */
    uint32_t alloc_offset;     /* Offset do primeiro cluster alocável */
    uint32_t root_dir_cluster; /* Cluster do diretório raiz */
    int is_formatted;          /* 1 se o Superblock for válido */
    int save_count;            /* Quantidade de saves identificados no diretório raiz */
    char version[16];          /* Versão da formatação (ex: "1.2.0.0") */
} VmcCardInfo;

/* Inicializa o módulo VMC Manager */
void vmc_manager_init(void);

/* Realiza a varredura de VMCs no USB (mass:) e na Rede (SMB) */
int vmc_manager_scan(void);

/* Retorna a quantidade de VMCs encontrados */
int vmc_manager_get_count(void);

/* Retorna os dados do VMC pelo índice (0 a count-1) */
const VmcCardInfo *vmc_manager_get_card(int idx);

/* Retorna string amigável do formato */
const char *vmc_manager_format_str(VmcFormat fmt);

/* Retorna string amigável da origem */
const char *vmc_manager_source_str(VmcStorageSource src);

/* =========================================================================
 * FASE 2: NAVEGADOR DE SAVES E METADADOS DO VMC
 * ========================================================================= */

/* Abre o VMC selecionado e carrega a lista de saves com seus arquivos e icon.sys.
 * Retorna a quantidade de saves encontrados, ou negativo se erro. */
int vmc_manager_open_card_saves(int card_idx);

/* Fecha o VMC atualmente aberto e libera memória */
void vmc_manager_close_card_saves(void);

/* Retorna a quantidade de saves carregados do VMC aberto */
int vmc_manager_get_save_count(void);

/* Retorna os metadados do save pelo índice (0 a save_count-1) */
const VmcSaveEntry *vmc_manager_get_save(int save_idx);

/* =========================================================================
 * FASE 3: OPERAÇÕES DE SAVES (EXPORTAÇÃO, IMPORTAÇÃO, CÓPIA E EXCLUSÃO)
 * ========================================================================= */

/* Exporta um save do VMC aberto para um arquivo .PSU no destino (ex: "mass:/VMC/export" ou "mass:/") */
int vmc_manager_export_save_psu(int save_idx, const char *dst_dir, char *out_psu_path, int max_path_len);

/* Copia um save do VMC aberto para um Memory Card físico (mc_port: 0 para mc0:, 1 para mc1:) */
int vmc_manager_copy_save_to_mc(int save_idx, int mc_port);

/* Exclui um save do VMC aberto e atualiza a lista interna */
int vmc_manager_delete_save(int save_idx);

/* Importa um arquivo .PSU para dentro do VMC aberto */
int vmc_manager_import_psu(const char *psu_path);

/* Copia um save de um Memory Card físico (mc0:/mc1:) para dentro do VMC aberto */
int vmc_manager_copy_save_from_mc(int mc_port, const char *save_dir);

/* =========================================================================
 * FASE 4: OPERAÇÕES DE IMAGEM COMPLETA E BACKUP/RESTORE
 * ========================================================================= */

/* Cria e formata um novo arquivo VMC com capacidade selecionável (8, 16, 32, 64 MB) */
int vmc_manager_create_vmc(const char *filename, int size_mb, VmcStorageSource storage);

/* Reformata uma imagem VMC existente preservando seu tamanho */
int vmc_manager_format_card(int card_idx);

/* Realiza backup completo do Memory Card físico (mc0:/mc1:) para uma nova imagem VMC */
int vmc_manager_backup_mc(int mc_port, const char *dst_vmc_filename);

/* Restaura uma imagem VMC completa para o Memory Card físico (mc0:/mc1:) */
int vmc_manager_restore_to_mc(int card_idx, int mc_port);

/* Transfere um save entre duas imagens VMC diferentes */
int vmc_manager_transfer_save_between_vmcs(int src_card_idx, int save_idx, int dst_card_idx);

/* =========================================================================
 * FASE 5: INTEGRIDADE, FSCK E RENOMEAÇÃO DE SAVES
 * ========================================================================= */

/* Executa o diagnóstico completo de integridade (fsck) na imagem VMC selecionada.
 * Retorna 0 em sucesso, ou negativo se falhar ao abrir. */
int vmc_manager_check_integrity(int card_idx, VmcIntegrityReport *out_report);

/* Renomeia uma pasta de save dentro do VMC atualmente aberto.
 * Retorna 0 em sucesso, ou negativo se o nome for inválido ou já existir. */
int vmc_manager_rename_save(int save_idx, const char *new_dir_name);

/* =========================================================================
 * FASE 6: BACKUP AVANÇADO, CLONAGEM E VERIFICAÇÃO COM MEMORY CARD
 * ========================================================================= */

typedef struct {
    int total_saves_vmc;
    int total_saves_mc;
    int matched_saves;
    int missing_saves;
    int corrupted_files;
    uint32_t vmc_crc32;
    int is_identical;
    char status_msg[128];
} VmcBackupVerifyReport;

/* Calcula a soma de verificação CRC32 completa do arquivo de imagem VMC */
int vmc_manager_calculate_card_crc32(int card_idx, uint32_t *out_crc32);

/* Clona uma imagem VMC inteira criando uma réplica exata com validação de hash */
int vmc_manager_clone_vmc(int src_card_idx, const char *dst_filename, uint32_t *out_crc32);

/* Transfere TODOS os saves de um VMC para outro VMC */
int vmc_manager_transfer_all_saves_between_vmcs(int src_card_idx, int dst_card_idx, int *out_transferred);

/* Realiza auditoria comparativa entre o VMC e um Memory Card físico (mc0:/mc1:) */
int vmc_manager_verify_mc_backup(int card_idx, int mc_port, VmcBackupVerifyReport *out_report);

#endif /* PS2L_VMC_MANAGER_H */
