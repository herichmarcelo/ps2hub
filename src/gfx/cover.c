// JPEG / PNG cover -> 16-bit RGB555 PS2 textures
// Conversão direta de alta velocidade em ponto fixo com matriz de Bayer (zero floats, zero estouro de RAM)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <jpeglib.h>
#include <png.h>
#include "gfx/gfx.h"
#include "gfx/cover.h"
#include "util/log.h"

static const unsigned char s_bayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 }
};

/* Reducao pela media da area. Ate a 1.0.91-teste de 2026-12-29 so se liam 4 pontos vizinhos por ponto de saida:
 * de 512 para 184 a maior parte da imagem era pulada, e letras e linhas finas saiam quebradas.
 * acc[] recebe a soma ponderada de uma linha de saida; a soma dos pesos e xs * ys (passos em 1/256). */
#define AREA_MAX_W 512
static unsigned area_x(int x, int xs, int sw, int *first, int *last)
{
    int a = x * xs, b = a + xs - 1;
    *first = a >> 8;
    *last = b >> 8;
    if (*last >= sw) *last = sw - 1;
    return (unsigned)a;
}

static int area_to_rgb555(const unsigned char *src, int sw, int sh, unsigned short *dst, int dw, int dh)
{
    int xs = (sw << 8) / dw, ys = (sh << 8) / dh;
    if (xs < 256 || ys < 256 || xs > 2048 || ys > 2048 || dw > AREA_MAX_W) return 0;
    unsigned *acc = malloc((size_t)dw * 3 * sizeof(unsigned));
    if (!acc) return 0;
    unsigned area = (unsigned)xs * (unsigned)ys;
    for (int y = 0; y < dh; y++) {
        int ya = y * ys, yb = ya + ys;
        memset(acc, 0, (size_t)dw * 3 * sizeof(unsigned));
        for (int r = ya >> 8; r < sh && (r << 8) < yb; r++) {
            int t = r << 8, wy = (yb < t + 256 ? yb : t + 256) - (ya > t ? ya : t);
            const unsigned char *row = src + r * sw * 3;
            for (int x = 0; x < dw; x++) {
                int c0, c1, xa = (int)area_x(x, xs, sw, &c0, &c1), xb = xa + xs;
                unsigned s0 = 0, s1 = 0, s2 = 0;
                for (int c = c0; c <= c1; c++) {
                    int l = c << 8;
                    unsigned wx = (unsigned)((xb < l + 256 ? xb : l + 256) - (xa > l ? xa : l));
                    s0 += row[c * 3] * wx; s1 += row[c * 3 + 1] * wx; s2 += row[c * 3 + 2] * wx;
                }
                acc[x * 3] += s0 * wy; acc[x * 3 + 1] += s1 * wy; acc[x * 3 + 2] += s2 * wy;
            }
        }
        for (int x = 0; x < dw; x++) {
            int d = ((int)s_bayer4[y & 3][x & 3] - 8) >> 1, v[3];
            for (int c = 0; c < 3; c++) {
                int k = (int)((acc[x * 3 + c] + area / 2) / area) + d;
                v[c] = (k < 0 ? 0 : k > 255 ? 255 : k) >> 3;
            }
            dst[y * dw + x] = 0x8000 | v[2] << 10 | v[1] << 5 | v[0];
        }
    }
    free(acc);
    return 1;
}

void cover_shrink(const unsigned short *src, int w, int h, unsigned short *dst, int dw, int dh)
{
    int xs = (w << 8) / dw, ys = (h << 8) / dh;
    unsigned area = (unsigned)xs * (unsigned)ys;
    for (int y = 0; y < dh; y++)
        for (int x = 0; x < dw; x++) {
            int c0, c1, xa = (int)area_x(x, xs, w, &c0, &c1), xb = xa + xs, ya = y * ys, yb = ya + ys;
            unsigned sr = 0, sg = 0, sb = 0;
            for (int r = ya >> 8; r < h && (r << 8) < yb; r++) {
                int t = r << 8;
                unsigned wy = (unsigned)((yb < t + 256 ? yb : t + 256) - (ya > t ? ya : t));
                const unsigned short *row = src + r * w;
                for (int c = c0; c <= c1; c++) {
                    int l = c << 8;
                    unsigned wt = wy * (unsigned)((xb < l + 256 ? xb : l + 256) - (xa > l ? xa : l)), p = row[c];
                    sr += (p & 31) * wt; sg += (p >> 5 & 31) * wt; sb += (p >> 10 & 31) * wt;
                }
            }
            /* 1/16 de nivel + matriz 4x4: a media nao muda e os degrade nao formam faixas */
            unsigned d = s_bayer4[y & 3][x & 3], a16 = area / 16;
            sr = (sr / a16 + d) >> 4; sg = (sg / a16 + d) >> 4; sb = (sb / a16 + d) >> 4;
            if (sr > 31) sr = 31;
            if (sg > 31) sg = 31;
            if (sb > 31) sb = 31;
            dst[y * dw + x] = (unsigned short)(0x8000 | sb << 10 | sg << 5 | sr);
        }
}

static void resample_to_rgb555(const unsigned char *src, int sw, int sh,
                               unsigned short *dst, int dw, int dh)
{
    if (!src || !dst || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    if (area_to_rgb555(src, sw, sh, dst, dw, dh)) return;

    int x_step = (sw << 16) / dw;
    int y_step = (sh << 16) / dh;

    for (int y = 0; y < dh; y++) {
        int y_fp = y * y_step;
        int y0 = y_fp >> 16;
        int y1 = (y0 + 1 < sh) ? y0 + 1 : y0;
        int y_frac = (y_fp >> 8) & 0xFF; // 0..255
        int y_inv = 256 - y_frac;

        const unsigned char *row0 = src + y0 * sw * 3;
        const unsigned char *row1 = src + y1 * sw * 3;
        unsigned short *dst_row = dst + y * dw;

        for (int x = 0; x < dw; x++) {
            int x_fp = x * x_step;
            int x0 = x_fp >> 16;
            int x1 = (x0 + 1 < sw) ? x0 + 1 : x0;
            int x_frac = (x_fp >> 8) & 0xFF; // 0..255
            int x_inv = 256 - x_frac;

            int w00 = (x_inv * y_inv) >> 8;
            int w10 = (x_frac * y_inv) >> 8;
            int w01 = (x_inv * y_frac) >> 8;
            int w11 = (x_frac * y_frac) >> 8;

            const unsigned char *p00 = row0 + x0 * 3;
            const unsigned char *p10 = row0 + x1 * 3;
            const unsigned char *p01 = row1 + x0 * 3;
            const unsigned char *p11 = row1 + x1 * 3;

            int r = (p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 128) >> 8;
            int g = (p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 128) >> 8;
            int b = (p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 128) >> 8;

            /* Bayer 4x4 dither para eliminar banding de cores no GS do PS2 (RGB555) */
            int dither = (int)s_bayer4[y & 3][x & 3] - 8;
            r += (dither >> 1);
            g += (dither >> 1);
            b += (dither >> 1);

            if (r < 0) r = 0; else if (r > 255) r = 255;
            if (g < 0) g = 0; else if (g > 255) g = 255;
            if (b < 0) b = 0; else if (b > 255) b = 255;

            /* GS PSM_16 / CT16: Red nos bits 0..4, Green nos bits 5..9, Blue nos bits 10..14 */
            dst_row[x] = 0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3);
        }
    }
}

void cover_half(const unsigned short *big, unsigned short *half, int sq)
{
    int tw = COVER_HW;
    int th = COVER_TALL(sq, COVER_HW, COVER_HH);
    int bw = COVER_W;
    for (int y = 0; y < th; y++) {
        for (int x = 0; x < tw; x++) {
            int sx = x * 2;
            int sy = y * 2;
            unsigned short p00 = big[sy * bw + sx];
            unsigned short p10 = big[sy * bw + sx + 1];
            unsigned short p01 = big[(sy + 1) * bw + sx];
            unsigned short p11 = big[(sy + 1) * bw + sx + 1];
            int r = ((p00 & 31) + (p10 & 31) + (p01 & 31) + (p11 & 31) + 2) >> 2;
            int g = ((p00 >> 5 & 31) + (p10 >> 5 & 31) + (p01 >> 5 & 31) + (p11 >> 5 & 31) + 2) >> 2;
            int b = ((p00 >> 10 & 31) + (p10 >> 10 & 31) + (p01 >> 10 & 31) + (p11 >> 10 & 31) + 2) >> 2;
            half[y * tw + x] = 0x8000 | (b << 10) | (g << 5) | r;
        }
    }
}

struct jerr { struct jpeg_error_mgr mgr; jmp_buf jmp; };
static void jpeg_fail(j_common_ptr c) { longjmp(((struct jerr *)c->err)->jmp, 1); }

static int from_rgb(unsigned char *rgb, int w, int h, unsigned short *big, unsigned short *small, int sq)
{
    if (!rgb || w <= 0 || h <= 0) {
        if (rgb) free(rgb);
        return 0;
    }

    if (big) {
        int tw = COVER_W;
        int th = COVER_TALL(sq, COVER_W, COVER_H);
        resample_to_rgb555(rgb, w, h, big, tw, th);
    }
    if (small) {
        int tw = COVER_SW;
        int th = COVER_TALL(sq, COVER_SW, COVER_SH);
        resample_to_rgb555(rgb, w, h, small, tw, th);
    }

    free(rgb);
    return (big != NULL || small != NULL);
}

unsigned char *cover_rgb(const unsigned char *data, int n, int *pw, int *ph)
{
    if (!data || n < 16) return NULL;

    /* 1. Detecção e Leitura de PNG via libpng */
    if (n > 8 && !png_sig_cmp(data, 0, 8)) {
        png_image img;
        memset(&img, 0, sizeof(img));
        img.version = PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_memory(&img, data, n)) return NULL;
        img.format = PNG_FORMAT_RGB;
        int w = img.width, h = img.height;
        png_color bg = {0x06, 0x07, 0x0A};
        if (w < 16 || h < 16 || w > 2048 || h > 2048) {
            png_image_free(&img);
            return NULL;
        }
        size_t sz = PNG_IMAGE_SIZE(img);
        unsigned char *rgb = malloc(sz);
        if (!rgb) {
            log_warn("cover_rgb: Memoria insuficiente (%u bytes) para PNG %dx%d", (unsigned)sz, w, h);
            png_image_free(&img);
            return NULL;
        }
        if (!png_image_finish_read(&img, &bg, rgb, 0, NULL)) {
            log_warn("cover_rgb: Falha ao decodificar pixels PNG");
            png_image_free(&img);
            free(rgb);
            return NULL;
        }
        if (pw) *pw = w;
        if (ph) *ph = h;
        return rgb;
    }

    /* 2. Decodificação de JPEG via libjpeg */
    struct jpeg_decompress_struct d;
    struct jerr err;
    unsigned char *volatile rgb = NULL;
    d.err = jpeg_std_error(&err.mgr);
    err.mgr.error_exit = jpeg_fail;
    jpeg_create_decompress(&d);
    if (setjmp(err.jmp)) {
        jpeg_destroy_decompress(&d);
        if (rgb) free(rgb);
        return NULL;
    }

    jpeg_mem_src(&d, (unsigned char *)data, n);
    jpeg_read_header(&d, TRUE);

    /* Otimização de heap no PS2: imagens muito grandes têm escala reduzida na própria libjpeg */
    if (d.image_width > 1024 || d.image_height > 1024) {
        d.scale_num = 1;
        d.scale_denom = 2;
    }

    d.out_color_space = JCS_RGB;
    jpeg_start_decompress(&d);

    int w = d.output_width, h = d.output_height;
    if (pw) *pw = w;
    if (ph) *ph = h;

    if (w < 16 || h < 16 || w > 2048 || h > 2048) {
        jpeg_destroy_decompress(&d);
        return NULL;
    }

    rgb = malloc(w * h * 3);
    if (!rgb) {
        log_warn("cover_rgb: Memoria insuficiente (%d bytes) para JPEG %dx%d", w * h * 3, w, h);
        jpeg_destroy_decompress(&d);
        return NULL;
    }

    while ((int)d.output_scanline < h) {
        unsigned char *row = rgb + d.output_scanline * w * 3;
        jpeg_read_scanlines(&d, &row, 1);
    }
    jpeg_finish_decompress(&d);
    jpeg_destroy_decompress(&d);
    return rgb;
}

/* Como cover_from_image, mas com o tamanho escolhido por quem chama (capas de emulador: SNES deitado) */
int cover_from_image_wh(const unsigned char *img, int n, unsigned short *big, int bw, int bh,
                        unsigned short *small, int sw, int sh)
{
    int w = 0, h = 0;
    unsigned char *rgb = cover_rgb(img, n, &w, &h);
    if (!rgb) return 0;
    if (big) resample_to_rgb555(rgb, w, h, big, bw, bh);
    if (small) resample_to_rgb555(rgb, w, h, small, sw, sh);
    free(rgb);
    return (big != NULL || small != NULL);
}

int cover_from_image(const unsigned char *img, int n, unsigned short *big, unsigned short *small, int sq)
{
    int w = 0, h = 0;
    unsigned char *rgb = cover_rgb(img, n, &w, &h);
    if (!rgb) return 0;
    return from_rgb(rgb, w, h, big, small, sq);
}
