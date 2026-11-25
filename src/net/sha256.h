#ifndef PS2L_SHA256_H
#define PS2L_SHA256_H

#include <tamtypes.h>
#include <stddef.h>

#define SHA256_BLOCK_SIZE 32
#define SHA256_HEX_LEN 65

typedef struct {
    u8 data[64];
    u32 datalen;
    u64 bitlen;
    u32 state[8];
} SHA256_CTX;

void sha256_init(SHA256_CTX *ctx);
void sha256_update(SHA256_CTX *ctx, const u8 *data, size_t len);
void sha256_final(SHA256_CTX *ctx, u8 hash[SHA256_BLOCK_SIZE]);

/* Calcula SHA-256 de um buffer e grava como string hexadecimal minúscula (64 caracteres + '\0') */
void sha256_buffer(const void *data, size_t len, char *out_hex);

/* Calcula SHA-256 de um arquivo físico no armazenamento */
int sha256_file(const char *path, char *out_hex);

#endif
