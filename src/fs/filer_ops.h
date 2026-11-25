#ifndef PS2L_FILER_OPS_H
#define PS2L_FILER_OPS_H

#include <tamtypes.h>

/* Callback de progresso chamado durante transferências de arquivo */
typedef void (*FilerProgressCallback)(const char *current_filename, u64 bytes_done, u64 bytes_total, float speed_kbps);

/* Cria uma nova pasta no caminho especificado (compatível com mc, mass, pfs e host) */
int filer_op_mkdir(const char *path);

/* Renomeia um arquivo ou pasta */
int filer_op_rename(const char *old_path, const char *new_path);

/* Exclui um arquivo ou pasta recursivamente com todo seu conteúdo */
int filer_op_delete(const char *path);

/* Copia um arquivo ou pasta (recursivamente) de src_path para dst_path com feedback de progresso */
int filer_op_copy(const char *src_path, const char *dst_path, FilerProgressCallback cb);

/* Move um arquivo ou pasta de src_path para dst_path (rename se mesmo dispositivo, ou copy+delete) */
int filer_op_move(const char *src_path, const char *dst_path, FilerProgressCallback cb);

/*
 * Lê o nome do diretório do save contido no cabeçalho do arquivo .psu.
 * Retorna 0 em sucesso, negativo em erro.
 */
int filer_op_peek_psu(const char *psu_path, char *out_save_dir, int max_len);

/*
 * Restaura um arquivo .psu para a raiz dst_root (ex: "mc0:/").
 * Seguindo especificação wLaunchELF v3.92:
 *   - apaga pasta existente antes de criar nova (evita mistura de saves)
 *   - ignora entradas dummy (. e ..)
 *   - respeita padding de 1024 bytes entre arquivos dentro do PSU
 * cb pode ser NULL.
 * Retorna 0 em sucesso, negativo em erro.
 */
int filer_op_restore_psu(const char *psu_path, const char *dst_root, FilerProgressCallback cb);

#endif /* PS2L_FILER_OPS_H */
