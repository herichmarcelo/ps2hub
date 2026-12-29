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
    s64 off = (s64)lba * ISO_SECTOR;
    if (fileXioLseek64(fd, off, FIO_SEEK_SET) < 0) {
        if (off > 0x7FFFFFFF || fileXioLseek(fd, (int)off, SEEK_SET) < 0)
            return 0;
    }
    return (fileXioRead(fd, buf, n) == (int)n);
}

static int vcd_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
    int fd = *(int *)ctx;
    for (unsigned k = 0; k * ISO_SECTOR < n; k++) {
        unsigned part = (n - k * ISO_SECTOR < ISO_SECTOR) ? (n - k * ISO_SECTOR) : ISO_SECTOR;
        s64 off = 0x100000 + (s64)(lba + k) * 2352 + 24;
        if (fileXioLseek64(fd, off, FIO_SEEK_SET) < 0) {
            if (off > 0x7FFFFFFF || fileXioLseek(fd, (int)off, SEEK_SET) < 0)
                return 0;
        }
        if (fileXioRead(fd, (u8 *)buf + k * ISO_SECTOR, part) != (int)part) {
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
    if (!cnf || !out_file || max_len < 4) return 0;
    out_file[0] = '\0';

    const char *target = ps1 ? "BOOT" : "BOOT2";
    int tlen = strlen(target);
    const char *p = cnf;

    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;

        if (strncasecmp(p, target, tlen) == 0) {
            const char *q = p + tlen;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '=') {
                q++;
                while (*q == ' ' || *q == '\t') q++;

                int n = strcspn(q, "\r\n");
                while (n > 0 && isspace((unsigned char)q[n - 1])) n--;

                const char *f = q;
                for (int i = 0; i < n; i++) {
                    if (q[i] == '\\' || q[i] == ':' || q[i] == '/')
                        f = q + i + 1;
                }

                int m = 0;
                while (f + m < q + n && f[m] != ';' && m < max_len - 1 && m < 15)
                    m++;

                if (m > 0) {
                    memcpy(out_file, f, m);
                    out_file[m] = '\0';
                    return 1;
                }
            }
        }

        const char *nl = strchr(p, '\n');
        if (nl) {
            p = nl + 1;
        } else {
            break;
        }
    }
    return 0;
}

/* ─── Funções Públicas ────────────────────────────────────────────────────── */

int iso9660_boot2_exe(iso_read_fn read_at, void *ctx, char *name, int name_len, unsigned *lba, unsigned *size)
{
    return iso9660_boot_exe(read_at, ctx, 0, name, name_len, lba, size);
}

/* PS2: chave BOOT2 e prefixo "cdrom0:" (rcheevos rc_hash_ps2). PS1: chave BOOT e prefixo "cdrom:" (rc_hash_psx,
 * hash_disc.c:942). "BOOT" nao pega a linha "BOOT2": depois da chave so pode vir espaco ou '=', como no rcheevos. */
int iso9660_boot_exe(iso_read_fn read_at, void *ctx, int ps1, char *name, int name_len, unsigned *lba, unsigned *size)
{
    static char cnf[2048];
    const char *key = ps1 ? "BOOT" : "BOOT2", *prefix = ps1 ? "cdrom:" : "cdrom0:";
    int klen = (int)strlen(key), plen = (int)strlen(prefix);
    if (!read_at || !name || name_len < 2 || !iso_cnf(read_at, ctx, cnf, sizeof(cnf)))
        return 0;
    for (const char *p = cnf; *p;) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (strncasecmp(p, key, klen) == 0) {
            const char *q = p + klen;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '=') {
                q++;
                while (*q == ' ' || *q == '\t') q++;
                if (strncmp(q, prefix, plen) == 0) q += plen; /* so o prefixo exato, como o rcheevos */
                while (*q == '\\') q++;
                int m = 0;
                while (q[m] && !isspace((unsigned char)q[m]) && q[m] != ';' && m < name_len - 1) m++;
                memcpy(name, q, m);
                name[m] = '\0';
                return m > 0 && iso_find(read_at, ctx, name, lba, size);
            }
        }
        const char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    return 0;
}

int iso9660_extract_from_reader(iso_read_fn read_at, void *ctx, int ps1, char *out_id, int max_len)
{
    if (!read_at || !out_id || max_len < 4) return -1;
    out_id[0] = '\0';

    static char cnf[ISO_SECTOR * 2];
    if (iso_cnf(read_at, ctx, cnf, sizeof(cnf))) {
        if (cnf_boot(cnf, ps1, out_id, max_len)) {
            return 0;
        }
    }
    return -1;
}

int iso9660_extract_id(const char *iso_path, char *out_id, int max_len)
{
    if (!iso_path || !out_id || max_len < 4) return -1;
    out_id[0] = '\0';

    int ok = 0;

    /* 1. Tenta via driver de hardware fileXio (64-bit lseek) */
    int fd = fileXioOpen(iso_path, FIO_O_RDONLY);
    if (fd >= 0) {
        ok = (iso9660_extract_from_reader(fx_read, &fd, 0, out_id, max_len) == 0);
        fileXioClose(fd);
    }

    /* 2. Fallback para stdio 64-bit fseeko (ex: host:/ ou emulador) */
    if (!ok) {
        FILE *fp = fopen(iso_path, "rb");
        if (fp) {
            ok = (iso9660_extract_from_reader(stdio_read, fp, 0, out_id, max_len) == 0);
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

    int ok = 0;

    int fd = fileXioOpen(vcd_path, FIO_O_RDONLY);
    if (fd >= 0) {
        ok = (iso9660_extract_from_reader(vcd_read, &fd, 1, out_id, max_len) == 0);
        fileXioClose(fd);
    }

    if (!ok) {
        FILE *fp = fopen(vcd_path, "rb");
        if (fp) {
            ok = (iso9660_extract_from_reader(stdio_vcd_read, fp, 1, out_id, max_len) == 0);
            fclose(fp);
        }
    }

    if (ok) {
        log_info("iso9660: Serial VCD PS1 extraido: %s -> %s", vcd_path, out_id);
        return 0;
    }

    return -1;
}

int iso9660_find(iso_read_fn read_at, void *ctx, const char *path, unsigned *lba, unsigned *size)
{
    return iso_find(read_at, ctx, path, lba, size);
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
