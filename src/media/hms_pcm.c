#include "media/hms_pcm.h"
#include "util/log.h"

#include <audsrv.h>
#include <mad.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#define FIFO_SIZE (256 * 1024) /* 1,5 s em 44100 Hz estereo */
#define MPA_SIZE  (16 * 1024)

typedef struct {
    struct mad_stream s;
    struct mad_frame  f;
    struct mad_synth  y;
    int               rem;
    short             pcm[1152 * 2];
    unsigned char     in[MPA_SIZE + MAD_BUFFER_GUARD];
} Mpa;

static unsigned char *s_fifo = NULL;
static int  s_rd = 0, s_len = 0;
static int  s_rate = 0, s_ch = 0, s_volume = 90;
static long s_sent = 0, s_dropped = 0;
static Mpa *s_mpa = NULL;

void hms_pcm_begin(int volume_0_100)
{
    hms_pcm_end();
    s_volume = volume_0_100;
    s_fifo = (unsigned char *)memalign(64, FIFO_SIZE);
}

void hms_pcm_end(void)
{
    if (s_mpa) {
        mad_synth_finish(&s_mpa->y);
        mad_frame_finish(&s_mpa->f);
        mad_stream_finish(&s_mpa->s);
        free(s_mpa);
        s_mpa = NULL;
    }
    if (s_rate) log_info("HMS: som do video: %ld bytes tocados, %ld descartados (fila cheia)", s_sent, s_dropped);
    free(s_fifo);
    s_fifo = NULL;
    s_rd = s_len = s_rate = s_ch = 0;
    s_sent = s_dropped = 0;
}

int hms_pcm_pending(void)  { return s_len; }
int hms_pcm_rate(void)     { return s_rate; }
int hms_pcm_channels(void) { return s_ch; }

void hms_pcm_push(const short *pcm, int samples, int rate, int channels)
{
    if (!s_fifo || samples <= 0) return;
    if (rate != s_rate || channels != s_ch) {
        struct audsrv_fmt_t fmt = { .bits = 16, .freq = rate, .channels = channels };
        int r = audsrv_set_format(&fmt);
        log_info("HMS: som do video em %d Hz, %d canais; audsrv_set_format=%d", rate, channels, r);
        if (r != 0) return;
        audsrv_set_volume((MAX_VOLUME * s_volume) / 100);
        s_rate = rate;
        s_ch = channels;
        s_rd = s_len = 0;
    }
    int bytes = samples * channels * 2;
    if (bytes > FIFO_SIZE - s_len) {
        s_dropped += bytes;
        return;
    }
    int wr = (s_rd + s_len) % FIFO_SIZE;
    int head = FIFO_SIZE - wr < bytes ? FIFO_SIZE - wr : bytes;
    memcpy(s_fifo + wr, pcm, (size_t)head);
    memcpy(s_fifo, (const unsigned char *)pcm + head, (size_t)(bytes - head));
    s_len += bytes;
}

static short to_s16(mad_fixed_t v)
{
    v += 1L << (MAD_F_FRACBITS - 16);
    if (v >= MAD_F_ONE) v = MAD_F_ONE - 1;
    else if (v < -MAD_F_ONE) v = -MAD_F_ONE;
    return (short)(v >> (MAD_F_FRACBITS + 1 - 16));
}

void hms_pcm_push_mpa(const unsigned char *data, int len)
{
    if (!s_fifo) return;
    if (!s_mpa) {
        s_mpa = (Mpa *)memalign(64, sizeof(Mpa));
        if (!s_mpa) return;
        s_mpa->rem = 0;
        mad_stream_init(&s_mpa->s);
        mad_frame_init(&s_mpa->f);
        mad_synth_init(&s_mpa->y);
    }
    Mpa *m = s_mpa;
    while (len > 0) {
        int take = MPA_SIZE - m->rem < len ? MPA_SIZE - m->rem : len;
        memcpy(m->in + m->rem, data, (size_t)take);
        m->rem += take;
        data += take;
        len -= take;

        mad_stream_buffer(&m->s, m->in, (unsigned long)m->rem);
        m->s.error = MAD_ERROR_NONE;
        for (;;) {
            if (mad_frame_decode(&m->f, &m->s) != 0) {
                if (MAD_RECOVERABLE(m->s.error)) continue;
                break;
            }
            mad_synth_frame(&m->y, &m->f);
            int n = m->y.pcm.length, ch = m->y.pcm.channels, o = 0;
            for (int i = 0; i < n; i++) {
                m->pcm[o++] = to_s16(m->y.pcm.samples[0][i]);
                if (ch == 2) m->pcm[o++] = to_s16(m->y.pcm.samples[1][i]);
            }
            hms_pcm_push(m->pcm, n, (int)m->y.pcm.samplerate, ch);
        }
        int left = m->s.next_frame ? (int)(m->s.bufend - m->s.next_frame) : 0;
        if (left >= MPA_SIZE) left = 0; /* nada reconhecido em 16 KB: recomeca */
        if (left > 0) memmove(m->in, m->s.next_frame, (size_t)left);
        m->rem = left;
    }
}

void hms_pcm_pump(void)
{
    if (!s_fifo || !s_rate || s_len == 0) return;
    int room = audsrv_available();
    while (s_len > 0 && room > 0) {
        int n = s_len < room ? s_len : room;
        if (n > FIFO_SIZE - s_rd) n = FIFO_SIZE - s_rd;
        if (n > 4096) n = 4096;
        n &= ~(s_ch * 2 - 1);
        if (n <= 0) break;
        int sent = audsrv_play_audio((const char *)s_fifo + s_rd, n);
        if (sent <= 0) break;
        s_rd = (s_rd + sent) % FIFO_SIZE;
        s_len -= sent;
        s_sent += sent;
        room -= sent;
    }
}
