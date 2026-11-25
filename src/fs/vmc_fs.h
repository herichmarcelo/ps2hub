/*
 * vmc_fs.h — Parser e Leitor de Filesystem PS2MCFS para Virtual Memory Cards
 *
 * Módulo nativo para interpretar a FAT, diretórios, saves e arquivos de imagens VMC
 * (tanto Raw de 8MB a 64MB quanto dumps com ECC de 528 bytes/página).
 */

#ifndef PS2L_VMC_FS_H
#define PS2L_VMC_FS_H

#include <tamtypes.h>
#include <stdint.h>

#define VMC_MAX_SAVES_PER_CARD 128
#define VMC_MAX_FILES_PER_SAVE 64

typedef struct {
    char name[36];             /* Nome do arquivo (ex: "icon.sys", "BASLUS-21408game") */
    uint32_t size;             /* Tamanho em bytes */
    uint16_t mode;             /* Atributos / Modo */
    uint32_t cluster;          /* Primeiro cluster do arquivo */
} VmcFileEntry;

typedef struct {
    char dir_name[36];         /* Nome da pasta do save (ex: "BISLPS-25675", "BASLUS-21408") */
    char title[68];            /* Título amigável extraído de icon.sys */
    uint32_t total_size;       /* Tamanho total ocupado pela pasta em bytes */
    int file_count;            /* Quantidade de arquivos dentro do save */
    VmcFileEntry files[VMC_MAX_FILES_PER_SAVE]; /* Lista de arquivos internos */
    
    /* Timestamps */
    uint16_t m_year;
    uint8_t  m_month, m_day, m_hour, m_min, m_sec;

    /* Metadados de icon.sys */
    int has_icon_sys;
    char icon_file[36];        /* Nome do arquivo .icn / .ico (ex: "icon.ico") */
} VmcSaveEntry;

typedef struct VmcFsHandle VmcFsHandle;

/* Abre e inicializa o parser de filesystem para a imagem VMC no caminho fornecido.
 * Suporta caminhos locais "mass:/" e "host:".
 * Retorna o handle opaco ou NULL se falhar. */
VmcFsHandle *vmc_fs_open(const char *path);

/* Fecha o handle do filesystem e libera buffers */
void vmc_fs_close(VmcFsHandle *fs);

/* Lista todos os saves (subdiretórios) existentes na raiz do VMC.
 * Preenche a lista com metadados e lê o icon.sys de cada save para extrair título e ícone.
 * Retorna o número de saves encontrados, ou negativo se erro. */
int vmc_fs_list_saves(VmcFsHandle *fs, VmcSaveEntry *out_saves, int max_saves);

/* Lê o conteúdo integral de um arquivo dentro do VMC (ex: "BISLPS-25675/icon.sys").
 * Retorna ponteiro alocado com malloc (o chamador deve liberar com free()),
 * ou NULL se o arquivo não for encontrado ou erro. */
void *vmc_fs_read_file(VmcFsHandle *fs, const char *relative_path, uint32_t *out_size);

/* =========================================================================
 * FASE 3: OPERAÇÕES DE ESCRITA, EXCLUSÃO E MODIFICAÇÃO NO VMC
 * ========================================================================= */

/* Retorna 1 se o filesystem estiver em modo somente-leitura, 0 se permite escrita */
int vmc_fs_is_readonly(const VmcFsHandle *fs);

/* Retorna a quantidade de clusters livres disponíveis no cartão */
uint32_t vmc_fs_get_free_clusters(VmcFsHandle *fs);

/* Deleta uma pasta de save e libera todos os seus clusters na FAT do VMC.
 * Retorna 0 em caso de sucesso, negativo em caso de falha. */
int vmc_fs_delete_save(VmcFsHandle *fs, const char *dir_name);

/* Escreve um novo save (pasta e todos os seus arquivos) dentro do VMC.
 * Se já existir save com mesmo nome, remove a versão anterior antes de gravar.
 * files_data é um array de ponteiros para os dados de cada arquivo.
 * Retorna 0 em sucesso, negativo em erro. */
int vmc_fs_write_save(VmcFsHandle *fs, const char *dir_name,
                      const VmcFileEntry *in_files, const void *const *files_data,
                      int file_count, uint16_t year, uint8_t month, uint8_t day,
                      uint8_t hour, uint8_t min, uint8_t sec);

/* =========================================================================
 * FASE 5: INTEGRIDADE, FSCK, ECC E RENOMEAÇÃO
 * ========================================================================= */

typedef struct {
    int valid_superblock;
    int is_ecc;
    uint32_t card_size_bytes;
    uint32_t cluster_size;
    uint32_t total_clusters;
    uint32_t allocatable_clusters;
    uint32_t free_clusters;
    uint32_t used_clusters;
    uint32_t orphaned_clusters;
    uint32_t bad_chains;
    int save_count;
    int health_percent;     /* 0..100 */
    char status_msg[128];
} VmcIntegrityReport;

/* Executa auditoria completa de integridade (fsck) na estrutura do filesystem:
 * valida superblock, percorre toda a FAT e arvore de diretorios, identifica
 * clusters orfaos ou inconsistencias na FAT. */
int vmc_fs_check_integrity(VmcFsHandle *fs, VmcIntegrityReport *out_report);

/* Renomeia uma pasta de save existente no VMC.
 * Retorna 0 em sucesso, negativo em caso de erro ou se o novo nome ja existir. */
int vmc_fs_rename_save(VmcFsHandle *fs, const char *old_dir_name, const char *new_dir_name);

#endif /* PS2L_VMC_FS_H */
