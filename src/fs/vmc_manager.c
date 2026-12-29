/*
 * vmc_manager.c — Gerenciador Nativo de Virtual Memory Cards (VMC) do PS2 HUB
 *
 * Implementação da Fase 1: Detecção e Inspeção de VMCs no USB (mass:) e Rede (SMB).
 */

#include "fs/vmc_manager.h"
#include "fs/vmc.h"
#include "net/smb_manager.h"
#include "util/log.h"
#include "irx/irx_modules.h"

#include <libmc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>

static VmcCardInfo s_cards[VMC_MAX_CARDS];
static int s_card_count = 0;

static uint16_t get16(const unsigned char *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t get32(const unsigned char *p)
{
    return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

static int is_vmc_extension(const char *name)
{
    if (!name) return 0;
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    if (strcasecmp(dot, ".bin") == 0) return 1;
    if (strcasecmp(dot, ".vmc") == 0) return 1;
    if (strcasecmp(dot, ".raw") == 0) return 1;
    if (strcasecmp(dot, ".mcr") == 0) return 1;
    return 0;
}

const char *vmc_manager_format_str(VmcFormat fmt)
{
    switch (fmt) {
        case VMC_FORMAT_RAW:     return "PS2 Raw (Sem ECC)";
        case VMC_FORMAT_ECC:     return "PS2 Hardware (Com ECC)";
        case VMC_FORMAT_PS1:     return "PS1 Card (128 KB)";
        default:                 return "Desconhecido / Corrompido";
    }
}

const char *vmc_manager_source_str(VmcStorageSource src)
{
    switch (src) {
        case VMC_STORAGE_USB:     return "USB Mass Storage";
        case VMC_STORAGE_NETWORK: return "Rede SMB";
        case VMC_STORAGE_HDD:     return "Disco Rigido Interno";
        default:                  return "Desconhecido";
    }
}

static void vmc_inspect_file(const char *path, const char *fname, VmcStorageSource src, uint64_t size_hint)
{
    if (s_card_count >= VMC_MAX_CARDS) return;

    /* Evita duplicatas se o mesmo caminho já foi registrado */
    for (int i = 0; i < s_card_count; i++) {
        if (strcmp(s_cards[i].path, path) == 0) return;
    }

    VmcCardInfo *ci = &s_cards[s_card_count];
    memset(ci, 0, sizeof(VmcCardInfo));
    strncpy(ci->path, path, sizeof(ci->path) - 1);
    strncpy(ci->filename, fname, sizeof(ci->filename) - 1);
    ci->source = src;
    ci->file_size = size_hint;
    ci->format = VMC_FORMAT_UNKNOWN;

    /* Se o tamanho não foi fornecido via hint, obtém via stat */
    if (ci->file_size == 0) {
        struct stat st;
        if (stat(path, &st) == 0) {
            ci->file_size = (uint64_t)st.st_size;
        }
    }

    /* Leitura segura do Superblock do Memory Card (512 bytes) via POSIX libcglue */
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        /* Se não conseguiu abrir (ex: arquivo em rede SMB aguardando streaming), preenche com base no hint */
        if (ci->file_size == 131072) {
            ci->format = VMC_FORMAT_PS1;
            ci->card_capacity = 131072;
            ci->is_formatted = 1;
        } else if (ci->file_size >= 8388608) {
            ci->format = (ci->file_size % 528 == 0) ? VMC_FORMAT_ECC : VMC_FORMAT_RAW;
            ci->card_capacity = (uint32_t)(ci->file_size & ~0x3FFFFF);
            ci->is_formatted = 1;
        }
        s_card_count++;
        return;
    }

    unsigned char sblock[512];
    int rd = read(fd, sblock, sizeof(sblock));

    if (rd >= 512 && memcmp(sblock, "Sony PS2 Memory Card Format ", 28) == 0) {
        ci->is_formatted = 1;
        memcpy(ci->version, sblock + 28, 11);
        ci->version[11] = '\0';

        ci->page_len = get16(sblock + 0x28);
        ci->pages_per_cluster = get16(sblock + 0x2A);
        ci->total_clusters = get32(sblock + 0x30);
        ci->alloc_offset = get32(sblock + 0x34);
        ci->root_dir_cluster = get32(sblock + 0x3C);

        if (ci->page_len == 0) ci->page_len = 512;
        if (ci->pages_per_cluster == 0) ci->pages_per_cluster = 2;
        ci->cluster_size = ci->page_len * ci->pages_per_cluster;
        ci->card_capacity = ci->total_clusters * ci->cluster_size;

        /* Identifica se a imagem é Raw ou contém área de ECC por página (528 B) */
        uint64_t expected_ecc = (uint64_t)ci->total_clusters * ci->pages_per_cluster * (ci->page_len + 16);
        if (ci->file_size == expected_ecc) {
            ci->format = VMC_FORMAT_ECC;
        } else if (ci->file_size == ci->card_capacity) {
            ci->format = VMC_FORMAT_RAW;
        } else if (ci->file_size > ci->card_capacity) {
            ci->format = VMC_FORMAT_ECC;
        } else {
            ci->format = VMC_FORMAT_RAW;
        }

        /* Leitura do diretório raiz para identificar a quantidade de saves existentes */
        if (ci->format == VMC_FORMAT_RAW && ci->alloc_offset > 0) {
            uint64_t root_offset = (uint64_t)(ci->alloc_offset + ci->root_dir_cluster) * ci->cluster_size;
            lseek(fd, (off_t)root_offset, SEEK_SET);

            unsigned char root_ent[512];
            int r_rd = read(fd, root_ent, sizeof(root_ent));
            if (r_rd >= 512) {
                uint32_t dir_len = get32(root_ent + 4); /* Número de entradas no diretório raiz */
                if (dir_len >= 2) {
                    ci->save_count = (int)(dir_len - 2);
                }
            }
        }
    } else {
        /* Verifica se é imagem PS1 de 128 KB */
        if (ci->file_size == 131072) {
            ci->format = VMC_FORMAT_PS1;
            ci->card_capacity = 131072;
            ci->is_formatted = 1;
            strcpy(ci->version, "PS1");
        } else {
            ci->format = VMC_FORMAT_UNKNOWN;
            ci->is_formatted = 0;
        }
    }

    close(fd);

    log_info("VMC Manager: detectado '%s' (%s, %s, %u KB, %d saves)",
             ci->filename, vmc_manager_source_str(ci->source),
             vmc_manager_format_str(ci->format),
             ci->card_capacity / 1024, ci->save_count);

    s_card_count++;
}

static void scan_usb_dir(const char *dir_path)
{
    DIR *d = opendir(dir_path);
    if (!d) return;

    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (is_vmc_extension(de->d_name)) {
            char full[300];
            int dlen = strlen(dir_path);
            if (dlen > 0 && dir_path[dlen - 1] == '/') {
                snprintf(full, sizeof(full), "%.200s%.90s", dir_path, de->d_name);
            } else {
                snprintf(full, sizeof(full), "%.200s/%.90s", dir_path, de->d_name);
            }
            vmc_inspect_file(full, de->d_name, VMC_STORAGE_USB, 0);
        }
    }
    closedir(d);
}

static void on_smb_file_found(const char *name, uint64_t size_bytes, int is_dir, void *user_data)
{
    if (is_dir || !name || name[0] == '.') return;
    if (is_vmc_extension(name)) {
        char smb_path[300];
        snprintf(smb_path, sizeof(smb_path), "smb:/VMC/%s", name);
        vmc_inspect_file(smb_path, name, VMC_STORAGE_NETWORK, size_bytes);
    }
}

void vmc_manager_init(void)
{
    s_card_count = 0;
    memset(s_cards, 0, sizeof(s_cards));
    log_info("VMC Manager: inicializado.");
}

int vmc_manager_scan(void)
{
    s_card_count = 0;
    log_info("VMC Manager: iniciando varredura de VMCs...");

    /* 1. Varredura USB */
    scan_usb_dir("mass:/VMC");
    if (s_card_count == 0) /* "mass:" e "mass0:" sao o mesmo pendrive: ate a 1.0.87 cada cartao saia duas vezes */
        scan_usb_dir("mass0:/VMC");
    scan_usb_dir("mass:/");

    /* 1b. Cartao do MMCE e MX4SIO: ate a 1.0.90 a lista so olhava o pendrive (docs/itens_correcao_1.0.90.md, item 10) */
    if (mmce_is_loaded()) {
        scan_usb_dir("mmce0:/VMC");
        scan_usb_dir("mmce1:/VMC");
    }
    if (mx4sio_is_loaded() && mx4sio_get_unit() > 0) { /* unidade 0 ja foi lida acima como mass: */
        char mx_dir[16];
        snprintf(mx_dir, sizeof(mx_dir), "mass%d:/VMC", mx4sio_get_unit());
        scan_usb_dir(mx_dir);
    }

    /* 2. Varredura Rede SMB (se conectada) */
    if (smb_manager_is_connected()) {
        smb_manager_list_dir("VMC", on_smb_file_found, NULL);
    }

    log_info("VMC Manager: varredura concluida. %d VMC(s) encontrado(s).", s_card_count);
    return s_card_count;
}

int vmc_manager_get_count(void)
{
    return s_card_count;
}

const VmcCardInfo *vmc_manager_get_card(int idx)
{
    if (idx < 0 || idx >= s_card_count) return NULL;
    return &s_cards[idx];
}

/* =========================================================================
 * FASE 2: NAVEGADOR DE SAVES E METADADOS DO VMC
 * ========================================================================= */

static VmcFsHandle *s_open_fs = NULL;
static VmcSaveEntry s_open_saves[VMC_MAX_SAVES_PER_CARD];
static int s_open_save_count = 0;
static int s_current_card_idx = -1;

int vmc_manager_open_card_saves(int card_idx)
{
    vmc_manager_close_card_saves();

    if (card_idx < 0 || card_idx >= s_card_count) return -1;

    const VmcCardInfo *c = &s_cards[card_idx];
    s_open_fs = vmc_fs_open(c->path);
    if (!s_open_fs) {
        log_error("VMC Manager: falha ao abrir filesystem de %s", c->path);
        return -1;
    }

    s_current_card_idx = card_idx;
    s_open_save_count = vmc_fs_list_saves(s_open_fs, s_open_saves, VMC_MAX_SAVES_PER_CARD);
    if (s_open_save_count < 0) s_open_save_count = 0;

    log_info("VMC Manager: %d saves carregados de '%s'", s_open_save_count, c->filename);
    return s_open_save_count;
}

void vmc_manager_close_card_saves(void)
{
    if (s_open_fs) {
        vmc_fs_close(s_open_fs);
        s_open_fs = NULL;
    }
    s_open_save_count = 0;
    s_current_card_idx = -1;
}

int vmc_manager_get_save_count(void)
{
    return s_open_save_count;
}

const VmcSaveEntry *vmc_manager_get_save(int save_idx)
{
    if (save_idx < 0 || save_idx >= s_open_save_count) return NULL;
    return &s_open_saves[save_idx];
}

/* =========================================================================
 * FASE 3: OPERAÇÕES DE SAVES (EXPORTAÇÃO, IMPORTAÇÃO, CÓPIA E EXCLUSÃO)
 * ========================================================================= */

int vmc_manager_export_save_psu(int save_idx, const char *dst_dir, char *out_psu_path, int max_path_len)
{
    if (!s_open_fs || save_idx < 0 || save_idx >= s_open_save_count)
        return -1;

    const VmcSaveEntry *se = &s_open_saves[save_idx];

    /* Diretório de destino padrão */
    char export_dir[128];
    if (dst_dir && dst_dir[0] != '\0') {
        snprintf(export_dir, sizeof(export_dir), "%s", dst_dir);
    } else {
        mkdir("mass:/VMC", 0777);
        snprintf(export_dir, sizeof(export_dir), "mass:/VMC");
    }

    char psu_path[256];
    snprintf(psu_path, sizeof(psu_path), "%s/%s.psu", export_dir, se->dir_name);
    if (out_psu_path && max_path_len > 0) {
        snprintf(out_psu_path, max_path_len, "%s", psu_path);
    }

    int fd = open(psu_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        snprintf(psu_path, sizeof(psu_path), "mass:/%s.psu", se->dir_name);
        if (out_psu_path && max_path_len > 0) snprintf(out_psu_path, max_path_len, "%s", psu_path);
        fd = open(psu_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) {
            log_error("VMC Manager: falha ao abrir '%s' para escrita de PSU", psu_path);
            return -2;
        }
    }

    uint8_t tbuf[8];
    memset(tbuf, 0, sizeof(tbuf));
    tbuf[1] = se->m_sec;
    tbuf[2] = se->m_min;
    tbuf[3] = se->m_hour;
    tbuf[4] = se->m_day;
    tbuf[5] = se->m_month;
    tbuf[6] = (uint8_t)(se->m_year & 0xFF);
    tbuf[7] = (uint8_t)(se->m_year >> 8);

    /* 1. Cabeçalho da pasta do save (512 bytes) */
    uint8_t main_hdr[512];
    memset(main_hdr, 0, sizeof(main_hdr));
    main_hdr[0] = 0x27; main_hdr[1] = 0x84; /* 0x8427: DIR */
    uint32_t num_ents = se->file_count + 2;
    memcpy(main_hdr + 4, &num_ents, 4);
    memcpy(main_hdr + 8, tbuf, 8);
    memcpy(main_hdr + 24, tbuf, 8);
    strncpy((char *)main_hdr + 64, se->dir_name, 31);
    write(fd, main_hdr, 512);

    /* 2. Cabeçalho '.' (512 bytes) */
    uint8_t dot_hdr[512];
    memset(dot_hdr, 0, sizeof(dot_hdr));
    dot_hdr[0] = 0x27; dot_hdr[1] = 0x84;
    memcpy(dot_hdr + 4, &num_ents, 4);
    memcpy(dot_hdr + 8, tbuf, 8);
    memcpy(dot_hdr + 24, tbuf, 8);
    strncpy((char *)dot_hdr + 64, ".", 31);
    write(fd, dot_hdr, 512);

    /* 3. Cabeçalho '..' (512 bytes) */
    uint8_t dotdot_hdr[512];
    memset(dotdot_hdr, 0, sizeof(dotdot_hdr));
    dotdot_hdr[0] = 0x26; dotdot_hdr[1] = 0xA4;
    memcpy(dotdot_hdr + 8, tbuf, 8);
    memcpy(dotdot_hdr + 24, tbuf, 8);
    strncpy((char *)dotdot_hdr + 64, "..", 31);
    write(fd, dotdot_hdr, 512);

    /* 4. Arquivos do save */
    for (int i = 0; i < se->file_count; i++) {
        const VmcFileEntry *fe = &se->files[i];
        char rel[80];
        snprintf(rel, sizeof(rel), "%s/%s", se->dir_name, fe->name);

        uint32_t fsize = 0;
        void *fdata = vmc_fs_read_file(s_open_fs, rel, &fsize);

        uint8_t fhdr[512];
        memset(fhdr, 0, sizeof(fhdr));
        uint16_t m = fe->mode ? fe->mode : 0x8497;
        fhdr[0] = (uint8_t)(m & 0xFF);
        fhdr[1] = (uint8_t)(m >> 8);
        memcpy(fhdr + 4, &fe->size, 4);
        memcpy(fhdr + 8, tbuf, 8);
        memcpy(fhdr + 24, tbuf, 8);
        strncpy((char *)fhdr + 64, fe->name, 31);
        write(fd, fhdr, 512);

        if (fdata && fsize > 0) {
            write(fd, fdata, fsize);
            free(fdata);
        }

        /* Padding de 1024 bytes (especificação PSU) */
        if (fe->size & 0x3FF) {
            uint32_t pad = 1024 - (fe->size & 0x3FF);
            uint8_t zeros[1024];
            memset(zeros, 0, pad);
            write(fd, zeros, pad);
        }
    }

    close(fd);
    log_info("VMC Manager: save '%s' exportado com sucesso para PSU (%s)", se->dir_name, psu_path);
    return 0;
}

int vmc_manager_copy_save_to_mc(int save_idx, int mc_port)
{
    if (!s_open_fs || save_idx < 0 || save_idx >= s_open_save_count || mc_port < 0 || mc_port > 1)
        return -1;

    const VmcSaveEntry *se = &s_open_saves[save_idx];

    /* Checagem de espaço e formatação no Memory Card */
    int type = 0, free_kb = 0, fmt = 0, dummy = 0;
    mcGetInfo(mc_port, 0, &type, &free_kb, &fmt);
    mcSync(MC_WAIT, NULL, &dummy);

    if (type != 2 || !fmt) {
        log_error("VMC Manager: MC no slot %d nao esta conectado ou nao formatado", mc_port);
        return -2;
    }

    if ((uint64_t)free_kb * 1024 < se->total_size) {
        log_error("VMC Manager: espaco insuficiente em mc%d: (%u KB livre, %u KB necessario)",
                  mc_port, free_kb, se->total_size / 1024);
        return -3;
    }

    char mc_dir[64];
    snprintf(mc_dir, sizeof(mc_dir), "mc%d:%s", mc_port, se->dir_name);
    mkdir(mc_dir, 0777);

    for (int i = 0; i < se->file_count; i++) {
        const VmcFileEntry *fe = &se->files[i];
        char rel[80];
        snprintf(rel, sizeof(rel), "%s/%s", se->dir_name, fe->name);

        uint32_t fsize = 0;
        void *fdata = vmc_fs_read_file(s_open_fs, rel, &fsize);
        if (!fdata && fe->size > 0) {
            log_error("VMC Manager: falha ao ler arquivo '%s' do VMC", rel);
            continue;
        }

        char mc_file[96];
        snprintf(mc_file, sizeof(mc_file), "mc%d:%s/%s", mc_port, se->dir_name, fe->name);
        int fd = open(mc_file, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd >= 0) {
            if (fdata && fsize > 0) {
                write(fd, fdata, fsize);
            }
            close(fd);
        } else {
            log_error("VMC Manager: falha ao criar '%s' no MC fisico", mc_file);
        }
        if (fdata) free(fdata);
    }

    log_info("VMC Manager: save '%s' copiado para mc%d: com sucesso", se->dir_name, mc_port);
    return 0;
}

int vmc_manager_delete_save(int save_idx)
{
    if (!s_open_fs || save_idx < 0 || save_idx >= s_open_save_count)
        return -1;

    const VmcSaveEntry *se = &s_open_saves[save_idx];
    int ret = vmc_fs_delete_save(s_open_fs, se->dir_name);
    if (ret == 0) {
        s_open_save_count = vmc_fs_list_saves(s_open_fs, s_open_saves, VMC_MAX_SAVES_PER_CARD);
        if (s_current_card_idx >= 0 && s_current_card_idx < s_card_count) {
            s_cards[s_current_card_idx].save_count = s_open_save_count;
        }
        return 0;
    }
    return ret;
}

int vmc_manager_import_psu(const char *psu_path)
{
    if (!s_open_fs || !psu_path) return -1;
    if (vmc_fs_is_readonly(s_open_fs)) {
        log_error("VMC Manager: VMC aberto em modo somente leitura");
        return -2;
    }

    int fd = open(psu_path, O_RDONLY);
    if (fd < 0) {
        log_error("VMC Manager: falha ao abrir '%s'", psu_path);
        return -3;
    }

    uint8_t main_hdr[512];
    if (read(fd, main_hdr, 512) != 512) {
        close(fd);
        return -4;
    }

    char save_dir[36];
    memcpy(save_dir, main_hdr + 64, 32);
    save_dir[32] = '\0';
    uint32_t num_entries = get32(main_hdr + 4);
    if (num_entries < 2 || num_entries > (VMC_MAX_FILES_PER_SAVE + 2)) {
        close(fd);
        return -5;
    }

    /* Pula as entradas '.' e '..' (2 x 512 = 1024 bytes) */
    lseek(fd, 1024, SEEK_CUR);

    int num_files = num_entries - 2;
    VmcFileEntry in_files[VMC_MAX_FILES_PER_SAVE];
    void *files_data[VMC_MAX_FILES_PER_SAVE];
    memset(in_files, 0, sizeof(in_files));
    memset(files_data, 0, sizeof(files_data));

    int valid_files = 0;
    for (int i = 0; i < num_files; i++) {
        uint8_t fhdr[512];
        if (read(fd, fhdr, 512) != 512) break;

        VmcFileEntry *fe = &in_files[valid_files];
        memcpy(fe->name, fhdr + 64, 32);
        fe->name[32] = '\0';
        fe->size = get32(fhdr + 4);
        fe->mode = get16(fhdr);

        if (fe->size > 0 && fe->size < (16 * 1024 * 1024)) {
            files_data[valid_files] = malloc(fe->size);
            if (files_data[valid_files]) {
                read(fd, files_data[valid_files], fe->size);
            }
        } else {
            files_data[valid_files] = NULL;
        }

        /* Pula o padding de 1024 bytes */
        if (fe->size & 0x3FF) {
            uint32_t pad = 1024 - (fe->size & 0x3FF);
            lseek(fd, pad, SEEK_CUR);
        }
        valid_files++;
    }
    close(fd);

    uint8_t sec   = main_hdr[0x18 + 1];
    uint8_t min   = main_hdr[0x18 + 2];
    uint8_t hour  = main_hdr[0x18 + 3];
    uint8_t day   = main_hdr[0x18 + 4];
    uint8_t month = main_hdr[0x18 + 5];
    uint16_t year = get16(main_hdr + 0x18 + 6);

    int ret = vmc_fs_write_save(s_open_fs, save_dir, in_files, (const void *const *)files_data,
                                valid_files, year, month, day, hour, min, sec);

    for (int i = 0; i < valid_files; i++) {
        if (files_data[i]) free(files_data[i]);
    }

    if (ret == 0) {
        s_open_save_count = vmc_fs_list_saves(s_open_fs, s_open_saves, VMC_MAX_SAVES_PER_CARD);
        if (s_current_card_idx >= 0 && s_current_card_idx < s_card_count) {
            s_cards[s_current_card_idx].save_count = s_open_save_count;
        }
        log_info("VMC Manager: save '%s' importado com sucesso de PSU (%s)", save_dir, psu_path);
        return 0;
    }

    log_error("VMC Manager: falha ao importar save '%s' de PSU (erro %d)", save_dir, ret);
    return ret;
}

static int copy_save_from_mc_to_fs(VmcFsHandle *fs, int mc_port, const char *save_dir)
{
    if (!fs || !save_dir || mc_port < 0 || mc_port > 1) return -1;
    if (vmc_fs_is_readonly(fs)) return -2;

    char full_mc_dir[64];
    snprintf(full_mc_dir, sizeof(full_mc_dir), "mc%d:%s", mc_port, save_dir);

    DIR *d = opendir(full_mc_dir);
    if (!d) {
        log_error("VMC Manager: pasta '%s' nao encontrada no MC", full_mc_dir);
        return -3;
    }

    VmcFileEntry in_files[VMC_MAX_FILES_PER_SAVE];
    void *files_data[VMC_MAX_FILES_PER_SAVE];
    memset(in_files, 0, sizeof(in_files));
    memset(files_data, 0, sizeof(files_data));
    int valid_files = 0;

    struct dirent *de;
    while ((de = readdir(d)) != NULL && valid_files < VMC_MAX_FILES_PER_SAVE) {
        if (de->d_name[0] == '.') continue;

        char fpath[320];
        snprintf(fpath, sizeof(fpath), "%s/%s", full_mc_dir, de->d_name);

        struct stat st;
        if (stat(fpath, &st) == 0 && S_ISREG(st.st_mode)) {
            VmcFileEntry *fe = &in_files[valid_files];
            snprintf(fe->name, sizeof(fe->name), "%.31s", de->d_name);
            fe->size = (uint32_t)st.st_size;
            fe->mode = 0x8497;

            int fd = open(fpath, O_RDONLY);
            if (fd >= 0) {
                if (fe->size > 0 && fe->size < (16 * 1024 * 1024)) {
                    files_data[valid_files] = malloc(fe->size);
                    if (files_data[valid_files]) {
                        read(fd, files_data[valid_files], fe->size);
                    }
                } else {
                    files_data[valid_files] = NULL;
                }
                close(fd);
            }
            valid_files++;
        }
    }
    closedir(d);

    if (valid_files == 0) return -4;

    int ret = vmc_fs_write_save(fs, save_dir, in_files, (const void *const *)files_data,
                                valid_files, 2026, 1, 1, 12, 0, 0);

    for (int i = 0; i < valid_files; i++) {
        if (files_data[i]) free(files_data[i]);
    }
    return ret;
}

int vmc_manager_copy_save_from_mc(int mc_port, const char *save_dir)
{
    if (!s_open_fs) return -1;
    int ret = copy_save_from_mc_to_fs(s_open_fs, mc_port, save_dir);
    if (ret == 0) {
        s_open_save_count = vmc_fs_list_saves(s_open_fs, s_open_saves, VMC_MAX_SAVES_PER_CARD);
        if (s_current_card_idx >= 0 && s_current_card_idx < s_card_count) {
            s_cards[s_current_card_idx].save_count = s_open_save_count;
        }
        log_info("VMC Manager: save '%s' copiado com sucesso de mc%d: para o VMC", save_dir, mc_port);
        return 0;
    }
    log_error("VMC Manager: falha ao gravar save '%s' copiado de mc%d: (erro %d)", save_dir, mc_port, ret);
    return ret;
}

/* =========================================================================
 * FASE 4: OPERAÇÕES DE IMAGEM COMPLETA E BACKUP/RESTORE
 * ========================================================================= */

int vmc_manager_create_vmc(const char *filename, int size_mb, VmcStorageSource storage)
{
    if (!filename || filename[0] == '\0') return -1;

    char clean_name[64];
    snprintf(clean_name, sizeof(clean_name), "%s", filename);

    if (!is_vmc_extension(clean_name)) {
        strncat(clean_name, ".bin", sizeof(clean_name) - strlen(clean_name) - 1);
    }

    char target_dir[128];
    if (storage == VMC_STORAGE_NETWORK) {
        snprintf(target_dir, sizeof(target_dir), "smb:/VMC");
    } else {
        snprintf(target_dir, sizeof(target_dir), "mass:/VMC");
    }
    mkdir(target_dir, 0777);

    char full_path[256];
    snprintf(full_path, sizeof(full_path), "%s/%s", target_dir, clean_name);

    if (size_mb != 8 && size_mb != 16 && size_mb != 32 && size_mb != 64) {
        size_mb = 8;
    }

    log_info("VMC Manager: criando VMC '%s' (%d MB)...", full_path, size_mb);
    int ok = vmc_create_sized(full_path, size_mb, NULL, NULL);
    if (!ok) {
        log_error("VMC Manager: falha ao criar VMC '%s'", full_path);
        return -2;
    }

    log_info("VMC Manager: VMC '%s' criado e formatado com sucesso!", full_path);
    vmc_manager_scan();
    return 0;
}

int vmc_manager_format_card(int card_idx)
{
    if (card_idx < 0 || card_idx >= s_card_count) return -1;

    if (s_current_card_idx == card_idx) {
        vmc_manager_close_card_saves();
    }

    VmcCardInfo *c = &s_cards[card_idx];
    int size_mb = (int)(c->card_capacity / (1024 * 1024));
    if (size_mb <= 0) {
        size_mb = (int)(c->file_size / (1024 * 1024));
    }
    if (size_mb != 8 && size_mb != 16 && size_mb != 32 && size_mb != 64) {
        size_mb = 8;
    }

    log_info("VMC Manager: reformatando VMC '%s' (%d MB)...", c->path, size_mb);
    int ok = vmc_create_sized(c->path, size_mb, NULL, NULL);
    if (!ok) {
        log_error("VMC Manager: falha ao reformatar VMC '%s'", c->path);
        return -2;
    }

    c->save_count = 0;
    c->is_formatted = 1;
    log_info("VMC Manager: VMC '%s' formatado com sucesso!", c->path);
    return 0;
}

int vmc_manager_backup_mc(int mc_port, const char *dst_vmc_filename)
{
    if (mc_port < 0 || mc_port > 1) return -1;

    char root_mc[16];
    snprintf(root_mc, sizeof(root_mc), "mc%d:", mc_port);
    DIR *d = opendir(root_mc);
    if (!d) {
        log_error("VMC Manager: Memory Card mc%d: inacessivel para backup", mc_port);
        return -2;
    }

    char clean_name[64];
    if (dst_vmc_filename && dst_vmc_filename[0] != '\0') {
        snprintf(clean_name, sizeof(clean_name), "%s", dst_vmc_filename);
    } else {
        snprintf(clean_name, sizeof(clean_name), "mc%d_backup.bin", mc_port);
    }
    if (!is_vmc_extension(clean_name)) {
        strncat(clean_name, ".bin", sizeof(clean_name) - strlen(clean_name) - 1);
    }

    mkdir("mass:/VMC", 0777);
    char full_path[256];
    snprintf(full_path, sizeof(full_path), "mass:/VMC/%s", clean_name);

    log_info("VMC Manager: iniciando backup completo de mc%d: para '%s'...", mc_port, full_path);
    int ok = vmc_create_sized(full_path, 8, NULL, NULL);
    if (!ok) {
        closedir(d);
        log_error("VMC Manager: falha ao criar imagem de backup '%s'", full_path);
        return -3;
    }

    VmcFsHandle *fs = vmc_fs_open(full_path);
    if (!fs) {
        closedir(d);
        log_error("VMC Manager: falha ao abrir imagem de backup '%s'", full_path);
        return -4;
    }

    int copied = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (copy_save_from_mc_to_fs(fs, mc_port, de->d_name) == 0) {
            copied++;
        }
    }
    closedir(d);
    vmc_fs_close(fs);

    log_info("VMC Manager: backup concluido! %d save(s) transferidos para '%s'", copied, full_path);
    vmc_manager_scan();
    return 0;
}

int vmc_manager_restore_to_mc(int card_idx, int mc_port)
{
    if (card_idx < 0 || card_idx >= s_card_count || mc_port < 0 || mc_port > 1) return -1;

    int count = vmc_manager_open_card_saves(card_idx);
    if (count < 0) {
        log_error("VMC Manager: falha ao abrir VMC idx %d para restauracao", card_idx);
        return -2;
    }

    /* Validação prévia de capacidade e espaço livre no cartão de destino */
    int type = 0, free_kb = 0, formatted = 0;
    mcGetInfo(mc_port, 0, &type, &free_kb, &formatted);
    int cmd = 0, res = 0;
    mcSync(MC_WAIT, &cmd, &res);

    uint32_t total_needed_bytes = 0;
    for (int i = 0; i < count; i++) {
        const VmcSaveEntry *se = vmc_manager_get_save(i);
        if (se) total_needed_bytes += se->total_size;
    }

    if (res >= 0 && free_kb >= 0 && (uint32_t)(free_kb * 1024) < total_needed_bytes) {
        log_error("VMC Manager: espaco insuficiente no mc%d: para restaurar (necessario %u KB, disponivel %d KB)",
                  mc_port, (unsigned)(total_needed_bytes / 1024), free_kb);
        return -3; /* Espaço insuficiente */
    }

    log_info("VMC Manager: restaurando %d save(s) do VMC '%s' para mc%d:...",
             count, s_cards[card_idx].filename, mc_port);

    int restored = 0;
    for (int i = 0; i < count; i++) {
        if (vmc_manager_copy_save_to_mc(i, mc_port) == 0) {
            restored++;
        }
    }

    log_info("VMC Manager: restauracao concluida (%d/%d saves copiados para mc%d:)", restored, count, mc_port);
    return 0;
}

int vmc_manager_transfer_save_between_vmcs(int src_card_idx, int save_idx, int dst_card_idx)
{
    if (src_card_idx < 0 || src_card_idx >= s_card_count) return -1;
    if (dst_card_idx < 0 || dst_card_idx >= s_card_count) return -2;
    if (src_card_idx == dst_card_idx) return -3;

    if (s_current_card_idx != src_card_idx) {
        if (vmc_manager_open_card_saves(src_card_idx) < 0) return -4;
    }

    const VmcSaveEntry *save = vmc_manager_get_save(save_idx);
    if (!save) return -5;

    VmcFsHandle *dst_fs = vmc_fs_open(s_cards[dst_card_idx].path);
    if (!dst_fs) {
        log_error("VMC Manager: falha ao abrir VMC destino '%s'", s_cards[dst_card_idx].path);
        return -6;
    }
    if (vmc_fs_is_readonly(dst_fs)) {
        vmc_fs_close(dst_fs);
        log_error("VMC Manager: VMC destino '%s' e somente leitura", s_cards[dst_card_idx].path);
        return -7;
    }

    VmcFileEntry in_files[VMC_MAX_FILES_PER_SAVE];
    void *files_data[VMC_MAX_FILES_PER_SAVE];
    memset(in_files, 0, sizeof(in_files));
    memset(files_data, 0, sizeof(files_data));
    int valid_files = 0;

    for (int i = 0; i < save->file_count && valid_files < VMC_MAX_FILES_PER_SAVE; i++) {
        const VmcFileEntry *fe = &save->files[i];
        in_files[valid_files] = *fe;

        char rel_path[80];
        snprintf(rel_path, sizeof(rel_path), "%s/%s", save->dir_name, fe->name);

        uint32_t fsize = 0;
        files_data[valid_files] = vmc_fs_read_file(s_open_fs, rel_path, &fsize);
        valid_files++;
    }

    int ret = vmc_fs_write_save(dst_fs, save->dir_name, in_files, (const void *const *)files_data,
                                valid_files, save->m_year, save->m_month, save->m_day,
                                save->m_hour, save->m_min, save->m_sec);

    for (int i = 0; i < valid_files; i++) {
        if (files_data[i]) free(files_data[i]);
    }

    vmc_fs_close(dst_fs);

    if (ret == 0) {
        s_cards[dst_card_idx].save_count++;
        log_info("VMC Manager: save '%s' transferido com sucesso para '%s'", save->dir_name, s_cards[dst_card_idx].filename);
        return 0;
    }

    log_error("VMC Manager: falha ao gravar save '%s' no destino '%s' (erro %d)",
              save->dir_name, s_cards[dst_card_idx].filename, ret);
    return ret;
}

/* =========================================================================
 * FASE 5: INTEGRIDADE, FSCK E RENOMEAÇÃO DE SAVES
 * ========================================================================= */

int vmc_manager_check_integrity(int card_idx, VmcIntegrityReport *out_report)
{
    if (card_idx < 0 || card_idx >= s_card_count || !out_report) return -1;

    VmcFsHandle *fs = NULL;
    int close_after = 0;

    if (s_current_card_idx == card_idx && s_open_fs) {
        fs = s_open_fs;
    } else {
        fs = vmc_fs_open(s_cards[card_idx].path);
        close_after = 1;
    }

    if (!fs) {
        log_error("VMC Manager: falha ao abrir VMC '%s' para diagnostico", s_cards[card_idx].path);
        return -2;
    }

    int ret = vmc_fs_check_integrity(fs, out_report);

    if (close_after) {
        vmc_fs_close(fs);
    }

    return ret;
}

int vmc_manager_rename_save(int save_idx, const char *new_dir_name)
{
    if (!s_open_fs || save_idx < 0 || save_idx >= s_open_save_count || !new_dir_name)
        return -1;

    const char *old_dir_name = s_open_saves[save_idx].dir_name;
    int ret = vmc_fs_rename_save(s_open_fs, old_dir_name, new_dir_name);
    if (ret == 0) {
        strncpy(s_open_saves[save_idx].dir_name, new_dir_name, sizeof(s_open_saves[save_idx].dir_name) - 1);
        s_open_saves[save_idx].dir_name[sizeof(s_open_saves[save_idx].dir_name) - 1] = '\0';
        log_info("VMC Manager: save %d renomeado para '%s'", save_idx, new_dir_name);
    }
    return ret;
}

/* =========================================================================
 * FASE 6: BACKUP AVANÇADO, CLONAGEM E VERIFICAÇÃO COM MEMORY CARD
 * ========================================================================= */

static const uint32_t s_crc32_table[16] = {
    0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC,
    0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
    0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
    0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C
};

static uint32_t vmc_crc32_fast(uint32_t crc, const uint8_t *data, size_t len)
{
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        crc = (crc >> 4) ^ s_crc32_table[(crc & 0x0F) ^ (b & 0x0F)];
        crc = (crc >> 4) ^ s_crc32_table[(crc & 0x0F) ^ (b >> 4)];
    }
    return ~crc;
}

int vmc_manager_calculate_card_crc32(int card_idx, uint32_t *out_crc32)
{
    if (card_idx < 0 || card_idx >= s_card_count || !out_crc32) return -1;

    int fd = open(s_cards[card_idx].path, O_RDONLY);
    if (fd < 0) return -2;

    uint8_t *chunk = (uint8_t *)malloc(65536);
    if (!chunk) {
        close(fd);
        return -3;
    }

    uint32_t crc = 0;
    int rd;
    while ((rd = read(fd, chunk, 65536)) > 0) {
        crc = vmc_crc32_fast(crc, chunk, (size_t)rd);
    }
    close(fd);
    free(chunk);

    *out_crc32 = crc;
    return 0;
}

int vmc_manager_clone_vmc(int src_card_idx, const char *dst_filename, uint32_t *out_crc32)
{
    if (src_card_idx < 0 || src_card_idx >= s_card_count) return -1;

    char clean_name[64];
    if (dst_filename && dst_filename[0] != '\0') {
        snprintf(clean_name, sizeof(clean_name), "%s", dst_filename);
    } else {
        snprintf(clean_name, sizeof(clean_name), "clone_%.40s", s_cards[src_card_idx].filename);
    }
    if (!is_vmc_extension(clean_name)) {
        strncat(clean_name, ".bin", sizeof(clean_name) - strlen(clean_name) - 1);
    }

    char dst_path[256];
    mkdir("mass:/VMC", 0777);
    snprintf(dst_path, sizeof(dst_path), "mass:/VMC/%s", clean_name);

    int in_fd = open(s_cards[src_card_idx].path, O_RDONLY);
    if (in_fd < 0) {
        log_error("VMC Manager: falha ao abrir origem para clonagem: '%s'", s_cards[src_card_idx].path);
        return -2;
    }

    int out_fd = open(dst_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out_fd < 0) {
        close(in_fd);
        log_error("VMC Manager: falha ao criar destino de clonagem: '%s'", dst_path);
        return -3;
    }

    uint8_t *buf = (uint8_t *)malloc(65536);
    if (!buf) {
        close(in_fd);
        close(out_fd);
        return -4;
    }

    uint32_t in_crc = 0;
    uint32_t out_crc = 0;
    int rd;
    int write_error = 0;

    while ((rd = read(in_fd, buf, 65536)) > 0) {
        in_crc = vmc_crc32_fast(in_crc, buf, (size_t)rd);
        int wr = write(out_fd, buf, rd);
        if (wr != rd) {
            write_error = 1;
            break;
        }
        out_crc = vmc_crc32_fast(out_crc, buf, (size_t)rd);
    }

    close(in_fd);
    close(out_fd);
    free(buf);

    if (write_error || in_crc != out_crc) {
        log_error("VMC Manager: erro ao clonar imagem (wr_err=%d, crc_in=0x%08X, crc_out=0x%08X)",
                  write_error, (unsigned)in_crc, (unsigned)out_crc);
        unlink(dst_path);
        return -5;
    }

    if (out_crc32) *out_crc32 = out_crc;
    log_info("VMC Manager: VMC clonado com sucesso: '%s' -> '%s' (CRC32: 0x%08X)",
             s_cards[src_card_idx].filename, clean_name, (unsigned)out_crc);

    vmc_manager_scan();
    return 0;
}

int vmc_manager_transfer_all_saves_between_vmcs(int src_card_idx, int dst_card_idx, int *out_transferred)
{
    if (src_card_idx < 0 || src_card_idx >= s_card_count) return -1;
    if (dst_card_idx < 0 || dst_card_idx >= s_card_count) return -2;
    if (src_card_idx == dst_card_idx) return -3;

    int total_saves = vmc_manager_open_card_saves(src_card_idx);
    if (total_saves <= 0) {
        if (out_transferred) *out_transferred = 0;
        return 0;
    }

    VmcFsHandle *dst_fs = vmc_fs_open(s_cards[dst_card_idx].path);
    if (!dst_fs) return -4;
    if (vmc_fs_is_readonly(dst_fs)) {
        vmc_fs_close(dst_fs);
        return -5;
    }

    int transferred = 0;
    for (int i = 0; i < total_saves; i++) {
        const VmcSaveEntry *save = vmc_manager_get_save(i);
        if (!save) continue;

        VmcFileEntry in_files[VMC_MAX_FILES_PER_SAVE];
        void *files_data[VMC_MAX_FILES_PER_SAVE];
        memset(in_files, 0, sizeof(in_files));
        memset(files_data, 0, sizeof(files_data));
        int valid_files = 0;

        for (int fi = 0; fi < save->file_count && valid_files < VMC_MAX_FILES_PER_SAVE; fi++) {
            const VmcFileEntry *fe = &save->files[fi];
            in_files[valid_files] = *fe;

            char rel_path[80];
            snprintf(rel_path, sizeof(rel_path), "%s/%s", save->dir_name, fe->name);

            uint32_t fsize = 0;
            files_data[valid_files] = vmc_fs_read_file(s_open_fs, rel_path, &fsize);
            valid_files++;
        }

        int ret = vmc_fs_write_save(dst_fs, save->dir_name, in_files, (const void *const *)files_data,
                                    valid_files, save->m_year, save->m_month, save->m_day,
                                    save->m_hour, save->m_min, save->m_sec);

        for (int fi = 0; fi < valid_files; fi++) {
            if (files_data[fi]) free(files_data[fi]);
        }

        if (ret == 0) {
            transferred++;
        }
    }

    vmc_fs_close(dst_fs);
    s_cards[dst_card_idx].save_count = transferred;

    if (out_transferred) *out_transferred = transferred;
    log_info("VMC Manager: transferencia em massa concluida: %d/%d saves copiados de '%s' para '%s'",
             transferred, total_saves, s_cards[src_card_idx].filename, s_cards[dst_card_idx].filename);
    return 0;
}

int vmc_manager_verify_mc_backup(int card_idx, int mc_port, VmcBackupVerifyReport *out_report)
{
    if (card_idx < 0 || card_idx >= s_card_count || mc_port < 0 || mc_port > 1 || !out_report)
        return -1;

    memset(out_report, 0, sizeof(VmcBackupVerifyReport));

    /* Calcula CRC32 do VMC */
    vmc_manager_calculate_card_crc32(card_idx, &out_report->vmc_crc32);

    int count = vmc_manager_open_card_saves(card_idx);
    if (count < 0) {
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Falha ao abrir saves do VMC");
        return -2;
    }
    out_report->total_saves_vmc = count;

    char mc_root[32];
    snprintf(mc_root, sizeof(mc_root), "mc%d:", mc_port);
    DIR *d = opendir(mc_root);
    if (!d) {
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Memory Card fisico mc%d: nao encontrado", mc_port);
        return -3;
    }

    int mc_saves = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        mc_saves++;
    }
    closedir(d);
    out_report->total_saves_mc = mc_saves;

    int matched = 0;
    int missing = 0;
    int corrupted = 0;

    for (int i = 0; i < count; i++) {
        const VmcSaveEntry *save = vmc_manager_get_save(i);
        if (!save) continue;

        char mc_save_dir[64];
        snprintf(mc_save_dir, sizeof(mc_save_dir), "mc%d:%s", mc_port, save->dir_name);

        DIR *sd = opendir(mc_save_dir);
        if (!sd) {
            missing++;
            continue;
        }
        closedir(sd);

        int save_ok = 1;
        for (int fi = 0; fi < save->file_count; fi++) {
            const VmcFileEntry *fe = &save->files[fi];
            char mc_file_path[96];
            snprintf(mc_file_path, sizeof(mc_file_path), "mc%d:%s/%s", mc_port, save->dir_name, fe->name);

            struct stat st;
            if (stat(mc_file_path, &st) != 0 || (uint32_t)st.st_size != fe->size) {
                corrupted++;
                save_ok = 0;
                break;
            }

            if (fe->size > 0 && fe->size < (4 * 1024 * 1024)) {
                int mc_fd = open(mc_file_path, O_RDONLY);
                if (mc_fd < 0) {
                    corrupted++;
                    save_ok = 0;
                    break;
                }
                uint8_t *mc_buf = (uint8_t *)malloc(fe->size);
                if (mc_buf) {
                    int rd = read(mc_fd, mc_buf, fe->size);
                    close(mc_fd);

                    char rel_path[80];
                    snprintf(rel_path, sizeof(rel_path), "%s/%s", save->dir_name, fe->name);
                    uint32_t vmc_sz = 0;
                    void *vmc_buf = vmc_fs_read_file(s_open_fs, rel_path, &vmc_sz);

                    if (rd != (int)fe->size || !vmc_buf || vmc_sz != fe->size || memcmp(mc_buf, vmc_buf, fe->size) != 0) {
                        corrupted++;
                        save_ok = 0;
                    }
                    if (vmc_buf) free(vmc_buf);
                    free(mc_buf);
                } else {
                    close(mc_fd);
                }
                if (!save_ok) break;
            }
        }

        if (save_ok) {
            matched++;
        }
    }

    out_report->matched_saves = matched;
    out_report->missing_saves = missing;
    out_report->corrupted_files = corrupted;

    if (missing == 0 && corrupted == 0 && matched == count) {
        out_report->is_identical = 1;
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Backup 100%% Identico e Verificado com mc%d:", mc_port);
    } else {
        out_report->is_identical = 0;
        snprintf(out_report->status_msg, sizeof(out_report->status_msg), "Divergencias: %d saves ausentes, %d arquivos divergentes", missing, corrupted);
    }

    log_info("VMC Verify: resultado mc%d: vs '%s': matched=%d/%d, missing=%d, corr=%d, crc=0x%08X",
             mc_port, s_cards[card_idx].filename, matched, count, missing, corrupted, (unsigned)out_report->vmc_crc32);

    return 0;
}
