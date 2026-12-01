#include "ui/pad_art.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "input/padfile.h"

#include <math.h>
#include <string.h>

#define PA_W       1110.0f
#define PA_TOP     (-272.0f)
#define PA_BOTTOM  416.0f
#define PA_PI      3.14159265f
#define PA_SAMPLES 6

typedef struct {
    float s, ox, oy;
} pa_view_t;

/* Metade direita do contorno do DualShock 2 (tracado de foto) */
static const float paOutline[][2] = {
    {0, -150}, {150, -152}, {205, -170}, {250, -195}, {320, -208}, {395, -204}, {465, -176}, {522, -118}, {552, -36},
    {550, 56}, {536, 140}, {550, 238}, {544, 328}, {514, 390}, {454, 412}, {394, 394}, {350, 338}, {326, 276}, {300, 238},
    {270, 268}, {232, 296}, {188, 306}, {142, 294}, {104, 262}, {76, 226}, {40, 214}, {0, 213}
};
#define PA_HALF ((int)(sizeof(paOutline) / sizeof(paOutline[0])))
#define PA_RING (2 * PA_HALF - 2)
#define PA_PTS  (PA_RING * PA_SAMPLES)

static float paCurve[PA_PTS][2];
static unsigned short paTris[PA_PTS - 2][3];
static int paTriCount = -1;

#define HOUSE_X  355.0f
#define HOUSE_Y  (-16.0f)
#define HOUSE_R  196.0f
#define STICK_X  190.0f
#define STICK_Y  172.0f
#define FACE_R   41.0f
#define FACE_D   96.0f

static void paRingPoint(int i, float *x, float *y)
{
    i = ((i % PA_RING) + PA_RING) % PA_RING;
    if (i < PA_HALF) {
        *x = paOutline[i][0];
        *y = paOutline[i][1];
    } else {
        int j = 2 * PA_HALF - 2 - i;
        *x = -paOutline[j][0];
        *y = paOutline[j][1];
    }
}

static float paCross(const float *o, const float *a, const float *b)
{
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

static void paPrepare(void)
{
    int i, s, n, idx[PA_PTS], guard;

    if (paTriCount >= 0)
        return;

    for (i = 0; i < PA_RING; i++) {
        float p0[2], p1[2], p2[2], p3[2];
        paRingPoint(i - 1, &p0[0], &p0[1]);
        paRingPoint(i, &p1[0], &p1[1]);
        paRingPoint(i + 1, &p2[0], &p2[1]);
        paRingPoint(i + 2, &p3[0], &p3[1]);
        for (s = 0; s < PA_SAMPLES; s++) {
            float t = (float)s / PA_SAMPLES, t2 = t * t, t3 = t2 * t, *q = paCurve[i * PA_SAMPLES + s];
            for (int c = 0; c < 2; c++)
                q[c] = 0.5f * (2 * p1[c] + (-p0[c] + p2[c]) * t + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * t2 +
                               (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * t3);
        }
    }

    for (i = 0; i < PA_PTS; i++)
        idx[i] = i;
    n = PA_PTS;
    paTriCount = 0;
    for (i = 0, guard = 0; n > 3 && guard < 4 * PA_PTS * PA_PTS; guard++) {
        int a = idx[(i + n - 1) % n], b = idx[i % n], c = idx[(i + 1) % n], j, ear = paCross(paCurve[a], paCurve[b], paCurve[c]) > 0;
        for (j = 0; ear && j < n; j++) {
            int p = idx[j];
            if (p == a || p == b || p == c)
                continue;
            if (paCross(paCurve[a], paCurve[b], paCurve[p]) > 0 && paCross(paCurve[b], paCurve[c], paCurve[p]) > 0 &&
                paCross(paCurve[c], paCurve[a], paCurve[p]) > 0)
                ear = 0;
        }
        if (ear) {
            paTris[paTriCount][0] = (unsigned short)a;
            paTris[paTriCount][1] = (unsigned short)b;
            paTris[paTriCount][2] = (unsigned short)c;
            paTriCount++;
            for (j = i % n; j < n - 1; j++)
                idx[j] = idx[j + 1];
            n--;
        } else
            i++;
    }
    if (n == 3) {
        paTris[paTriCount][0] = (unsigned short)idx[0];
        paTris[paTriCount][1] = (unsigned short)idx[1];
        paTris[paTriCount][2] = (unsigned short)idx[2];
        paTriCount++;
    }
}

static void pad_tone_color(int tone, float shade, unsigned *rgb, int *alpha)
{
    unsigned sel = ACCENT;
    unsigned txt = TEXT;
    unsigned edge = EDGE;
    unsigned panel = PANEL;

    switch (tone) {
        case PA_GLASS:
            *rgb = panel;
            *alpha = 0x24 - (int)(shade * 0x10);
            if (*alpha < 8) *alpha = 8;
            break;
        case PA_RECESS:
            *rgb = 0x000000;
            *alpha = 0x36;
            break;
        case PA_EDGE:
            *rgb = sel;
            *alpha = 0x7A;
            break;
        case PA_DETAIL:
            *rgb = edge;
            *alpha = 0x5C;
            break;
        case PA_LIT:
            *rgb = txt;
            *alpha = 0x80;
            break;
        case PA_LITFILL:
            *rgb = sel;
            *alpha = 0x54;
            break;
        case PA_GLOW:
            *rgb = sel;
            *alpha = 0x1C;
            break;
        case PA_KEY:
        default:
            *rgb = panel;
            *alpha = 0x76;
            break;
    }
}

static void paLine(const pa_view_t *v, float x1, float y1, float x2, float y2, int tone)
{
    unsigned rgb;
    int a;
    pad_tone_color(tone, 0.0f, &rgb, &a);
    gfx_line(v->ox + x1 * v->s, v->oy + y1 * v->s, v->ox + x2 * v->s, v->oy + y2 * v->s, rgb, a, a);
}

static void paTri(const pa_view_t *v, float x1, float y1, float x2, float y2, float x3, float y3, int tone)
{
    float xy[6] = {
        v->ox + x1 * v->s, v->oy + y1 * v->s,
        v->ox + x2 * v->s, v->oy + y2 * v->s,
        v->ox + x3 * v->s, v->oy + y3 * v->s
    };
    unsigned rgb;
    int a;
    pad_tone_color(tone, 0.0f, &rgb, &a);
    unsigned colors[3] = {rgb, rgb, rgb};
    gfx_alpha(a);
    gfx_strip(xy, colors, 3);
    gfx_alpha(0x80);
}

static void paPoly(const pa_view_t *v, const float (*p)[2], int n, int edge, int fill)
{
    int i;
    if (fill >= 0)
        for (i = 1; i + 1 < n; i++)
            paTri(v, p[0][0], p[0][1], p[i][0], p[i][1], p[i + 1][0], p[i + 1][1], fill);
    if (edge >= 0)
        for (i = 0; i < n; i++)
            paLine(v, p[i][0], p[i][1], p[(i + 1) % n][0], p[(i + 1) % n][1], edge);
}

static void paArc(const pa_view_t *v, float cx, float cy, float r, float a0, float a1, int tone)
{
    int i, n = (int)(fabsf(a1 - a0) * r * v->s / 3.0f) + 8;
    float px = cx + r * cosf(a0), py = cy + r * sinf(a0);
    for (i = 1; i <= n; i++) {
        float a = a0 + (a1 - a0) * i / n, x = cx + r * cosf(a), y = cy + r * sinf(a);
        paLine(v, px, py, x, y, tone);
        px = x;
        py = y;
    }
}

static void paDisc(const pa_view_t *v, float cx, float cy, float r, int edge, int fill)
{
    float p[48][2];
    int i, n = 24 + (int)(r * v->s / 4.0f);
    if (n > 48)
        n = 48;
    for (i = 0; i < n; i++) {
        p[i][0] = cx + r * cosf(2 * PA_PI * i / n);
        p[i][1] = cy + r * sinf(2 * PA_PI * i / n);
    }
    paPoly(v, (const float(*)[2])p, n, edge, fill);
}

static void paRoundRect(const pa_view_t *v, float x0, float y0, float x1, float y1, float c, int edge, int fill)
{
    const float p[8][2] = {
        {x0 + c, y0}, {x1 - c, y0}, {x1, y0 + c}, {x1, y1 - c},
        {x1 - c, y1}, {x0 + c, y1}, {x0, y1 - c}, {x0, y0 + c}
    };
    paPoly(v, p, 8, edge, fill);
}

static void paTurn(float cx, float cy, int r, float x, float y, float *ox, float *oy)
{
    float dx = x, dy = y, t;
    while (r-- > 0) {
        t = dx;
        dx = -dy;
        dy = t;
    }
    *ox = cx + dx;
    *oy = cy + dy;
}

static void paCrossRecess(const pa_view_t *v, float cx, float cy, float half, float w)
{
    const float c = w * 0.4f;
    const float arm[6][2] = {{-w, -w}, {-w, -half + c}, {-w + c, -half}, {w - c, -half}, {w, -half + c}, {w, -w}};
    float p[20][2], q[6][2];
    int r, i;

    for (r = 0; r < 4; r++) {
        for (i = 0; i < 6; i++)
            paTurn(cx, cy, r, arm[i][0], arm[i][1], &q[i][0], &q[i][1]);
        paPoly(v, (const float(*)[2])q, 6, -1, PA_RECESS);
        for (i = 0; i < 5; i++) {
            p[r * 5 + i][0] = q[i][0];
            p[r * 5 + i][1] = q[i][1];
        }
    }
    {
        const float m[4][2] = {{cx - w, cy - w}, {cx + w, cy - w}, {cx + w, cy + w}, {cx - w, cy + w}};
        paPoly(v, m, 4, -1, PA_RECESS);
    }
    paPoly(v, (const float(*)[2])p, 20, PA_DETAIL, -1);
}

static void paDpadKey(const pa_view_t *v, float cx, float cy, int r, int lit)
{
    static const float key[5][2] = {{-33, -104}, {33, -104}, {33, -46}, {0, -24}, {-33, -46}};
    float p[5][2];
    int i;
    for (i = 0; i < 5; i++)
        paTurn(cx, cy, r, key[i][0], key[i][1], &p[i][0], &p[i][1]);
    paPoly(v, (const float(*)[2])p, 5, lit ? PA_LIT : PA_DETAIL, lit ? PA_LITFILL : PA_KEY);
    {
        float a[3][2];
        paTurn(cx, cy, r, -10, -124, &a[0][0], &a[0][1]);
        paTurn(cx, cy, r, 10, -124, &a[1][0], &a[1][1]);
        paTurn(cx, cy, r, 0, -136, &a[2][0], &a[2][1]);
        paPoly(v, (const float(*)[2])a, 3, PA_DETAIL, -1);
    }
}

static void paFaceButton(const pa_view_t *v, float x, float y, int symbol, int lit)
{
    int t = lit ? PA_LIT : PA_DETAIL;
    paDisc(v, x, y, FACE_R, lit ? PA_LIT : PA_EDGE, lit ? PA_LITFILL : PA_KEY);
    switch (symbol) {
        case 0: { /* triangle */
            const float p[3][2] = {{x, y - 22}, {x + 20, y + 13}, {x - 20, y + 13}};
            paPoly(v, p, 3, t, -1);
            break;
        }
        case 1: /* circle */
            paArc(v, x, y, 19, 0, 2 * PA_PI, t);
            break;
        case 2: /* cross */
            paLine(v, x - 15, y - 15, x + 15, y + 15, t);
            paLine(v, x - 15, y + 15, x + 15, y - 15, t);
            break;
        default: { /* square */
            const float p[4][2] = {{x - 15, y - 15}, {x + 15, y - 15}, {x + 15, y + 15}, {x - 15, y + 15}};
            paPoly(v, p, 4, t, -1);
        }
    }
}

static void paStick(const pa_view_t *v, float x, float y, int lit, float dx, float dy)
{
    paDisc(v, x, y, 128, PA_EDGE, PA_RECESS);
    paArc(v, x, y, 112, 0, 2 * PA_PI, PA_DETAIL);
    x += dx * 26;
    y += dy * 26;
    paDisc(v, x, y, 88, lit ? PA_LIT : PA_EDGE, lit ? PA_LITFILL : PA_KEY);
    paArc(v, x, y, 62, 0, 2 * PA_PI, lit ? PA_LIT : PA_DETAIL);
}

static void paGlowPoint(const pa_view_t *v, int i, float *out)
{
    const float *p = paCurve[((i % PA_PTS) + PA_PTS) % PA_PTS];
    const float *a = paCurve[((i - 1) % PA_PTS + PA_PTS) % PA_PTS];
    const float *b = paCurve[(i + 1) % PA_PTS];
    float nx = b[1] - a[1], ny = -(b[0] - a[0]), l = sqrtf(nx * nx + ny * ny), d = 2.0f / v->s;
    if (l <= 0) {
        out[0] = p[0];
        out[1] = p[1];
        return;
    }
    if (nx * p[0] + ny * (p[1] - 70.0f) < 0)
        nx = -nx, ny = -ny;
    out[0] = p[0] + nx / l * d;
    out[1] = p[1] + ny / l * d;
}

static void paView(pa_view_t *v, float cx, float cy, float width)
{
    v->s = width / PA_W;
    v->ox = cx;
    v->oy = cy - (PA_TOP + PA_BOTTOM) * 0.5f * v->s;
}

float pad_art_height(float width)
{
    return (PA_BOTTOM - PA_TOP) * width / PA_W;
}

#define LIT(f) ((lit >> (f)) & 1)

void pad_art_draw(float cx, float cy, float width, unsigned lit, const float *sticks)
{
    static const float zero[4] = {0, 0, 0, 0};
    pa_view_t v;
    int i, side;

    paPrepare();
    paView(&v, cx, cy, width);
    if (sticks == NULL)
        sticks = zero;

    /* Ombros: L2/R2 no fundo, L1/R1 na frente */
    for (side = -1; side <= 1; side += 2) {
        int l2 = side < 0 ? LIT(PA_F_L2) : LIT(PA_F_R2), l1 = side < 0 ? LIT(PA_F_L1) : LIT(PA_F_R1);
        float a = side * 432.0f, b = side * 250.0f, x0 = a < b ? a : b, x1 = a < b ? b : a;
        paRoundRect(&v, x0 + 12, -270, x1 - 12, -236, 12, l2 ? PA_LIT : PA_EDGE, l2 ? PA_LITFILL : PA_KEY);
        paRoundRect(&v, x0, -234, x1, -196, 14, l1 ? PA_LIT : PA_EDGE, l1 ? PA_LITFILL : PA_KEY);
    }

    /* Corpo de vidro e contorno */
    for (i = 0; i < paTriCount; i++)
        paTri(&v, paCurve[paTris[i][0]][0], paCurve[paTris[i][0]][1],
                  paCurve[paTris[i][1]][0], paCurve[paTris[i][1]][1],
                  paCurve[paTris[i][2]][0], paCurve[paTris[i][2]][1], PA_GLASS);

    for (i = 0; i < PA_PTS; i++) {
        float a[2], b[2];
        paGlowPoint(&v, i, a);
        paGlowPoint(&v, i + 1, b);
        paLine(&v, a[0], a[1], b[0], b[1], PA_GLOW);
        paLine(&v, paCurve[i][0], paCurve[i][1], paCurve[(i + 1) % PA_PTS][0], paCurve[(i + 1) % PA_PTS][1], PA_EDGE);
    }

    /* Costuras das carcaças */
    paArc(&v, -HOUSE_X, HOUSE_Y, HOUSE_R, -0.95f, 0.28f, PA_DETAIL);
    paArc(&v, HOUSE_X, HOUSE_Y, HOUSE_R, PA_PI - 0.28f, PA_PI + 0.95f, PA_DETAIL);
    paArc(&v, -HOUSE_X, HOUSE_Y, HOUSE_R, 1.55f, 2.45f, PA_DETAIL);
    paArc(&v, HOUSE_X, HOUSE_Y, HOUSE_R, 0.69f, 1.59f, PA_DETAIL);

    /* D-Pad */
    paCrossRecess(&v, -HOUSE_X, HOUSE_Y, 150, 58);
    paDpadKey(&v, -HOUSE_X, HOUSE_Y, 0, LIT(PA_F_UP));
    paDpadKey(&v, -HOUSE_X, HOUSE_Y, 1, LIT(PA_F_RIGHT));
    paDpadKey(&v, -HOUSE_X, HOUSE_Y, 2, LIT(PA_F_DOWN));
    paDpadKey(&v, -HOUSE_X, HOUSE_Y, 3, LIT(PA_F_LEFT));

    /* Botões Frontais (Triângulo, Círculo, Cruz, Quadrado) */
    paCrossRecess(&v, HOUSE_X, HOUSE_Y, 150, 58);
    paFaceButton(&v, HOUSE_X, HOUSE_Y - FACE_D, 0, LIT(PA_F_TRIANGLE));
    paFaceButton(&v, HOUSE_X + FACE_D, HOUSE_Y, 1, LIT(PA_F_CIRCLE));
    paFaceButton(&v, HOUSE_X, HOUSE_Y + FACE_D, 2, LIT(PA_F_CROSS));
    paFaceButton(&v, HOUSE_X - FACE_D, HOUSE_Y, 3, LIT(PA_F_SQUARE));

    /* SELECT, START, ANALOG */
    paRoundRect(&v, -122, -26, -64, 6, 6, LIT(PA_F_SELECT) ? PA_LIT : PA_DETAIL, LIT(PA_F_SELECT) ? PA_LITFILL : PA_KEY);
    {
        const float st[3][2] = {{96, -28}, {164, -10}, {96, 8}};
        paPoly(&v, st, 3, LIT(PA_F_START) ? PA_LIT : PA_DETAIL, LIT(PA_F_START) ? PA_LITFILL : PA_KEY);
    }
    paRoundRect(&v, -27, 84, 27, 110, 5, PA_DETAIL, PA_KEY);
    paRoundRect(&v, -16, 142, 16, 154, 3, PA_DETAIL, -1);

    /* Analógicos nos poços */
    paStick(&v, -STICK_X, STICK_Y, LIT(PA_F_L3) | LIT(PA_F_LSTICK), sticks[0], sticks[1]);
    paStick(&v, STICK_X, STICK_Y, LIT(PA_F_R3) | LIT(PA_F_RSTICK), sticks[2], sticks[3]);
}

static const float paAnchors[PA_F_COUNT][2] = {
    {-432, -254}, {-440, -215}, {-355, -94}, {-438, -16}, {-272, -16}, {-355, 62}, {-318, 196},
    {432, -254}, {440, -215}, {355, -126}, {241, -16}, {469, -16}, {355, 94}, {318, 196},
    {-93, -26}, {124, -26}, {-190, 300}, {190, 300}
};

void pad_art_anchor(int f, float cx, float cy, float width, float *x, float *y)
{
    pa_view_t v;
    paView(&v, cx, cy, width);
    if (f < 0 || f >= PA_F_COUNT)
        f = 0;
    *x = v.ox + paAnchors[f][0] * v.s;
    *y = v.oy + paAnchors[f][1] * v.s;
}

int pad_art_button(int f)
{
    static const signed char b[PA_F_COUNT] = {
        PAD_B_L2, PAD_B_L1, PAD_B_UP, PAD_B_LEFT, PAD_B_RIGHT, PAD_B_DOWN, PAD_B_L3,
        PAD_B_R2, PAD_B_R1, PAD_B_TRIANGLE, PAD_B_SQUARE, PAD_B_CIRCLE, PAD_B_CROSS, PAD_B_R3,
        PAD_B_SELECT, PAD_B_START, -1, -1
    };
    return (f >= 0 && f < PA_F_COUNT) ? b[f] : -1;
}

void pad_art_layout(float x0, float y0, float x1, float y1, float fieldW, float fieldH, padart_layout_t *L)
{
    static const char *const names[PA_F_COUNT] = {
        "L2", "L1", "UP", "LEFT", "RIGHT", "DOWN", "L3",
        "R2", "R1", "TRIANGLE", "SQUARE", "CIRCLE", "CROSS", "R3",
        "SELECT", "START", "L STICK", "R STICK"
    };
    const float gap = 16, pitch = fieldH + 5, above = fieldH + 10, below = fieldH + 12;
    float w = x1 - x0 - 2 * (fieldW + gap), room = y1 - y0 - above - below;
    int i, side;

    if (pad_art_height(w) > room)
        w = room * PA_W / (PA_BOTTOM - PA_TOP);
    L->width = w;
    L->cx = (x0 + x1) * 0.5f;
    L->cy = y0 + above + room * 0.5f;
    for (i = 0; i < PA_F_COUNT; i++) {
        float ax, ay;
        L->f[i].name = names[i];
        L->f[i].w = fieldW;
        L->f[i].h = fieldH;
        pad_art_anchor(i, L->cx, L->cy, w, &ax, &ay);
        L->f[i].lx[2] = ax;
        L->f[i].ly[2] = ay;
        if (i < 2 * PA_F_PER_SIDE) {
            int right = i >= PA_F_PER_SIDE;
            L->f[i].x = right ? x1 - fieldW : x0;
            L->f[i].y = ay - fieldH * 0.5f;
        } else {
            int first = (i == PA_F_SELECT || i == PA_F_LSTICK);
            L->f[i].x = L->cx + (first ? -fieldW - 6 : 6);
            L->f[i].y = (i < PA_F_SELECT + 2) ? y0 : y1 - fieldH;
        }
    }
    for (side = 0; side < 2; side++) {
        int a = side * PA_F_PER_SIDE, b = a + PA_F_PER_SIDE;
        for (i = a; i < b; i++) {
            float lo = (i == a) ? y0 : L->f[i - 1].y + pitch;
            if (L->f[i].y < lo)
                L->f[i].y = lo;
        }
        for (i = b - 1; i >= a; i--) {
            float hi = (i == b - 1) ? y1 - fieldH : L->f[i + 1].y - pitch;
            if (L->f[i].y > hi)
                L->f[i].y = hi;
        }
    }
    for (i = 0; i < PA_F_COUNT; i++) {
        float *lx = L->f[i].lx, *ly = L->f[i].ly;
        if (i < 2 * PA_F_PER_SIDE) {
            int right = (i >= PA_F_PER_SIDE);
            lx[0] = right ? L->f[i].x : L->f[i].x + fieldW;
            ly[0] = L->f[i].y + fieldH * 0.5f;
            lx[1] = lx[0] + (right ? -gap * 0.5f : gap * 0.5f);
        } else {
            int top = (i < PA_F_SELECT + 2);
            lx[0] = lx[2] < L->f[i].x + 8 ? L->f[i].x + 8 : lx[2] > L->f[i].x + fieldW - 8 ? L->f[i].x + fieldW - 8 : lx[2];
            ly[0] = top ? L->f[i].y + fieldH : L->f[i].y;
            lx[1] = lx[0];
        }
        ly[1] = (i < 2 * PA_F_PER_SIDE) ? ly[0] : ly[0] + (i < PA_F_SELECT + 2 ? 4 : -4);
    }
}
