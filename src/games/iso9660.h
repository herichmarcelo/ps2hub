#ifndef PS2L_ISO9660_H
#define PS2L_ISO9660_H

#include <tamtypes.h>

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

#endif /* PS2L_ISO9660_H */
