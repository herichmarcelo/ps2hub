#define NEWLIB_PORT_AWARE

#include "games/iso9660.h"
#include "util/log.h"

#include <tamtypes.h>
#include <fileXio_rpc.h>
#include <io_common.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifndef FIO_O_RDONLY
#define FIO_O_RDONLY 0x0001
#endif
#ifndef FIO_SEEK_SET
#define FIO_SEEK_SET 0
#endif

#define ISO_SECTOR 2048

typedef int (*iso_read_fn)(void *ctx, unsigned lba, void *buf, unsigned n);

static unsigned le32(const unsigned char *p)
{
    return p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

/* ─── Drivers de Leitura com Seek de 64-bits ──────────────────────────────── */

static int fx_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
    int fd = *(int *)ctx;
    return (fileXioLseek64(fd, (s64)lba * ISO_SECTOR, FIO_SEEK_SET) >= 0) &&
           (fileXioRead(fd, buf, n) == (int)n);
}

static int vcd_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
    int fd = *(int *)ctx;
    for (unsigned k = 0; k * ISO_SECTOR < n; k++) {
        unsigned part = (n - k * ISO_SECTOR < ISO_SECTOR) ? (n - k * ISO_SECTOR) : ISO_SECTOR;
        if (fileXioLseek64(fd, 0x100000 + (s64)(lba + k) * 2352 + 24, FIO_SEEK_SET) < 0 ||
            fileXioRead(fd, (u8 *)buf + k * ISO_SECTOR, part) != (int)part) {
            return 0;
        }
    }
    return 1;
}

static int stdio_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
    FILE *f = (FILE *)ctx;
    off_t off = (off_t)lba * ISO_SECTOR;
    return (fseeko(f, off, SEEK_SET) == 0) && (fread(buf, 1, n, f) == n);
}

static int stdio_vcd_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
    FILE *f = (FILE *)ctx;
    for (unsigned k = 0; k * ISO_SECTOR < n; k++) {
        unsigned part = (n - k * ISO_SECTOR < ISO_SECTOR) ? (n - k * ISO_SECTOR) : ISO_SECTOR;
        off_t off = 0x100000 + (off_t)(lba + k) * 2352 + 24;
        if (fseeko(f, off, SEEK_SET) != 0 || fread((u8 *)buf + k * ISO_SECTOR, 1, part, f) != part) {
            return 0;
        }
    }
    return 1;
}

/* ─── Parser ISO9660 & SYSTEM.CNF (Design NULD) ───────────────────────────── */

static int iso_find(iso_read_fn read_at, void *ctx, const char *path, unsigned *lba_out, unsigned *size_out)
{
    static unsigned char buf[ISO_SECTOR] __attribute__((aligned(64)));
    if (!read_at(ctx, 16, buf, ISO_SECTOR) || buf[0] != 1 || memcmp(buf + 1, "CD001", 5) != 0)
        return 0;

    unsigned lba = le32(buf + 156 + 2);
    unsigned size = le32(buf + 156 + 10);

    while (*path == '\\' || *path == '/') path++;

    for (;;) {
        unsigned n = strcspn(path, "\\/");
        unsigned found = 0;

        for (unsigned off = 0; off < size && !found; off += ISO_SECTOR) {
            if (!read_at(ctx, lba + off / ISO_SECTOR, buf, ISO_SECTOR))
                return 0;

            for (unsigned p = 0; p + 33 < ISO_SECTOR && buf[p] && !found; p += buf[p]) {
                unsigned nl = buf[p + 32];
                if ((nl == n || (nl > n && buf[p + 33 + n] == ';')) &&
                    !strncasecmp((char *)buf + p + 33, path, n)) {
                    lba = le32(buf + p + 2);
                    size = le32(buf + p + 10);
                    found = 1;
                }
            }
        }
        if (!found) return 0;
        if (!path[n]) break;
        path += n + 1;
    }

    *lba_out = lba;
    *size_out = size;
    return 1;
}

static int iso_cnf(iso_read_fn read_at, void *ctx, char *out, unsigned max_len)
{
    static unsigned char buf[ISO_SECTOR * 2] __attribute__((aligned(64)));
    unsigned lba, size;
    if (!iso_find(read_at, ctx, "SYSTEM.CNF", &lba, &size))
        return 0;

    if (size > max_len - 1) size = max_len - 1;
    if (size > sizeof(buf)) size = sizeof(buf);

    if (!read_at(ctx, lba, buf, size))
        return 0;

    memcpy(out, buf, size);
    out[size] = '\0';
    return 1;
}

static int cnf_boot(const char *cnf, int ps1, char *out_file, int max_len)
{
    const char *b = cnf;
    for (;; b += 4) {
        if (!(b = strstr(b, "BOOT"))) return 0;
        if ((b == cnf || b[-1] == '\n' || b[-1] == '\r') && (ps1 ? b[4] != '2' : b[4] == '2'))
            break;
    }

    if (!(b = strchr(b, '='))) return 0;
    for (b++; *b == ' ' || *b == '\t'; b++) {}

    int n = strcspn(b, "\r\n");
    while (n && isspace((unsigned char)b[n - 1])) n--;

    const char *f = b;
    for (int i = 0; i < n; i++) {
        if (b[i] == '\\' || b[i] == ':' || b[i] == '/')
            f = b + i + 1;
    }

    int m = 0;
    while (f + m < b + n && f[m] != ';' && m < max_len - 1 && m < 15)
        m++;

    if (m <= 0) return 0;
    memcpy(out_file, f, m);
    out_file[m] = '\0';
    return 1;
}

/* ─── Funções Públicas ────────────────────────────────────────────────────── */

int iso9660_extract_id(const char *iso_path, char *out_id, int max_len)
{
    if (!iso_path || !out_id || max_len < 4) return -1;
    out_id[0] = '\0';

    static char cnf[ISO_SECTOR * 2];
    int ok = 0;

    /* 1. Tenta via driver de hardware fileXio (64-bit lseek) */
    int fd = fileXioOpen(iso_path, FIO_O_RDONLY);
    if (fd >= 0) {
        if (iso_cnf(fx_read, &fd, cnf, sizeof(cnf))) {
            ok = cnf_boot(cnf, 0, out_id, max_len);
        }
        fileXioClose(fd);
    }

    /* 2. Fallback para stdio 64-bit fseeko (ex: host:/ ou emulador) */
    if (!ok) {
        FILE *fp = fopen(iso_path, "rb");
        if (fp) {
            if (iso_cnf(stdio_read, fp, cnf, sizeof(cnf))) {
                ok = cnf_boot(cnf, 0, out_id, max_len);
            }
            fclose(fp);
        }
    }

    if (ok) {
        log_info("iso9660: Serial extraido do SYSTEM.CNF: %s -> %s", iso_path, out_id);
        return 0;
    }

    return -1;
}

int iso9660_extract_vcd_id(const char *vcd_path, char *out_id, int max_len)
{
    if (!vcd_path || !out_id || max_len < 4) return -1;
    out_id[0] = '\0';

    static char cnf[ISO_SECTOR * 2];
    int ok = 0;

    int fd = fileXioOpen(vcd_path, FIO_O_RDONLY);
    if (fd >= 0) {
        if (iso_cnf(vcd_read, &fd, cnf, sizeof(cnf))) {
            ok = cnf_boot(cnf, 1, out_id, max_len);
        }
        fileXioClose(fd);
    }

    if (!ok) {
        FILE *fp = fopen(vcd_path, "rb");
        if (fp) {
            if (iso_cnf(stdio_vcd_read, fp, cnf, sizeof(cnf))) {
                ok = cnf_boot(cnf, 1, out_id, max_len);
            }
            fclose(fp);
        }
    }

    if (ok) {
        log_info("iso9660: Serial VCD PS1 extraido: %s -> %s", vcd_path, out_id);
        return 0;
    }

    return -1;
}

int iso9660_name_serial(const char *file, char *out_id, int max_len)
{
    if (!file || !out_id || max_len < 12) return 0;
    out_id[0] = '\0';

    int len = strlen(file);
    /* Formato OPL tradicional: SLUS_209.46.Title.iso */
    if (len >= 12 && file[4] == '_' && file[8] == '.' && file[11] == '.') {
        for (int i = 0; i < 11; i++) {
            if (i != 4 && i != 8 && !isalnum((unsigned char)file[i])) return 0;
        }
        snprintf(out_id, max_len, "%.11s", file);
        return 1;
    }
    /* Formato com traço: SLUS-20946.Title.iso */
    if (len >= 11 && file[4] == '-' && file[10] == '.') {
        for (int i = 0; i < 10; i++) {
            if (i != 4 && !isalnum((unsigned char)file[i])) return 0;
        }
        snprintf(out_id, max_len, "%.10s", file);
        return 1;
    }
    return 0;
}

void iso9660_serial_dash(const char *in, char *out, int max_len)
{
    if (!in || !out || max_len < 2) return;
    int j = 0;
    for (int i = 0; in[i] && j < max_len - 1; i++) {
        if (in[i] == '_') {
            out[j++] = '-';
        } else if (in[i] != '.') {
            out[j++] = in[i];
        }
    }
    out[j] = '\0';
}
