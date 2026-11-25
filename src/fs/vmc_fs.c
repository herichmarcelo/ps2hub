/*
 * vmc_fs.c — Parser e Leitor de Filesystem PS2MCFS para Virtual Memory Cards
 *
 * Implementação nativa da Fase 2: Interpretação de Superblock, IFC, FAT,
 * navegação de diretórios, leitura de arquivos e extração de metadados de icon.sys.
 */

#include "fs/vmc_fs.h"
#include "fs/vmc_ecc.h"
#include "util/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#define DEFAULT_CLUSTER_SIZE 1024

struct VmcFsHandle {
    int fd;
    int is_readonly;
    int is_ecc;
    uint64_t file_size;
    uint8_t card_flags;
    uint32_t page_len;
    uint32_t pages_per_cluster;
    uint32_t cluster_size;
    uint32_t clusters_per_card;
    uint32_t alloc_offset;
    uint32_t root_dir_cluster;
    uint32_t ifc_list[32];

    /* Cache de FAT e IFC para acelerar leitura */
    uint32_t cached_ifc_cluster;
    int ifc_valid;
    uint8_t ifc_buf[2048];

    uint32_t cached_fat_cluster;
    int fat_valid;
    uint8_t fat_buf[2048];
};

static uint16_t get16(const unsigned char *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t get32(const unsigned char *p)
{
    return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int read_raw_cluster(VmcFsHandle *fs, uint32_t abs_cluster, uint8_t *out_buf)
{
    if (!fs || fs->fd < 0 || !out_buf) return 0;

    if (!fs->is_ecc) {
        uint64_t offset = (uint64_t)abs_cluster * fs->cluster_size;
        if (lseek(fs->fd, (off_t)offset, SEEK_SET) == (off_t)-1) return 0;
        int rd = read(fs->fd, out_buf, fs->cluster_size);
        return (rd == (int)fs->cluster_size);
    } else {
        /* Imagem com ECC: 528 bytes por página (512 dados + 16 spare ECC) */
        uint64_t file_cluster_size = (uint64_t)(fs->page_len + 16) * fs->pages_per_cluster;
        uint64_t offset = (uint64_t)abs_cluster * file_cluster_size;
        if (lseek(fs->fd, (off_t)offset, SEEK_SET) == (off_t)-1) return 0;

        for (uint32_t p = 0; p < fs->pages_per_cluster; p++) {
            uint8_t *dst_page = out_buf + p * fs->page_len;
            int rd = read(fs->fd, dst_page, fs->page_len);
            if (rd != (int)fs->page_len) return 0;

            uint8_t spare[16];
            int rds = read(fs->fd, spare, 16);
            if (rds != 16) return 0;

            /* Verificação e correção de paridade em tempo real (Hamming Code) */
            vmc_ecc_check_page(dst_page, spare);
        }
        return 1;
    }
}

static int write_raw_cluster(VmcFsHandle *fs, uint32_t abs_cluster, const uint8_t *in_buf)
{
    if (!fs || fs->fd < 0 || fs->is_readonly || !in_buf) return 0;

    if (!fs->is_ecc) {
        uint64_t offset = (uint64_t)abs_cluster * fs->cluster_size;
        if (lseek(fs->fd, (off_t)offset, SEEK_SET) == (off_t)-1) return 0;
        int wr = write(fs->fd, in_buf, fs->cluster_size);
        return (wr == (int)fs->cluster_size);
    } else {
        uint64_t file_cluster_size = (uint64_t)(fs->page_len + 16) * fs->pages_per_cluster;
        uint64_t offset = (uint64_t)abs_cluster * file_cluster_size;

        for (uint32_t p = 0; p < fs->pages_per_cluster; p++) {
            off_t page_offset = (off_t)(offset + (uint64_t)p * (fs->page_len + 16));
            if (lseek(fs->fd, page_offset, SEEK_SET) == (off_t)-1) return 0;

            uint8_t page_with_ecc[528];
            const uint8_t *page_data = in_buf + p * fs->page_len;
            memcpy(page_with_ecc, page_data, 512);
            vmc_ecc_calculate_page(page_data, page_with_ecc + 512);

            int wr = write(fs->fd, page_with_ecc, 528);
            if (wr != 528) return 0;
        }
        return 1;
    }
}

static uint32_t get_next_cluster(VmcFsHandle *fs, uint32_t rel_cluster)
{
    if (!fs || fs->fd < 0) return 0xFFFFFFFF;

    uint32_t entries_per_cluster = fs->cluster_size / 4;
    if (entries_per_cluster == 0) return 0xFFFFFFFF;

    uint32_t fat_idx = rel_cluster / entries_per_cluster;
    uint32_t ifc_idx = fat_idx / entries_per_cluster;

    if (ifc_idx >= 32 || fs->ifc_list[ifc_idx] == 0xFFFFFFFF)
        return 0xFFFFFFFF;

    uint32_t ifc_cluster = fs->ifc_list[ifc_idx];
    if (!fs->ifc_valid || fs->cached_ifc_cluster != ifc_cluster) {
        if (!read_raw_cluster(fs, ifc_cluster, fs->ifc_buf))
            return 0xFFFFFFFF;
        fs->cached_ifc_cluster = ifc_cluster;
        fs->ifc_valid = 1;
    }

    uint32_t fat_cluster = get32(fs->ifc_buf + 4 * (fat_idx % entries_per_cluster));
    if (fat_cluster == 0xFFFFFFFF) return 0xFFFFFFFF;

    if (!fs->fat_valid || fs->cached_fat_cluster != fat_cluster) {
        if (!read_raw_cluster(fs, fat_cluster, fs->fat_buf))
            return 0xFFFFFFFF;
        fs->cached_fat_cluster = fat_cluster;
        fs->fat_valid = 1;
    }

    uint32_t fat_entry = get32(fs->fat_buf + 4 * (rel_cluster % entries_per_cluster));
    if (fat_entry == 0xFFFFFFFF || !(fat_entry & 0x80000000))
        return 0xFFFFFFFF;

    return fat_entry & 0x7FFFFFFF;
}

static int get_dir_entry(VmcFsHandle *fs, uint32_t start_rel_cluster, uint32_t entry_idx, uint8_t *out_entry_512)
{
    if (!fs || !out_entry_512) return 0;

    uint32_t epc = fs->cluster_size / 512;
    if (epc == 0) epc = 2;

    uint32_t cluster_hops = entry_idx / epc;
    uint32_t sub_idx = entry_idx % epc;
    uint32_t cur_rel = start_rel_cluster;

    for (uint32_t h = 0; h < cluster_hops; h++) {
        cur_rel = get_next_cluster(fs, cur_rel);
        if (cur_rel == 0xFFFFFFFF) return 0;
    }

    uint8_t cbuf[2048];
    if (!read_raw_cluster(fs, fs->alloc_offset + cur_rel, cbuf))
        return 0;

    memcpy(out_entry_512, cbuf + sub_idx * 512, 512);
    return 1;
}

static int write_dir_entry(VmcFsHandle *fs, uint32_t start_rel_cluster, uint32_t entry_idx, const uint8_t *in_entry_512)
{
    if (!fs || !in_entry_512 || fs->is_readonly) return 0;

    uint32_t epc = fs->cluster_size / 512;
    if (epc == 0) epc = 2;

    uint32_t cluster_hops = entry_idx / epc;
    uint32_t sub_idx = entry_idx % epc;
    uint32_t cur_rel = start_rel_cluster;

    for (uint32_t h = 0; h < cluster_hops; h++) {
        cur_rel = get_next_cluster(fs, cur_rel);
        if (cur_rel == 0xFFFFFFFF) return 0;
    }

    uint8_t cbuf[2048];
    if (!read_raw_cluster(fs, fs->alloc_offset + cur_rel, cbuf))
        return 0;

    memcpy(cbuf + sub_idx * 512, in_entry_512, 512);
    return write_raw_cluster(fs, fs->alloc_offset + cur_rel, cbuf);
}

static int set_fat_entry(VmcFsHandle *fs, uint32_t rel_cluster, uint32_t new_val)
{
    if (!fs || fs->fd < 0 || fs->is_readonly) return 0;

    uint32_t entries_per_cluster = fs->cluster_size / 4;
    if (entries_per_cluster == 0) return 0;

    uint32_t fat_idx = rel_cluster / entries_per_cluster;
    uint32_t ifc_idx = fat_idx / entries_per_cluster;

    if (ifc_idx >= 32 || fs->ifc_list[ifc_idx] == 0xFFFFFFFF)
        return 0;

    uint32_t ifc_cluster = fs->ifc_list[ifc_idx];
    if (!fs->ifc_valid || fs->cached_ifc_cluster != ifc_cluster) {
        if (!read_raw_cluster(fs, ifc_cluster, fs->ifc_buf))
            return 0;
        fs->cached_ifc_cluster = ifc_cluster;
        fs->ifc_valid = 1;
    }

    uint32_t fat_cluster = get32(fs->ifc_buf + 4 * (fat_idx % entries_per_cluster));
    if (fat_cluster == 0xFFFFFFFF) return 0;

    if (!fs->fat_valid || fs->cached_fat_cluster != fat_cluster) {
        if (!read_raw_cluster(fs, fat_cluster, fs->fat_buf))
            return 0;
        fs->cached_fat_cluster = fat_cluster;
        fs->fat_valid = 1;
    }

    put32(fs->fat_buf + 4 * (rel_cluster % entries_per_cluster), new_val);
    return write_raw_cluster(fs, fat_cluster, fs->fat_buf);
}

static uint32_t allocate_free_cluster(VmcFsHandle *fs)
{
    if (!fs || fs->fd < 0 || fs->is_readonly) return 0xFFFFFFFF;

    uint32_t total_allocatable = fs->clusters_per_card - fs->alloc_offset;
    uint32_t entries_per_cluster = fs->cluster_size / 4;

    for (uint32_t c = 1; c < total_allocatable; c++) {
        uint32_t fat_idx = c / entries_per_cluster;
        uint32_t ifc_idx = fat_idx / entries_per_cluster;
        if (ifc_idx >= 32 || fs->ifc_list[ifc_idx] == 0xFFFFFFFF) continue;

        uint32_t ifc_cluster = fs->ifc_list[ifc_idx];
        if (!fs->ifc_valid || fs->cached_ifc_cluster != ifc_cluster) {
            if (!read_raw_cluster(fs, ifc_cluster, fs->ifc_buf)) continue;
            fs->cached_ifc_cluster = ifc_cluster;
            fs->ifc_valid = 1;
        }

        uint32_t fat_cluster = get32(fs->ifc_buf + 4 * (fat_idx % entries_per_cluster));
        if (fat_cluster == 0xFFFFFFFF) continue;

        if (!fs->fat_valid || fs->cached_fat_cluster != fat_cluster) {
            if (!read_raw_cluster(fs, fat_cluster, fs->fat_buf)) continue;
            fs->cached_fat_cluster = fat_cluster;
            fs->fat_valid = 1;
        }

        uint32_t fat_val = get32(fs->fat_buf + 4 * (c % entries_per_cluster));
        if (!(fat_val & 0x80000000)) {
            if (set_fat_entry(fs, c, 0xFFFFFFFF))
                return c;
        }
    }
    return 0xFFFFFFFF;
}

static void free_cluster_chain(VmcFsHandle *fs, uint32_t start_rel_cluster)
{
    if (!fs || fs->is_readonly) return;
    uint32_t cur = start_rel_cluster;
    uint32_t total_allocatable = fs->clusters_per_card - fs->alloc_offset;
    uint32_t max_hops = total_allocatable;

    while (cur != 0xFFFFFFFF && cur < total_allocatable && max_hops-- > 0) {
        uint32_t nxt = get_next_cluster(fs, cur);
        set_fat_entry(fs, cur, 0x7FFFFFFF);
        cur = nxt;
    }
}

VmcFsHandle *vmc_fs_open(const char *path)
{
    if (!path) return NULL;

    int is_ro = 0;
    int fd = open(path, O_RDWR);
    if (fd < 0) {
        fd = open(path, O_RDONLY);
        if (fd < 0) return NULL;
        is_ro = 1;
    }

    unsigned char sblock[512];
    int rd = read(fd, sblock, sizeof(sblock));
    if (rd < 512 || memcmp(sblock, "Sony PS2 Memory Card Format ", 28) != 0) {
        close(fd);
        return NULL;
    }

    VmcFsHandle *fs = (VmcFsHandle *)malloc(sizeof(VmcFsHandle));
    if (!fs) {
        close(fd);
        return NULL;
    }
    memset(fs, 0, sizeof(VmcFsHandle));
    fs->fd = fd;
    fs->is_readonly = is_ro;

    fs->page_len = get16(sblock + 0x28);
    fs->pages_per_cluster = get16(sblock + 0x2A);
    fs->clusters_per_card = get32(sblock + 0x30);
    fs->alloc_offset = get32(sblock + 0x34);
    fs->root_dir_cluster = get32(sblock + 0x3C);
    fs->card_flags = sblock[0x151];

    if (fs->page_len == 0) fs->page_len = 512;
    if (fs->pages_per_cluster == 0) fs->pages_per_cluster = 2;
    fs->cluster_size = fs->page_len * fs->pages_per_cluster;
    if (fs->cluster_size == 0) fs->cluster_size = DEFAULT_CLUSTER_SIZE;

    for (int i = 0; i < 32; i++) {
        fs->ifc_list[i] = get32(sblock + 0x50 + 4 * i);
    }

    /* Checagem de tamanho para verificar se é imagem com ECC */
    struct stat st;
    uint64_t file_size = 0;
    if (stat(path, &st) == 0) file_size = (uint64_t)st.st_size;
    fs->file_size = file_size;

    uint64_t expected_ecc = (uint64_t)fs->clusters_per_card * fs->pages_per_cluster * (fs->page_len + 16);
    if (file_size == expected_ecc || (file_size > (uint64_t)fs->clusters_per_card * fs->cluster_size && file_size % 528 == 0)) {
        fs->is_ecc = 1;
    } else {
        fs->is_ecc = 0;
    }

    log_info("VMC FS: aberto com sucesso: %s (cluster_size=%u, alloc=%u, ecc=%d)",
             path, fs->cluster_size, fs->alloc_offset, fs->is_ecc);
    return fs;
}

void vmc_fs_close(VmcFsHandle *fs)
{
    if (!fs) return;
    if (fs->fd >= 0) close(fs->fd);
    free(fs);
}

static void parse_icon_sys_data(const uint8_t *data, uint32_t size, VmcSaveEntry *save)
{
    if (!data || size < 964 || memcmp(data, "PS2D", 4) != 0) return;

    /* Título do Save (offset 0x04) */
    char title_buf[68];
    memset(title_buf, 0, sizeof(title_buf));
    int t_len = 0;
    for (int i = 0; i < 64 && data[0x04 + i] != '\0'; i++) {
        char ch = (char)data[0x04 + i];
        if (ch == '\r' || ch == '\n') ch = ' ';
        /* Se for caractere ASCII imprimível básico */
        if (ch >= 32 && ch <= 126) {
            title_buf[t_len++] = ch;
        } else if (ch == ' ') {
            title_buf[t_len++] = ' ';
        }
    }
    title_buf[t_len] = '\0';

    if (t_len > 0) {
        snprintf(save->title, sizeof(save->title), "%s", title_buf);
    }

    /* Nome do arquivo de ícone principal (offset 0x104) */
    char ico_name[36];
    memset(ico_name, 0, sizeof(ico_name));
    for (int i = 0; i < 32 && data[0x104 + i] != '\0'; i++) {
        ico_name[i] = (char)data[0x104 + i];
    }
    ico_name[32] = '\0';
    if (ico_name[0] != '\0') {
        snprintf(save->icon_file, sizeof(save->icon_file), "%s", ico_name);
        save->has_icon_sys = 1;
    }
}

void *vmc_fs_read_file(VmcFsHandle *fs, const char *relative_path, uint32_t *out_size)
{
    if (!fs || !relative_path) return NULL;
    if (out_size) *out_size = 0;

    const char *slash = strchr(relative_path, '/');
    if (!slash) return NULL;

    char dir_name[36];
    int dlen = slash - relative_path;
    if (dlen >= (int)sizeof(dir_name)) dlen = sizeof(dir_name) - 1;
    strncpy(dir_name, relative_path, dlen);
    dir_name[dlen] = '\0';

    const char *file_name = slash + 1;

    /* 1. Localiza a pasta no diretório raiz */
    uint8_t root_ent[512];
    if (!get_dir_entry(fs, fs->root_dir_cluster, 0, root_ent))
        return NULL;

    uint32_t root_entry_count = get32(root_ent + 4);
    uint32_t target_dir_cluster = 0xFFFFFFFF;
    uint32_t target_dir_entries = 0;

    for (uint32_t i = 2; i < root_entry_count; i++) {
        uint8_t ent[512];
        if (!get_dir_entry(fs, fs->root_dir_cluster, i, ent)) break;

        uint16_t mode = get16(ent);
        if (!(mode & 0x8000)) continue; /* Apagado */
        if (!(mode & 0x0020)) continue; /* Não é pasta */

        char name[36];
        memcpy(name, ent + 64, 32);
        name[32] = '\0';

        if (strcmp(name, dir_name) == 0) {
            target_dir_cluster = get32(ent + 16);
            target_dir_entries = get32(ent + 4);
            break;
        }
    }

    if (target_dir_cluster == 0xFFFFFFFF) return NULL;

    /* Quantidade de entradas do diretório vem de ent + 4 do pai (especificação ps2mcfs) */
    uint32_t sub_entry_count = target_dir_entries;
    if (sub_entry_count < 2) {
        uint8_t sub_dot[512];
        if (get_dir_entry(fs, target_dir_cluster, 0, sub_dot)) {
            uint32_t dcnt = get32(sub_dot + 4);
            if (dcnt > sub_entry_count) sub_entry_count = dcnt;
        }
    }

    uint32_t file_cluster = 0xFFFFFFFF;
    uint32_t file_len = 0;

    for (uint32_t i = 2; i < sub_entry_count; i++) {
        uint8_t ent[512];
        if (!get_dir_entry(fs, target_dir_cluster, i, ent)) break;

        uint16_t mode = get16(ent);
        if (!(mode & 0x8000)) continue;
        if (mode & 0x0020) continue; /* Ignora subpastas */

        char name[36];
        memcpy(name, ent + 64, 32);
        name[32] = '\0';

        if (strcmp(name, file_name) == 0) {
            file_cluster = get32(ent + 16);
            file_len = get32(ent + 4);
            break;
        }
    }

    if (file_cluster == 0xFFFFFFFF || file_len == 0 || file_len > (8 * 1024 * 1024))
        return NULL;

    uint8_t *data = (uint8_t *)malloc(file_len + fs->cluster_size);
    if (!data) return NULL;

    uint32_t got = 0;
    uint32_t rel = file_cluster;
    uint8_t cbuf[2048];

    while (got < file_len && rel != 0xFFFFFFFF) {
        if (!read_raw_cluster(fs, fs->alloc_offset + rel, cbuf)) {
            free(data);
            return NULL;
        }
        uint32_t chunk = (file_len - got > fs->cluster_size) ? fs->cluster_size : (file_len - got);
        memcpy(data + got, cbuf, chunk);
        got += chunk;
        if (got < file_len) {
            rel = get_next_cluster(fs, rel);
        }
    }

    if (out_size) *out_size = got;
    return data;
}

int vmc_fs_list_saves(VmcFsHandle *fs, VmcSaveEntry *out_saves, int max_saves)
{
    if (!fs || !out_saves || max_saves <= 0) return -1;

    uint8_t root_dot[512];
    if (!get_dir_entry(fs, fs->root_dir_cluster, 0, root_dot))
        return -1;

    uint32_t total_entries = get32(root_dot + 4);
    if (total_entries < 2) return 0;

    int save_count = 0;

    for (uint32_t i = 2; i < total_entries && save_count < max_saves; i++) {
        uint8_t ent[512];
        if (!get_dir_entry(fs, fs->root_dir_cluster, i, ent)) break;

        uint16_t mode = get16(ent);
        if (!(mode & 0x8000)) continue; /* Entrada deletada */
        if (!(mode & 0x0020)) continue; /* Apenas subpastas de save */

        VmcSaveEntry *save = &out_saves[save_count];
        memset(save, 0, sizeof(VmcSaveEntry));

        memcpy(save->dir_name, ent + 64, 32);
        save->dir_name[32] = '\0';

        /* Título padrão baseado no nome da pasta até carregar icon.sys */
        strncpy(save->title, save->dir_name, sizeof(save->title) - 1);

        uint32_t save_cluster = get32(ent + 16);
        uint32_t dir_entries = get32(ent + 4);

        /* Timestamps de modificação (offset 0x18) */
        save->m_sec   = ent[0x18 + 1];
        save->m_min   = ent[0x18 + 2];
        save->m_hour  = ent[0x18 + 3];
        save->m_day   = ent[0x18 + 4];
        save->m_month = ent[0x18 + 5];
        save->m_year  = get16(ent + 0x18 + 6);

        /* Diagnóstico detalhado de formato e integridade (Step 3) */
        char fat_chain[128] = "";
        uint32_t fc = save_cluster;
        int hops = 0, fpos = 0;
        while (fc != 0xFFFFFFFF && hops < 16) {
            fpos += snprintf(fat_chain + fpos, sizeof(fat_chain) - fpos, "%u -> ", (unsigned)fc);
            fc = get_next_cluster(fs, fc);
            hops++;
        }
        snprintf(fat_chain + fpos, sizeof(fat_chain) - fpos, "%s", (fc == 0xFFFFFFFF) ? "EOF" : "...");

        uint64_t byte_off = !fs->is_ecc ?
            (uint64_t)(fs->alloc_offset + save_cluster) * fs->cluster_size :
            (uint64_t)(fs->alloc_offset + save_cluster) * (fs->page_len + 16) * fs->pages_per_cluster;

        log_info("VMC Diag [%s]: img_sz=%llu, page_len=%u, pages_per_cl=%u, alloc_off=%u, card_flags=0x%02X",
                 save->dir_name, (unsigned long long)fs->file_size, fs->page_len, fs->pages_per_cluster,
                 fs->alloc_offset, fs->card_flags);
        log_info("VMC Diag [%s]: mode=0x%04X, length=%u, cluster=%u, byte_offset=%llu, FAT: %s",
                 save->dir_name, mode, dir_entries, save_cluster, (unsigned long long)byte_off, fat_chain);

        /* Em ps2mcfs, o número de entradas do diretório está em ent + 4 do pai */
        uint32_t child_count = dir_entries;
        if (child_count < 2) {
            uint8_t sub_dot[512];
            if (get_dir_entry(fs, save_cluster, 0, sub_dot)) {
                uint32_t dot_cnt = get32(sub_dot + 4);
                if (dot_cnt > child_count) child_count = dot_cnt;
            }
        }

        /* Log das primeiras 3 entradas do subdiretório (incluindo . e .. se disponíveis) */
        for (uint32_t d = 0; d < 3 && d < child_count; d++) {
            uint8_t d_ent[512];
            if (get_dir_entry(fs, save_cluster, d, d_ent)) {
                char d_name[36];
                memcpy(d_name, d_ent + 64, 32);
                d_name[32] = '\0';
                log_info("VMC Diag [%s] ent[%u]: mode=0x%04X, length=%u, cluster=%u, nome='%s'",
                         save->dir_name, d, get16(d_ent), get32(d_ent + 4), get32(d_ent + 16), d_name);
            }
        }

        /* Lê os arquivos pertencentes a este save (entradas k >= 2) */
        int f_idx = 0;
        save->total_size = 0;

        for (uint32_t k = 2; k < child_count; k++) {
            uint8_t child[512];
            if (!get_dir_entry(fs, save_cluster, k, child)) break;

            uint16_t c_mode = get16(child);
            if (!(c_mode & 0x8000)) continue;
            if (c_mode & 0x0020) continue;

            if (f_idx < VMC_MAX_FILES_PER_SAVE) {
                VmcFileEntry *f = &save->files[f_idx++];
                memcpy(f->name, child + 64, 32);
                f->name[32] = '\0';
                f->size = get32(child + 4);
                f->mode = c_mode;
                f->cluster = get32(child + 16);
                save->total_size += f->size;
            }
        }
        save->file_count = f_idx;

        /* Lê e interpreta o icon.sys se presente no save */
        char icon_sys_path[80];
        snprintf(icon_sys_path, sizeof(icon_sys_path), "%s/icon.sys", save->dir_name);
        uint32_t isize = 0;
        void *idata = vmc_fs_read_file(fs, icon_sys_path, &isize);
        if (idata) {
            parse_icon_sys_data((const uint8_t *)idata, isize, save);
            free(idata);
        }

        log_info("VMC FS: save encontrado '%s' ('%s', %u KB, %d arquivos)",
                 save->dir_name, save->title, save->total_size / 1024, save->file_count);

        save_count++;
    }

    return save_count;
}

int vmc_fs_is_readonly(const VmcFsHandle *fs)
{
    return (!fs || fs->is_readonly);
}

uint32_t vmc_fs_get_free_clusters(VmcFsHandle *fs)
{
    if (!fs || fs->fd < 0) return 0;
    uint32_t total_allocatable = fs->clusters_per_card - fs->alloc_offset;
    uint32_t free_cnt = 0;
    uint32_t entries_per_cluster = fs->cluster_size / 4;

    for (uint32_t c = 1; c < total_allocatable; c++) {
        uint32_t fat_idx = c / entries_per_cluster;
        uint32_t ifc_idx = fat_idx / entries_per_cluster;
        if (ifc_idx >= 32 || fs->ifc_list[ifc_idx] == 0xFFFFFFFF) continue;

        uint32_t ifc_cluster = fs->ifc_list[ifc_idx];
        if (!fs->ifc_valid || fs->cached_ifc_cluster != ifc_cluster) {
            if (!read_raw_cluster(fs, ifc_cluster, fs->ifc_buf)) continue;
            fs->cached_ifc_cluster = ifc_cluster;
            fs->ifc_valid = 1;
        }

        uint32_t fat_cluster = get32(fs->ifc_buf + 4 * (fat_idx % entries_per_cluster));
        if (fat_cluster == 0xFFFFFFFF) continue;

        if (!fs->fat_valid || fs->cached_fat_cluster != fat_cluster) {
            if (!read_raw_cluster(fs, fat_cluster, fs->fat_buf)) continue;
            fs->cached_fat_cluster = fat_cluster;
            fs->fat_valid = 1;
        }

        uint32_t fat_val = get32(fs->fat_buf + 4 * (c % entries_per_cluster));
        if (!(fat_val & 0x80000000)) {
            free_cnt++;
        }
    }
    return free_cnt;
}

int vmc_fs_delete_save(VmcFsHandle *fs, const char *dir_name)
{
    if (!fs || !dir_name || fs->is_readonly) return -1;

    uint8_t root_dot[512];
    if (!get_dir_entry(fs, fs->root_dir_cluster, 0, root_dot))
        return -1;

    uint32_t root_entry_count = get32(root_dot + 4);
    uint32_t found_idx = 0xFFFFFFFF;
    uint32_t dir_cluster = 0xFFFFFFFF;
    uint32_t dir_entries = 0;
    uint8_t target_ent[512];

    for (uint32_t i = 2; i < root_entry_count; i++) {
        if (!get_dir_entry(fs, fs->root_dir_cluster, i, target_ent)) break;

        uint16_t mode = get16(target_ent);
        if (!(mode & 0x8000)) continue; /* Já deletado */
        if (!(mode & 0x0020)) continue; /* Não é diretório */

        char name[36];
        memcpy(name, target_ent + 64, 32);
        name[32] = '\0';

        if (strcmp(name, dir_name) == 0) {
            found_idx = i;
            dir_cluster = get32(target_ent + 16);
            dir_entries = get32(target_ent + 4);
            break;
        }
    }

    if (found_idx == 0xFFFFFFFF || dir_cluster == 0xFFFFFFFF) {
        log_warn("VMC FS: save '%s' nao encontrado para exclusao", dir_name);
        return -2;
    }

    /* 1. Libera todos os arquivos do save */
    uint32_t child_count = dir_entries;
    if (child_count < 2) {
        uint8_t sub_dot[512];
        if (get_dir_entry(fs, dir_cluster, 0, sub_dot)) {
            uint32_t dot_cnt = get32(sub_dot + 4);
            if (dot_cnt > child_count) child_count = dot_cnt;
        }
    }
    for (uint32_t k = 2; k < child_count; k++) {
        uint8_t child[512];
        if (!get_dir_entry(fs, dir_cluster, k, child)) break;
        uint16_t cm = get16(child);
        if (!(cm & 0x8000)) continue;
        uint32_t f_cl = get32(child + 16);
        if (f_cl != 0xFFFFFFFF) {
            free_cluster_chain(fs, f_cl);
        }
    }

    /* 2. Libera o cluster da própria pasta do save */
    free_cluster_chain(fs, dir_cluster);

    /* 3. Marca a entrada no diretório raiz como apagada (desliga bit 15: 0x8000) */
    uint16_t cur_mode = get16(target_ent);
    cur_mode &= ~0x8000;
    put16(target_ent, cur_mode);
    write_dir_entry(fs, fs->root_dir_cluster, found_idx, target_ent);

    log_info("VMC FS: save '%s' excluido com sucesso do VMC", dir_name);
    return 0;
}

int vmc_fs_write_save(VmcFsHandle *fs, const char *dir_name,
                      const VmcFileEntry *in_files, const void *const *files_data,
                      int file_count, uint16_t year, uint8_t month, uint8_t day,
                      uint8_t hour, uint8_t min, uint8_t sec)
{
    if (!fs || !dir_name || fs->is_readonly || file_count <= 0 || file_count > VMC_MAX_FILES_PER_SAVE)
        return -1;

    /* Se já existir save com o mesmo nome, exclui antes */
    vmc_fs_delete_save(fs, dir_name);

    /* Checagem de espaço livre */
    uint32_t dir_clusters_needed = (file_count + 2 + 1) / 2;
    uint32_t file_clusters_needed = 0;
    for (int i = 0; i < file_count; i++) {
        uint32_t sz = in_files[i].size;
        file_clusters_needed += (sz + fs->cluster_size - 1) / fs->cluster_size;
    }
    uint32_t total_needed = dir_clusters_needed + file_clusters_needed;
    uint32_t free_avail = vmc_fs_get_free_clusters(fs);
    if (total_needed > free_avail) {
        log_error("VMC FS: espaco insuficiente no VMC (necessario %u clusters, disponivel %u)",
                  total_needed, free_avail);
        return -2;
    }

    /* Timestamp padrão do PS2 */
    uint8_t tbuf[8];
    memset(tbuf, 0, 8);
    tbuf[1] = sec;
    tbuf[2] = min;
    tbuf[3] = hour;
    tbuf[4] = day;
    tbuf[5] = month;
    put16(tbuf + 6, year ? year : 2026);

    /* 1. Grava cada arquivo no VMC e anota seu primeiro cluster */
    uint32_t file_first_clusters[VMC_MAX_FILES_PER_SAVE];
    memset(file_first_clusters, 0xFF, sizeof(file_first_clusters));

    for (int i = 0; i < file_count; i++) {
        uint32_t sz = in_files[i].size;
        const uint8_t *fdata = (const uint8_t *)files_data[i];
        if (sz == 0 || !fdata) {
            file_first_clusters[i] = 0xFFFFFFFF;
            continue;
        }

        uint32_t clusters_for_file = (sz + fs->cluster_size - 1) / fs->cluster_size;
        uint32_t prev_cl = 0xFFFFFFFF;
        uint32_t offset = 0;

        for (uint32_t c = 0; c < clusters_for_file; c++) {
            uint32_t new_cl = allocate_free_cluster(fs);
            if (new_cl == 0xFFFFFFFF) {
                log_error("VMC FS: erro inesperado ao alocar cluster para '%s'", in_files[i].name);
                return -3;
            }

            if (c == 0) file_first_clusters[i] = new_cl;
            else set_fat_entry(fs, prev_cl, 0x80000000 | new_cl);

            /* Prepara o cluster com os dados */
            uint8_t cbuf[2048];
            memset(cbuf, 0, fs->cluster_size);
            uint32_t chunk = (sz - offset > fs->cluster_size) ? fs->cluster_size : (sz - offset);
            memcpy(cbuf, fdata + offset, chunk);
            offset += chunk;

            write_raw_cluster(fs, fs->alloc_offset + new_cl, cbuf);
            prev_cl = new_cl;
        }
        /* O último cluster da cadeia é marcado com EOF (0xFFFFFFFF) */
        if (prev_cl != 0xFFFFFFFF) {
            set_fat_entry(fs, prev_cl, 0xFFFFFFFF);
        }
    }

    /* 2. Cria e grava os clusters do diretório do save */
    uint32_t dir_first_cluster = 0xFFFFFFFF;
    uint32_t prev_dir_cl = 0xFFFFFFFF;
    uint32_t *dir_cl_list = (uint32_t *)malloc(dir_clusters_needed * sizeof(uint32_t));
    if (!dir_cl_list) return -4;

    for (uint32_t d = 0; d < dir_clusters_needed; d++) {
        uint32_t dcl = allocate_free_cluster(fs);
        if (dcl == 0xFFFFFFFF) {
            free(dir_cl_list);
            return -5;
        }
        dir_cl_list[d] = dcl;
        if (d == 0) dir_first_cluster = dcl;
        else set_fat_entry(fs, prev_dir_cl, 0x80000000 | dcl);
        prev_dir_cl = dcl;
    }
    set_fat_entry(fs, prev_dir_cl, 0xFFFFFFFF);

    /* Monta e escreve cada entrada do diretório do save */
    /* Entrada 0: '.' */
    uint8_t ent_dot[512];
    memset(ent_dot, 0, 512);
    put16(ent_dot, 0x8427); /* DF_EXISTS | 0400 | DF_DIRECTORY | rwx */
    put32(ent_dot + 4, (uint32_t)(file_count + 2));
    put32(ent_dot + 16, dir_first_cluster);
    memcpy(ent_dot + 8, tbuf, 8);
    memcpy(ent_dot + 24, tbuf, 8);
    strncpy((char *)ent_dot + 64, ".", 31);
    write_dir_entry(fs, dir_first_cluster, 0, ent_dot);

    /* Entrada 1: '..' */
    uint8_t ent_dotdot[512];
    memset(ent_dotdot, 0, 512);
    put16(ent_dotdot, 0xA426); /* DF_EXISTS | DF_HIDDEN | 0400 | DF_DIRECTORY | wx */
    put32(ent_dotdot + 4, 0);
    put32(ent_dotdot + 16, fs->root_dir_cluster);
    memcpy(ent_dotdot + 8, tbuf, 8);
    memcpy(ent_dotdot + 24, tbuf, 8);
    strncpy((char *)ent_dotdot + 64, "..", 31);
    write_dir_entry(fs, dir_first_cluster, 1, ent_dotdot);

    /* Entradas 2..file_count+1: Arquivos filhos */
    for (int i = 0; i < file_count; i++) {
        uint8_t f_ent[512];
        memset(f_ent, 0, 512);
        uint16_t m = in_files[i].mode ? in_files[i].mode : 0x8497;
        put16(f_ent, m);
        put32(f_ent + 4, in_files[i].size);
        put32(f_ent + 16, file_first_clusters[i]);
        memcpy(f_ent + 8, tbuf, 8);
        memcpy(f_ent + 24, tbuf, 8);
        strncpy((char *)f_ent + 64, in_files[i].name, 31);
        write_dir_entry(fs, dir_first_cluster, i + 2, f_ent);
    }
    free(dir_cl_list);

    /* 3. Adiciona a entrada do save no Diretório Raiz */
    uint8_t root_dot[512];
    if (!get_dir_entry(fs, fs->root_dir_cluster, 0, root_dot))
        return -6;

    uint32_t root_entry_count = get32(root_dot + 4);
    uint32_t target_root_idx = 0xFFFFFFFF;

    /* Procura entrada deletada no diretório raiz para reaproveitar */
    for (uint32_t i = 2; i < root_entry_count; i++) {
        uint8_t r_ent[512];
        if (!get_dir_entry(fs, fs->root_dir_cluster, i, r_ent)) break;
        uint16_t r_mode = get16(r_ent);
        if (!(r_mode & 0x8000)) {
            target_root_idx = i;
            break;
        }
    }

    int append_root = 0;
    if (target_root_idx == 0xFFFFFFFF) {
        target_root_idx = root_entry_count;
        append_root = 1;
    }

    uint8_t save_root_ent[512];
    memset(save_root_ent, 0, 512);
    put16(save_root_ent, 0x8427); /* DF_EXISTS | 0400 | DF_DIRECTORY | rwx */
    put32(save_root_ent + 4, (uint32_t)(file_count + 2));
    put32(save_root_ent + 16, dir_first_cluster);
    memcpy(save_root_ent + 8, tbuf, 8);
    memcpy(save_root_ent + 24, tbuf, 8);
    strncpy((char *)save_root_ent + 64, dir_name, 31);

    write_dir_entry(fs, fs->root_dir_cluster, target_root_idx, save_root_ent);

    if (append_root) {
        put32(root_dot + 4, root_entry_count + 1);
        write_dir_entry(fs, fs->root_dir_cluster, 0, root_dot);
    }

    /* 4. Verificação pós-gravação (Read-after-write) para garantir integridade */
    for (int i = 0; i < file_count; i++) {
        if (in_files[i].size == 0) continue;
        char check_path[96];
        snprintf(check_path, sizeof(check_path), "%s/%s", dir_name, in_files[i].name);
        uint32_t read_sz = 0;
        void *verify_data = vmc_fs_read_file(fs, check_path, &read_sz);
        if (!verify_data || read_sz != in_files[i].size) {
            if (verify_data) free(verify_data);
            log_error("VMC FS: falha na verificacao pos-gravacao (read-after-write) de '%s' (tam %u != %u)",
                      check_path, read_sz, in_files[i].size);
            return -7;
        }
        if (files_data[i] && memcmp(verify_data, files_data[i], in_files[i].size) != 0) {
            free(verify_data);
            log_error("VMC FS: checksum divergente na verificacao pos-gravacao de '%s'", check_path);
            return -8;
        }
        free(verify_data);
    }

    log_info("VMC FS: save '%s' gravado e verificado com sucesso no VMC (%d arquivos, cluster=%u)",
             dir_name, file_count, dir_first_cluster);
    return 0;
}

/* =========================================================================
 * FASE 5: INTEGRIDADE, FSCK E RENOMEAÇÃO
 * ========================================================================= */

int vmc_fs_check_integrity(VmcFsHandle *fs, VmcIntegrityReport *out_report)
{
    if (!fs || !out_report) return -1;
    memset(out_report, 0, sizeof(VmcIntegrityReport));

    out_report->valid_superblock = 1;
    out_report->is_ecc = fs->is_ecc;
    out_report->cluster_size = fs->cluster_size;
    out_report->total_clusters = fs->clusters_per_card;
    out_report->card_size_bytes = (uint32_t)((uint64_t)fs->clusters_per_card * fs->cluster_size);

    uint32_t total_alloc = fs->clusters_per_card - fs->alloc_offset;
    out_report->allocatable_clusters = total_alloc;

    /* Bitmap de clusters alocáveis:
     * 0 = Livre na FAT
     * 1 = Marcado como alocado na FAT
     * 2 = Referenciado legitimamente na árvore de diretórios */
    uint8_t *cl_map = (uint8_t *)calloc(total_alloc, sizeof(uint8_t));
    if (!cl_map) {
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Memoria insuficiente para fsck");
        return -2;
    }

    uint32_t fat_free = 0;
    uint32_t fat_allocated = 0;
    uint32_t entries_per_cluster = fs->cluster_size / 4;

    for (uint32_t c = 1; c < total_alloc; c++) {
        uint32_t fat_idx = c / entries_per_cluster;
        uint32_t ifc_idx = fat_idx / entries_per_cluster;
        if (ifc_idx >= 32 || fs->ifc_list[ifc_idx] == 0xFFFFFFFF) continue;

        uint32_t ifc_cluster = fs->ifc_list[ifc_idx];
        if (!fs->ifc_valid || fs->cached_ifc_cluster != ifc_cluster) {
            if (!read_raw_cluster(fs, ifc_cluster, fs->ifc_buf)) continue;
            fs->cached_ifc_cluster = ifc_cluster;
            fs->ifc_valid = 1;
        }

        uint32_t fat_cluster = get32(fs->ifc_buf + 4 * (fat_idx % entries_per_cluster));
        if (fat_cluster == 0xFFFFFFFF) continue;

        if (!fs->fat_valid || fs->cached_fat_cluster != fat_cluster) {
            if (!read_raw_cluster(fs, fat_cluster, fs->fat_buf)) continue;
            fs->cached_fat_cluster = fat_cluster;
            fs->fat_valid = 1;
        }

        uint32_t entry = get32(fs->fat_buf + 4 * (c % entries_per_cluster));
        if (entry & 0x80000000) {
            cl_map[c] = 1; /* Marcado como alocado na FAT */
            fat_allocated++;
        } else {
            fat_free++;
        }
    }

    out_report->free_clusters = fat_free;

    /* Percorre a árvore de diretórios a partir do root */
    uint8_t root_dot[512];
    if (!get_dir_entry(fs, fs->root_dir_cluster, 0, root_dot)) {
        out_report->valid_superblock = 0;
        out_report->bad_chains++;
    } else {
        /* Marca clusters da raiz */
        uint32_t cur = fs->root_dir_cluster;
        uint32_t r_hops = 0;
        while (cur < total_alloc && cur != 0xFFFFFFFF) {
            cl_map[cur] = 2;
            cur = get_next_cluster(fs, cur);
            if (++r_hops > total_alloc) {
                out_report->bad_chains++;
                break;
            }
        }

        uint32_t root_entries = get32(root_dot + 4);
        int saves_found = 0;

        for (uint32_t i = 2; i < root_entries; i++) {
            uint8_t r_ent[512];
            if (!get_dir_entry(fs, fs->root_dir_cluster, i, r_ent)) break;
            uint16_t mode = get16(r_ent);
            if (!(mode & 0x8000) || !(mode & 0x0020)) continue; /* DF_EXISTS | DF_DIRECTORY */

            saves_found++;
            uint32_t dir_start = get32(r_ent + 16);
            uint32_t d_cur = dir_start;
            uint32_t d_hops = 0;

            /* Marca clusters do diretório do save */
            while (d_cur < total_alloc && d_cur != 0xFFFFFFFF) {
                if (cl_map[d_cur] == 2) {
                    out_report->bad_chains++;
                    break;
                }
                cl_map[d_cur] = 2;
                d_cur = get_next_cluster(fs, d_cur);
                if (++d_hops > total_alloc) {
                    out_report->bad_chains++;
                    break;
                }
            }

            /* Lê entradas internas do save (número de entradas em r_ent + 4) */
            uint32_t sub_entries = get32(r_ent + 4);
            if (sub_entries < 2) {
                uint8_t sub_dot[512];
                if (get_dir_entry(fs, dir_start, 0, sub_dot)) {
                    uint32_t dot_cnt = get32(sub_dot + 4);
                    if (dot_cnt > sub_entries) sub_entries = dot_cnt;
                }
            }

            for (uint32_t j = 2; j < sub_entries; j++) {
                uint8_t f_ent[512];
                if (!get_dir_entry(fs, dir_start, j, f_ent)) break;
                uint16_t f_mode = get16(f_ent);
                if (!(f_mode & 0x8000) || !(f_mode & 0x0010)) continue; /* DF_EXISTS | DF_FILE */

                uint32_t f_start = get32(f_ent + 16);
                uint32_t f_cur = f_start;
                uint32_t f_hops = 0;

                while (f_cur < total_alloc && f_cur != 0xFFFFFFFF) {
                    if (cl_map[f_cur] == 2) {
                        out_report->bad_chains++;
                        break;
                    }
                    cl_map[f_cur] = 2;
                    f_cur = get_next_cluster(fs, f_cur);
                    if (++f_hops > total_alloc) {
                        out_report->bad_chains++;
                        break;
                    }
                }
            }
        }
        out_report->save_count = saves_found;
    }

    /* Contabiliza clusters usados vs órfãos */
    uint32_t legitimate_used = 0;
    uint32_t orphaned = 0;

    for (uint32_t c = 1; c < total_alloc; c++) {
        if (cl_map[c] == 2) {
            legitimate_used++;
        } else if (cl_map[c] == 1) {
            orphaned++;
        }
    }
    free(cl_map);

    out_report->used_clusters = legitimate_used;
    out_report->orphaned_clusters = orphaned;

    /* Avaliação de saúde */
    if (!out_report->valid_superblock) {
        out_report->health_percent = 0;
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Superblock corrompido ou invalido");
    } else if (out_report->bad_chains > 0) {
        out_report->health_percent = 50;
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Atencao: %u cadeia(s) corrompida(s)", (unsigned)out_report->bad_chains);
    } else if (orphaned > 0) {
        int penalty = (int)((orphaned * 100) / total_alloc);
        out_report->health_percent = (penalty >= 90) ? 10 : (100 - penalty);
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Atencao: %u cluster(s) orfao(s)", (unsigned)orphaned);
    } else {
        out_report->health_percent = 100;
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "100%% Saudavel - Filesystem integro");
    }

    log_info("VMC FSCK: tamanho=%u B, saude=%d%%, orfaos=%u, cadeias_ruins=%u (%s)",
             (unsigned)out_report->card_size_bytes, out_report->health_percent,
             (unsigned)out_report->orphaned_clusters, (unsigned)out_report->bad_chains, out_report->status_msg);
    return 0;
}

int vmc_fs_rename_save(VmcFsHandle *fs, const char *old_dir_name, const char *new_dir_name)
{
    if (!fs || !old_dir_name || !new_dir_name || fs->is_readonly) return -1;
    if (strlen(new_dir_name) == 0 || strlen(new_dir_name) >= 32) return -2;

    /* Caracteres proibidos */
    if (strchr(new_dir_name, '/') || strchr(new_dir_name, '\\') ||
        strcmp(new_dir_name, "..") == 0 || strcmp(new_dir_name, ".") == 0)
        return -3;

    /* Lê o diretório raiz */
    uint8_t root_dot[512];
    if (!get_dir_entry(fs, fs->root_dir_cluster, 0, root_dot))
        return -4;

    uint32_t root_entry_count = get32(root_dot + 4);
    uint32_t old_entry_idx = 0xFFFFFFFF;

    for (uint32_t i = 2; i < root_entry_count; i++) {
        uint8_t ent[512];
        if (!get_dir_entry(fs, fs->root_dir_cluster, i, ent)) break;
        uint16_t mode = get16(ent);
        if (!(mode & 0x8000)) continue;

        char name[36];
        memcpy(name, ent + 64, 32);
        name[32] = '\0';

        if (strcmp(name, new_dir_name) == 0) {
            log_warn("VMC FS: renomear falhou, '%s' ja existe no VMC", new_dir_name);
            return -5;
        }
        if (strcmp(name, old_dir_name) == 0) {
            old_entry_idx = i;
        }
    }

    if (old_entry_idx == 0xFFFFFFFF) {
        log_warn("VMC FS: save '%s' nao encontrado para renomear", old_dir_name);
        return -6;
    }

    uint8_t target_ent[512];
    if (!get_dir_entry(fs, fs->root_dir_cluster, old_entry_idx, target_ent))
        return -7;

    memset(target_ent + 64, 0, 32);
    strncpy((char *)target_ent + 64, new_dir_name, 31);

    if (!write_dir_entry(fs, fs->root_dir_cluster, old_entry_idx, target_ent))
        return -8;

    log_info("VMC FS: save renomeado com sucesso: '%s' -> '%s'", old_dir_name, new_dir_name);
    return 0;
}
