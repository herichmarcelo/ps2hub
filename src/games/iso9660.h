#ifndef PS2L_ISO9660_H
#define PS2L_ISO9660_H

#include <tamtypes.h>

typedef int (*iso_read_fn)(void *ctx, unsigned lba, void *buf, unsigned n);

/* Lê o arquivo ISO através de uma função de leitura de setores e extrai o ID a partir do SYSTEM.CNF.
   ps1=0 para PS2 (BOOT2), ps1=1 para PS1 (BOOT).
   Retorna 0 em caso de sucesso, ou -1 em caso de falha. */
int iso9660_extract_from_reader(iso_read_fn read_at, void *ctx, int ps1, char *out_id, int max_len);

/* Lê o arquivo ISO e extrai o ID do jogo a partir do SYSTEM.CNF (ex: "SLUS_200.62").
   Retorna 0 em caso de sucesso, ou -1 em caso de falha. */
int iso9660_extract_id(const char *iso_path, char *out_id, int max_len);

/* Lê o arquivo VCD (POPStarter) e extrai o ID do jogo PS1 a partir do SYSTEM.CNF.
   Retorna 0 em caso de sucesso, ou -1 em caso de falha. */
int iso9660_extract_vcd_id(const char *vcd_path, char *out_id, int max_len);

/* Extrai serial do nome do arquivo no padrão OPL (ex: "SLUS_209.46.God of War.iso" -> "SLUS_209.46").
   Retorna 1 se encontrado, 0 caso contrário. */
int iso9660_name_serial(const char *filename, char *out_id, int max_len);

/* Converte serial OPL para formato com traço (ex: "SLUS_209.46" -> "SLUS-20946"). */
void iso9660_serial_dash(const char *in, char *out, int max_len);

/* Conquistas (rcheevos rc_hash_ps2): executavel do BOOT2 com o caminho como esta no SYSTEM.CNF, sem "cdrom0:" e
 * sem as barras do inicio, ate ';' ou espaco (ex.: "SLUS_209.46" ou "DATA\MAIN.ELF"). Tambem o LBA e o tamanho.
 * 1 = achado. Le no maximo os primeiros 2047 bytes do SYSTEM.CNF, como o rcheevos. */
int iso9660_boot2_exe(iso_read_fn read_at, void *ctx, char *name, int name_len, unsigned *lba, unsigned *size);
/* O mesmo para PS1 (ps1=1: BOOT e "cdrom:", rcheevos rc_hash_psx) ou PS2 (ps1=0). */
int iso9660_boot_exe(iso_read_fn read_at, void *ctx, int ps1, char *name, int name_len, unsigned *lba, unsigned *size);
/* Acha um arquivo na raiz ou numa pasta (caminho com '\\'). 1 = achado. */
int iso9660_find(iso_read_fn read_at, void *ctx, const char *path, unsigned *lba, unsigned *size);

#endif /* PS2L_ISO9660_H */
