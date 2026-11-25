#include "fs/boot_installer.h"
#include "fs/fmcb.h"
#include "util/log.h"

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

int boot_installer_install(int port, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len)
{
    if (port < 0 || port > 1) port = 0;
    char boot_dir[64];
    char elf_path[64];

    snprintf(boot_dir, sizeof(boot_dir), "mc%d:/BOOT", port);
    snprintf(elf_path, sizeof(elf_path), "mc%d:/BOOT/BOOT.ELF", port);

    log_info("BootInstaller: Iniciando gravacao em %s (tamanho stub: %u bytes)", elf_path, size_boot_stub_elf);

    /* 1. Cria a pasta BOOT no Memory Card se não existir */
    mkdir(boot_dir, 0777);

    /* 2. Grava o binário BOOT.ELF */
    FILE *f = fopen(elf_path, "wb");
    if (!f) {
        log_error("BootInstaller: Falha ao abrir %s para escrita", elf_path);
        if (out_msg && msg_len > 0) {
            snprintf(out_msg, msg_len, "Erro ao abrir %s (MC ausente/cheio)", elf_path);
        }
        return 0;
    }

    size_t written = fwrite(boot_stub_elf, 1, size_boot_stub_elf, f);
    fclose(f);

    if (written != (size_t)size_boot_stub_elf) {
        log_error("BootInstaller: Gravacao incompleta em %s (%u de %u)", elf_path, (unsigned)written, size_boot_stub_elf);
        if (out_msg && msg_len > 0) {
            snprintf(out_msg, msg_len, "Gravacao incompleta no Memory Card (%u bytes)", (unsigned)written);
        }
        return 0;
    }

    log_info("BootInstaller: %s gravado com sucesso!", elf_path);

    /* 3. Configuração do FreeMcBoot (FREEMCB.CNF) se solicitado */
    int fmcb_updated = 0;
    if (set_fmcb_autoboot || set_fmcb_menu) {
        char cnf_path[64];
        char bak_path[64];
        snprintf(cnf_path, sizeof(cnf_path), "mc%d:/SYS-CONF/FREEMCB.CNF", port);
        snprintf(bak_path, sizeof(bak_path), "mc%d:/SYS-CONF/FREEMCB.CNF.bak", port);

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
            snprintf(out_msg, msg_len, "BOOT.ELF e FMCB instalados no MC Slot %d!", port + 1);
        } else {
            snprintf(out_msg, msg_len, "BOOT.ELF instalado no MC Slot %d com sucesso!", port + 1);
        }
    }

    return 1;
}
