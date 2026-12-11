#ifndef PS2L_THEME_H
#define PS2L_THEME_H

#include <tamtypes.h>

#define THEME_MAX_NAME 32
#define THEME_MAX_KEY  32
#define THEME_MAX_PATH 256
#define THEME_MAX_TOTAL 32

/* ─── Paleta de Cores Dinâmica (11 Cores NULD v1.3) ─── */
typedef struct {
    unsigned bg;      /* fondo: plano de fundo geral */
    unsigned panel;   /* panel: cartões, modais, painéis elevados */
    unsigned row;     /* fila: linha selecionada e moldura de opções inativas */
    unsigned edge;    /* borde: bordas de 1px e linhas divisórias */
    unsigned dim;     /* tenue: itens desmarcados ou desligados */
    unsigned text;    /* texto: títulos e textos principais */
    unsigned text2;   /* texto2: textos secundários e linhas não em foco */
    unsigned label;   /* etiqueta: seriais, contadores e rodapé mono */
    unsigned accent;  /* acento: cor de seleção / destaque */
    unsigned steel;   /* acero: preenchimentos neutros ativos e trilhos */
    unsigned inv;     /* inverso: texto sobre preenchimento acento ou texto */
} ThemePalette;

/* ─── Definição de Tema ─── */
typedef struct {
    char key[THEME_MAX_KEY];          /* Identificador único (ex: "nuld", "torres", "ocaso") */
    char name[THEME_MAX_NAME];        /* Nome legível (ex: "NULD", "Torres", "Ocaso") */
    char base[THEME_MAX_KEY];         /* Tema base de herança */
    char image_path[THEME_MAX_PATH];  /* Caminho do fundo (fondo.jpg / fondo.png) */
    ThemePalette pal;                 /* Paleta de cores do tema */
    int is_custom;                    /* 0 = built-in, 1 = pasta THEMES/ */
    int accent_is_cover;              /* 1 = "acento = portada" (dinâmico da capa) */
    int has_image;                    /* 1 se possui imagem de fundo */
    int hub_cards;                    /* 1 = caixas de PS2 completas; 0 = modo limpo (somente ícones) */
    int hub_icon_size;                /* Tamanho customizado do ícone ativo em px (0 = padrão) */
    char dir[THEME_MAX_PATH];         /* Pasta onde o theme.ini foi achado ("" = tema do programa) */
} ThemeDef;

/* Paleta ativa global acessível pela GPU/UI */
extern ThemePalette g_theme_pal;

/* Macros Dinâmicas de Cores do Sistema */
#define BG       (g_theme_pal.bg)
#define PANEL    (g_theme_pal.panel)
#define ROW      (g_theme_pal.row)
#define EDGE     (g_theme_pal.edge)
#define DIM      (g_theme_pal.dim)
#define TEXT     (g_theme_pal.text)
#define FG       (g_theme_pal.text)
#define TEXT2    (g_theme_pal.text2)
#define LABEL    (g_theme_pal.label)
#define MUTED    (g_theme_pal.label)
#define ACID     (g_theme_pal.accent)
#define ACCENT   (g_theme_pal.accent)
#define STEEL    (g_theme_pal.steel)
#define INVERSO  (g_theme_pal.inv)

/* Constantes Canônicas NULD (Fallback / Legado) */
#define NULD_BG      0x06070A
#define NULD_PANEL   0x0C0E12
#define NULD_ROW     0x161A21
#define NULD_EDGE    0x2A303A
#define NULD_DIM     0x4A515C
#define NULD_FG      0xE6E8EC
#define NULD_MUTED   0x8A919C
#define NULD_ACID    0xC8FF2E

/* Dimensões de Capas NULD (720p) */
#define COVER_LW 256
#define COVER_LH 368
#define COVER_SW 184
#define COVER_SH 264
#define CAROUSEL_D (COVER_SW + 28)
#define CAROUSEL_CY 376

/* Funções de Gerenciamento de Temas */
void theme_init(void);
void theme_scan(void);
int  theme_get_count(void);
const ThemeDef *theme_get(int idx);
const ThemeDef *theme_get_current(void);
int  theme_get_current_index(void);
int  theme_set_current_by_index(int idx);
int  theme_set_current_by_key(const char *key);
void theme_tick(float dt);
void theme_draw_bg(void);
int  theme_has_bg_image(void);
int  theme_has_animated_bg(void);
int  theme_is_curved(void);
int  theme_has_footer_bar(void);
int  theme_has_hub_cards(void);
int  theme_hub_icon_size(void);
void theme_apply_hub_icons(int idx);
#define THEME_KEY_SLY_COOPER "slycooper"
#define THEME_KEY_SLYCOOPER  "slycooper"

int  theme_is_sly_cooper(void);
int  theme_is_techstep(void);
int  theme_is_dragonball(void);
int  theme_is_dragonball_z(void);
int  theme_is_techstep_layout(void);
void theme_draw_techstep_num(int num, int x, int y, int h, unsigned rgb);
void theme_draw_techstep_sel(int x, int y, int w, int h, int is_sel, int front);
void theme_draw_sly_mask(float cx, float cy, float r, unsigned outline_col, unsigned eye_col, int fill);
void theme_draw_ps_hint_icon(int key_icon, float cx, float cy, unsigned default_ring, unsigned default_icon);
void theme_halo(int x, int y, int w, int h, unsigned rgb, int grow);
void theme_cover_update(const unsigned short *pix, int w, int h);
unsigned theme_accent(void);
unsigned theme_accent_contrast_text(void);

#endif /* PS2L_THEME_H */
