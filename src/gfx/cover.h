#pragma once

#define COVER_W 256  // <serial>.c16 (256x368)
#define COVER_H 368
#define COVER_SW 184 // <serial>_s.c16 (184x264)
#define COVER_SH 264
#define COVER_HW 128 // grid tiles (128x184)
#define COVER_HH 184

// sq: capa quadrada (PS1 / apps)
#define COVER_TALL(sq, w, h) ((sq) ? (w) : (h))

/* Reduz uma capa de 16 bits pela media de todos os pontos (dw <= w e dh <= h), no tamanho exato da saida */
void cover_shrink(const unsigned short *src, int w, int h, unsigned short *dst, int dw, int dh);
void cover_half(const unsigned short *big, unsigned short *half, int sq);
int cover_from_image(const unsigned char *img, int n, unsigned short *big, unsigned short *small, int sq);
int cover_from_image_wh(const unsigned char *img, int n, unsigned short *big, int bw, int bh,
                        unsigned short *small, int sw, int sh);
unsigned char *cover_rgb(const unsigned char *data, int n, int *pw, int *ph);
