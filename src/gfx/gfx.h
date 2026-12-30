#pragma once
#include <gs_psm.h>
// Render engine: 1280x720 CT16 double buffer, PATH3, one GIF packet per frame. Colours are 0xRRGGBB everywhere
// (textured draws modulate a white texel by that colour). Alpha: 0..0x80, set by gfx_alpha (0x80 = opaque).
#define GFX_W 1280
#define GFX_H 720
#define GFX_GLYPHS 167 // ASCII 32-126, then GFX_EXTRAS Latin-1 letters (font_extras, tools/font.py)
#define GFX_EXTRAS 72

typedef struct { unsigned long long tex0; } gfx_tex;
typedef struct { unsigned short u, v; unsigned char w, h; signed char xo, yo; unsigned char adv; } gfx_glyph;
typedef struct { const gfx_glyph *g; int line_h, asc; } gfx_font;
// Archivo 700 at 125 % 38 px, Archivo 500 17 px, IBM Plex Mono 14 px, Michroma 60 px ("NULD" only) — font_data.c
extern const gfx_font gfx_font_title, gfx_font_ui, gfx_font_mono, gfx_font_logo;

#define GFX_VIDEO_MODE_COUNT 20
#define GFX_VIDEO_IS_VGA(m) ((m) >= 7 && (m) < GFX_VIDEO_MODE_COUNT)
#define GFX_VIDEO_IS_SD(m)  ((m) == 3 || (m) == 4 || (m) == 6)

int gfx_init(void); // video mode, black screen, atlases, vsync semaphore; returns 0 if VRAM could not hold them
int gfx_init_mode(int video_mode); // 0..6 Component/HDMI/Auto, 7..19 VGA (see gfx.c)
void gfx_set_video_mode(int video_mode); // live switch between frames
int gfx_get_video_mode(void);
const char *gfx_video_mode_name(int video_mode);
int gfx_w(void);     // largura em pontos (1280 em 720p, 960 em 1080i e no 480p inteiro, 640..720 em SD/EDTV)
int gfx_h(void);     // altura em pontos (720 em 720p, 540 em 1080i e no 480p inteiro, 448..576 em SD/EDTV)
int gfx_pix_w(void); // a mesma area em pixels da saida (720x480 em 480p): para imagens geradas no tamanho final
int gfx_pix_h(void);
int gfx_pix_y(int y); // a linha de pixel onde cai o ponto y, com o mesmo arredondamento dos retangulos
// Menu em 480p (modo 2): 1 = inteiro, 960x540 pontos desenhados em 720x480 pixels com letra propria (padrao);
// 0 = letra grande, 720x480 pontos, como ate a 1.0.87. Vale na hora. Nos outros modos nao muda nada.
void gfx_set_menu480(int full);
int gfx_console_rgb(void); // 1 = o console esta em RGB (a escolha do usuario, nao a troca feita para os modos HD)
void gfx_set_tv_wide(int wide); // formato da TV: 1 = 16:9, 0 = 4:3 (so muda imagens nos modos SD)
// Encolhe a caixa de uma imagem, sem mudar o centro, para ela sair na proporcao certa na TV
void gfx_fit_image(int *x, int *y, int *w, int *h);
// Tamanho, em pixels da saida, da caixa dada em pontos
void gfx_box_pixels(int x, int y, int w, int h, int *pw, int *ph);
int gfx_is_sd(void); // 1 quando largura < 1280 (SD/EDTV/1080i), 0 em 720p
// Ajuste de tela (overscan) por modo de video: tamanho pct (GFX_ADJ_MIN_PCT..100) e deslocamento em pixels
// a partir do centro. gfx_w()/gfx_h() passam a ser o tamanho da area visivel. Aplica na hora se for o modo atual.
#define GFX_ADJ_MIN_PCT 80
void gfx_screen_adjust_set(int video_mode, int x, int y, int pct);
void gfx_screen_adjust_get(int video_mode, int *x, int *y, int *pct);
void gfx_crt(int on); // 1 = 480i / 576i for CRTs (same 1280x720 coordinates, scaled), 0 = 720p; between frames
// Uploads a texture into the VRAM pool. psm: GS_PSM_8 (clut = 256 ABGR words), GS_PSM_4 (clut = 16), GS_PSM_16
// (clut = NULL). pix and clut must be 16-byte aligned. Returns 0, changing nothing, if it does not fit.
int gfx_tex_upload(gfx_tex *t, const void *pix, int w, int h, int psm, const unsigned *clut);

void gfx_begin(void);        // starts the frame on the back buffer
void gfx_alpha(int a);       // alpha for what follows: 0x80 = opaque, less = blended
void gfx_tracking(int px);   // extra pixels after every glyph (letter spacing), 0 = font default
void gfx_rect(int x, int y, int w, int h, unsigned rgb);
void gfx_grad(int x, int y, int w, int h, unsigned a, unsigned b, int vertical); // a -> b, left-right or top-bottom
void gfx_rrect(int x, int y, int w, int h, int r, unsigned top, unsigned bottom); // rounded rect; pill: r = h / 2
void gfx_line(float x0, float y0, float x1, float y1, unsigned rgb, int a0, int a1); // anti-aliased, alpha a0 -> a1
void gfx_ribbon(const float *px, const float *py, int n, float width, unsigned rgb, int a); // soft thick polyline
void gfx_stroke(const float *px, const float *py, int n, float width, unsigned rgb); // solid thick polyline, soft edge
void gfx_add(int on);        // 1: what follows adds its light to the picture (Cs * As + Cd); 0: normal blending
void gfx_strip(const float *xy, const unsigned *rgb, int n); // gouraud triangle strip (curtains, ribbons of light)
void gfx_scissor(int x0, int y0, int x1, int y1); // draw only inside this rectangle (inclusive) until the next call
// vector glyph (logo_data.c): triangles + contours (AA edges), font units y up, at (ox + x * s, oy - y * s)
void gfx_vmesh(const short *v, int nv, const unsigned short *tri, int ntri, const unsigned short *ctr, int nctr,
               float ox, float oy, float s, unsigned rgb);
// UI atlas entry (ui_data.h UI_*) at native size, or stretched to w x h with a vertical gradient (glows, sparkles)
void gfx_icon(int id, int x, int y, unsigned rgb);
void gfx_icon_scaled(int id, int x, int y, int w, int h, unsigned top, unsigned bottom);
void gfx_hub_icon(int id, int x, int y, int size, unsigned rgb);
void gfx_sly_logo(int x, int y, int w, int h);
int  gfx_hub_icons_upload(const void *pix, int psm, const unsigned *clut, int is_custom);
void gfx_hub_icons_reset(void);
void gfx_orb(int x, int y, int size); // chrome orb, size px wide (pixel-exact at 56 and 110)
void gfx_glow(int x, int y, int w, int h, unsigned top, unsigned bottom); // soft radial glow, 256 alpha levels
void gfx_dither(int on); // GS dither for what follows: soft gradients and glows on, text / covers / orb off
void gfx_sprite(const gfx_tex *t, int x, int y, int w, int h, int u, int v, int uw, int vh, unsigned rgb);
// Streams a CT16 image (w <= 256, any h) from EE RAM in 128-line bands and draws it at (x, y) sized dw x dh:
// pixel-exact when dw x dh == w x h, bilinear otherwise. pix must be 16-byte aligned and written back from the
// D-cache (SyncDCache once after loading); it is read by DMA during this call.
void gfx_image(const void *pix, int w, int h, int x, int y, int dw, int dh);
// imagem ja no tamanho de gfx_box_pixels(x, y, ...): um ponto da imagem = um pixel da saida
void gfx_image_exact(const void *pix, int w, int h, int x, int y);
// Pre-dithered backgrounds (docs/image-quality.md): Floyd-Steinberg straight to RGB555, col() gives 0..255 floats
typedef void (*gfx_color_fn)(int x, int y, float *rgb, void *u);
void gfx_fs_dither(unsigned short *dst, int w, int h, gfx_color_fn col, void *u); // CT16 pixels, bit 15 set
void gfx_tiles_from(unsigned short *tiles, const unsigned short *lin, int w, int h); // reorder into 256x128 tiles
// A picture as the IPU decodes it (ps2sdk libmpeg: RGBA32 in 16x16 macroblocks, row-major) at (x, y) sized dw x dh,
// bilinear when scaled. Streamed in 256x64 CT32 bands straight from pix by DMA; pix 16-byte aligned, not in the D-cache.
void gfx_mb32(const void *pix, int w, int h, int x, int y, int dw, int dh);
// these two take output pixels, not points (gfx_pix_w/h): dithered pictures must not be scaled
void gfx_image_tiled(const unsigned short *tiles, int w, int h, int x, int y);     // any size, 1:1, pixel-exact
void gfx_hstrip(const unsigned short *pix, int w, int h, int y); // w-px strip (power of 2) tiled across the width
// 3D mesh (save icons): triangle list in a 64x64 box, x/y in box pixels, z 0..1 (1 = nearest), u/v texels of a
// 128x128 CT16 texture (NULL: untextured), r/g/b GS colour (0x80 = x1). Drawn with a Z buffer into an own 64x64
// target, then blended at (x, y) with the current alpha. Returns 0 if its VRAM could not be reserved.
typedef struct { float x, y, z, u, v; unsigned char r, g, b; } gfx_vtx;
int gfx_mesh(const unsigned short *tex, const gfx_vtx *v, int n, int x, int y);
// UTF-8 text; y = top of the line. chrome: the canvas's chrome fill (white over steel, split at 55 % of the ascent)
void gfx_text(const gfx_font *f, int x, int y, const char *s, unsigned rgb);
void gfx_text_chrome(const gfx_font *f, int x, int y, const char *s);
int gfx_text_width(const gfx_font *f, const char *s); // first line, in points, with the current tracking
int gfx_text_fit(const gfx_font *f, const char *s, int max_w); // how many bytes of the first line of s fit in max_w
int gfx_text_height(const gfx_font *f); // line height, in points, of the letters the current mode really uses
int gfx_text_mid(const gfx_font *f); // from the top of the line to the middle of the capital letters, in points
void gfx_end(void);   // sends the frame and waits until the GS has drawn it
void gfx_flip(void);
int gfx_vsync_sema_id(void); /* diagnostico (vigia) */
void gfx_shutdown(void); // remove the vsync interrupt handler before LoadELFFromFile / ExecPS2  // sleeps until vsync (other threads run meanwhile) and shows the frame just drawn
