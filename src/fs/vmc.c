/*
 * vmc.c — Gerenciador e Formatador de Virtual Memory Card (VMC) de 8 MB
 *
 * Cria imagens de Memory Card compatíveis com o formato nativo do PlayStation 2,
 * OPL genvmc e o módulo mc_emu.irx do Neutrino (512 bytes/página, 1024 bytes/cluster,
 * 16 páginas/bloco, 8192 clusters, sem ECC).
 */

#include "fs/vmc.h"
#include "irx/irx_modules.h"
#include "ui/ui_text.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "util/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#define CSIZE 1024
#define NCL (VMC_SIZE / CSIZE)                  /* 8192 clusters */
#define PER (CSIZE / 4)                         /* 256 entradas de FAT por cluster */
#define IFC 8                                   /* Cluster do IFC (indirect FAT cluster) */
#define FAT0 9                                  /* Primeiro cluster de FAT */
#define FATN 32                                 /* 32 clusters de FAT */
#define ALLOC (FAT0 + FATN)                     /* 41: Cluster do diretório raiz */
#define ALLOC_END (((NCL / 8) - 2) * 8 - ALLOC) /* 8135: Até os blocos de backup */

static void put16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static void get_mc_timestamp(unsigned char *t)
{
    time_t s = time(NULL);
    struct tm *tm = gmtime(&s);
    memset(t, 0, 8);
    if (!tm) {
        t[4] = 1;
        t[5] = 1;
        put16(t + 6, 2000);
        return;
    }
    t[1] = (unsigned char)tm->tm_sec;
    t[2] = (unsigned char)tm->tm_min;
    t[3] = (unsigned char)tm->tm_hour;
    t[4] = (unsigned char)tm->tm_mday;
    t[5] = (unsigned char)(tm->tm_mon + 1);
    put16(t + 6, (unsigned)(tm->tm_year + 1900));
}

static void create_dir_entry(unsigned char *e, unsigned mode, const char *name, const unsigned char *t)
{
    memset(e, 0, 512);
    put16(e, mode);
    put32(e + 4, 2);      /* length: 2 entradas (. e ..) */
    memcpy(e + 8, t, 8);  /* created */
    memcpy(e + 24, t, 8); /* modified */
    strncpy((char *)e + 64, name, 32);
}

static void format_cluster_sized(unsigned c, unsigned char *b, const unsigned char *t, unsigned ncl)
{
    unsigned fatn = (ncl + PER - 1) / PER;
    unsigned alloc = FAT0 + fatn;
    unsigned alloc_end = (((ncl / 8) - 2) * 8 - alloc);

    memset(b, 0xFF, CSIZE);
    if (c == 0) {
        /* Superblock (genvmc MCDevInfo, 384 bytes) */
        memset(b, 0, 384);
        memcpy(b, "Sony PS2 Memory Card Format 1.2.0.0", 35);
        put16(b + 0x28, 512);
        put16(b + 0x2A, 2);
        put16(b + 0x2C, 16);
        put32(b + 0x30, ncl);
        put32(b + 0x34, alloc);
        put32(b + 0x38, alloc_end);
        put32(b + 0x3C, 0);
        put32(b + 0x40, ncl / 8 - 1);
        put32(b + 0x44, ncl / 8 - 2);
        for (int i = 0; i < 32; i++) {
            put32(b + 0x50 + 4 * i, (i == 0) ? IFC : 0xFFFFFFFF);
            put32(b + 0xD0 + 4 * i, 0xFFFFFFFF);
        }
        b[0x150] = 2;    /* PS2 card type */
        b[0x151] = 0x2B; /* Flags que genvmc e Neutrino mc_emu reportam */
        put32(b + 0x154, CSIZE);
        put32(b + 0x158, PER);
        put32(b + 0x15C, 8);
        put32(b + 0x160, 1);
        put32(b + 0x170, (ncl / 1000) * 1000 + 1);
        put32(b + 0x17C, 0xFFFFFFFF);
    } else if (c == IFC) {
        memset(b, 0, CSIZE);
        for (unsigned i = 0; i < fatn; i++) {
            put32(b + 4 * i, FAT0 + i);
        }
    } else if (c >= FAT0 && c < FAT0 + fatn) {
        memset(b, 0, CSIZE);
        for (int i = 0; i < PER; i++) {
            unsigned e = (c - FAT0) * PER + i;
            if (e < alloc_end) {
                put32(b + 4 * i, e ? 0x7FFFFFFF : 0xFFFFFFFF); /* e=0 é o root */
            }
        }
    } else if (c == alloc) {
        create_dir_entry(b, 0x8427, ".", t);        /* exists | 0400 | subdir | rwx */
        create_dir_entry(b + 512, 0xA426, "..", t);  /* exists | hidden | 0400 | subdir | wx */
    }
}

int vmc_create_sized(const char *full_path, int size_mb, vmc_progress_fn progress_cb, void *userdata)
{
    if (size_mb < 8) size_mb = 8;
    if (size_mb > 64) size_mb = 64;

    unsigned ncl = (unsigned)((size_mb * 1024 * 1024) / CSIZE);

    FILE *f = fopen(full_path, "wb");
    if (!f) {
        log_error("vmc_create_sized: falha ao abrir '%s' para escrita", full_path);
        return 0;
    }

    unsigned char t[8];
    get_mc_timestamp(t);

    /* Buffer de escrita de 32 KB (32 clusters de 1 KB cada) */
    unsigned char *buf = malloc(32 * CSIZE);
    if (!buf) {
        log_error("vmc_create_sized: sem memoria para buffer de formatacao");
        fclose(f);
        remove(full_path);
        return 0;
    }

    int ok = 1;
    for (unsigned c = 0; ok && c < ncl; c += 32) {
        for (unsigned k = 0; k < 32; k++) {
            format_cluster_sized(c + k, buf + k * CSIZE, t, ncl);
        }
        if (fwrite(buf, 32 * CSIZE, 1, f) != 1) {
            log_error("vmc_create_sized: erro de escrita no cluster %u", c);
            ok = 0;
            break;
        }

        if (progress_cb && (c % 128 == 0 || c + 32 >= ncl)) {
            int pct = (int)(((long long)(c + 32) * 100) / ncl);
            if (pct > 100) pct = 100;
            progress_cb(pct, "Formatando blocos e superbloco...", userdata);
        }
    }

    free(buf);
    fclose(f);

    if (!ok) {
        remove(full_path);
        return 0;
    }

    log_info("vmc_create_sized: VMC de %dMB criado com sucesso em '%s'", size_mb, full_path);
    return 1;
}

int vmc_create(const char *full_path, vmc_progress_fn progress_cb, void *userdata)
{
    return vmc_create_sized(full_path, 8, progress_cb, userdata);
}

static void frame2(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 2, rgb);
    gfx_rect(x,         y + h - 2, w, 2, rgb);
    gfx_rect(x,         y,         2, h, rgb);
    gfx_rect(x + w - 2, y,         2, h, rgb);
}

static void vmc_default_ui_progress(int percent, const char *msg, void *userdata)
{
    const char *title = (const char *)userdata;

    int gw = gfx_w(), gh = gfx_h();
    gfx_begin();
    gfx_rect(0, 0, gw, gh, BG);

    /* Modal centralizado com borda de destaque do tema (ate a 1.0.86 saia cortado em 480i) */
    int mw = gw < 760 ? gw - 80 : 680, mh = 220;
    int mx = (gw - mw) / 2;
    int my = (gh - mh) / 2;
    gfx_rect(mx, my, mw, mh, PANEL);
    frame2(mx, my, mw, mh, ACID);

    /* Título principal */
    gfx_text(&gfx_font_ui, mx + 32, my + 26, "CRIANDO MEMORY CARD VIRTUAL (8 MB)", TEXT);

    /* Jogo / Alvo */
    if (title && title[0]) {
        ui_text(&gfx_font_mono, mx + 32, my + 70, mw - 64, title, LABEL);
    }

    /* Mensagem descritiva */
    if (msg && msg[0]) {
        ui_text(&gfx_font_mono, mx + 32, my + 102, mw - 64, msg, TEXT);
    }

    /* Barra de progresso */
    int bx = mx + 32;
    int by = my + 144;
    int bw = mw - 64;
    int bh = 14;
    gfx_rect(bx, by, bw, bh, BG);

    int fill_w = (bw * percent) / 100;
    if (fill_w > 0) {
        gfx_rect(bx, by, fill_w, bh, ACID);
    }

    /* Indicador numérico */
    char pct_str[16];
    snprintf(pct_str, sizeof(pct_str), "%d%%", percent);
    gfx_text(&gfx_font_mono, bx + bw - 48, by + 22, pct_str, ACID);

    gfx_end();
    gfx_flip();
}

static void sanitize_filename(const char *src, char *dst, int max_len)
{
    int j = 0;
    for (int i = 0; src[i] && j < max_len - 1; i++) {
        char ch = src[i];
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.') {
            dst[j++] = ch;
        } else if (ch == ' ' || ch == '/' || ch == '\\') {
            dst[j++] = '_';
        }
    }
    dst[j] = '\0';
}

static void ensure_directory(const char *dir_path)
{
    mkdir(dir_path, 0777);
}

int vmc_prepare_for_game(const char *root_dev, const char *game_id, const char *game_title,
                         VmcMode mode, char *out_neutrino_arg, int max_arg_len)
{
    if (mode == VMC_MODE_DISABLED) {
        log_info("VMC desativada pelo usuario. Usando Memory Card fisico nativo.");
        return 0;
    }

    char card_file[64];
    if (mode == VMC_MODE_SHARED) {
        snprintf(card_file, sizeof(card_file), "PS2HUB.bin");
    } else {
        if (game_id && game_id[0] != '\0' && strncmp(game_id, "PS2_", 4) != 0 && strncmp(game_id, "HDL_", 4) != 0) {
            char clean_id[32];
            sanitize_filename(game_id, clean_id, sizeof(clean_id));
            snprintf(card_file, sizeof(card_file), "%s.bin", clean_id);
        } else if (game_title && game_title[0] != '\0') {
            char clean_title[48];
            sanitize_filename(game_title, clean_title, sizeof(clean_title));
            snprintf(card_file, sizeof(card_file), "%s.bin", clean_title);
        } else {
            snprintf(card_file, sizeof(card_file), "PS2HUB.bin");
        }
    }

    /* Mapeia dispositivo físico e prefixo Neutrino */
    char phys_dev_buf[16] = "mass:";
    const char *phys_dev = phys_dev_buf;
    const char *neutrino_dev = "usb:";

    if (root_dev && strncmp(root_dev, "mass", 4) == 0 &&
        root_dev[4] >= '0' && root_dev[4] <= '3' && root_dev[5] == ':') {
        int unit = root_dev[4] - '0';
        snprintf(phys_dev_buf, sizeof(phys_dev_buf), "mass%d:", unit);
        neutrino_dev = mx4sio_is_mass_unit(unit) ? "mx4sio:" : "usb:";
    } else if (root_dev && strncmp(root_dev, "mass", 4) == 0) {
        neutrino_dev = mx4sio_is_mass_unit(0) ? "mx4sio:" : "usb:";
    } else if (root_dev && strncmp(root_dev, "host", 4) == 0) {
        phys_dev = "host:";
        neutrino_dev = "host:";
    }

    char vmc_dir[128];
    char vmc_full_path[256];
    snprintf(vmc_dir, sizeof(vmc_dir), "%s/VMC", phys_dev);
    snprintf(vmc_full_path, sizeof(vmc_full_path), "%s/VMC/%s", phys_dev, card_file);

    /* Verifica se o arquivo de VMC já existe e está íntegro */
    FILE *chk = fopen(vmc_full_path, "rb");
    if (chk) {
        fseek(chk, 0, SEEK_END);
        long sz = ftell(chk);
        fclose(chk);
        if (sz == VMC_SIZE) {
            log_info("VMC ja existente e pronta: %s", vmc_full_path);
            if (out_neutrino_arg && max_arg_len > 0) {
                snprintf(out_neutrino_arg, max_arg_len, "%sVMC/%s", neutrino_dev, card_file);
            }
            return 1;
        } else {
            log_warn("VMC '%s' possui tamanho incorreto (%ld bytes). Recriando...", vmc_full_path, sz);
            remove(vmc_full_path);
        }
    }

    /* Cria o diretório VMC se não existir */
    ensure_directory(vmc_dir);

    /* Formata a nova imagem com feedback na tela */
    log_info("Iniciando criacao de nova VMC de 8 MB em: %s", vmc_full_path);
    int ok = vmc_create(vmc_full_path, vmc_default_ui_progress, (void *)game_title);
    if (!ok) {
        log_error("Falha ao criar imagem de VMC em: %s", vmc_full_path);
        return -1;
    }

    if (out_neutrino_arg && max_arg_len > 0) {
        snprintf(out_neutrino_arg, max_arg_len, "%sVMC/%s", neutrino_dev, card_file);
    }
    return 1;
}
