#ifndef PS2L_PAD_ART_H
#define PS2L_PAD_ART_H

/*
 * pad_art.h — Desenho vetorial estilizado do DualShock 2 (PS2 Hub)
 * Adaptado do formato de arte em curvas/triângulos do RIPPS2 (build 166).
 */

enum {
    PA_GLASS = 0, /* corpo transparente do controle */
    PA_RECESS,    /* concavidades do D-Pad, botões frontais e analógicos */
    PA_EDGE,      /* contorno externo principal */
    PA_DETAIL,    /* costuras, linhas de detalhe e símbolos */
    PA_LIT,       /* botão ou direcional iluminado/selecionado */
    PA_LITFILL,   /* preenchimento da face do botão iluminado */
    PA_GLOW,      /* brilho suave ao redor da carcaça */
    PA_KEY        /* face sólida do botão para mascarar guias */
};

enum {
    PA_F_L2 = 0, PA_F_L1, PA_F_UP, PA_F_LEFT, PA_F_RIGHT, PA_F_DOWN, PA_F_L3,
    PA_F_R2, PA_F_R1, PA_F_TRIANGLE, PA_F_SQUARE, PA_F_CIRCLE, PA_F_CROSS, PA_F_R3,
    PA_F_SELECT, PA_F_START, PA_F_LSTICK, PA_F_RSTICK,
    PA_F_COUNT
};
#define PA_F_PER_SIDE 7

typedef struct {
    float cx, cy, width;
    struct {
        float x, y, w, h;
        float lx[3], ly[3];
        const char *name;
    } f[PA_F_COUNT];
} padart_layout_t;

/* Calcula a disposição do controle e das caixas de campos para 720p */
void pad_art_layout(float x0, float y0, float x1, float y1, float fieldW, float fieldH, padart_layout_t *L);

/* Renderiza o DualShock 2 centrado em (cx, cy) com largura width */
void pad_art_draw(float cx, float cy, float width, unsigned lit, const float *sticks);

/* Retorna a altura proporcional do controle para a largura informada */
float pad_art_height(float width);

/* Obtém o ponto de ancoragem no controle onde a linha guia do campo f conecta */
void pad_art_anchor(int f, float cx, float cy, float width, float *x, float *y);

/* Retorna o ID de botão DS2 correspondente ao campo (PAD_B_*), ou -1 para analógico */
int pad_art_button(int f);

#endif /* PS2L_PAD_ART_H */
