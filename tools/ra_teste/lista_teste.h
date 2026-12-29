/* Lista de enderecos do teste: a mesma no cliente falso e na conferencia do ra.wl. 300 enderecos (1216 bytes, dois
 * pedacos de 896), depois uma cauda RAN2 com 2 cadeias e o RAH1 com o hash (xeRAbora protocol/PROTOCOL.md). */
#pragma once
#include <string.h>
#define LT_COUNT 300
static int lt_build(unsigned char *o, const char *hash, int *direct)
{
    unsigned h[4] = { 0x4C574152, 1, LT_COUNT, 0 }, e;
    int n = 16;
    for (unsigned i = 0; i < LT_COUNT; i++) {
        unsigned s = (i % 3 == 0) ? 1 : (i % 3 == 1) ? 2 : 4;
        e = (s << 28) | (0x100000 + i * 8);
        memcpy(o + n, &e, 4);
        n += 4;
        h[3] += s;
    }
    memcpy(o, h, 16);
    *direct = n;
    unsigned tail[2 + 2 * 3] = { 0x324E4152, 2, 5, 0, 0x10, 0x8000001, 0, 0 }; /* "RAN2", 2 nos de 3 palavras */
    memcpy(o + n, tail, sizeof(tail));
    n += sizeof(tail);
    unsigned rah = 0x31484152; /* "RAH1" */
    memcpy(o + n, &rah, 4);
    memcpy(o + n + 4, hash, 32);
    return n + 36;
}
