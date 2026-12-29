/* Teste em Linux: wc_Md5 do wolfSSL -> md5 do rcheevos (o mesmo que o rc_hash usa) */
#pragma once
#include <rhash/md5.h> /* rcheevos src/rhash/md5.h */
typedef md5_state_t wc_Md5;
typedef unsigned char byte;
#define wc_InitMd5(m)        md5_init(m)
#define wc_Md5Update(m, d, n) md5_append((m), (d), (int)(n))
#define wc_Md5Final(m, o)    md5_finish((m), (o))
