/* Teste em Linux: as funcoes do fileXio que o ra_client.c e o iso9660.c usam (fileXioOpen e variadico no ps2sdk) */
#pragma once
#include "tamtypes.h"
int fileXioOpen(const char *p, int f, ...);
s64 fileXioLseek64(int fd, s64 o, int w);
int fileXioLseek(int fd, int o, int w);
int fileXioRead(int fd, void *b, int n);
int fileXioClose(int fd);
