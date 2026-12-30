#pragma once
#include "tamtypes.h"
int fileXioOpen(const char *p, int f, int m); s64 fileXioLseek64(int fd, s64 o, int w);
int fileXioRead(int fd, void *b, int n); int fileXioWrite(int fd, const void *b, int n); int fileXioClose(int fd);
int fileXioRemove(const char *p); int fileXioRename(const char *a, const char *b); int fileXioMkdir(const char *p, int m);
int fileXioRmdir(const char *p);
