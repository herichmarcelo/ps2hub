#include "fs/boot_installer.h"
#include "fs/fmcb.h"
#include "irx/irx_modules.h"
#include "util/log.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <malloc.h>
#include <time.h>
#include <unistd.h>

extern unsigned int size_boot_stub_elf;
extern unsigned char boot_stub_elf[];

/* 1 = mcN:/BOOT/BOOT.ELF e do HUB. Um BOOT.ELF de outro programa nao conta: a volta do jogo abriria esse programa. */
int boot_installer_is_installed(int port)
{
    return boot_installer_owner(port) == 1;
}

/* O mmceman (SD2PSX/MMCE) perde dados em gravacoes grandes: um fwrite unico de ~400 KB
 * deixava o BOOT.ELF com so 4096 bytes e ainda informava sucesso. Grava em blocos pequenos. */
#define BOOTINST_CHUNK 2048

/* Buffer alinhado: o mmceman falha ao gravar direto do array boot_stub_elf (sem alinhamento).
 * Na 1.0.77 so os 4096 bytes que passaram pelo buffer alinhado da newlib foram gravados. */
static unsigned char s_wbuf[BOOTINST_CHUNK] __attribute__((aligned(64)));

/* Andamento da gravacao do BOOT.ELF antes de uma partida (0 a 100); NULL fora dela. No console, criar um arquivo
 * de 225 bytes em mc0: ja levou 3 s (docs/sources.md): sem numero na tela, parece travado. */
static void (*s_progress)(int pct);
#define PROGRESS_STEP (32 * 1024)

/* Grava data[0..size) em path em blocos de BOOTINST_CHUNK. Devolve os bytes gravados, ou -1 se nao abriu. */
static long write_file_chunked(const char *path, const unsigned char *data, unsigned int size)
{
    remove(path); /* O_TRUNC em arquivo existente deu errno=1 no MMCE */
    int fd = open(path, O_WRONLY | O_CREAT, 0666);
    if (fd < 0) {
        log_warn("BootInstaller: open(%s) falhou (ret=%d errno=%d)", path, fd, errno);
        return -1;
    }
    unsigned int done = 0;
    while (done < size) {
        unsigned int n = size - done;
        if (n > BOOTINST_CHUNK) n = BOOTINST_CHUNK;
        memcpy(s_wbuf, data + done, n);
        int w = write(fd, s_wbuf, n);
        if (w <= 0) {
            log_warn("BootInstaller: write em %s falhou no byte %u (ret=%d errno=%d)", path, done, w, errno);
            break;
        }
        unsigned int before = done;
        done += (unsigned int)w;
        if (s_progress && done / PROGRESS_STEP != before / PROGRESS_STEP)
            s_progress((int)((unsigned long long)done * 100 / size));
    }
    if (close(fd) < 0) {
        log_warn("BootInstaller: close(%s) falhou (errno=%d)", path, errno);
        return (long)done < (long)size ? (long)done : (long)size - 1; /* forca a verificacao a falhar */
    }
    return (long)done;
}

/* Rele path e compara com data. Devolve os bytes lidos e grava em *same se o conteudo bate. */
static long verify_file(const char *path, const unsigned char *data, unsigned int size, int *same)
{
    *same = 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;
    static unsigned char buf[BOOTINST_CHUNK] __attribute__((aligned(64)));
    unsigned int total = 0;
    int match = 1;
    for (;;) {
        int r = read(fd, buf, sizeof(buf));
        if (r <= 0)
            break;
        if (total + (unsigned int)r > size || memcmp(buf, data + total, (size_t)r) != 0)
            match = 0;
        total += (unsigned int)r;
    }
    close(fd);
    *same = (match && total == size);
    return (long)total;
}

int boot_installer_write_file(const char *path, const unsigned char *data, unsigned int size)
{
    int same = 0;
    if (write_file_chunked(path, data, size) == (long)size)
        verify_file(path, data, size, &same);
    return same;
}

/* Grava e confere. Devolve 1 se o arquivo ficou identico ao conteudo embutido. */
static int write_and_verify(const char *path, long *out_written, long *out_read)
{
    int same = 0;
    *out_written = write_file_chunked(path, boot_stub_elf, size_boot_stub_elf);
    if (s_progress)
        s_progress(100); /* gravado; agora rele tudo para conferir */
    *out_read = (*out_written >= 0) ? verify_file(path, boot_stub_elf, size_boot_stub_elf, &same) : -1;
    return same;
}

/* Tamanho do arquivo, ou -1 se ele nao existe */
static long boot_size(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;
    long sz = lseek(fd, 0, SEEK_END);
    close(fd);
    return sz;
}

/* Todo BOOT.ELF do HUB, da 1.0.0 a 1.0.90, traz o texto "PS2HUB" (conferido em Release/<versao>/BOOT/BOOT.ELF) */
static int has_hub_mark(const char *path)
{
    static unsigned char s_scan[BOOTINST_CHUNK + 8];
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    int kept = 0, found = 0, r;
    long total = 0;
    while (!found && total < 4L * 1024 * 1024 && (r = read(fd, s_wbuf, BOOTINST_CHUNK)) > 0) {
        memcpy(s_scan + kept, s_wbuf, (size_t)r);
        int n = kept + r;
        for (int i = 0; i + 6 <= n && !found; i++)
            found = (s_scan[i] == 'P' && memcmp(s_scan + i, "PS2HUB", 6) == 0);
        kept = n < 5 ? n : 5; /* o texto pode cair entre dois blocos */
        memmove(s_scan, s_scan + n - kept, (size_t)kept);
        total += r;
    }
    close(fd);
    return found;
}

/* 0 = nao existe, 1 = BOOT.ELF do HUB, 2 = de outro programa (wLaunchELF, por exemplo) */
static int boot_owner(const char *elf_path)
{
    long size = boot_size(elf_path);
    if (size < 0)
        return 0;
    if (size == (long)size_boot_stub_elf || has_hub_mark(elf_path))
        return 1;
    return 2;
}

int boot_installer_owner(int port)
{
    /* O arquivo de outro programa e lido inteiro para procurar a marca: guarda a resposta enquanto o tamanho nao mudar */
    static long s_size[2] = {-2, -2};
    static int s_owner[2];
    int p = port ? 1 : 0;
    char path[40];
    snprintf(path, sizeof(path), "mc%d:/BOOT/BOOT.ELF", p);
    long size = boot_size(path);
    if (size != s_size[p]) {
        s_owner[p] = boot_owner(path);
        s_size[p] = size;
    }
    return s_owner[p];
}

static int s_allow_foreign; /* 1 = o usuario deixou trocar o BOOT.ELF de outro programa */

void boot_installer_allow_foreign(int allow)
{
    s_allow_foreign = allow;
}

/* Guarda o BOOT.ELF de outro programa em BOOT_OLD.ELF antes de gravar o do HUB. No memory card nao ha rename,
 * entao copia e confere. Nunca apaga um BOOT_OLD.ELF que ja exista. */
static int backup_foreign(const char *clean_dev, const char *elf_path, char *out_msg, int msg_len)
{
    char old[64];
    snprintf(old, sizeof(old), "%s/BOOT/BOOT_OLD.ELF", clean_dev);
    if (boot_size(old) >= 0) {
        log_warn("BootInstaller: %s e de outro programa e %s ja existe: nada foi gravado", elf_path, old);
        if (out_msg && msg_len > 0)
            snprintf(out_msg, msg_len, "Ja existe BOOT_OLD.ELF: mova-o antes de instalar");
        return 0;
    }
    long size = boot_size(elf_path);
    unsigned char *buf = (size > 0 && size < 16L * 1024 * 1024) ? (unsigned char *)memalign(64, (size_t)size) : NULL;
    long got = 0;
    int fd = buf ? open(elf_path, O_RDONLY) : -1;
    if (fd >= 0) {
        int r;
        while (got < size && (r = read(fd, s_wbuf, BOOTINST_CHUNK)) > 0) {
            if (got + r > size)
                r = (int)(size - got);
            memcpy(buf + got, s_wbuf, (size_t)r);
            got += r;
        }
        close(fd);
    }
    int ok = (buf && got == size && boot_installer_write_file(old, buf, (unsigned int)size));
    free(buf);
    log_info("BootInstaller: BOOT.ELF de outro programa (%ld bytes) guardado em %s: %s", size, old, ok ? "OK" : "FALHOU");
    if (!ok) {
        remove(old);
        if (out_msg && msg_len > 0)
            snprintf(out_msg, msg_len, "Falha ao guardar o BOOT.ELF antigo");
    }
    return ok;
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
        int slot2_busy = (strncmp(clean_dev, "mmce1", 5) == 0 && !mmce1_allowed());
        if (slot2_busy || mmce_ensure_loaded() != 0) {
            log_error("BootInstaller: %s indisponivel (mx4sio_unit=%d)", clean_dev, mx4sio_get_unit());
            if (out_msg && msg_len > 0) {
                snprintf(out_msg, msg_len, "%s", slot2_busy ? "Slot 2 em uso pelo MX4SIO" :
                         mx4sio_is_loaded() ? "Para gravar no MMCE, abra o HUB pelo MMCE" : "MMCE indisponivel (driver falhou)");
            }
            return 0;
        }
    } else if (strncmp(clean_dev, "mass1", 5) == 0) {
        /* mass1: costuma ser o cartao do MX4SIO: se a unidade nao existe, tenta o driver e espera o cartao */
        DIR *d = opendir("mass1:/");
        if (d)
            closedir(d);
        else if (mx4sio_ensure_loaded() == 0)
            mx4sio_wait_card(4000);
    }

    /* Nunca apaga o BOOT.ELF de outro programa: ele vira BOOT_OLD.ELF antes */
    if (boot_owner(elf_path) == 2 && !backup_foreign(clean_dev, elf_path, out_msg, msg_len))
        return 0;

    log_info("BootInstaller: Iniciando gravacao em %s (tamanho stub: %u bytes)", elf_path, size_boot_stub_elf);

    /* 1. Cria a pasta BOOT no dispositivo se não existir */
    mkdir(boot_dir, 0777);

    /* 2. Grava o BOOT.ELF: primeiro em BOOT.TMP (nao destroi um BOOT.ELF bom se falhar),
     *    confere relendo e so entao troca. Sem rename no dispositivo, grava direto e confere.
     *    No memory card o rename nunca existe: o mcman embutido se registra no ioman antigo e o iomanX devolve 48,
     *    "nao suportado" (docs/sources.md). La o BOOT.TMP so gravava os 400 KB duas vezes. */
    char tmp_path[64];
    snprintf(tmp_path, sizeof(tmp_path), "%s/BOOT/BOOT.TMP", clean_dev);
    long wr = 0, rd = 0;
    int ok = 0, used_rename = 0;
    int is_mc = (strcmp(clean_dev, "mc0:") == 0 || strcmp(clean_dev, "mc1:") == 0);

    if (is_mc) {
        remove(tmp_path); /* sobra de uma gravacao interrompida de versao antiga */
    } else if (write_and_verify(tmp_path, &wr, &rd)) {
        remove(elf_path);
        if (rename(tmp_path, elf_path) == 0) {
            int same = 0;
            rd = verify_file(elf_path, boot_stub_elf, size_boot_stub_elf, &same);
            ok = same;
            used_rename = same;
        }
        if (!ok) {
            log_warn("BootInstaller: rename/verificacao %s -> %s falhou (errno=%d); gravando direto", tmp_path, elf_path, errno);
            remove(tmp_path);
        }
    } else {
        log_warn("BootInstaller: %s nao confere (gravado=%ld relido=%ld de %u)", tmp_path, wr, rd, size_boot_stub_elf);
        remove(tmp_path);
    }
    if (!ok) {
        ok = write_and_verify(elf_path, &wr, &rd);
    }

    log_info("BootInstaller: %s gravado=%ld relido=%ld esperado=%u rename=%d -> %s",
             elf_path, wr, rd, size_boot_stub_elf, used_rename, ok ? "OK" : "FALHOU");

    if (!ok) {
        remove(elf_path); /* nunca deixar um BOOT.ELF incompleto: o boot tentaria carrega-lo */
        if (wr < 0) {
            log_error("BootInstaller: Falha ao abrir %s para escrita (errno=%d, mmce=%d mx4sio_unit=%d)", elf_path, errno, mmce_is_loaded(), mx4sio_get_unit());
            if (out_msg && msg_len > 0)
                snprintf(out_msg, msg_len, "Erro ao abrir %s (ausente/cheio)", elf_path);
        } else {
            log_error("BootInstaller: Gravacao incompleta em %s (%ld de %u bytes); arquivo removido", elf_path, rd > 0 ? rd : wr, size_boot_stub_elf);
            if (out_msg && msg_len > 0)
                snprintf(out_msg, msg_len, "Gravacao incompleta em %s (%ld de %u bytes)", clean_dev, rd > 0 ? rd : wr, size_boot_stub_elf);
        }
        return 0;
    }

    log_info("BootInstaller: verificado %ld bytes em %s", rd, elf_path);

    /* 3. Configuração do FreeMcBoot (FREEMCB.CNF) apenas para Memory Cards mc0:/mc1: */
    int fmcb_updated = 0;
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

/* CRC32 do BOOT.ELF embutido, calculado uma vez */
static unsigned int stub_crc(void)
{
    static unsigned int s_crc = 0;
    if (s_crc)
        return s_crc;
    unsigned int table[16], crc = 0xFFFFFFFFu;
    for (unsigned int i = 0; i < 16; i++) {
        unsigned int v = i;
        for (int k = 0; k < 4; k++)
            v = (v & 1) ? (v >> 1) ^ 0xEDB88320u : v >> 1;
        table[i] = v;
    }
    for (unsigned int i = 0; i < size_boot_stub_elf; i++) {
        crc = (crc >> 4) ^ table[(crc ^ boot_stub_elf[i]) & 15];
        crc = (crc >> 4) ^ table[(crc ^ (boot_stub_elf[i] >> 4)) & 15];
    }
    s_crc = ~crc ? ~crc : 1;
    return s_crc;
}

/* Lugar do HUB do jeito que o BOOT.ELF entende: o numero da unidade massN: muda de um boot para outro, entao
 * fica so o tipo da midia */
static void hub_home(char *out, size_t max)
{
    extern char g_boot_path[256];
    out[0] = '\0';
    const char *colon = strchr(g_boot_path, ':');
    if (!colon)
        return;
    if (strncmp(g_boot_path, "mass", 4) == 0) {
        int unit = (g_boot_path[4] >= '0' && g_boot_path[4] <= '9') ? g_boot_path[4] - '0' : 0;
        snprintf(out, max, "%s%s", mx4sio_is_mass_unit(unit) ? "mx4sio" : "mass", colon);
    } else {
        snprintf(out, max, "%s", g_boot_path);
    }
}

static long file_size(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;
    long sz = lseek(fd, 0, SEEK_END);
    close(fd);
    return sz;
}

int boot_installer_prepare_return(int port, void (*on_write)(int pct))
{
    char dev[8], elf[40], txt[40], home[256], want[320], have[320] = "";
    snprintf(dev, sizeof(dev), "mc%d:", port ? 1 : 0);
    snprintf(elf, sizeof(elf), "%s/BOOT/BOOT.ELF", dev);
    snprintf(txt, sizeof(txt), "%s/BOOT/PS2HUB.TXT", dev);
    hub_home(home, sizeof(home));
    int line2 = snprintf(want, sizeof(want), "%s\r\n", home);
    snprintf(want + line2, sizeof(want) - line2, "BOOT.ELF %u %08x\r\n", size_boot_stub_elf, stub_crc());

    clock_t t0 = clock();
    long size = file_size(elf);
    if (size >= 0 && size != (long)size_boot_stub_elf && boot_installer_owner(port) == 2 && !s_allow_foreign) {
        log_warn("Volta ao HUB: %s e de outro programa e o usuario nao deixou trocar", elf);
        return 0;
    }
    if (size < 0) { /* nada instalado: sem cartao formatado nao ha o que gravar nem o que avisar */
        char root[8];
        snprintf(root, sizeof(root), "%s/", dev);
        DIR *d = opendir(root);
        if (!d) {
            log_warn("Volta ao HUB: sem memory card em %s", dev);
            return 0;
        }
        closedir(d);
    }
    int fd = open(txt, O_RDONLY);
    if (fd >= 0) {
        int n = read(fd, s_wbuf, sizeof(have) - 1);
        close(fd);
        if (n > 0) {
            memcpy(have, s_wbuf, (size_t)n);
            have[n] = '\0';
        }
    }
    const char *have2 = strstr(have, "BOOT.ELF ");
    int same_elf = (size == (long)size_boot_stub_elf && have2 && strcmp(have2, want + line2) == 0);
    if (same_elf && strcmp(have, want) == 0) {
        log_info("Volta ao HUB: %s e PS2HUB.TXT em dia (%s) (%d ms)", elf, home,
                 (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC));
        return 1;
    }

    if (on_write)
        on_write(0);
    if (!same_elf && size == (long)size_boot_stub_elf) /* sem PS2HUB.TXT: confere o conteudo antes de regravar */
        verify_file(elf, boot_stub_elf, size_boot_stub_elf, &same_elf);
    if (!same_elf) {
        int first = (size < 0); /* so a primeira instalacao mexe no FMCB */
        s_progress = on_write;
        int installed = boot_installer_install(port, first, first, NULL, 0);
        s_progress = NULL;
        if (!installed)
            return boot_installer_is_installed(port); /* o BOOT.ELF de outra versao ainda serve */
    }
    long len = (long)strlen(want);
    long wr = write_file_chunked(txt, (const unsigned char *)want, (unsigned int)len);
    log_info("Volta ao HUB: %s %s, PS2HUB.TXT gravado=%ld de %ld (%s) (%d ms)", elf,
             same_elf ? "em dia" : "atualizado", wr, len, home,
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC));
    return 1;
}

int boot_installer_install(int port, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len)
{
    if (port < 0 || port > 1) port = 0;
    char dev_root[8];
    snprintf(dev_root, sizeof(dev_root), "mc%d:", port);
    return boot_installer_install_dev(dev_root, set_fmcb_autoboot, set_fmcb_menu, out_msg, msg_len);
}
