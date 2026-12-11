#define NEWLIB_PORT_AWARE

#include "fs/filer_ops.h"
#include "fs/filer.h"
#include "irx/irx_modules.h"
#include "util/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <tamtypes.h>
#include <io_common.h>
#include <fileXio_rpc.h>
#include <libmc.h>

#define CHUNK_BUFFER_SIZE (256 * 1024) /* 256 KB equilibrado para DMA estável e renderização GS */
#define BUS_CHUNK_SIZE (64 * 1024)     /* barramento lento e dividido: trecho menor, trava mais curta */
#define MMCE_WRITE_BLOCK 2048          /* um pedido grande ao MMCE ja perdeu dados sem avisar (boot_installer.c) */
#define MC_NAME_MAX 32                 /* o memory card corta o resto do nome */

/* fileXioOpen usa os codigos FIO_O_* (leitura 1, gravacao 2), e nao os O_* do C (0 e 1). Ate a 1.0.86 iam os do C: a
 * leitura devolvia 0 bytes, a copia criava um arquivo vazio sem erro, e Mover apagava o original. */
#define XIO_READ  FIO_O_RDONLY
#define XIO_WRITE (FIO_O_WRONLY | FIO_O_CREAT | FIO_O_TRUNC)

static int is_directory_path(const char *path)
{
    char real_path[256];
    if (filer_translate_path(path, real_path, sizeof(real_path), "pfs2:") != 0) {
        strncpy(real_path, path, sizeof(real_path) - 1);
        real_path[sizeof(real_path) - 1] = '\0';
    }

    struct stat st;
    if (stat(real_path, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    /* Fallback via opendir */
    DIR *d = opendir(real_path);
    if (d) {
        closedir(d);
        return 1;
    }
    return 0;
}

int filer_op_mkdir(const char *path)
{
    if (!path || path[0] == '\0')
        return -1;

    char clean[256];
    strncpy(clean, path, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';

    int len = strlen(clean);
    if (len > 1 && clean[len - 1] == '/') {
        clean[len - 1] = '\0';
    }

    if (strncmp(clean, "hdd0:", 5) == 0 && (clean[5] == '\0' || strcmp(clean + 5, "/") == 0 || !strchr(clean + 5, '/'))) {
        log_warn("FilerOps: Impossivel criar pasta diretamente na particao raiz do APA (hdd0:). Entre em uma particao PFS primeiro.");
        return -1;
    }

    char real_path[256];
    if (filer_translate_path(clean, real_path, sizeof(real_path), "pfs2:") != 0) {
        log_warn("FilerOps: falha ao traduzir caminho de mkdir: %s", clean);
        return -1;
    }

    log_info("FilerOps: criando pasta '%s' (real: '%s')", clean, real_path);
    int ret = fileXioMkdir(real_path, 0777);
    if (ret < 0) {
        ret = mkdir(real_path, 0777);
    }

    if (ret >= 0) {
        log_info("FilerOps: pasta criada com sucesso: %s", clean);
        return 0;
    }

    log_warn("FilerOps: falha ao criar pasta: %s (ret=%d)", clean, ret);
    return ret;
}

int filer_op_rename(const char *old_path, const char *new_path)
{
    if (!old_path || !new_path)
        return -1;

    char real_old[256], real_new[256];
    if (filer_translate_path(old_path, real_old, sizeof(real_old), "pfs2:") != 0 ||
        filer_translate_path(new_path, real_new, sizeof(real_new), "pfs2:") != 0)
        return -1;

    log_info("FilerOps: renomeando '%s' -> '%s'", real_old, real_new);
    int ret = fileXioRename(real_old, real_new);
    if (ret < 0) {
        ret = rename(real_old, real_new);
    }

    if (ret >= 0) {
        log_info("FilerOps: renomeado com sucesso!");
        return 0;
    }

    log_warn("FilerOps: falha ao renomear (ret=%d)", ret);
    return ret;
}

int filer_op_delete(const char *path)
{
    if (!path || path[0] == '\0')
        return -1;

    char clean[256];
    strncpy(clean, path, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';
    int len = strlen(clean);
    if (len > 1 && clean[len - 1] == '/') {
        clean[len - 1] = '\0';
    }

    if (strncmp(clean, "hdd0:", 5) == 0 && (clean[5] == '\0' || strcmp(clean + 5, "/") == 0 || !strchr(clean + 5, '/'))) {
        log_warn("FilerOps: Impossivel excluir particao diretamente por este menu.");
        return -1;
    }

    char real_path[256];
    if (filer_translate_path(clean, real_path, sizeof(real_path), "pfs2:") != 0) {
        log_warn("FilerOps: falha ao traduzir caminho de delete: %s", clean);
        return -1;
    }

    if (is_directory_path(clean)) {
        DIR *d = opendir(real_path);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
                    continue;

                char sub[300];
                snprintf(sub, sizeof(sub), "%s/%s", clean, ent->d_name);
                filer_op_delete(sub);
            }
            closedir(d);
        }

        log_info("FilerOps: removendo diretorio '%s' (real: '%s')", clean, real_path);
        int ret = fileXioRmdir(real_path);
        if (ret < 0) ret = rmdir(real_path);
        return (ret >= 0) ? 0 : ret;
    } else {
        log_info("FilerOps: removendo arquivo '%s' (real: '%s')", clean, real_path);
        int ret = fileXioRemove(real_path);
        if (ret < 0) ret = remove(real_path);
        if (ret < 0) ret = unlink(real_path);
        return (ret >= 0) ? 0 : ret;
    }
}

/* Tamanho do arquivo no dispositivo, ou -1 se nao abriu */
static s64 real_file_size(const char *real_path)
{
    s64 n = -1;
    int fd = fileXioOpen(real_path, XIO_READ, 0666);
    if (fd >= 0) {
        n = fileXioLseek64(fd, 0, SEEK_END);
        fileXioClose(fd);
    }
    struct stat st;
    if (n <= 0 && stat(real_path, &st) == 0)
        n = st.st_size;
    return n;
}

/* Grava size bytes em pedidos de ate block bytes. Devolve quantos foram. */
static int write_blocks(int fd, int is_fio, const char *data, int size, int block)
{
    int done = 0;
    while (done < size) {
        int n = (size - done < block) ? size - done : block;
        int w = is_fio ? fileXioWrite(fd, data + done, n) : (int)write(fd, data + done, n);
        if (w <= 0)
            break;
        done += w;
    }
    return done;
}

/* 1 = o destino e a propria origem ou fica dentro dela: a copia zeraria o arquivo, ou nao teria fim numa pasta */
static int same_or_inside(const char *src, const char *dst)
{
    size_t n = strlen(src);
    while (n > 0 && src[n - 1] == '/')
        n--;
    return strncasecmp(src, dst, n) == 0 && (dst[n] == '\0' || dst[n] == '/');
}

static const char *base_name(const char *path)
{
    const char *p = strrchr(path, '/');
    if (!p) p = strrchr(path, ':');
    return p ? p + 1 : path;
}

/* Junta pasta e nome sem repetir a barra: a lista entrega as pastas ja com "/" no fim */
static void join_path(char *out, size_t size, const char *dir, const char *name)
{
    size_t n = strlen(dir);
    snprintf(out, size, "%s%s%s", dir, (n > 0 && dir[n - 1] == '/') ? "" : "/", name);
}

/* Arquivos copiados inteiros desde o comeco do ultimo Mover */
static int s_copied;

static int copy_single_file(const char *real_src, const char *real_dst, FilerProgressCallback cb)
{
    /* Alinhado em 64 bytes: de um endereco sem alinhamento o MMCE perdeu dados (boot_installer.c) */
    char *buffer = (char *)memalign(64, CHUNK_BUFFER_SIZE);
    if (!buffer) {
        log_error("FilerOps: sem memoria para buffer de copia");
        return -1;
    }

    /* Memory card, MMCE e MX4SIO dividem um barramento com as outras tarefas. A trava vale por bloco: entre um e outro
     * o andamento vai para a tela e as outras tarefas andam. */
    int bus = sio2_path_uses_bus(real_src) || sio2_path_uses_bus(real_dst);
    int to_mmce = (strncmp(real_dst, "mmce", 4) == 0);
    int chunk = bus ? BUS_CHUNK_SIZE : CHUNK_BUFFER_SIZE;
    int block = to_mmce ? MMCE_WRITE_BLOCK : chunk;

    if (bus) sio2_lock();
    int in_is_fio = 1;
    int in_fd = fileXioOpen(real_src, XIO_READ, 0666);
    if (in_fd < 0) {
        in_fd = open(real_src, O_RDONLY);
        in_is_fio = 0;
    }
    if (in_fd < 0) {
        if (bus) sio2_unlock();
        free(buffer);
        log_error("FilerOps: erro ao abrir origem para leitura: %s", real_src);
        return -1;
    }

    s64 total_size = in_is_fio ? fileXioLseek64(in_fd, 0, SEEK_END) : (s64)lseek(in_fd, 0, SEEK_END);
    if (in_is_fio) fileXioLseek64(in_fd, 0, SEEK_SET);
    else lseek(in_fd, 0, SEEK_SET);
    if (total_size <= 0) {
        struct stat st;
        if (stat(real_src, &st) == 0) total_size = st.st_size;
    }

    /* No MMCE, abrir um arquivo que ja existe pedindo para zerar deu errno=1 no console: apaga antes e cria */
    if (to_mmce)
        fileXioRemove(real_dst);
    int out_is_fio = 1;
    int out_fd = fileXioOpen(real_dst, to_mmce ? (XIO_WRITE & ~FIO_O_TRUNC) : XIO_WRITE, 0666);
    if (out_fd < 0) {
        out_fd = open(real_dst, to_mmce ? (O_WRONLY | O_CREAT) : (O_WRONLY | O_CREAT | O_TRUNC), 0666);
        out_is_fio = 0;
    }
    if (out_fd < 0) {
        if (in_is_fio) fileXioClose(in_fd); else close(in_fd);
    }
    if (bus) sio2_unlock();
    if (out_fd < 0) {
        free(buffer);
        log_error("FilerOps: erro ao abrir destino para escrita: %s", real_dst);
        return -1;
    }

    const char *just_name = base_name(real_src);
    u64 bytes_done = 0;
    int error = 0;
    clock_t t_start = clock();

    while (bytes_done < (u64)total_size) {
        int to_read = chunk;
        if ((u64)total_size - bytes_done < (u64)to_read) {
            to_read = (int)((u64)total_size - bytes_done);
        }

        if (bus) sio2_lock();
        int r = in_is_fio ? fileXioRead(in_fd, buffer, to_read) : (int)read(in_fd, buffer, to_read);
        int w = (r > 0) ? write_blocks(out_fd, out_is_fio, buffer, r, block) : 0;
        if (bus) sio2_unlock();
        if (r <= 0) {
            break; /* Fim do arquivo ou erro: a conferencia do tamanho, no fim, decide */
        }

        if (w != r) {
            log_error("FilerOps: erro ao gravar dados no destino!");
            error = 1;
            break;
        }

        bytes_done += w;

        if (cb) {
            float speed_kbps = 0.0f;
            clock_t t_now = clock();
            double elapsed = (double)(t_now - t_start) / (double)CLOCKS_PER_SEC;
            if (elapsed > 0.05) {
                speed_kbps = (float)((bytes_done / 1024.0) / elapsed);
            }
            cb(just_name, bytes_done, (u64)total_size, speed_kbps);
        }
    }

    free(buffer);
    if (bus) sio2_lock();
    if (in_is_fio) fileXioClose(in_fd); else close(in_fd);
    if (out_is_fio) fileXioClose(out_fd); else close(out_fd);

    /* So vale a copia inteira: filer_op_move apaga o original em seguida */
    s64 dst_size = error ? -1 : real_file_size(real_dst);
    int incomplete = !error && (bytes_done != (u64)total_size || dst_size != total_size);
    if (error || incomplete) {
        if (out_is_fio) fileXioRemove(real_dst);
        else remove(real_dst);
    }
    if (bus) sio2_unlock();

    if (incomplete)
        log_error("FilerOps: copia incompleta de '%s': lidos %u de %u KB, destino com %d KB", real_src,
                  (unsigned)(bytes_done / 1024), (unsigned)(total_size / 1024), (int)(dst_size / 1024));
    if (error || incomplete)
        return FILER_ERR_IO;
    s_copied++;
    return 0;
}

/* Quantos arquivos ha em path, contando os das subpastas */
static int count_files(const char *path)
{
    if (!is_directory_path(path))
        return 1;

    char real[256];
    DIR *d = filer_translate_path(path, real, sizeof(real), "pfs2:") == 0 ? opendir(real) : NULL;
    if (!d)
        return 0;

    int n = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;
        char sub[300];
        join_path(sub, sizeof(sub), path, ent->d_name);
        n += count_files(sub);
    }
    closedir(d);
    return n;
}

int filer_op_copy(const char *src_path, const char *dst_path, FilerProgressCallback cb)
{
    if (!src_path || !dst_path)
        return -1;

    char real_src[256], real_dst[256];
    if (filer_translate_path(src_path, real_src, sizeof(real_src), "pfs2:") != 0 ||
        filer_translate_path(dst_path, real_dst, sizeof(real_dst), "pfs3:") != 0) {
        log_error("FilerOps: sem acesso a '%s' ou '%s'", src_path, dst_path);
        return FILER_ERR_IO;
    }

    if (same_or_inside(src_path, dst_path)) {
        log_warn("FilerOps: origem e destino sao o mesmo lugar: '%s' -> '%s'", src_path, dst_path);
        return FILER_ERR_SAME;
    }

    /* O cartao gravaria com o nome cortado e depois nao acharia o arquivo pelo nome inteiro */
    if (strncmp(real_dst, "mc", 2) == 0 && strlen(base_name(real_dst)) > MC_NAME_MAX) {
        log_warn("FilerOps: nome com mais de %d letras nao cabe no memory card: '%s'", MC_NAME_MAX, real_dst);
        return FILER_ERR_NAME;
    }

    if (is_directory_path(src_path)) {
        filer_op_mkdir(dst_path);

        DIR *d = opendir(real_src);
        if (!d) return -1;

        struct dirent *ent;
        int ret = 0;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
                continue;

            char sub_src[300], sub_dst[300];
            join_path(sub_src, sizeof(sub_src), src_path, ent->d_name);
            join_path(sub_dst, sizeof(sub_dst), dst_path, ent->d_name);

            ret = filer_op_copy(sub_src, sub_dst, cb);
            if (ret < 0) break;
        }
        closedir(d);
        return ret;
    } else {
        return copy_single_file(real_src, real_dst, cb);
    }
}

int filer_op_move(const char *src_path, const char *dst_path, FilerProgressCallback cb)
{
    if (src_path && dst_path && same_or_inside(src_path, dst_path)) {
        log_warn("FilerOps: origem e destino sao o mesmo lugar: '%s' -> '%s'", src_path, dst_path);
        return FILER_ERR_SAME;
    }

    /* Tenta primeiro renomeação rápida se no mesmo sistema de arquivos */
    if (filer_op_rename(src_path, dst_path) == 0) {
        return 0;
    }

    /* Caso contrário (ex: transferindo de USB para Memory Card ou HD), faz Cópia + Exclusão */
    s_copied = 0;
    int ret = filer_op_copy(src_path, dst_path, cb);
    if (ret != 0)
        return ret;

    /* A leitura de uma pasta que para no meio nao da erro: so apaga se todos os arquivos dela foram copiados */
    int found = count_files(src_path);
    if (found != s_copied) {
        log_error("FilerOps: '%s' tem %d arquivos e %d foram copiados: o original fica", src_path, found, s_copied);
        return FILER_ERR_LIST;
    }

    filer_op_delete(src_path);
    return 0;
}

#ifndef MC_SFI
#define MC_SFI 0xFEED
#endif

typedef struct {
    u8 unused;
    u8 sec;
    u8 min;
    u8 hour;
    u8 day;
    u8 month;
    u16 year;
} ps2time;

typedef struct {
    ps2time cTime;
    ps2time mTime;
    u32 size;
    u16 attr;
    u16 unknown_1_u16;
    u64 unknown_2_u64;
    u8 name[32];
} mcT_header;

typedef struct {
    u16 attr;                       /* 0x00: 0x8427 para pasta, 0x8497 para arquivo */
    u16 unknown_1_u16;              /* 0x02 */
    u32 size;                       /* 0x04: tamanho do arquivo, ou qtd de entradas no cabecalho */
    ps2time cTime;                  /* 0x08: data/hora criacao */
    u64 EMS_used_u64;               /* 0x10 */
    ps2time mTime;                  /* 0x18: data/hora modificacao */
    u64 unknown_2_u64;              /* 0x20 */
    u8 unknown_3_24_bytes[24];      /* 0x28 */
    u8 name[32];                    /* 0x40: nome do save / arquivo */
    u8 unknown_4_416_bytes[0x1A0];  /* 0x60: padding 416 bytes para totalizar 512 bytes */
} psu_header;

#define PSU_COPY_BUF_SIZE (64 * 1024)

typedef struct {
    int fd;
    int xio;
} FopsFile;

static int fops_open_ro(FopsFile *f, const char *path, const char **out_via, char *out_xio_buf, int xio_buf_len)
{
    f->fd = -1;
    f->xio = 0;
    if (out_via) *out_via = "none";
    if (out_xio_buf && xio_buf_len > 0) snprintf(out_xio_buf, xio_buf_len, "skip");

    /* 1. Tentar open(path, O_RDONLY) primeiro (libcglue / fio) */
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        f->fd = fd;
        f->xio = 0;
        if (out_via) *out_via = "open";
        if (out_xio_buf && xio_buf_len > 0) snprintf(out_xio_buf, xio_buf_len, "skip");
        return 0;
    }

    /* 2. Se open() falhar, tentar fileXioOpen (fallback para drivers fileXio puros) */
    int xio = fileXioOpen(path, XIO_READ, 0666);
    if (xio >= 0) {
        f->fd = xio;
        f->xio = 1;
        if (out_via) *out_via = "fileXio";
        if (out_xio_buf && xio_buf_len > 0) snprintf(out_xio_buf, xio_buf_len, "%d", xio);
        return 0;
    }

    if (out_xio_buf && xio_buf_len > 0) snprintf(out_xio_buf, xio_buf_len, "%d", xio);
    return -1;
}

static int fops_open_wo(FopsFile *f, const char *path)
{
    f->fd = -1;
    f->xio = 0;

    /* 1. Tentar open() primeiro (mesmo padrao da leitura: libcglue/fio suporta mc0: perfeitamente) */
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        f->fd = fd;
        f->xio = 0;
        return 0;
    }

    /* 2. Se open() falhar, tentar fileXioOpen (fallback para particoes PFS no HDD) */
    int xio = fileXioOpen(path, XIO_WRITE, 0666);
    if (xio >= 0) {
        f->fd = xio;
        f->xio = 1;
        return 0;
    }

    return -1;
}

static int fops_read(FopsFile *f, void *buf, int size)
{
    if (!f || f->fd < 0) return -1;
    if (f->xio) {
        return fileXioRead(f->fd, buf, size);
    } else {
        return read(f->fd, buf, size);
    }
}

static int fops_write(FopsFile *f, const void *buf, int size)
{
    if (!f || f->fd < 0) return -1;
    if (f->xio) {
        return fileXioWrite(f->fd, buf, size);
    } else {
        return write(f->fd, buf, size);
    }
}

static s64 fops_lseek(FopsFile *f, s64 offset, int whence)
{
    if (!f || f->fd < 0) return -1;
    if (f->xio) {
        return fileXioLseek64(f->fd, offset, whence);
    } else {
        return (s64)lseek(f->fd, (off_t)offset, whence);
    }
}

static void fops_close(FopsFile *f)
{
    if (!f || f->fd < 0) return;
    if (f->xio) {
        fileXioClose(f->fd);
    } else {
        close(f->fd);
    }
    f->fd = -1;
    f->xio = 0;
}

static int is_safe_psu_name(const char *name)
{
    if (!name || name[0] == '\0') return 0;
    if (strchr(name, '/') || strchr(name, '\\')) return 0;
    if (strstr(name, "..")) return 0;
    return 1;
}

int filer_op_peek_psu(const char *psu_path, char *out_save_dir, int max_len)
{
    if (!psu_path || !out_save_dir || max_len <= 0)
        return -1;

    char real_psu[256];
    filer_translate_path(psu_path, real_psu, sizeof(real_psu), "pfs2:");

    FopsFile f;
    const char *via = "none";
    char xio_str[16] = "skip";
    if (fops_open_ro(&f, real_psu, &via, xio_str, sizeof(xio_str)) < 0) {
        return -1;
    }

    fops_lseek(&f, 0, SEEK_SET);

    psu_header hdr;
    memset(&hdr, 0, sizeof(hdr));
    int r = fops_read(&f, &hdr, sizeof(hdr));
    fops_close(&f);

    log_info("PSU open via=%s fd=%d xio=%s read=%d", via, f.fd, xio_str, r);

    if (r < 0) {
        log_error("FilerOps: erro de I/O ao ler cabecalho PSU (r=%d)", r);
        return -2;
    }
    if (r != (int)sizeof(hdr)) {
        log_error("FilerOps: arquivo PSU truncado no cabecalho (lidos=%d, esperado=%d)", r, (int)sizeof(hdr));
        return -2;
    }

    char name[33];
    memset(name, 0, sizeof(name));
    memcpy(name, hdr.name, 32);
    name[32] = '\0';
    if (!is_safe_psu_name(name)) {
        log_error("FilerOps: nome de pasta do save invalido ou inseguro no PSU");
        return -3;
    }

    strncpy(out_save_dir, name, max_len - 1);
    out_save_dir[max_len - 1] = '\0';
    return 0;
}

int filer_op_restore_psu(const char *psu_path, const char *dst_root, FilerProgressCallback cb)
{
    if (!psu_path || !dst_root)
        return -1;

    char real_psu[256];
    filer_translate_path(psu_path, real_psu, sizeof(real_psu), "pfs2:");

    FopsFile in_f;
    const char *via = "none";
    char xio_str[16] = "skip";
    if (fops_open_ro(&in_f, real_psu, &via, xio_str, sizeof(xio_str)) < 0) {
        log_error("FilerOps: falha ao abrir arquivo PSU: %s", real_psu);
        return -1;
    }

    /* Garante offset 0 antes do primeiro read */
    fops_lseek(&in_f, 0, SEEK_SET);

    psu_header main_hdr;
    memset(&main_hdr, 0, sizeof(main_hdr));
    int r = fops_read(&in_f, &main_hdr, sizeof(main_hdr));

    log_info("PSU open via=%s fd=%d xio=%s read=%d", via, in_f.fd, xio_str, r);

    if (r < 0) {
        log_error("FilerOps: erro de I/O ao ler cabecalho principal do PSU (r=%d)", r);
        fops_close(&in_f);
        return -2;
    }
    if (r != (int)sizeof(main_hdr)) {
        log_error("FilerOps: arquivo PSU truncado no cabecalho principal (lidos=%d, esperado=%d)", r, (int)sizeof(main_hdr));
        fops_close(&in_f);
        return -2;
    }

    char save_dir[36];
    memset(save_dir, 0, sizeof(save_dir));
    memcpy(save_dir, main_hdr.name, 32);
    save_dir[32] = '\0';

    if (!is_safe_psu_name(save_dir)) {
        log_error("FilerOps: PSU invalido: nome do diretorio do save vazio ou inseguro: '%s'", save_dir);
        fops_close(&in_f);
        return -3;
    }

    /* Validação PASSO 5: length >= 2, numFiles = length - 2 razoável (<= 512) */
    u32 psu_len = main_hdr.size;
    if (psu_len < 2) {
        log_error("FilerOps: PSU invalido: length de entradas menor que 2 (length=%u)", (unsigned)psu_len);
        fops_close(&in_f);
        return -3;
    }
    int num_files = (int)(psu_len - 2);
    if (num_files > 512) {
        log_error("FilerOps: PSU invalido: total de arquivos excessivo (numFiles=%d, length=%u)", num_files, (unsigned)psu_len);
        fops_close(&in_f);
        return -3;
    }

    int num_entries = (int)psu_len;
    log_info("FilerOps: Restaurando PSU: pasta='%s', total_arquivos=%d", save_dir, num_files);

    /* Obtém tamanho total do arquivo PSU para integridade e cálculo de progresso */
    s64 psu_file_size = fops_lseek(&in_f, 0, SEEK_END);
    fops_lseek(&in_f, sizeof(psu_header), SEEK_SET);
    if (psu_file_size <= 0) {
        struct stat st;
        if (stat(real_psu, &st) == 0) psu_file_size = st.st_size;
    }

    /* Validação completa de integridade antes de tocar no destino */
    u64 expected_offset = sizeof(psu_header);
    u64 total_save_bytes = 0;
    for (int i = 0; i < num_entries; i++) {
        psu_header ent;
        memset(&ent, 0, sizeof(ent));
        int er = fops_read(&in_f, &ent, sizeof(ent));
        if (er != (int)sizeof(ent)) {
            log_error("FilerOps: PSU corrompido/truncado na validacao inicial (entrada %d/%d)", i + 1, num_entries);
            fops_close(&in_f);
            return -3;
        }
        expected_offset += sizeof(psu_header);

        char ent_name[33];
        memcpy(ent_name, ent.name, 32);
        ent_name[32] = '\0';

        int is_dummy = (strcmp(ent_name, ".") == 0 || strcmp(ent_name, "..") == 0);
        if (!is_dummy && !is_safe_psu_name(ent_name)) {
            log_error("FilerOps: PSU contem nome de arquivo invalido/inseguro: '%s'", ent_name);
            fops_close(&in_f);
            return -3;
        }

        u32 pad = 0;
        if (ent.size & 0x3FF) {
            pad = 0x400 - (ent.size & 0x3FF);
        }
        expected_offset += ent.size + pad;
        if (psu_file_size > 0 && expected_offset > (u64)psu_file_size) {
            log_error("FilerOps: PSU truncado: entrada '%s' excede o arquivo PSU", ent_name);
            fops_close(&in_f);
            return -3;
        }

        if (!is_dummy && !(ent.attr & 0x0020)) {
            total_save_bytes += ent.size;
        }
        if (ent.size + pad > 0) {
            fops_lseek(&in_f, ent.size + pad, SEEK_CUR);
        }
    }

    /* Volta ponteiro para início das entradas de dados */
    fops_lseek(&in_f, sizeof(psu_header), SEEK_SET);

    /* Checagem de espaço livre no Memory Card antes de tocar no cartão */
    if (strncmp(dst_root, "mc", 2) == 0 && (dst_root[2] == '0' || dst_root[2] == '1')) {
        int port = dst_root[2] - '0';
        int mc_type = 0, free_kb = 0, mc_fmt = 0, dummy = 0;
        mcGetInfo(port, 0, &mc_type, &free_kb, &mc_fmt);
        mcSync(0, NULL, &dummy);
        u64 free_bytes = (u64)free_kb * 1024;
        if (free_kb > 0 && total_save_bytes > free_bytes) {
            log_error("FilerOps: espaco insuficiente em mc%d: (necessario %llu B, livre %llu B)",
                      port, (unsigned long long)total_save_bytes, (unsigned long long)free_bytes);
            fops_close(&in_f);
            return -9;
        }
    }

    /* Monta caminho da pasta do save no destino */
    char full_dst_dir[256];
    int dlen = strlen(dst_root);
    if (dlen > 0 && (dst_root[dlen - 1] == '/' || dst_root[dlen - 1] == ':')) {
        snprintf(full_dst_dir, sizeof(full_dst_dir), "%.200s%.32s", dst_root, save_dir);
    } else {
        snprintf(full_dst_dir, sizeof(full_dst_dir), "%.200s/%.32s", dst_root, save_dir);
    }

    /* Ordem segura: não apaga save pré-existente antes de gravar com sucesso */
    int dir_existed_before = 0;
    DIR *chk_dir = opendir(full_dst_dir);
    if (chk_dir) {
        dir_existed_before = 1;
        closedir(chk_dir);
        log_info("FilerOps: pasta de save ja existe no destino: %s", full_dst_dir);
    } else {
        if (filer_op_mkdir(full_dst_dir) < 0) {
            log_error("FilerOps: falha ao criar pasta de destino do save: %s", full_dst_dir);
            fops_close(&in_f);
            return -4;
        }
    }

    char *copy_buf = (char *)malloc(PSU_COPY_BUF_SIZE);
    if (!copy_buf) {
        copy_buf = (char *)malloc(16 * 1024);
    }
    if (!copy_buf) {
        log_error("FilerOps: memoria insuficiente para buffer de restauracao PSU");
        if (!dir_existed_before) filer_op_delete(full_dst_dir);
        fops_close(&in_f);
        return -5;
    }

    u64 bytes_transferred = sizeof(psu_header);
    int status = 0;
    clock_t t_start = clock();

    for (int i = 0; i < num_entries; i++) {
        psu_header child;
        memset(&child, 0, sizeof(child));
        int cr = fops_read(&in_f, &child, sizeof(child));
        if (cr < 0) {
            log_error("FilerOps: erro de I/O ao ler cabecalho de entrada %d/%d do PSU (cr=%d)", i + 1, num_entries, cr);
            status = -6;
            break;
        }
        if (cr != (int)sizeof(child)) {
            log_error("FilerOps: arquivo PSU truncado na entrada %d/%d (lidos=%d, esperado=%d)", i + 1, num_entries, cr, (int)sizeof(child));
            status = -6;
            break;
        }
        bytes_transferred += sizeof(psu_header);

        /* Ignora entradas dummy (. e ..) */
        if ((child.size == 0) && (child.attr & 0x0020)) {
            continue;
        }

        /* Se for flag de subdiretório em PSU, ignora por padrão de Memory Card do PS2 */
        if (child.attr & 0x0020) {
            continue;
        }

        char child_name[36];
        memset(child_name, 0, sizeof(child_name));
        memcpy(child_name, child.name, 32);
        child_name[32] = '\0';

        char dst_file_path[300];
        snprintf(dst_file_path, sizeof(dst_file_path), "%s/%s", full_dst_dir, child_name);

        char real_dst_file[300];
        filer_translate_path(dst_file_path, real_dst_file, sizeof(real_dst_file), "pfs2:");

        FopsFile out_f;
        if (fops_open_wo(&out_f, real_dst_file) < 0) {
            log_error("FilerOps: erro ao criar arquivo no destino: %s", real_dst_file);
            status = -7;
            break;
        }

        u32 rem = child.size;
        int file_err = 0;
        while (rem > 0) {
            u32 to_read = (rem > PSU_COPY_BUF_SIZE) ? PSU_COPY_BUF_SIZE : rem;
            int rd = fops_read(&in_f, copy_buf, to_read);
            if (rd <= 0) {
                if (rd < 0)
                    log_error("FilerOps: erro de I/O ao ler dados de %s (rd=%d)", child_name, rd);
                else
                    log_error("FilerOps: arquivo PSU truncado ao ler dados de %s (restavam=%u)", child_name, (unsigned)rem);
                file_err = 1;
                break;
            }

            int total_wr = 0;
            while (total_wr < rd) {
                int wr = fops_write(&out_f, copy_buf + total_wr, rd - total_wr);
                if (wr < 0) {
                    log_error("FilerOps: erro de I/O na escrita de %s (fd=%d len=%d ret=%d)",
                              child_name, out_f.fd, rd - total_wr, wr);
                    file_err = 1;
                    break;
                }
                if (wr == 0) {
                    log_error("FilerOps: escrita sem progresso para %s (fd=%d len=%d ret=0)",
                              child_name, out_f.fd, rd - total_wr);
                    file_err = 1;
                    break;
                }
                total_wr += wr;
            }
            if (file_err) break;

            rem -= rd;
            bytes_transferred += rd;

            if (cb) {
                float speed_kbps = 0.0f;
                clock_t t_now = clock();
                double elapsed = (double)(t_now - t_start) / (double)CLOCKS_PER_SEC;
                if (elapsed > 0.05) {
                    speed_kbps = (float)((bytes_transferred / 1024.0) / elapsed);
                }
                cb(child_name, bytes_transferred, (u64)psu_file_size, speed_kbps);
            }
        }
        fops_close(&out_f);

        /* Pós-gravação: relê tamanho no destino e compara com child.size */
        if (!file_err) {
            FopsFile chk_f;
            if (fops_open_ro(&chk_f, real_dst_file, NULL, NULL, 0) == 0) {
                s64 written_len = fops_lseek(&chk_f, 0, SEEK_END);
                fops_close(&chk_f);
                if (written_len != (s64)child.size) {
                    log_error("FilerOps: tamanho gravado diverge para %s (gravado=%lld, esperado=%u)",
                              child_name, (long long)written_len, (unsigned)child.size);
                    file_err = 1;
                }
            } else {
                log_error("FilerOps: falha ao reabrir arquivo no destino para verificacao de tamanho: %s", real_dst_file);
                file_err = 1;
            }
        }

        if (file_err) {
            log_error("FilerOps: falha ao processar conteudo do arquivo %s", child_name);
            status = -8;
            break;
        }

        /* Padding de 1024 bytes no formato PSU */
        u32 pad = 0;
        if (child.size & 0x3FF) {
            pad = 0x400 - (child.size & 0x3FF);
        }
        if (pad > 0) {
            fops_lseek(&in_f, pad, SEEK_CUR);
            bytes_transferred += pad;
        }

        /* Preserva atributos e timestamps no Memory Card via libmc */
        if (strncmp(full_dst_dir, "mc", 2) == 0 && (full_dst_dir[2] == '0' || full_dst_dir[2] == '1')) {
            int port = full_dst_dir[2] - '0';
            mcT_header mc_entry;
            memset(&mc_entry, 0, sizeof(mc_entry));
            mc_entry.attr = child.attr;
            mc_entry.size = child.size;
            mc_entry.cTime = child.cTime;
            mc_entry.mTime = child.mTime;
            memcpy(mc_entry.name, child.name, 32);
            mc_entry.unknown_1_u16 = child.unknown_1_u16;
            mc_entry.unknown_2_u64 = child.unknown_2_u64;

            int dummy = 0;
            mcGetInfo(port, 0, &dummy, &dummy, &dummy);
            mcSync(0, NULL, &dummy);
            char mc_rel_file[128];
            snprintf(mc_rel_file, sizeof(mc_rel_file), "%s/%s", save_dir, child_name);
            mcSetFileInfo(port, 0, mc_rel_file, (const sceMcTblGetDir *)&mc_entry, MC_SFI);
            mcSync(0, NULL, &dummy);
        }
    }

    /* Corrige atributos e timestamps da pasta principal no Memory Card */
    if (status == 0 && strncmp(full_dst_dir, "mc", 2) == 0 && (full_dst_dir[2] == '0' || full_dst_dir[2] == '1')) {
        int port = full_dst_dir[2] - '0';
        mcT_header mc_folder;
        memset(&mc_folder, 0, sizeof(mc_folder));
        mc_folder.attr = main_hdr.attr;
        mc_folder.size = 0;
        mc_folder.cTime = main_hdr.cTime;
        mc_folder.mTime = main_hdr.mTime;
        memcpy(mc_folder.name, main_hdr.name, 32);
        mc_folder.unknown_1_u16 = main_hdr.unknown_1_u16;
        mc_folder.unknown_2_u64 = main_hdr.unknown_2_u64;

        int dummy = 0;
        mcGetInfo(port, 0, &dummy, &dummy, &dummy);
        mcSync(0, NULL, &dummy);
        mcSetFileInfo(port, 0, save_dir, (const sceMcTblGetDir *)&mc_folder, MC_SFI);
        mcSync(0, NULL, &dummy);
    }

    /* Se a gravação falhou, remove somente a pasta se ela NÃO existia antes */
    if (status != 0 && !dir_existed_before) {
        log_warn("FilerOps: Removendo pasta parcial criada nesta execucao: %s", full_dst_dir);
        filer_op_delete(full_dst_dir);
    }

    free(copy_buf);
    fops_close(&in_f);

    if (status == 0) {
        log_info("FilerOps: PSU restaurado com sucesso em: %s", full_dst_dir);
    }
    return status;
}
