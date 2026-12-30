/* Confere a assinatura do update.txt (ECDSA P-256 sobre SHA-256). Separado de update.c porque o teste do PC
 * (tools/atualizacao) nao tem a wolfSSL. */
#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/ecc.h>
#include <wolfssl/wolfcrypt/sha256.h>

#include "net/update_key.h"

int upd_verify(const char *text, int len, const unsigned char *sig, int siglen)
{
    unsigned char h[32];
    ecc_key key;
    int ok = 0;
    if (len <= 0 || siglen <= 0 || siglen > 100) return 0;
    if (wc_Sha256Hash((const unsigned char *)text, len, h) != 0 || wc_ecc_init(&key) != 0) return 0;
    if (wc_ecc_import_x963(update_public_key, sizeof(update_public_key), &key) != 0 ||
        wc_ecc_verify_hash(sig, siglen, h, sizeof(h), &ok, &key) != 0)
        ok = 0;
    wc_ecc_free(&key);
    return ok == 1;
}
