// Render engine. Specs: openspec/specs/render-engine, cover-art; changes/phase-4-orbit-style. Mode: docs/phase0-results.md.
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <osd_config.h>
#include "gfx.h"
#include "ui_data.h"
#include "hub_icons_data.h"
#include "sly_hub_icons_data.h"
#include "theme.h"
#include "util/log.h"
#ifndef SELFTEST
#include <math.h>
#endif

// ---- VRAM pool: free words [vram_lo, vram_hi). Textures grow up page-aligned (2048 words, ps2tek:110),
// CLUTs grow down block-aligned (64 words) so they do not cost a page each. ----
static int vram_lo, vram_hi;

static int vram_alloc(int words, int clut)
{
	int a = clut ? (vram_hi - words) & ~63 : (vram_lo + 2047) & ~2047;
	if (clut ? a < vram_lo : a + words > vram_hi) return -1;
	if (clut) vram_hi = a; else vram_lo = a + words;
	return a;
}

// ---- text: UTF-8 -> glyph index (ASCII 32-126 = 0..94, font_extras = 95..), -1 = not in the fonts. A font that
// did not bake an extra letter (only ui has them all, tools/font.py) gets its ASCII base instead: è -> e, œ -> o ----
extern const unsigned short font_extras[GFX_EXTRAS];
extern const unsigned char font_fallback[GFX_EXTRAS];
static int tracking;

static int next_glyph(const gfx_font *f, const char **ps)
{
	const unsigned char *s = (const unsigned char *)*ps;
	if (*s < 0x80) { *ps += 1; return *s >= 32 && *s < 127 ? *s - 32 : -1; }
	if ((*s & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
		unsigned cp = (s[0] & 0x1F) << 6 | (s[1] & 0x3F);
		*ps += 2;
		for (int i = 0; i < GFX_EXTRAS; i++)
			if (font_extras[i] == cp) return f->g[95 + i].adv ? 95 + i : font_fallback[i] - 32;
		return -1;
	}
	int g = -1;
	if (*s == 0xE2 && s[1] == 0x80) switch (s[2]) { // typographic signs are not in the fonts: the plain one instead
	case 0x93: case 0x94: g = '-' - 32; break;  // en dash, em dash
	case 0x98: case 0x99: g = '\'' - 32; break; // single quotes
	case 0x9C: case 0x9D: g = '"' - 32; break;  // double quotes
	case 0xA2: g = '|' - 32; break;             // bullet
	case 0xA6: g = '.' - 32; break;             // ellipsis
	}
	// Skip the whole sequence. Walk with s, not with *ps seen through an unsigned char **: the compiler took the two
	// pointer types as unrelated, kept the first address and never left the loop. Up to 1.0.87 a bullet or a long dash
	// on the screen froze the HUB (docs/sources.md, "Travamentos observados").
	do s++; while ((*s & 0xC0) == 0x80);
	*ps = (const char *)s;
	return g;
}

static int out_w = GFX_W;
static int out_h = GFX_H;

/* Area visivel ajustavel (Configuracoes -> Ajustar Tela): TVs e conversores cortam as bordas
 * (overscan) e deslocam a imagem. A interface e desenhada num retangulo view_w x view_h dentro
 * do quadro out_w x out_h, deslocado por (view_x, view_y); fora dele fica preto.
 * Ajuste guardado por modo de video: tamanho em % (GFX_ADJ_MIN_PCT..100) e posicao em pixels. */
static int view_x = 0, view_y = 0, view_w = GFX_W, view_h = GFX_H;
static signed short s_adj_x[GFX_VIDEO_MODE_COUNT], s_adj_y[GFX_VIDEO_MODE_COUNT];
static unsigned char s_adj_pct[GFX_VIDEO_MODE_COUNT];
static int cur_video_mode_for_view(void);

/* 720p (modo 0): o HUB escreve o registro DISPLAY, entao a posicao e ajustada no proprio sinal de video
 * (DX/DY, como a calibracao do modetest do NULD, feita num SCPH-75001 + adaptador HDMI). Cada console e
 * adaptador desloca a imagem de um jeito; mover no sinal nao perde resolucao. Nos outros modos a posicao
 * move a area desenhada dentro do quadro. */
#define HWPOS_MAX_X 240
#define HWPOS_MAX_Y 60
static int hw_position_mode(int m) { return m == 0; }

/* Menu inteiro em 480p (modo 2): as telas sao montadas em 960x540 pontos, a arrumacao do 1080i e a proporcao do 720p,
 * e desenhadas nos 720x480 pixels da saida. Em 720x480 pontos a tela tem so 37% da area do 720p: abas, paineis e
 * opcoes ficavam de fora. As letras tem um atlas proprio no tamanho de saida (tools/font_480p.py): encolher a letra
 * do 720p deu 4,5 pixels de largura e ficou ilegivel (1.0.66 a 1.0.70).
 * Nos outros modos, ou com "Letra grande", um ponto continua sendo um pixel e nada muda. */
#define MENU480_MODE 2
#define MENU480_W 960
#define MENU480_H 540
static int s_menu480 = 1;                  /* escolha do usuario (Configuracoes) */
static int cv_on = 0;                      /* 1 = o modo atual usa os 960x540 pontos */
static int log_w = GFX_W, log_h = GFX_H;   /* area visivel em pontos: gfx_w() e gfx_h() */

static int fdiv(int a, int b) { int r = a / b; return r - (a % b < 0); } /* arredonda para baixo tambem nos negativos */
/* ponto -> pixel, para posicoes inteiras (arredonda) e em 1/16 (so o modo 480p tem escala: 3/4 e 8/9) */
static int pix_x(int x) { return cv_on ? fdiv(x * 3 + 2, 4) : x; }
static int pix_y(int y) { return cv_on ? fdiv(y * 16 + 9, 18) : y; }
static int pix_x16(int x16) { return cv_on ? fdiv(x16 * 3, 4) : x16; }
static int pix_y16(int y16) { return cv_on ? fdiv(y16 * 8, 9) : y16; }

static void apply_view(void)
{
	int m = cur_video_mode_for_view();
	int hw = hw_position_mode(m);
	int pct = s_adj_pct[m] ? s_adj_pct[m] : 100;
	if (pct < GFX_ADJ_MIN_PCT) pct = GFX_ADJ_MIN_PCT;
	if (pct > 100) pct = 100;
	view_w = (out_w * pct / 100) & ~1;
	view_h = (out_h * pct / 100) & ~1;
	int free_x = out_w - view_w, free_y = out_h - view_h;
	view_x = free_x / 2 + (hw ? 0 : s_adj_x[m]);
	view_y = free_y / 2 + (hw ? 0 : s_adj_y[m]);
	view_x = view_x < 0 ? 0 : view_x > free_x ? free_x : view_x;
	view_y = view_y < 0 ? 0 : view_y > free_y ? free_y : view_y;
	cv_on = (m == MENU480_MODE && s_menu480);
	log_w = cv_on ? view_w * MENU480_W / out_w : view_w;
	log_h = cv_on ? view_h * MENU480_H / out_h : view_h;
}

static int is_sd_font_mode(void)
{
	return (out_w < 900 && out_h < 600);
}

extern const gfx_font gfx_font_title_sd, gfx_font_ui_sd, gfx_font_mono_sd, gfx_font_logo_sd;
extern const gfx_font gfx_font_title_480p, gfx_font_ui_480p, gfx_font_mono_480p;

static const gfx_font *active_font_for(const gfx_font *f)
{
	if (!f) return f;
	if (cv_on) {
		if (f == &gfx_font_title || f == &gfx_font_logo) return &gfx_font_title_480p;
		if (f == &gfx_font_ui)    return &gfx_font_ui_480p;
		if (f == &gfx_font_mono)  return &gfx_font_mono_480p;
		return f;
	}
	if (!is_sd_font_mode()) return f;
	if (f == &gfx_font_title) return &gfx_font_title_sd;
	if (f == &gfx_font_ui)    return &gfx_font_ui_sd;
	if (f == &gfx_font_mono)  return &gfx_font_mono_sd;
	if (f == &gfx_font_logo)  return &gfx_font_logo_sd;
	return f;
}

/* gfx_tracking() e pedido em pontos; as letras andam em pixels */
static int tracking_px(void) { return cv_on ? (tracking * 3 + 2) / 4 : tracking; }

int gfx_text_width(const gfx_font *f, const char *s)
{
	const gfx_font *af = active_font_for(f);
	int w = 0, tr = tracking_px();
	while (*s && *s != '\n') {
		int g = next_glyph(af, &s);
		if (g >= 0) w += af->g[g].adv + tr;
	}
	if (w <= 0) return 0;
	w -= tr;
	return cv_on ? (w * 4 + 2) / 3 : w; /* em pontos, para cima: alinhar a direita nao passa da borda */
}

int gfx_text_fit(const gfx_font *f, const char *s, int max_w)
{
	const gfx_font *af = active_font_for(f);
	int w = 0, tr = tracking_px(), max = cv_on ? max_w * 3 / 4 : max_w;
	const char *p = s;
	while (*p && *p != '\n') {
		const char *next = p;
		int g = next_glyph(af, &next);
		if (g >= 0) {
			if (w + af->g[g].adv > max) break;
			w += af->g[g].adv + tr;
		}
		p = next;
	}
	return p - s;
}

int gfx_text_height(const gfx_font *f)
{
	int h = active_font_for(f)->line_h;
	return cv_on ? (h * 9 + 7) / 8 : h;
}

int gfx_text_mid(const gfx_font *f)
{
	const gfx_glyph *h = &active_font_for(f)->g['H' - 32];
	int m = h->yo * 2 + h->h; // dobro, para nao perder o meio pixel
	return cv_on ? (m * 9 + 8) / 16 - 1 : (m + 1) / 2;
}

// ---- Floyd-Steinberg straight to the CT16 levels k*8 (the GS truncates 8 -> 5 bits), as tools/covers.py does
// offline: big dark gradients still showed steps with the GS's 4x4 ordered dither (docs/image-quality.md) ----
void gfx_fs_dither(unsigned short *dst, int w, int h, gfx_color_fn col, void *u)
{
	float *err = calloc(2 * (w + 2) * 3, sizeof(float)), rgb[3];
	if (!err) return;
	for (int y = 0; y < h; y++) {
		float *cur = err + (y & 1) * (w + 2) * 3, *nxt = err + (~y & 1) * (w + 2) * 3;
		memset(nxt, 0, (w + 2) * 3 * sizeof(float));
		for (int x = 0; x < w; x++) {
			col(x, y, rgb, u);
			unsigned short px = 0x8000;
			for (int c = 0; c < 3; c++) {
				float v = rgb[c] + cur[(x + 1) * 3 + c];
				int k = (int)(v / 8 + 0.5f);
				k = k < 0 ? 0 : k > 31 ? 31 : k;
				float e = v - k * 8;
				cur[(x + 2) * 3 + c] += e * 7 / 16;
				nxt[x * 3 + c] += e * 3 / 16;
				nxt[(x + 1) * 3 + c] += e * 5 / 16;
				nxt[(x + 2) * 3 + c] += e / 16;
				px |= k << (5 * c);
			}
			dst[y * w + x] = px;
		}
	}
	free(err);
}

void gfx_tiles_from(unsigned short *tiles, const unsigned short *lin, int w, int h) // row-major 256x128 tiles
{
	for (int ty = 0; ty < h; ty += 128)
		for (int tx = 0; tx < w; tx += 256) {
			int tw = w - tx < 256 ? w - tx : 256, th = h - ty < 128 ? h - ty : 128;
			for (int r = 0; r < th; r++, tiles += tw) memcpy(tiles, lin + (ty + r) * w + tx, tw * 2);
		}
}

#ifdef SELFTEST // host check: `make test` (links font_data.c)
#include <assert.h>
#include <stdio.h>
static void flat(int x, int y, float *c, void *u) { (void)x, (void)y, (void)u; c[0] = 80, c[1] = 160, c[2] = 248; }
static void ramp(int x, int y, float *c, void *u) { (void)y, (void)u; c[0] = c[1] = c[2] = 30 + x * 0.1f; }

int main(void)
{
	vram_lo = 1000, vram_hi = 4 * 2048;
	assert(vram_alloc(16, 1) == 4 * 2048 - 64);          // CLUT at the top, block-aligned
	assert(vram_alloc(2048, 0) == 2048);                 // texture page-aligned at the bottom
	assert(vram_alloc(2048, 0) == 4096);
	int lo = vram_lo, hi = vram_hi;
	assert(vram_alloc(2048, 0) == -1 && vram_lo == lo && vram_hi == hi); // would overlap the CLUT: refused, unchanged
	assert(vram_alloc(256, 1) == hi - 256);              // CLUT still fits between them
	assert(vram_alloc(64 * 30, 1) == -1);

	const gfx_font *f = &gfx_font_ui;
	const char *s = "a\xC3\xA9" "b";                    // "aéb"
	assert(next_glyph(f, &s) == 'a' - 32 && next_glyph(f, &s) == 95 + 1 && next_glyph(f, &s) == 'b' - 32 && !*s);
	s = "\xE2\x82\xAC!";                                 // 3-byte sequence (euro): skipped as one unknown
	assert(next_glyph(f, &s) == -1 && next_glyph(f, &s) == '!' - 32);
	s = "\xE2\x80\x94\xE2\x80\xA2\xE2\x84\xA2!";     // em dash, bullet, trade mark: '-', '|', skipped
	assert(next_glyph(f, &s) == '-' - 32 && next_glyph(f, &s) == '|' - 32 && next_glyph(f, &s) == -1 && *s == '!');
	assert(gfx_text_width(f, "AB") == f->g['A' - 32].adv + f->g['B' - 32].adv);
	assert(gfx_text_width(f, "AB\nCCCC") == gfx_text_width(f, "AB")); // first line only
	tracking = 4;
	assert(gfx_text_width(f, "AB") == f->g['A' - 32].adv + f->g['B' - 32].adv + 4); // between glyphs only
	tracking = 0;
	s = "\xC3\xA8\xC5\x93";                              // e-grave, oe: the ui font bakes both
	int eg = next_glyph(f, &s), oe = next_glyph(f, &s);
	assert(eg >= 95 && oe >= 95 && f->g[eg].w > 0 && f->g[oe].w > 0 && !*s);
	s = "\xC3\xA8\xC5\x93";                              // the title font did not: its ASCII base
	assert(next_glyph(&gfx_font_title, &s) == 'e' - 32 && next_glyph(&gfx_font_title, &s) == 'o' - 32);
	assert(gfx_text_width(f, "t\xC3\xA9") == f->g['t' - 32].adv + f->g[96].adv && f->g[96].w > 0); // é baked
	assert(gfx_font_logo.g['N' - 32].w > 0 && gfx_font_logo.g['A' - 32].w == 0); // logo: "NULD" only
	for (int c = 33; c < 127; c++) assert(gfx_font_title.g[c - 32].w > 0 && gfx_font_mono.g[c - 32].w > 0);
	static unsigned short img[64 * 64], lin[300 * 140], tl[300 * 140];
	gfx_fs_dither(img, 64, 64, flat, NULL);                // exact levels: no noise added
	for (int i = 0; i < 64 * 64; i++) assert(img[i] == (0x8000 | 10 | 20 << 5 | 31 << 10));
	gfx_fs_dither(img, 64, 64, ramp, NULL);                // dithered mean follows the input (no bands)
	double m = 0, want = 0;
	for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) m += (img[y * 64 + x] & 31) * 8, want += 30 + x * 0.1;
	assert(m / want > 0.97 && m / want < 1.03);
	for (int i = 0; i < 300 * 140; i++) lin[i] = i;
	gfx_tiles_from(tl, lin, 300, 140);                     // tile (1,0) is 44 wide, tile (0,1) 12 rows tall
	assert(tl[0] == 0 && tl[1] == 1 && tl[256] == 300 && tl[256 * 128] == 256 && tl[256 * 128 + 44] == 556);
	assert(tl[256 * 128 + 44 * 128] == 128 * 300);
	puts("gfx selftest ok");
	return 0;
}
#else
#include <kernel.h>
#include <gif_tags.h>
#include <dma_tags.h>
#include <gs_gp.h>
#include <gs_psm.h>
#include <gs_privileged.h>
#include <dma.h>
#include <draw.h>
#include <graph.h>
#include <packet.h>
#include <draw_tests.h>
#include <stdio.h>

#define DISPLAY_DX 300 // calibrated on SCPH-75001 + HDMI adapter with modetest (docs/phase0-results.md)
#define DISPLAY_DY 27
#define PACKET_QW 32768
// cover slot: one 256x128 CT16 band at a time = 4x2 CT16 pages (design: phase-4-orbit-style)
#define SLOT_W 256
#define SLOT_H 128

extern const unsigned char font_atlas[];
extern const int font_atlas_h;
extern const unsigned char font_sd_atlas[];
extern const int font_sd_atlas_h;
extern const unsigned char font_480p_atlas[];
extern const int font_480p_atlas_h;
static unsigned font_pal[16] __attribute__((aligned(16)));
static int font_vram_ad = -1, font_vram_cl = -1, font_loaded = -1; /* font_loaded: 0 = 720p, 1 = SD, 2 = 480p inteiro */

static framebuffer_t fb[2];
static zbuffer_t z;
static int back = 1;
static packet_t *pk;
static qword_t *q, *tag, *qend;
static unsigned long long cur_tex0, font_tex0, ui_tex0, glow_tex0, orb56_tex0, orb110_tex0, hub_icons_tex0;
static int hub_icons_vram_ad = -1, hub_icons_vram_cl = -1, hub_icons_is_custom = 0;
static int slot = -1, alpha = 0x80, cur_filter, cur_dither, vsync_sema = -1, vsync_handler_id = -1;
static int mesh_fb = -1, mesh_z = -1; // gfx_mesh: 64x64 CT16 target + 64x64 Z16, one page each (ps2tek:110)

static void send(qword_t *e)
{
	e = draw_finish(e);
	dma_channel_send_normal(DMA_CHANNEL_GIF, pk->data, e - pk->data, 0, 0);
	draw_wait_finish();
	dma_wait_fast();
}

static void upload(const void *src, int bytes, int w, int h, int psm, int dest, int dest_w)
{
	SyncDCache((void *)src, (u8 *)src + bytes); // the chain REFs src; dma.c syncs only the tags (docs/sources.md)
	qword_t *e = draw_texture_transfer(pk->data, (void *)src, w, h, psm, dest, dest_w);
	e = draw_texture_flush(e);
	dma_channel_send_chain(DMA_CHANNEL_GIF, pk->data, e - pk->data, 0, 0);
	dma_wait_fast();
}

static int log2up(int n) { int l = 0; while (1 << l < n) l++; return l; }

int gfx_tex_upload(gfx_tex *t, const void *pix, int w, int h, int psm, const unsigned *clut)
{
	// page sizes in pixels: CT16 64x64, T8 128x64, T4 128x128 (gsKit gsTexture.c, docs/sources.md)
	int pw = psm == GS_PSM_16 ? 64 : 128, ph = psm == GS_PSM_8 ? 64 : psm == GS_PSM_4 ? 128 : 64;
	int ncl = psm == GS_PSM_8 ? 256 : psm == GS_PSM_4 ? 16 : 0;
	int bpp = psm == GS_PSM_4 ? 4 : psm == GS_PSM_8 ? 8 : 16;
	int tbw = (w + pw - 1) / pw * pw / 64; // T8/T4 widths are whole 128-px pages, so TBW is even for them
	int lo = vram_lo, hi = vram_hi;
	int ad = vram_alloc((w + pw - 1) / pw * ((h + ph - 1) / ph) * 2048, 0);
	int cl = ncl ? vram_alloc(ncl, 1) : 0;
	if (ad < 0 || cl < 0) { vram_lo = lo, vram_hi = hi; return 0; }

	upload(pix, w * h * bpp / 8, w, h, psm, ad, tbw * 64);
	if (ncl) { // CT32 CLUT, CSM1: 256 entries as 16x16 with index bits 3 and 4 swapped; 16 entries as 8x2
		static unsigned c[256] __attribute__((aligned(64)));
		for (int i = 0; i < ncl; i++) c[ncl == 256 ? (i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1 : i] = clut[i];
		upload(c, ncl * 4, ncl == 256 ? 16 : 8, ncl == 256 ? 16 : 2, GS_PSM_32, cl, 64);
	}
	// TCC=1 (texture alpha), MODULATE, CLD=1: the CLUT is reloaded whenever this TEX0 is written
	t->tex0 = GS_SET_TEX0(ad >> 6, tbw, psm, log2up(w), log2up(h), 1, 0, cl >> 6, GS_PSM_32, 0, 0, ncl ? 1 : 0);
	return 1;
}

int gfx_hub_icons_upload(const void *pix, int psm, const unsigned *clut, int is_custom)
{
	if (hub_icons_vram_ad < 0 || hub_icons_vram_cl < 0 || !pix) return 0;
	int ncl = psm == GS_PSM_8 ? 256 : 16;
	int bpp = psm == GS_PSM_8 ? 8 : 4;
	int tbw = 4; // 256 / 64 = 4

	upload(pix, 256 * 128 * bpp / 8, 256, 128, psm, hub_icons_vram_ad, tbw * 64);
	if (clut) {
		static unsigned c[256] __attribute__((aligned(64)));
		for (int i = 0; i < ncl; i++) c[ncl == 256 ? (i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1 : i] = clut[i];
		upload(c, ncl * 4, ncl == 256 ? 16 : 8, ncl == 256 ? 16 : 2, GS_PSM_32, hub_icons_vram_cl, 64);
	}
	hub_icons_tex0 = GS_SET_TEX0(hub_icons_vram_ad >> 6, tbw, psm, log2up(256), log2up(128), 1, 0,
	                             hub_icons_vram_cl >> 6, GS_PSM_32, 0, 0, 1);
	hub_icons_is_custom = is_custom;
	return 1;
}

void gfx_hub_icons_reset(void)
{
	static unsigned pal[16] __attribute__((aligned(16)));
	for (int i = 0; i < 16; i++) pal[i] = (unsigned)(i * 0x80 / 15) << 24 | 0xFFFFFF;
	gfx_hub_icons_upload(hub_icons_atlas, GS_PSM_4, pal, 0);
}

// DIMX: 16 entries of 3 bits (signed -4..3) every 4 bits. Matrix from gsKit gsInit.c:472-473; ps2sdk GS_SET_DIMX
// masks entries to 2 bits, so pack here (same as modetest.c, docs/sources.md).
static unsigned long long dimx(void)
{
	static const signed char m[16] = {-4, 2, -3, 3, 0, -2, 1, -1, -3, 3, -4, 2, 1, -1, 0, -2};
	unsigned long long v = 0;
	for (int i = 0; i < 16; i++) v |= (unsigned long long)(m[i] & 7) << (i * 4);
	return v;
}

static int vsync_handler(int cause) // VBLANK_S: wake the render thread (gfx_flip); graph_wait_vsync busy-polls
{
	(void)cause;
	iSignalSema(vsync_sema);
	ExitHandler();
	return 0;
}

int gfx_vsync_sema_id(void) { return vsync_sema; } /* diagnostico (vigia) */

// CRT (480i / 576i by the console's region): composite and RF show no 720p at all, only black. The buffers stay
// 1280 wide (NTSC and PAL lines are 2560 VCK: MAGH x2) and every Y is scaled to out_h lines in xyz16.
static int cur_video_mode = 6; /* 6 = Auto (NTSC 480i / PAL 576i mantendo proporcao 1280x720) */
static int cur_video_mode_for_view(void) { return cur_video_mode; }

typedef struct {
	int gs_mode;
	int out_w;
	int out_h;
	int interlaced;
	int ffmd;
	int is_vga;
	const char *name;
} GfxModeDesc;

static const GfxModeDesc s_gfx_modes[GFX_VIDEO_MODE_COUNT] = {
	{ GRAPH_MODE_HDTV_720P,   1280, 720, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 0, "720p HD (1280x720 @ 60Hz)" },
	{ GRAPH_MODE_HDTV_1080I,   960, 540, GRAPH_MODE_INTERLACED,    GRAPH_MODE_FIELD, 0, "1080i Full HD (1920x1080i @ 60Hz)" },
	{ GRAPH_MODE_HDTV_480P,    720, 480, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 0, "480p Progressive (720x480 @ 60Hz)" },
	{ GRAPH_MODE_NTSC,         640, 448, GRAPH_MODE_INTERLACED,    GRAPH_MODE_FIELD, 0, "480i Nativo NTSC (640x448 @ 60Hz)" },
	{ GRAPH_MODE_PAL,          640, 512, GRAPH_MODE_INTERLACED,    GRAPH_MODE_FIELD, 0, "576i Nativo PAL (640x512 @ 50Hz)" },
	{ GRAPH_MODE_HDTV_576P,    704, 576, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 0, "576p Progressive (704x576 @ 50Hz)" },
	{ GRAPH_MODE_AUTO,         640, 448, GRAPH_MODE_INTERLACED,    GRAPH_MODE_FIELD, 0, "Auto (NTSC 480i / PAL 576i - 16:9)" },
	{ GRAPH_MODE_VGA_640_60,   640, 480, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 640x480 @ 60Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_640_72,   640, 480, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 640x480 @ 72Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_640_75,   640, 480, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 640x480 @ 75Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_640_85,   640, 480, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 640x480 @ 85Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_800_56,   800, 600, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 800x600 @ 56Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_800_60,   800, 600, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 800x600 @ 60Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_800_72,   800, 600, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 800x600 @ 72Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_800_75,   800, 600, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 800x600 @ 75Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_800_85,   800, 600, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 800x600 @ 85Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_1024_60, 1024, 768, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 1024x768 @ 60Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_1024_70, 1024, 768, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 1024x768 @ 70Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_1024_75, 1024, 768, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 1024x768 @ 75Hz (SoG/RGB)" },
	{ GRAPH_MODE_VGA_1024_85, 1024, 768, GRAPH_MODE_NONINTERLACED, GRAPH_MODE_FRAME, 1, "VGA 1024x768 @ 85Hz (SoG/RGB)" }
};

const char *gfx_video_mode_name(int video_mode)
{
	if (video_mode < 0 || video_mode >= GFX_VIDEO_MODE_COUNT) video_mode = 6;
	return s_gfx_modes[video_mode].name;
}

/* Saida de video do console (OSD) antes de o HUB altera-la. E restaurada em gfx_shutdown()
 * para que o jogo/app iniciado depois use a saida escolhida no console (senao um cabo
 * RGB/SCART receberia YPbPr e a imagem sairia verde/roxa). */
static ConfigParam s_osd_orig;
static int s_osd_changed = 0;

static void osd_set_video_output(int value)
{
	ConfigParam osd;
	GetOsdConfigParam(&osd);
	if ((int)osd.videoOutput == value) return;
	if (!s_osd_changed) {
		s_osd_orig = osd;
		s_osd_changed = 1;
	}
	osd.videoOutput = value;
	SetOsdConfigParam(&osd);
	printf("gfx: OSD videoOutput = %s\n", value ? "YPbPr" : "RGB/SoG");
}

static void ensure_sync_for_mode(int hw_mode)
{
	/* Modos progressivos/HDTV (720p=0, 1080i=1, 480p=2, 576p=5) exigem YPbPr; VGA (7..19) usa RGB/Sync-on-Green. */
	if ((hw_mode >= 0 && hw_mode <= 2) || hw_mode == 5) {
		osd_set_video_output(1);
	} else if (GFX_VIDEO_IS_VGA(hw_mode)) {
		osd_set_video_output(0);
	} else if (s_osd_changed) {
		/* 480i/576i usam a saida escolhida no console. Ate a 2.0.6 a volta de um modo HD ficava em YPbPr: quem usa RGB
		 * continuava sem imagem depois dos 30 s sem resposta. */
		osd_set_video_output(s_osd_orig.videoOutput);
	}
}

static void set_mode_ex(int mode) // graph_set_mode resets the GS: everything below is written again on every switch
{
	if (mode < 0 || mode >= GFX_VIDEO_MODE_COUNT) mode = 6;
	cur_video_mode = mode;
	int hw_mode = mode;
	if (hw_mode == 6) {
		hw_mode = (graph_get_region() == GRAPH_MODE_PAL) ? 4 : 3;
	}
	ensure_sync_for_mode(hw_mode);

	const GfxModeDesc *md = &s_gfx_modes[hw_mode];
	out_w = md->out_w;
	out_h = md->out_h;
	apply_view();

	if (hw_mode == 5) {
		/* Em consoles NTSC, SetGsCrt(0x53) nao configura 576p; inicializa 480p (0x50) e aplica timings 576p (ref_SMS3.0) */
		graph_set_mode(GRAPH_MODE_NONINTERLACED, GRAPH_MODE_HDTV_480P, GRAPH_MODE_FRAME, GRAPH_DISABLE);
		*(volatile u64 *)0x12000010 = 0x00000017404B0504ULL | (1ULL << 25); /* SMODE1 (YPbPr, PLL reset) */
		*(volatile u64 *)0x12000040 = 0x000402E02003C827ULL; /* SYNCH1 */
		*(volatile u64 *)0x12000050 = 0x000000000019CA67ULL; /* SYNCH2 */
		*(volatile u64 *)0x12000060 = 0x000000A902700005ULL; /* SYNCV */
		*(volatile u64 *)0x12000020 = 0ULL;                  /* SMODE2 */
		*(volatile u64 *)0x12000030 = 4ULL;                  /* SRFSH */
		*(volatile u64 *)0x12000010 = 0x0000001740490504ULL | (1ULL << 25); /* SMODE1 (PLL active) */
		graph_set_screen(0, 0, out_w, out_h);
		u64 d = GS_SET_DISPLAY(184, 35, 1, 0, out_w * 2 - 1, out_h - 1);
		*GS_REG_DISPLAY1 = d;
		*GS_REG_DISPLAY2 = d;
	} else {
		graph_set_mode(md->interlaced, md->gs_mode, md->ffmd, GRAPH_DISABLE);
		graph_set_screen(0, 0, out_w, out_h);
		if (hw_mode == 0) {
			// native 1280x720: MAGH = MAGV = x1; DX/DY + ajuste de posicao do usuario (Ajustar Tela)
			u64 d = GS_SET_DISPLAY(DISPLAY_DX + s_adj_x[0], DISPLAY_DY + s_adj_y[0], 0, 0, GFX_W - 1, GFX_H - 1);
			*GS_REG_DISPLAY1 = d;
			*GS_REG_DISPLAY2 = d;
		}
	}
	/* Diagnostico (registradores do GS sao so de escrita: registra o que foi escrito) */
	if (hw_mode == 0)
		log_info("Video: modo %d '%s' DX=%d DY=%d DW=%d DH=%d MAGH=1 adj=%d,%d", mode, gfx_video_mode_name(mode),
		         DISPLAY_DX + s_adj_x[0], DISPLAY_DY + s_adj_y[0], GFX_W, GFX_H, s_adj_x[0], s_adj_y[0]);
	else if (hw_mode == 5)
		log_info("Video: modo %d '%s' DX=184 DY=35 DW=%d DH=%d MAGH=2 (timings 576p manuais)", mode,
		         gfx_video_mode_name(mode), out_w * 2, out_h);
	else
		log_info("Video: modo %d '%s' (hw=%d) quadro %dx%d, posicao pelo graph_set_screen", mode,
		         gfx_video_mode_name(mode), hw_mode, out_w, out_h);
	graph_set_bgcolor(0, 0, 0);
	graph_set_framebuffer(0, fb[back ^ 1].address, GFX_W, GS_PSM_16, 0, 0);
	graph_set_framebuffer(1, fb[back ^ 1].address, GFX_W, GS_PSM_16, 0, 0);

	// alpha test NOTEQUAL 0 and ALPHA = (Cs - Cd) * As + Cd come from draw_setup_environment (ps2sdk draw.c)
	qword_t *e = draw_setup_environment(pk->data, 0, &fb[back], &z);
	PACK_GIFTAG(e, GIF_SET_TAG(3, 0, 0, 0, 0, 1), GIF_REG_AD); e++;
	PACK_GIFTAG(e, GS_SET_DTHE(0), GS_REG_DTHE); e++; // off by default (phase-0 modetest); gfx_dither for gradients
	PACK_GIFTAG(e, dimx(), GS_REG_DIMX); e++;
	// TEX1 is not set by draw_setup_environment: the console keeps the previous program's value (PCSX2 starts at 0).
	PACK_GIFTAG(e, GS_SET_TEX1(1, 0, 0, 0, 0, 0, 0), GS_REG_TEX1); e++; // point sampling, fixed LOD 0
	send(e);
	cur_filter = cur_dither = 0;
}

static void upload_active_font_atlas(void)
{
	if (font_vram_ad < 0 || font_vram_cl < 0) return;
	static const char *const names[] = { "HD 720p", "SD 1:1", "480p inteiro" };
	int want = cv_on ? 2 : is_sd_font_mode();
	if (font_loaded == want) return;
	const unsigned char *src = want == 2 ? font_480p_atlas : want ? font_sd_atlas : font_atlas;
	int h = want == 2 ? font_480p_atlas_h : want ? font_sd_atlas_h : font_atlas_h;
	upload(src, 512 * h / 2, 512, h, GS_PSM_4, font_vram_ad, 512);
	font_tex0 = GS_SET_TEX0(font_vram_ad >> 6, 512 / 64, GS_PSM_4, 9, log2up(h), 1, 0, font_vram_cl >> 6, GS_PSM_32, 0, 0, 1);
	font_loaded = want;
	log_info("Video: letras %s, tela de %dx%d pontos em %dx%d pixels", names[want], log_w, log_h, view_w, view_h);
}

static void clear_full_framebuffers(void)
{
	/* Limpa integralmente ambos os framebuffers (1280x768) para zerar lixo de VRAM fora de out_w x out_h */
	for (int i = 0; i < 2; i++) {
		q = draw_framebuffer(pk->data, 0, &fb[back]);
		tag = q++;
		qend = pk->data + PACKET_QW - 4;
		PACK_GIFTAG(q, GS_SET_SCISSOR(0, GFX_W - 1, 0, 767), GS_REG_SCISSOR); q++;
		PACK_GIFTAG(q, GIF_SET_PRIM(GS_PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0), GIF_REG_PRIM); q++;
		PACK_GIFTAG(q, GIF_SET_RGBAQ(0, 0, 0, 0x80, 0x3F800000), GIF_REG_RGBAQ); q++;
		PACK_GIFTAG(q, GIF_SET_XYZ(2048 << 4, 2048 << 4, 0), GIF_REG_XYZ2); q++;
		PACK_GIFTAG(q, GIF_SET_XYZ((2048 + GFX_W) << 4, (2048 + 768) << 4, 0), GIF_REG_XYZ2); q++;
		gfx_end();
		back ^= 1;
	}
}

void gfx_set_video_mode(int video_mode)
{
	if (video_mode < 0 || video_mode >= GFX_VIDEO_MODE_COUNT) video_mode = 6;
	if (video_mode == cur_video_mode) return;
	set_mode_ex(video_mode);
	upload_active_font_atlas();
	clear_full_framebuffers();
	graph_enable_output();
}

int gfx_console_rgb(void)
{
	if (s_osd_changed) return s_osd_orig.videoOutput == 0;
	ConfigParam c;
	GetOsdConfigParam(&c);
	return c.videoOutput == 0;
}

int gfx_get_video_mode(void)
{
	return cur_video_mode;
}

int gfx_w(void)
{
	return log_w;
}

int gfx_h(void)
{
	return log_h;
}

int gfx_pix_w(void)
{
	return view_w;
}

int gfx_pix_h(void)
{
	return view_h;
}

void gfx_box_pixels(int x, int y, int w, int h, int *pw, int *ph)
{
	*pw = pix_x(x + w) - pix_x(x);
	*ph = pix_y(y + h) - pix_y(y);
}

/* Nos modos SD o ponto nao e quadrado: 640x448 esticado numa TV 16:9 deixa tudo 24% mais largo. Imagens (capas)
 * encolhem no lado que sobra; textos e paineis continuam ocupando a tela toda. */
static int s_tv_wide = 1;
void gfx_set_tv_wide(int wide) { s_tv_wide = wide != 0; }

void gfx_fit_image(int *x, int *y, int *w, int *h)
{
	if (cur_video_mode < 2 || cur_video_mode > 6) return; // 720p, 1080i e VGA: ponto quadrado
	int num = (cv_on ? MENU480_W : out_w) * (s_tv_wide ? 9 : 3); // largura certa / largura pedida
	int den = (cv_on ? MENU480_H : out_h) * (s_tv_wide ? 16 : 4);
	int nw = *w, nh = *h;
	if (num < den) nw = (*w * num + den / 2) / den;
	else nh = (*h * den + num / 2) / num;
	*x += (*w - nw) / 2;
	*y += (*h - nh) / 2;
	*w = nw;
	*h = nh;
}

int gfx_pix_y(int y)
{
	return pix_y(y);
}

void gfx_set_menu480(int full) // between frames, from the render thread
{
	full = full != 0;
	if (full == s_menu480) return;
	s_menu480 = full;
	if (cur_video_mode != MENU480_MODE || !pk) return;
	apply_view();
	upload_active_font_atlas();
	clear_full_framebuffers();
}

void gfx_screen_adjust_get(int video_mode, int *x, int *y, int *pct)
{
	if (video_mode < 0 || video_mode >= GFX_VIDEO_MODE_COUNT) video_mode = 6;
	if (x) *x = s_adj_x[video_mode];
	if (y) *y = s_adj_y[video_mode];
	if (pct) *pct = s_adj_pct[video_mode] ? s_adj_pct[video_mode] : 100;
}

void gfx_screen_adjust_set(int video_mode, int x, int y, int pct)
{
	if (video_mode < 0 || video_mode >= GFX_VIDEO_MODE_COUNT) return;
	if (pct < GFX_ADJ_MIN_PCT) pct = GFX_ADJ_MIN_PCT;
	if (pct > 100) pct = 100;
	int hw = hw_position_mode(video_mode);
	int mx = hw ? HWPOS_MAX_X : 400, my = hw ? HWPOS_MAX_Y : 300;
	if (x < -mx) x = -mx;
	if (x > mx) x = mx;
	if (y < -my) y = -my;
	if (y > my) y = my;
	if (hw && y < -DISPLAY_DY) y = -DISPLAY_DY; // DY nao pode ficar negativo
	s_adj_x[video_mode] = (signed short)x;
	s_adj_y[video_mode] = (signed short)y;
	s_adj_pct[video_mode] = (unsigned char)pct;
	if (video_mode != cur_video_mode || !pk) return; // so aplica ao modo ativo (e depois do gfx_init)
	int ox = view_x, oy = view_y, ow = view_w, oh = view_h;
	apply_view();
	if (hw) {
		// move a imagem no sinal: reescreve DISPLAY1/2 (entre quadros, na thread de render)
		u64 d = GS_SET_DISPLAY(DISPLAY_DX + x, DISPLAY_DY + y, 0, 0, GFX_W - 1, GFX_H - 1);
		*GS_REG_DISPLAY1 = d;
		*GS_REG_DISPLAY2 = d;
	} else {
		// guarda so o deslocamento que cabe na margem atual: apertar alem do limite nao acumula
		int free_x = out_w - view_w, free_y = out_h - view_h;
		s_adj_x[video_mode] = (signed short)(view_x - free_x / 2);
		s_adj_y[video_mode] = (signed short)(view_y - free_y / 2);
	}
	if (ox != view_x || oy != view_y || ow != view_w || oh != view_h)
		clear_full_framebuffers(); // a margem antiga ainda teria a imagem anterior
}

int gfx_is_sd(void)
{
	return out_w < GFX_W;
}

void gfx_crt(int on) // between frames, from the render thread
{
	if (on) {
		int pal = graph_get_region() == GRAPH_MODE_PAL;
		gfx_set_video_mode(pal ? 4 : 3);
	} else {
		gfx_set_video_mode(0);
	}
}

int gfx_init_mode(int video_mode)
{
	pk = packet_init(PACKET_QW, PACKET_NORMAL);
	dma_channel_initialize(DMA_CHANNEL_GIF, NULL, 0);
	dma_channel_fast_waits(DMA_CHANNEL_GIF);

	graph_vram_clear();
	for (int i = 0; i < 2; i++) {
		fb[i] = (framebuffer_t){ .width = GFX_W, .height = GFX_H, .psm = GS_PSM_16, .mask = 0 };
		// height rounded to whole CT16 pages (64 lines): graph_vram_size does not round it (docs/sources.md)
		fb[i].address = graph_vram_allocate(GFX_W, (GFX_H + 63) / 64 * 64, GS_PSM_16, GRAPH_ALIGN_PAGE);
	}
	vram_lo = fb[1].address + GFX_W * 768 / 2; // CT16 = 2 px per word
	vram_hi = 1048576;                          // GS VRAM in words (ps2tek:110)
	z = (zbuffer_t){ 0 };

	set_mode_ex(video_mode);
	upload_active_font_atlas();
	clear_full_framebuffers();
	graph_enable_output();

	ee_sema_t sema = { .init_count = 0, .max_count = 1, .option = 0 };
	vsync_sema = CreateSema(&sema);
	vsync_handler_id = AddIntcHandler(INTC_VBLANK_S, vsync_handler, 0);
	EnableIntc(INTC_VBLANK_S);

	slot = vram_alloc(SLOT_W / 64 * (SLOT_H / 64) * 2048, 0);
	for (int i = 0; i < 16; i++) font_pal[i] = (unsigned)(i * 0x80 / 15) << 24 | 0xFFFFFF;
	/* Reserva um unico slot de 24576 words (512x384 PSM_4) compartilhado entre atlas HD e SD */
	font_vram_ad = vram_alloc((512 / 128) * ((font_atlas_h + 127) / 128) * 2048, 0);
	font_vram_cl = vram_alloc(16, 1);
	if (slot < 0 || font_vram_ad < 0 || font_vram_cl < 0) return 0;
	upload(font_pal, 16 * 4, 8, 2, GS_PSM_32, font_vram_cl, 64);
	font_loaded = -1;
	upload_active_font_atlas();
	gfx_tex t;
	if (!gfx_tex_upload(&t, ui_atlas, UI_ATLAS_W, UI_ATLAS_H, GS_PSM_4, font_pal)) return 0;
	ui_tex0 = t.tex0;
	hub_icons_vram_ad = vram_alloc((256 / 128) * (128 / 64) * 2048, 0); // 8192 words (suporta GS_PSM_8 e GS_PSM_4)
	hub_icons_vram_cl = vram_alloc(256, 1);                              // 256 words
	if (hub_icons_vram_ad < 0 || hub_icons_vram_cl < 0) return 0;
	gfx_hub_icons_reset();
	printf("gfx: hub_icons_vram_ad = 0x%x, hub_icons_tex0 = 0x%llx\n", hub_icons_vram_ad, hub_icons_tex0);

	static unsigned ramp[256] __attribute__((aligned(16))); // glow: white, 256 alpha levels (16 showed as rings)
	for (int i = 0; i < 256; i++) ramp[i] = (unsigned)(i * 0x80 / 255) << 24 | 0xFFFFFF;
	if (!gfx_tex_upload(&t, ui_glow, UI_GLOW, UI_GLOW, GS_PSM_8, ramp)) return 0;
	glow_tex0 = t.tex0;
	if (!gfx_tex_upload(&t, ui_orb56, UI_ORB56, UI_ORB56, GS_PSM_8, ui_orb56_clut)) return 0;
	orb56_tex0 = t.tex0;
	orb110_tex0 = orb56_tex0; // Reutiliza textura do orb56 para economizar 4096 words de VRAM
	mesh_fb = vram_alloc(2048, 0); // optional: without it gfx_mesh draws nothing and the caller keeps its glyph
	mesh_z = mesh_fb < 0 ? -1 : vram_alloc(2048, 0);
	printf("gfx: VRAM audit mode=%d (%dx%d) lo=0x%x hi=0x%x free_words=%d mesh_z=%d\n",
	       cur_video_mode, out_w, out_h, vram_lo, vram_hi, vram_hi - vram_lo, mesh_z >= 0);
	if (vram_lo > vram_hi) {
		printf("gfx: ERRO CRITICO DE VRAM - sobreposicao detectada!\n");
		return 0;
	}
	return 1;
}

int gfx_init(void)
{
	return gfx_init_mode(3);
}

// ---- frame: one A+D block, PRIM written per primitive ----
void gfx_begin(void)
{
	q = draw_framebuffer(pk->data, 0, &fb[back]);
	tag = q++;
	qend = pk->data + PACKET_QW - 4; // room for draw_finish
	cur_tex0 = 0;
	alpha = 0x80;
	PACK_GIFTAG(q, GS_SET_SCISSOR(view_x, view_x + view_w - 1, view_y, view_y + view_h - 1), GS_REG_SCISSOR); q++;
}

void gfx_alpha(int a) { alpha = a; }
void gfx_tracking(int px) { tracking = px; }

static int room(int n) { return q + n <= qend; } // a full packet drops the rest of the frame instead of overflowing

static void prim(int type, int gouraud, int textured, int abe, int aa)
{
	PACK_GIFTAG(q, GIF_SET_PRIM(type, gouraud, textured, 0, abe, aa, textured /*FST: UV*/, 0, 0), GIF_REG_PRIM); q++;
}
static void rgba_a(unsigned rgb, int a)
{
	PACK_GIFTAG(q, GIF_SET_RGBAQ(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, a, 0x3F800000), GIF_REG_RGBAQ); q++;
}
static void rgba(unsigned rgb) { rgba_a(rgb, alpha); }
static unsigned half(unsigned rgb) // textured draws: MODULATE by 0x80 = x1, so 0xFF must become 0x80
{
	return ((rgb >> 16 & 255) + 1) >> 1 << 16 | ((rgb >> 8 & 255) + 1) >> 1 << 8 | ((rgb & 255) + 1) >> 1;
}
static void out16(int x16, int y16, int snap) // pixels da saida em 1/16, a partir do canto da area visivel (Ajustar Tela)
{
	if (snap) {
		x16 = (x16 + 8) & ~15;
		y16 = (y16 + 8) & ~15;
	}
	PACK_GIFTAG(q, GIF_SET_XYZ(x16 + ((2048 + view_x) << 4), y16 + ((2048 + view_y) << 4), 0), GIF_REG_XYZ2); q++;
}
static void xyz16(int x16, int y16) { out16(pix_x16(x16), pix_y16(y16), 0); } // pontos em 1/16

/* Bordas de um retangulo em pixels. No 480p inteiro elas sao arredondadas (caixas encostadas continuam encostadas) e
 * nada com 1 ponto ou mais some: sem isso uma linha vertical de 1 ponto em cada 4 cairia entre dois pixels. */
typedef struct { int x0, y0, x1, y1; } box_t;
static box_t box(int x, int y, int w, int h)
{
	box_t b = { pix_x(x), pix_y(y), pix_x(x + w), pix_y(y + h) };
	if (cv_on) {
		if (w > 0 && b.x1 <= b.x0) b.x1 = b.x0 + 1;
		if (h > 0 && b.y1 <= b.y0) b.y1 = b.y0 + 1;
	}
	return b;
}
static void uv16(int u16, int v16) { PACK_GIFTAG(q, GIF_SET_UV(u16, v16), GIF_REG_UV); q++; }
static unsigned lerp(unsigned a, unsigned b, int t, int n) // colour a -> b at t / n
{
	if (n <= 0) return a;
	t = t < 0 ? 0 : t > n ? n : t; // outside [0, n] the per-channel result would carry into the next channel
	unsigned r = 0;
	for (int s = 0; s < 24; s += 8) {
		int ca = a >> s & 255, cb = b >> s & 255;
		r |= (unsigned)(ca + (cb - ca) * t / n) << s;
	}
	return r;
}

static void filter(int linear) // TEX1_1 MMAG/MMIN, written only when it changes
{
	if (linear == cur_filter || !room(1)) return;
	PACK_GIFTAG(q, GS_SET_TEX1(1, 0, linear, linear, 0, 0, 0), GS_REG_TEX1); q++; // LCM=1: fixed LOD 0
	cur_filter = linear;
}

void gfx_rect(int x, int y, int w, int h, unsigned rgb)
{
	if (!room(6)) return;
	box_t b = box(x, y, w, h);
	prim(GS_PRIM_SPRITE, 0, 0, alpha < 0x80, 0);
	rgba(rgb);
	out16(b.x0 << 4, b.y0 << 4, 0);
	out16(b.x1 << 4, b.y1 << 4, 0);
}

void gfx_grad(int x, int y, int w, int h, unsigned a, unsigned b, int vertical)
{
	if (!room(9)) return;
	box_t r = box(x, y, w, h);
	prim(GS_PRIM_TRIANGLE_STRIP, 1, 0, alpha < 0x80, 0);
	rgba(a); out16(r.x0 << 4, r.y0 << 4, 0);
	rgba(vertical ? b : a); out16(r.x0 << 4, r.y1 << 4, 0);
	rgba(vertical ? a : b); out16(r.x1 << 4, r.y0 << 4, 0);
	rgba(b); out16(r.x1 << 4, r.y1 << 4, 0);
}

void gfx_line(float x0, float y0, float x1, float y1, unsigned rgb, int a0, int a1)
{
	if (!room(5)) return;
	prim(GS_PRIM_LINE, 1, 0, 1, 1); // AA1: coverage-blended edges
	rgba_a(rgb, a0); xyz16((int)(x0 * 16), (int)(y0 * 16));
	rgba_a(rgb, a1); xyz16((int)(x1 * 16), (int)(y1 * 16));
}

// anti-aliased thick polyline: two gouraud strips per point list, alpha a along the centre fading to 0 at both
// edges over the half width (AA1 lines stacked side by side showed seams on the console)
void gfx_ribbon(const float *px, const float *py, int n, float width, unsigned rgb, int a)
{
	if (n < 2) return;
	for (int side = -1; side <= 1; side += 2) {
		if (!room(1 + 4 * n)) return;
		prim(GS_PRIM_TRIANGLE_STRIP, 1, 0, 1, 0);
		for (int i = 0; i < n; i++) {
			int i0 = i ? i - 1 : 0, i1 = i < n - 1 ? i + 1 : n - 1;
			float tx = px[i1] - px[i0], ty = py[i1] - py[i0], l = sqrtf(tx * tx + ty * ty);
			float nx = l > 0 ? -ty / l : 0, ny = l > 0 ? tx / l : 0, h = width / 2 * side;
			rgba_a(rgb, a); xyz16((int)(px[i] * 16), (int)(py[i] * 16));
			rgba_a(rgb, 0); xyz16((int)((px[i] + nx * h) * 16), (int)((py[i] + ny * h) * 16));
		}
	}
}

// solid thick polyline (current alpha) under a gfx_ribbon 3 px wider: crisp letters with a 1-2 px soft edge
void gfx_stroke(const float *px, const float *py, int n, float width, unsigned rgb)
{
	if (n < 2 || !room(2 + 2 * n)) return;
	prim(GS_PRIM_TRIANGLE_STRIP, 0, 0, alpha < 0x80, 0);
	rgba(rgb);
	for (int i = 0; i < n; i++) {
		int i0 = i ? i - 1 : 0, i1 = i < n - 1 ? i + 1 : n - 1;
		float tx = px[i1] - px[i0], ty = py[i1] - py[i0], l = sqrtf(tx * tx + ty * ty);
		float nx = l > 0 ? -ty / l * width / 2 : 0, ny = l > 0 ? tx / l * width / 2 : 0;
		xyz16((int)((px[i] + nx) * 16), (int)((py[i] + ny) * 16));
		xyz16((int)((px[i] - nx) * 16), (int)((py[i] - ny) * 16));
	}
	gfx_ribbon(px, py, n, width + 3, rgb, alpha);
}

// a vector glyph (tools/logo.py): its triangles filled flat, then its contours again as AA1 line strips, which
// blend the edges by coverage. v: x y pairs in font units, y up; on screen (ox + x * s, oy - y * s)
void gfx_vmesh(const short *v, int nv, const unsigned short *tri, int ntri, const unsigned short *ctr, int nctr,
               float ox, float oy, float s, unsigned rgb)
{
	if (!room(2 + 3 * ntri)) return;
	prim(GS_PRIM_TRIANGLE, 0, 0, alpha < 0x80, 0);
	rgba(rgb);
	for (int i = 0; i < 3 * ntri; i++)
		xyz16((int)((ox + v[2 * tri[i]] * s) * 16), (int)((oy - v[2 * tri[i] + 1] * s) * 16));
	for (int c = 0; c < nctr; c++) {
		int a = ctr[c], b = c + 1 < nctr ? ctr[c + 1] : nv;
		if (!room(3 + b - a)) return;
		prim(GS_PRIM_LINE_STRIP, 0, 0, 1, 1);
		rgba(rgb);
		for (int k = a; k <= b; k++) {
			int j = k < b ? k : a; // closed: back to the first point
			xyz16((int)((ox + v[2 * j] * s) * 16), (int)((oy - v[2 * j + 1] * s) * 16));
		}
	}
}

void gfx_add(int on)
{
	if (!room(1)) return;
	PACK_GIFTAG(q, GS_SET_ALPHA(0, on ? 2 : 1, 0, 1, 0x80), GS_REG_ALPHA); q++;
}

void gfx_strip(const float *xy, const unsigned *rgb, int n)
{
	if (n < 3 || !room(1 + 2 * n)) return;
	prim(GS_PRIM_TRIANGLE_STRIP, 1, 0, 1, 0);
	for (int k = 0; k < n; k++) rgba(rgb[k]), xyz16((int)(xy[2 * k] * 16), (int)(xy[2 * k + 1] * 16));
}

void gfx_scissor(int x0, int y0, int x1, int y1)
{
	if (!room(1)) return;
	if (cv_on) x1 = pix_x(x1 + 1) - 1, y1 = pix_y(y1 + 1) - 1, x0 = pix_x(x0), y0 = pix_y(y0);
	x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0; // a box partly off screen: the register takes no negatives
	x1 = x1 > view_w - 1 ? view_w - 1 : x1, y1 = y1 > view_h - 1 ? view_h - 1 : y1;
	PACK_GIFTAG(q, GS_SET_SCISSOR(view_x + x0, view_x + x1, view_y + y0, view_y + y1), GS_REG_SCISSOR); q++;
}

// textured quad, output rect in 1/16 px, texels (u, v)-(u2, v2) in 1/16, colour top -> bottom (true RGB), blended
static void pquad16(unsigned long long tex0, int x0, int y0, int x1, int y1, int u, int v, int u2, int v2,
                    unsigned top, unsigned bottom, int linear)
{
	if (!tex0 || !room(16)) return;
	filter(linear);
	if (!linear) // the console's GS samples point-filtered quads half a texel up: without this, the row above
		u += 8, v += 8, u2 += 8, v2 += 8; // shows as a line over each glyph (test pattern row C, 2026-10-01)
	if (tex0 != cur_tex0) { PACK_GIFTAG(q, tex0, GS_REG_TEX0); q++; cur_tex0 = tex0; }
	top = half(top), bottom = half(bottom);
	prim(GS_PRIM_TRIANGLE_STRIP, 1, 1, 1, 0);
	rgba(top); uv16(u, v); out16(x0, y0, !linear);
	rgba(bottom); uv16(u, v2); out16(x0, y1, !linear);
	rgba(top); uv16(u2, v); out16(x1, y0, !linear);
	rgba(bottom); uv16(u2, v2); out16(x1, y1, !linear);
}

// Faixa da textura (1/16 de texel) para n pixels com o filtro ligado. Reduzindo, o centro de cada pixel cai no centro do
// pedaco que ele representa; ampliando, o primeiro e o ultimo pixel mostram o texel da borda. Nos dois casos nada de fora
// do desenho (o vizinho no atlas, ou a capa anterior que ficou na memoria de video) e lido.
static void fit_uv(int *a, int *b, int n)
{
	int w = *b - *a;
	if (n < 1) return;
	if (w >= n * 16 || w <= 16 || n == 1) {
		int d = w / (2 * n);
		*a += d, *b += d;
	} else {
		*a += 8;
		*b = *a + n * (w - 16) / (n - 1);
	}
}

// o mesmo quad, com o retangulo em pontos. No 480p inteiro toda imagem muda de tamanho: bordas no pixel, filtro ligado
static void tquad16(unsigned long long tex0, int x0, int y0, int x1, int y1, int u, int v, int u2, int v2,
                    unsigned top, unsigned bottom, int linear)
{
	if (cv_on) {
		x0 = (pix_x16(x0) + 8) & ~15, x1 = (pix_x16(x1) + 8) & ~15;
		y0 = (pix_y16(y0) + 8) & ~15, y1 = (pix_y16(y1) + 8) & ~15;
		if (x1 <= x0) x1 = x0 + 16;
		if (y1 <= y0) y1 = y0 + 16;
		fit_uv(&u, &u2, (x1 - x0) >> 4);
		fit_uv(&v, &v2, (y1 - y0) >> 4);
		linear = 1;
	}
	pquad16(tex0, x0, y0, x1, y1, u, v, u2, v2, top, bottom, linear);
}

void gfx_icon(int id, int x, int y, unsigned rgb)
{
	const unsigned short *r = ui_rect[id];
	tquad16(ui_tex0, x << 4, y << 4, (x + r[2]) << 4, (y + r[3]) << 4, r[0] << 4, r[1] << 4, (r[0] + r[2]) << 4,
	        (r[1] + r[3]) << 4, rgb, rgb, 0);
}

void gfx_icon_scaled(int id, int x, int y, int w, int h, unsigned top, unsigned bottom)
{
	const unsigned short *r = ui_rect[id];
	tquad16(ui_tex0, x << 4, y << 4, (x + w) << 4, (y + h) << 4, r[0] << 4, r[1] << 4, (r[0] + r[2]) << 4,
	        (r[1] + r[3]) << 4, top, bottom, w != r[2] || h != r[3]);
}

void gfx_hub_icon(int id, int x, int y, int size, unsigned rgb)
{
	if (id < 0 || id >= HUB_ICON_COUNT) return;
	const unsigned short *r = hub_icons_rect[id];
	unsigned c = rgb;
	if (hub_icons_is_custom) {
		c = (rgb == ACID || rgb == 0xFFFFFF) ? 0xFFFFFF : 0x989898;
	}
	tquad16(hub_icons_tex0, x << 4, y << 4, (x + size) << 4, (y + size) << 4,
	        r[0] << 4, r[1] << 4, (r[0] + r[2]) << 4, (r[1] + r[3]) << 4,
	        c, c, size != r[2] || size != r[3]);
}

void gfx_sly_logo(int x, int y, int w, int h)
{
	tquad16(hub_icons_tex0, x << 4, y << 4, (x + w) << 4, (y + h) << 4,
	        SLY_LOGO_U << 4, SLY_LOGO_V << 4, (SLY_LOGO_U + SLY_LOGO_W) << 4, (SLY_LOGO_V + SLY_LOGO_H) << 4,
	        0xFFFFFF, 0xFFFFFF, 1);
}

void gfx_orb(int x, int y, int size) // baked at 56 (header) and 110 (splash): pixel-exact there, bilinear between
{
	int n = size == UI_ORB56 ? UI_ORB56 : UI_ORB110;
	tquad16(n == UI_ORB56 ? orb56_tex0 : orb110_tex0, x << 4, y << 4, (x + size) << 4, (y + size) << 4, 0, 0, n << 4,
	        n << 4, 0xFFFFFF, 0xFFFFFF, size != n);
}

void gfx_glow(int x, int y, int w, int h, unsigned top, unsigned bottom)
{
	tquad16(glow_tex0, x << 4, y << 4, (x + w) << 4, (y + h) << 4, 0, 0, UI_GLOW << 4, UI_GLOW << 4, top, bottom, 1);
}

void gfx_dither(int on) // GS ordered dither on the CT16 writes: for soft gradients and glows only
{
	if (on == cur_dither || !room(1)) return;
	PACK_GIFTAG(q, GS_SET_DTHE(on), GS_REG_DTHE); q++;
	cur_dither = on;
}

void gfx_rrect(int x, int y, int w, int h, int r, unsigned top, unsigned bottom)
{
	if (r > w / 2) r = w / 2;
	if (r > h / 2) r = h / 2;
	unsigned c1 = lerp(top, bottom, r, h), c2 = lerp(top, bottom, h - r, h);
	gfx_grad(x + r, y, w - 2 * r, h, top, bottom, 1);
	if (r <= 0) return;
	gfx_grad(x, y + r, r, h - 2 * r, c1, c2, 1);
	gfx_grad(x + w - r, y + r, r, h - 2 * r, c1, c2, 1);
	// corners from the disc baked at diameter 2r (point-sampled, 1:1); other radii: the 64 px disc, bilinear
	static const short discs[][2] = {{6, UI_DISC_6}, {12, UI_DISC_12}, {14, UI_DISC_14}, {24, UI_DISC_24},
	                                 {26, UI_DISC_26}, {28, UI_DISC_28}, {30, UI_DISC_30}, {36, UI_DISC_36},
	                                 {38, UI_DISC_38}, {42, UI_DISC_42}, {44, UI_DISC_44}};
	int id = UI_DISC_64, lin = 1;
	for (unsigned i = 0; i < sizeof(discs) / sizeof(discs[0]); i++) {
		if (cv_on) { // 480p inteiro: o menor disco que ainda reduz (a saida tem 2r * 8/9 linhas)
			if (discs[i][0] * 9 >= 16 * r) { id = discs[i][1]; break; }
		} else if (discs[i][0] == 2 * r) {
			id = discs[i][1], lin = 0;
		}
	}
	const unsigned short *d = ui_rect[id];
	int u0 = d[0] << 4, v0 = d[1] << 4, um = (d[0] + d[2] / 2) << 4, vm = (d[1] + d[3] / 2) << 4;
	int u1 = (d[0] + d[2]) << 4, v1 = (d[1] + d[3]) << 4;
	tquad16(ui_tex0, x << 4, y << 4, (x + r) << 4, (y + r) << 4, u0, v0, um, vm, top, c1, lin);
	tquad16(ui_tex0, (x + w - r) << 4, y << 4, (x + w) << 4, (y + r) << 4, um, v0, u1, vm, top, c1, lin);
	tquad16(ui_tex0, x << 4, (y + h - r) << 4, (x + r) << 4, (y + h) << 4, u0, vm, um, v1, c2, bottom, lin);
	tquad16(ui_tex0, (x + w - r) << 4, (y + h - r) << 4, (x + w) << 4, (y + h) << 4, um, vm, u1, v1, c2, bottom, lin);
}

void gfx_sprite(const gfx_tex *t, int x, int y, int w, int h, int u, int v, int uw, int vh, unsigned rgb)
{
	tquad16(t->tex0, x << 4, y << 4, (x + w) << 4, (y + h) << 4, u << 4, v << 4, (u + uw) << 4, (v + vh) << 4, rgb,
	        rgb, w != uw || h != vh);
}

static void flush(void) // send what is queued (DMA only) and open a new A+D block at the packet start
{
	PACK_GIFTAG(tag, GIF_SET_TAG(q - tag - 1, 1, 0, 0, 0, 1), GIF_REG_AD);
	dma_channel_send_normal(DMA_CHANNEL_GIF, pk->data, q - pk->data, 0, 0);
	dma_wait_fast();
	q = pk->data;
	tag = q++;
	cur_tex0 = 0;
}

void gfx_image(const void *pix, int w, int h, int x, int y, int dw, int dh)
{
	if (slot < 0 || w > SLOT_W) return;
	int scaled = (dw != w || dh != h);
	// TCC=0: alpha from the vertex. PATH3 keeps the order, so each band's upload cannot overwrite the slot before
	// the previous band's quad is drawn (phase-2 design). DMA waits only.
	unsigned long long tex0 = GS_SET_TEX0(slot >> 6, SLOT_W / 64, GS_PSM_16, log2up(SLOT_W), log2up(SLOT_H), 0, 0, 0,
	                                      0, 0, 0, 0);
	for (int r0 = 0; r0 < h; r0 += SLOT_H) {
		int bh = h - r0 < SLOT_H ? h - r0 : SLOT_H;
		flush();
		qword_t *e = draw_texture_transfer(pk->data, (u8 *)pix + r0 * w * 2, w, bh, GS_PSM_16, slot, SLOT_W);
		e = draw_texture_flush(e);
		dma_channel_send_chain(DMA_CHANNEL_GIF, pk->data, e - pk->data, 0, 0);
		dma_wait_fast();
		tquad16(tex0, x << 4, (y << 4) + r0 * dh * 16 / h, (x + dw) << 4, (y << 4) + (r0 + bh) * dh * 16 / h, 0, 0,
		        w << 4, bh << 4, 0xFFFFFF, 0xFFFFFF, scaled);
	}
}

// IPU pictures (phase 15): the slot's 8 pages hold a 256x64 CT32 band; each band is sent as a DMA chain of
// 16x16 IMAGE transfers that REF the macroblocks where libmpeg left them (as ps2sdk samples/mpeg/mpeg.c), so the
// EE never touches a pixel, then drawn like gfx_image. The IPU wrote them by DMA: nothing to flush.
void gfx_mb32(const void *pix, int w, int h, int x, int y, int dw, int dh)
{
	static packet_t *vp;
	// per 16x16 block: CNT tag + 5 qwords (A+D tag, TRXPOS, TRXREG, TRXDIR, IMAGE tag) + REF tag = 7; 64 per band.
	// (It said 6: the chain ran 62 qwords past the packet and corrupted the heap, ~5 s into playback in PCSX2.)
	if (slot < 0 || (!vp && !(vp = packet_init(64 * 7 + 8, PACKET_NORMAL)))) return;
	int mbw = (w + 15) >> 4, scaled = dw != w || dh != h;
	unsigned long long tex0 = GS_SET_TEX0(slot >> 6, 4, GS_PSM_32, 8, 6, 0, 0, 0, 0, 0, 0, 0); // TCC 0: vertex alpha
	for (int by = 0; by < h; by += 64)
		for (int bx = 0; bx < w; bx += 256) {
			int bw = w - bx < 256 ? w - bx : 256, bh = h - by < 64 ? h - by : 64;
			flush(); // what is queued draws before the slot is overwritten (PATH3 keeps the order)
			qword_t *v = vp->data;
			DMATAG_CNT(v, 2, 0, 0, 0); v++;
			PACK_GIFTAG(v, GIF_SET_TAG(1, 0, 0, 0, 0, 1), GIF_REG_AD); v++;
			PACK_GIFTAG(v, GS_SET_BITBLTBUF(0, 0, 0, slot >> 6, 4, GS_PSM_32), GS_REG_BITBLTBUF); v++;
			for (int my = by; my < by + bh; my += 16)
				for (int mx = bx; mx < bx + bw; mx += 16) {
					DMATAG_CNT(v, 5, 0, 0, 0); v++;
					PACK_GIFTAG(v, GIF_SET_TAG(3, 0, 0, 0, 0, 1), GIF_REG_AD); v++;
					PACK_GIFTAG(v, GS_SET_TRXPOS(0, 0, mx - bx, my - by, 0), GS_REG_TRXPOS); v++;
					PACK_GIFTAG(v, GS_SET_TRXREG(16, 16), GS_REG_TRXREG); v++;
					PACK_GIFTAG(v, GS_SET_TRXDIR(0), GS_REG_TRXDIR); v++;
					PACK_GIFTAG(v, GIF_SET_TAG(64, 1, 0, 0, 2, 0), 0); v++; // IMAGE, 64 qwords = 16x16 x 4 bytes
					DMATAG_REF(v, 64, (u32)pix + ((my >> 4) * mbw + (mx >> 4)) * 1024, 0, 0, 0); v++;
				}
			DMATAG_END(v, 2, 0, 0, 0); v++;
			PACK_GIFTAG(v, GIF_SET_TAG(1, 1, 0, 0, 0, 1), GIF_REG_AD); v++;
			PACK_GIFTAG(v, 0, GS_REG_TEXFLUSH); v++;
			dma_channel_send_chain(DMA_CHANNEL_GIF, vp->data, v - vp->data, 0, 0);
			dma_wait_fast();
			tquad16(tex0, (x << 4) + bx * dw * 16 / w, (y << 4) + by * dh * 16 / h, (x << 4) + (bx + bw) * dw * 16 / w,
			        (y << 4) + (by + bh) * dh * 16 / h, 0, 0, bw << 4, bh << 4, 0xFFFFFF, 0xFFFFFF, scaled);
		}
}

static void band(const void *pix, int w, int h) // upload one image band (w <= 256, h <= 128) into the slot
{
	flush();
	qword_t *e = draw_texture_transfer(pk->data, (void *)pix, w, h, GS_PSM_16, slot, SLOT_W);
	e = draw_texture_flush(e);
	dma_channel_send_chain(DMA_CHANNEL_GIF, pk->data, e - pk->data, 0, 0);
	dma_wait_fast();
}

void gfx_image_tiled(const unsigned short *tiles, int w, int h, int x, int y) // gfx_tiles_from layout, 1:1 in output px
{
	if (slot < 0) return;
	unsigned long long tex0 = GS_SET_TEX0(slot >> 6, SLOT_W / 64, GS_PSM_16, log2up(SLOT_W), log2up(SLOT_H), 0, 0, 0,
	                                      0, 0, 0, 0);
	for (int ty = 0; ty < h; ty += SLOT_H)
		for (int tx = 0; tx < w; tx += SLOT_W) {
			int tw = w - tx < SLOT_W ? w - tx : SLOT_W, th = h - ty < SLOT_H ? h - ty : SLOT_H;
			band(tiles, tw, th);
			pquad16(tex0, (x + tx) << 4, (y + ty) << 4, (x + tx + tw) << 4, (y + ty + th) << 4, 0, 0, tw << 4, th << 4,
			        0xFFFFFF, 0xFFFFFF, 0);
			tiles += tw * th;
		}
}

void gfx_image_exact(const void *pix, int w, int h, int x, int y)
{
	if (slot < 0 || w > SLOT_W) return;
	unsigned long long tex0 = GS_SET_TEX0(slot >> 6, SLOT_W / 64, GS_PSM_16, log2up(SLOT_W), log2up(SLOT_H), 0, 0, 0,
	                                      0, 0, 0, 0);
	int px = pix_x(x), py = pix_y(y);
	for (int r0 = 0; r0 < h; r0 += SLOT_H) {
		int bh = h - r0 < SLOT_H ? h - r0 : SLOT_H;
		band((const unsigned short *)pix + r0 * w, w, bh);
		pquad16(tex0, px << 4, (py + r0) << 4, (px + w) << 4, (py + r0 + bh) << 4, 0, 0, w << 4, bh << 4, 0xFFFFFF,
		        0xFFFFFF, 0);
	}
}

static void ad(unsigned long long v, int reg) { PACK_GIFTAG(q, v, reg); q++; }

// Own 64x64 target with a Z16 buffer (the screen has none: two 1280x720 CT16 buffers leave no room for one), then
// that target is drawn as a CT16 texture whose cleared texels have A = 0 -> transparent (TEXA), so only the mesh shows
int gfx_mesh(const unsigned short *tex, const gfx_vtx *v, int n, int x, int y)
{
	if (mesh_fb < 0 || slot < 0) return 0;
	if (tex) band(tex, 128, 128); // through the cover slot; PATH3 keeps earlier draws ahead of the upload
	else flush();
	if (!room(24 + n * 3)) return 0;
	ad(GS_SET_FRAME(mesh_fb >> 11, 1, GS_PSM_16, 0), GS_REG_FRAME);
	ad(mesh_z >= 0 ? GS_SET_ZBUF(mesh_z >> 11, GS_ZBUF_16, 0) : GS_SET_ZBUF(0, 0, 1), GS_REG_ZBUF);
	ad(GS_SET_SCISSOR(0, 63, 0, 63), GS_REG_SCISSOR);
	ad(GS_SET_FBA(0), GS_REG_FBA); // the environment's FBA = 1 would set A on the cleared texels too
	ad(GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, ZTEST_METHOD_ALLPASS), GS_REG_TEST);
	prim(GS_PRIM_SPRITE, 0, 0, 0, 0); // clear: colour 0, alpha 0 (A bit 0), Z 0 (1:1 64x64 offscreen)
	rgba_a(0, 0);
	PACK_GIFTAG(q, GIF_SET_XYZ(2048 << 4, 2048 << 4, 0), GIF_REG_XYZ2); q++;
	PACK_GIFTAG(q, GIF_SET_XYZ((2048 + 64) << 4, (2048 + 64) << 4, 0), GIF_REG_XYZ2); q++;
	ad(GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, mesh_z >= 0 ? ZTEST_METHOD_GREATER_EQUAL : ZTEST_METHOD_ALLPASS), GS_REG_TEST);
	if (tex) {
		filter(1); // 128x128 texture on a ~56 px mesh: bilinear
		cur_tex0 = GS_SET_TEX0(slot >> 6, SLOT_W / 64, GS_PSM_16, 7, 7, 0, 0, 0, 0, 0, 0, 0);
		ad(cur_tex0, GS_REG_TEX0);
	}
	prim(GS_PRIM_TRIANGLE, 1, tex != NULL, 0, 0);
	for (int i = 0; i < n; i++) {
		float z = v[i].z < 0 ? 0 : v[i].z > 1 ? 1 : v[i].z;
		rgba_a((unsigned)v[i].r << 16 | v[i].g << 8 | v[i].b, 0x80); // alpha 0x80: A bit 1
		if (tex) uv16((int)(v[i].u * 16), (int)(v[i].v * 16));
		PACK_GIFTAG(q, GIF_SET_XYZ(pix_x16((int)(v[i].x * 16)) + (2048 << 4), pix_y16((int)(v[i].y * 16)) + (2048 << 4),
		                           256 + (unsigned)(z * 65000)), GIF_REG_XYZ2);
		q++;
	}
	// back to the screen, as draw_setup_environment left it (z = {0}: ZBUF masked, Z test always)
	ad(GS_SET_FRAME(fb[back].address >> 11, GFX_W >> 6, GS_PSM_16, 0), GS_REG_FRAME);
	ad(GS_SET_ZBUF(0, 0, 1), GS_REG_ZBUF);
	ad(GS_SET_SCISSOR(view_x, view_x + view_w - 1, view_y, view_y + view_h - 1), GS_REG_SCISSOR);
	ad(GS_SET_FBA(1), GS_REG_FBA);
	ad(GS_SET_TEST(1, ATEST_METHOD_NOTEQUAL, 0, ATEST_KEEP_FRAMEBUFFER, 0, 0, 1, ZTEST_METHOD_ALLPASS), GS_REG_TEST);
	ad(GS_SET_TEXFLUSH(1), GS_REG_TEXFLUSH); // the target was just written: drop cached texels
	ad(GS_SET_TEXA(0, 0, 0x80), GS_REG_TEXA); // CT16 texel alpha: A 0 -> 0, A 1 -> 0x80
	// a malha ja foi montada no tamanho de saida (48x57 pixels no 480p inteiro): copia 1:1
	int mw = pix_x(64), mh = pix_y(64), mx = pix_x(x), my = pix_y(y);
	pquad16(GS_SET_TEX0(mesh_fb >> 6, 1, GS_PSM_16, 6, 6, 1, 0, 0, 0, 0, 0, 0), mx << 4, my << 4, (mx + mw) << 4,
	        (my + mh) << 4, 0, 0, mw << 4, mh << 4, 0xFFFFFF, 0xFFFFFF, 0);
	return 1;
}

void gfx_hstrip(const unsigned short *pix, int w, int h, int y) // w-wide strip (power of 2) repeated across the screen, output px
{
	if (slot < 0 || w > SLOT_W) return;
	unsigned long long tex0 = GS_SET_TEX0(slot >> 6, SLOT_W / 64, GS_PSM_16, log2up(w), log2up(SLOT_H), 0, 0, 0, 0, 0,
	                                      0, 0);
	for (int r0 = 0; r0 < h; r0 += SLOT_H) {
		int bh = h - r0 < SLOT_H ? h - r0 : SLOT_H;
		band(pix + r0 * w, w, bh);
		if (!room(2)) return;
		PACK_GIFTAG(q, GS_SET_CLAMP(0, 1, 0, 0, 0, 0), GS_REG_CLAMP); q++; // U repeats every w texels
		pquad16(tex0, 0, (y + r0) << 4, view_w << 4, (y + r0 + bh) << 4, 0, 0, view_w << 4, bh << 4, 0xFFFFFF, 0xFFFFFF, 0);
		if (!room(1)) return;
		PACK_GIFTAG(q, GS_SET_CLAMP(1, 1, 0, 0, 0, 0), GS_REG_CLAMP); q++;
	}
}

static void text(const gfx_font *f, int x, int y, const char *s, unsigned rgb, int chrome)
{
	const gfx_font *af = active_font_for(f);
	int tr = tracking_px();
	x = pix_x(x), y = pix_y(y - cv_on); // daqui em diante tudo em pixels: cada letra e desenhada 1:1
	                                    // (1 ponto acima: o meio das maiusculas fica na altura da letra do 720p)
	// chrome: canvas .chrome-text stops; white -> #E3EAF8 above the split, #9FADCB -> #F2F6FF below it
	int split = y + af->asc * 55 / 100, bot = y + af->line_h;
	for (int x0 = x; *s;) {
		if (*s == '\n') { x = x0; y += af->line_h; split += af->line_h; bot += af->line_h; s++; continue; }
		int gi = next_glyph(af, &s);
		if (gi < 0) continue;
		const gfx_glyph *g = &af->g[gi];
		if (!g->w) { x += g->adv + tr; continue; }
		int gx0 = x + g->xo, gy0 = y + g->yo, gx1 = gx0 + g->w, gy1 = gy0 + g->h;
		if (!chrome) {
			pquad16(font_tex0, gx0 << 4, gy0 << 4, gx1 << 4, gy1 << 4, g->u << 4, g->v << 4, (g->u + g->w) << 4,
			        (g->v + g->h) << 4, rgb, rgb, 0);
		} else {
			int top = split - y, all = bot - y;
			unsigned ca = 0xFFFFFF, cb = 0xE3EAF8, cc = 0x9FADCB, cd = 0xF2F6FF;
			#define AT(yy) ((yy) < split ? lerp(ca, cb, (yy) - y, top) : lerp(cc, cd, (yy) - split, all - top))
			int ys = gy0 < split && gy1 > split ? split : gy1; // first part ends at the split when the glyph spans it
			pquad16(font_tex0, gx0 << 4, gy0 << 4, gx1 << 4, ys << 4, g->u << 4, g->v << 4, (g->u + g->w) << 4,
			        (g->v + ys - gy0) << 4, AT(gy0), ys == split ? cb : AT(gy1), 0);
			if (ys < gy1)
				pquad16(font_tex0, gx0 << 4, ys << 4, gx1 << 4, gy1 << 4, g->u << 4, (g->v + ys - gy0) << 4,
				        (g->u + g->w) << 4, (g->v + g->h) << 4, cc, AT(gy1), 0);
			#undef AT
		}
		x += g->adv + tr;
	}
}
void gfx_text(const gfx_font *f, int x, int y, const char *s, unsigned rgb) { text(f, x, y, s, rgb, 0); }
void gfx_text_chrome(const gfx_font *f, int x, int y, const char *s) { text(f, x, y, s, 0, 1); }

void gfx_end(void)
{
	PACK_GIFTAG(tag, GIF_SET_TAG(q - tag - 1, 1, 0, 0, 0, 1), GIF_REG_AD);
	send(q);
}

void gfx_shutdown(void) // before launching another ELF: remove the vsync handler that points into this one
{
	DisableIntc(INTC_VBLANK_S);
	if (vsync_handler_id >= 0) RemoveIntcHandler(INTC_VBLANK_S, vsync_handler_id);
	vsync_handler_id = -1;
	if (s_osd_changed) { // devolve ao proximo programa a saida de video configurada no console
		SetOsdConfigParam(&s_osd_orig);
		s_osd_changed = 0;
	}
}

void gfx_flip(void)
{
	while (PollSema(vsync_sema) >= 0) {} // drop a vblank that already passed: wait for the next one
	WaitSema(vsync_sema);
	graph_set_framebuffer(0, fb[back].address, GFX_W, GS_PSM_16, 0, 0);
	graph_set_framebuffer(1, fb[back].address, GFX_W, GS_PSM_16, 0, 0);
	back ^= 1;
}
#endif
