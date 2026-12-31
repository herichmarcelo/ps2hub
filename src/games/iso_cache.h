#ifndef PS2L_ISO_CACHE_H
#define PS2L_ISO_CACHE_H

#include <tamtypes.h>

/* 1 se a ISO (mesmo nome, tamanho e data) ja foi lida antes; id recebe o codigo do jogo. */
int iso_cache_get(const char *filename, u64 size, u32 mtime, char *id, int max_len);
/* Guarda o codigo lido de dentro da ISO. Codigo vazio nao e guardado: a ISO e lida de novo no proximo boot. */
void iso_cache_put(const char *filename, u64 size, u32 mtime, const char *id);
/* Grava o arquivo, so se algo mudou. Chamar no fim de cada varredura. */
void iso_cache_flush(void);

#endif
