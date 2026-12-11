#ifndef PS2L_FILER_H
#define PS2L_FILER_H

#include <tamtypes.h>
#include "fs/filer_ops.h"

#define MAX_PANE_ITEMS 128
#define PATH_MAX_LEN 256
#define NAME_MAX_LEN 64

/* Caminho do painel MX4SIO enquanto o cartao SD nao apareceu */
#define FILER_MX4SIO_WAIT "MX4SIO:/"

typedef enum {
    FT_DIR = 0,
    FT_ELF,
    FT_ISO,
    FT_CFG,
    FT_PSU,
    FT_VMC,
    FT_TXT,
    FT_OTHER
} FileType;

typedef struct {
    char name[NAME_MAX_LEN];
    char full_path[PATH_MAX_LEN];
    FileType type;
    u64 size_bytes;
    int is_marked;
} FileEntry;

typedef struct {
    char current_path[PATH_MAX_LEN];
    char device_name[16];   /* mc0:, mass:, mass1:, host:, hdd0:, pfs0: */
    int device_idx;          /* 0=mc0, 1=mc1, 2=USB, 3=MX4SIO, 4=host:, 5=hdd0: */
    int pane_id;             /* 0=PANE_LEFT (pfs2:), 1=PANE_RIGHT (pfs3:) */
    FileEntry items[MAX_PANE_ITEMS];
    int count;
    int selected;
    int scroll;
    u64 free_bytes;
} FilePane;

/* Inicializa um painel com um dispositivo específico */
void filer_init_pane(FilePane *pane, int dev_idx);

/* Retorna o ponto de montagem padrão do painel (pfs2: para esquerdo, pfs3: para direito) */
const char *filer_get_pane_mountpoint(const FilePane *pane);

/* Traduz caminho virtual (ex: hdd0:/+HUB/APPS/) para caminho real de sistema de arquivos (ex: pfs2:/APPS) */
int filer_translate_path(const char *in_path, char *out_path, int max_len, const char *prefer_mountpoint);

/* Lê o diretório atual do painel */
int filer_refresh_pane(FilePane *pane);

/* Entra no diretório selecionado ou executa ELF */
int filer_enter_selected(FilePane *pane);

/* Sobe para o diretório pai */
int filer_go_up(FilePane *pane);

/* Alterna marcação do item atual */
void filer_toggle_mark(FilePane *pane);

/* Alterna marcação de todos os itens do painel */
void filer_toggle_mark_all(FilePane *pane);

/* Retorna a quantidade de itens marcados no painel */
int filer_count_marked(const FilePane *pane);

/* Troca de dispositivo no painel */
void filer_switch_device(FilePane *pane, int dev_idx);

/* Executa um arquivo ELF */
int filer_launch_elf(const char *elf_path);

/* Ações entre painéis com suporte a callbacks de progresso. Devolvem quantos itens falharam (0 = tudo certo) e, em
 * *why, o motivo do ultimo (FILER_ERR_*). */
int filer_copy(FilePane *src, FilePane *dst, FilerProgressCallback cb, int *why);
int filer_move(FilePane *src, FilePane *dst, FilerProgressCallback cb, int *why);
int filer_delete(FilePane *pane);

/* Cria uma nova pasta no painel ativo */
int filer_create_folder(FilePane *pane, const char *folder_name);

/* Renomeia o item selecionado do painel ativo */
int filer_rename_selected(FilePane *pane, const char *new_name);

/* Formata tamanho em string legível (ex: "1.48 MB", "5.4 GB", "416 KB") */
void filer_format_size(u64 bytes, char *out_buf, int max_len);

/* Ordena os itens do painel (pastas primeiro A-Z, depois arquivos A-Z) */
void filer_sort_pane(FilePane *pane);

#endif /* PS2L_FILER_H */
