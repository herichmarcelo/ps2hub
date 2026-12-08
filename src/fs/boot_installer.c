#include "fs/boot_installer.h"
#include "fs/fmcb.h"
#include "irx/irx_modules.h"
#include "util/log.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

extern unsigned int size_boot_stub_elf;
extern unsigned char boot_stub_elf[];

int boot_installer_is_installed(int port)
{
    if (port < 0 || port > 1) port = 0;
    char path[64];
    snprintf(path, sizeof(path), "mc%d:/BOOT/BOOT.ELF", port);

    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    return 0;
}

int boot_installer_install_dev(const char *dev_root, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len)
{
    if (!dev_root || dev_root[0] == '\0')
        dev_root = "mc0:";

    char clean_dev[32];
    snprintf(clean_dev, sizeof(clean_dev), "%s", dev_root);
    size_t dlen = strlen(clean_dev);
    while (dlen > 0 && clean_dev[dlen - 1] == '/') {
        clean_dev[--dlen] = '\0';
    }

    char boot_dir[64];
    char elf_path[64];

    snprintf(boot_dir, sizeof(boot_dir), "%s/BOOT", clean_dev);
    snprintf(elf_path, sizeof(elf_path), "%s/BOOT/BOOT.ELF", clean_dev);

    if (strncmp(clean_dev, "mmce", 4) == 0) {
        if (mmce_ensure_loaded() != 0) {
            log_error("BootInstaller: mmceman indisponivel (mx4sio_unit=%d)", mx4sio_get_unit());
            if (out_msg && msg_len > 0) {
                snprintf(out_msg, msg_len, "MMCE indisponivel (MX4SIO ativo ou driver falhou)");
            }
            return 0;
        }
    } else if (strncmp(clean_dev, "mass", 4) == 0) {
        mx4sio_ensure_loaded();
    }

    log_info("BootInstaller: Iniciando gravacao em %s (tamanho stub: %u bytes)", elf_path, size_boot_stub_elf);

    /* 1. Cria a pasta BOOT no dispositivo se não existir */
    mkdir(boot_dir, 0777);

    /* 2. Grava o binário BOOT.ELF */
    FILE *f = fopen(elf_path, "wb");
    if (!f) {
        log_error("BootInstaller: Falha ao abrir %s para escrita (errno=%d, mmce=%d mx4sio_unit=%d)", elf_path, errno, mmce_is_loaded(), mx4sio_get_unit());
        if (out_msg && msg_len > 0) {
            snprintf(out_msg, msg_len, "Erro ao abrir %s (ausente/cheio)", elf_path);
        }
        return 0;
    }

    size_t written = fwrite(boot_stub_elf, 1, size_boot_stub_elf, f);
    fclose(f);

    if (written != (size_t)size_boot_stub_elf) {
        log_error("BootInstaller: Gravacao incompleta em %s (%u de %u)", elf_path, (unsigned)written, size_boot_stub_elf);
        if (out_msg && msg_len > 0) {
            snprintf(out_msg, msg_len, "Gravacao incompleta em %s (%u bytes)", clean_dev, (unsigned)written);
        }
        return 0;
    }

    log_info("BootInstaller: %s gravado com sucesso!", elf_path);

    /* 3. Configuração do FreeMcBoot (FREEMCB.CNF) apenas para Memory Cards mc0:/mc1: */
    int fmcb_updated = 0;
    int is_mc = (strcmp(clean_dev, "mc0:") == 0 || strcmp(clean_dev, "mc1:") == 0);
    if (is_mc && (set_fmcb_autoboot || set_fmcb_menu)) {
        char cnf_path[64];
        char bak_path[64];
        snprintf(cnf_path, sizeof(cnf_path), "%s/SYS-CONF/FREEMCB.CNF", clean_dev);
        snprintf(bak_path, sizeof(bak_path), "%s/SYS-CONF/FREEMCB.CNF.bak", clean_dev);

        FILE *fcnf = fopen(cnf_path, "rb");
        if (fcnf) {
            fseek(fcnf, 0, SEEK_END);
            long fsz = ftell(fcnf);
            fseek(fcnf, 0, SEEK_SET);

            if (fsz > 0 && fsz < 65536) {
                char *buf = malloc(fsz + 4096);
                if (buf) {
                    size_t read_bytes = fread(buf, 1, fsz, fcnf);
                    buf[read_bytes] = '\0';
                    fclose(fcnf);
                    fcnf = NULL;

                    /* Backup original se ainda não existir */
                    FILE *fbak = fopen(bak_path, "rb");
                    if (!fbak) {
                        fbak = fopen(bak_path, "wb");
                        if (fbak) {
                            fwrite(buf, 1, read_bytes, fbak);
                            fclose(fbak);
                            log_info("BootInstaller: Backup criado em %s", bak_path);
                        }
                    } else {
                        fclose(fbak);
                    }

                    int modified = 0;
                    if (set_fmcb_autoboot) {
                        if (cnf_set(buf, fsz + 4096, "LK_Auto_E1", "mc?:/BOOT/BOOT.ELF")) {
                            modified = 1;
                            log_info("BootInstaller: FMCB LK_Auto_E1 configurado");
                        }
                    }
                    if (set_fmcb_menu) {
                        if (cnf_menu_add(buf, fsz + 4096, "PS2 HUB", "mc?:/BOOT/BOOT.ELF") > 0) {
                            modified = 1;
                            log_info("BootInstaller: FMCB menu OSDSYS item adicionado");
                        }
                    }

                    if (modified) {
                        FILE *fout = fopen(cnf_path, "wb");
                        if (fout) {
                            fwrite(buf, 1, strlen(buf), fout);
                            fclose(fout);
                            fmcb_updated = 1;
                            log_info("BootInstaller: %s atualizado com sucesso!", cnf_path);
                        }
                    }
                    free(buf);
                }
            }
            if (fcnf) fclose(fcnf);
        }
    }

    if (out_msg && msg_len > 0) {
        if (fmcb_updated) {
            snprintf(out_msg, msg_len, "BOOT.ELF e FMCB instalados em %s!", clean_dev);
        } else {
            snprintf(out_msg, msg_len, "BOOT.ELF instalado em %s com sucesso!", clean_dev);
        }
    }

    return 1;
}

int boot_installer_install(int port, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len)
{
    if (port < 0 || port > 1) port = 0;
    char dev_root[8];
    snprintf(dev_root, sizeof(dev_root), "mc%d:", port);
    return boot_installer_install_dev(dev_root, set_fmcb_autoboot, set_fmcb_menu, out_msg, msg_len);
}
