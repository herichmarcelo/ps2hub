#ifndef PS2L_HMS_FILE_H
#define PS2L_HMS_FILE_H

#include <stddef.h>

/* Arquivo de midia com leitura adiantada: uma tarefa propria enche 256 KB enquanto o player toca. Assim a rede e
 * o cartao nao param a tela, e pedidos de poucos bytes (o MPG lia de 1 em 1) nao viram um pedido de rede cada.
 * Serve para smb:, mass, mc, pfs e mmce (este em pedidos de 2 KB, com a trava do barramento). Um leitor por vez. */
typedef struct HmsFile HmsFile;

HmsFile *hms_file_open(const char *path);
void     hms_file_close(HmsFile *f);
long     hms_file_size(const HmsFile *f);
size_t   hms_file_read(HmsFile *f, void *dst, size_t len); /* menos que len: acabou ou falhou */
int      hms_file_getc(HmsFile *f);
int      hms_file_seek(HmsFile *f, long offset, int whence);
long     hms_file_tell(const HmsFile *f);
int      hms_file_ready(const HmsFile *f);  /* 0: ler agora pararia a tela a espera do dispositivo */
int      hms_file_failed(const HmsFile *f); /* 1: a leitura parou por erro, nao por fim de arquivo */

#endif
