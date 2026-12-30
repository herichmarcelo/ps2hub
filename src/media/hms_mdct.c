/*
 * Transformada inversa (IMDCT) do Vorbis, em C.
 *
 * A do SMS (DSP_IMDCT, em assembly) devolvia so zeros: todo OGG "tocava" em silencio. O Makefile troca os nomes ao
 * compilar o SMS_OGG.c, e o decodificador passa a usar estas funcoes. Elas so mexem na memoria de quem chamou, sem
 * registradores da VU0, porque o som roda em tarefa propria.
 *
 * Saida: y[i] = soma de X[k] * cos(pi / (2n) * (2i + 1 + n/2) * (2k + 1)), com k < n/2 e i < n.
 */
#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "SMS_DSP.h"

int hms_mdct_init(SMS_MDCTContext *s, int nbits, float scale);
void hms_mdct_destroy(SMS_MDCTContext *s);
void hms_imdct(SMS_MDCTContext *s, float *out, const float *in);

int hms_mdct_init(SMS_MDCTContext *s, int nbits, float scale)
{
    int n = 1 << nbits, n4 = n >> 2, i, j;
    float *tw;

    memset(s, 0, sizeof(*s));
    /* cos, sin (n4 cada), fatores da FFT (n4: n4/2 pares) e area de trabalho (2 * n4) */
    s->m_pCos = (float *)memalign(64, 5 * n4 * sizeof(float));
    s->m_FFT.m_pRevTab = (unsigned short *)malloc(n4 * sizeof(unsigned short));
    if (!s->m_pCos || !s->m_FFT.m_pRevTab) {
        hms_mdct_destroy(s);
        return 0;
    }
    s->m_N = n;
    s->m_nBits = nbits;
    s->m_pSin = s->m_pCos + n4;
    tw = s->m_pSin + n4;
    s->m_FFT.m_nBits = nbits - 2;
    s->m_FFT.m_pExpTab = (SMS_Complex *)tw;
    s->m_pTmp = tw + n4;

    for (i = 0; i < n4; i++) {
        float a = 2.0f * (float)M_PI * ((float)i + 0.125f) / (float)n;
        int r = 0;
        s->m_pCos[i] = cosf(a) * scale;
        s->m_pSin[i] = sinf(a) * scale;
        for (j = 0; j < nbits - 2; j++) r |= ((i >> j) & 1) << (nbits - 3 - j);
        s->m_FFT.m_pRevTab[i] = (unsigned short)r;
    }
    for (i = 0; i < n4 / 2; i++) {
        float a = 2.0f * (float)M_PI * (float)i / (float)n4;
        s->m_FFT.m_pExpTab[i].m_RE = cosf(a);
        s->m_FFT.m_pExpTab[i].m_IM = sinf(a);
    }
    return 1;
}

void hms_mdct_destroy(SMS_MDCTContext *s)
{
    free(s->m_pCos);
    free(s->m_FFT.m_pRevTab);
    memset(s, 0, sizeof(*s));
}

/* `out` pode ser o mesmo endereco de `in`: a entrada e toda lida antes da primeira escrita */
void hms_imdct(SMS_MDCTContext *s, float *out, const float *in)
{
    int n = s->m_N, n2 = n >> 1, n4 = n >> 2, n8 = n >> 3;
    const float *tc = s->m_pCos, *ts = s->m_pSin;
    const SMS_Complex *w = s->m_FFT.m_pExpTab;
    SMS_Complex *z = (SMS_Complex *)s->m_pTmp;
    float *h = out + n4;
    int half, step, k, j;

    for (k = 0; k < n4; k++) {
        float a = in[n2 - 1 - 2 * k], b = in[2 * k];
        SMS_Complex *d = &z[s->m_FFT.m_pRevTab[k]];
        d->m_RE = a * tc[k] - b * ts[k];
        d->m_IM = a * ts[k] + b * tc[k];
    }

    for (half = 1, step = n4 >> 1; half < n4; half <<= 1, step >>= 1) {
        for (j = 0; j < half; j++) {
            float wr = w[j * step].m_RE, wi = w[j * step].m_IM;
            for (k = j; k < n4; k += half << 1) {
                SMS_Complex *p = &z[k], *q = &z[k + half];
                float re = q->m_RE * wr - q->m_IM * wi;
                float im = q->m_RE * wi + q->m_IM * wr;
                q->m_RE = p->m_RE - re;
                q->m_IM = p->m_IM - im;
                p->m_RE += re;
                p->m_IM += im;
            }
        }
    }

    for (k = 0; k < n8; k++) {
        int p = n8 - k - 1, q = n8 + k;
        h[2 * p]     = z[p].m_RE * tc[p] - z[p].m_IM * ts[p];
        h[2 * q + 1] = -(z[p].m_IM * tc[p] + z[p].m_RE * ts[p]);
        h[2 * q]     = z[q].m_RE * tc[q] - z[q].m_IM * ts[q];
        h[2 * p + 1] = -(z[q].m_IM * tc[q] + z[q].m_RE * ts[q]);
    }

    for (k = 0; k < n4; k++) {
        out[k] = -out[n2 - k - 1];
        out[n - k - 1] = out[n2 + k];
    }
}
