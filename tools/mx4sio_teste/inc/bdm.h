#pragma once
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
struct block_device {
    void *priv; char *name; uint32_t devNr, parNr; uint8_t parId; uint32_t sectorSize; uint64_t sectorOffset, sectorCount;
    int (*read)(struct block_device *, uint64_t, void *, uint16_t);
    int (*write)(struct block_device *, uint64_t, const void *, uint16_t);
    void (*flush)(struct block_device *); int (*stop)(struct block_device *); char *path;
};
/* registradores do PS2: o driver nao os toca direto nestas funcoes */
#define _sw(v, a) ((void)(v))
#define _sh(v, a) ((void)(v))
#define _sb(v, a) ((void)(v))
#define _lw(a) 0
#define _lh(a) 0
#define _lb(a) 0
