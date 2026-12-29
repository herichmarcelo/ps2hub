#include "media/hms_engine.h"
#include "media/hms_avi.h"
#include "gfx/gfx.h"
#include "net/smb_manager.h"
#include "util/log.h"

#include <audsrv.h>
#include <dma.h>
#include <id3tag.h>
#include <kernel.h>
#include <libmpeg.h>
#include <mad.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "SMS_OGG.h"

extern void *_gp;

#define HMS_AUDIO_STACK_SIZE (64 * 1024)
#define HMS_PCM_BUF_SIZE     4096
#define HMS_MPEG_DMA_CHUNK   2048

static HmsStatus s_st;
static int s_inited = 0;
static int s_sema = -1;
static int s_thread_id = -1;
static volatile int s_stop_req = 0;
static volatile int s_pause_req = 0;
static volatile int s_seek_req_sec = 0;
static volatile int s_thread_running = 0;
static unsigned char s_audio_stack[HMS_AUDIO_STACK_SIZE] __attribute__((aligned(16)));

/* ─── Camada de Arquivo Unificada (Local + SMB2/SMB3) ─────────────────────── */

typedef struct {
    FILE          *fp;
    SmbStreamFile *smb;
    long           size;
    unsigned char  getc_buf[512];
    int            getc_pos;
    int            getc_len;
} HmsFile;

static HmsFile *hms_fopen(const char *path) {
    if (!path) return NULL;
    HmsFile *hf = (HmsFile *)calloc(1, sizeof(HmsFile));
    if (!hf) return NULL;

    if (strncmp(path, "smb:", 4) == 0) {
        hf->smb = smb_manager_stream_open(path);
        if (!hf->smb) {
            free(hf);
            return NULL;
        }
        hf->size = (long)smb_manager_stream_size(hf->smb);
        return hf;
    }

    hf->fp = fopen(path, "rb");
    if (!hf->fp) {
        free(hf);
        return NULL;
    }
    fseek(hf->fp, 0, SEEK_END);
    hf->size = ftell(hf->fp);
    fseek(hf->fp, 0, SEEK_SET);
    return hf;
}

static size_t hms_fread(void *dst, size_t size, size_t nmemb, HmsFile *hf) {
    if (!hf || !dst || size == 0 || nmemb == 0) return 0;
    size_t total = size * nmemb;
    if (hf->smb) {
        /* Se havia bytes pre-lidos no buffer de hms_fgetc, consome primeiro */
        size_t copied = 0;
        if (hf->getc_pos < hf->getc_len) {
            size_t avail = (size_t)(hf->getc_len - hf->getc_pos);
            size_t take = total < avail ? total : avail;
            memcpy(dst, hf->getc_buf + hf->getc_pos, take);
            hf->getc_pos += (int)take;
            copied += take;
        }
        if (copied < total) {
            int n = smb_manager_stream_read(hf->smb, (unsigned char *)dst + copied, total - copied);
            if (n > 0) copied += (size_t)n;
        }
        return copied / size;
    }
    return fread(dst, size, nmemb, hf->fp);
}

static int hms_fseek(HmsFile *hf, long offset, int whence) {
    if (!hf) return -1;
    if (hf->smb) {
        if (whence == SEEK_CUR && hf->getc_pos < hf->getc_len) {
            offset -= (long)(hf->getc_len - hf->getc_pos);
        }
        hf->getc_pos = 0;
        hf->getc_len = 0;
        return smb_manager_stream_seek(hf->smb, (int64_t)offset, whence) >= 0 ? 0 : -1;
    }
    return fseek(hf->fp, offset, whence);
}

static long hms_ftell(HmsFile *hf) {
    if (!hf) return -1;
    if (hf->smb) {
        long p = (long)smb_manager_stream_tell(hf->smb);
        if (hf->getc_pos < hf->getc_len) p -= (long)(hf->getc_len - hf->getc_pos);
        return p;
    }
    return ftell(hf->fp);
}

static int hms_fgetc(HmsFile *hf) {
    if (!hf) return EOF;
    if (hf->smb) {
        if (hf->getc_pos >= hf->getc_len) {
            int n = smb_manager_stream_read(hf->smb, hf->getc_buf, sizeof(hf->getc_buf));
            if (n <= 0) return EOF;
            hf->getc_pos = 0;
            hf->getc_len = n;
        }
        return hf->getc_buf[hf->getc_pos++];
    }
    return fgetc(hf->fp);
}

static void hms_fclose(HmsFile *hf) {
    if (!hf) return;
    if (hf->smb) smb_manager_stream_close(hf->smb);
    if (hf->fp) fclose(hf->fp);
    free(hf);
}

/* Estado de Video MPEG (thread principal + IPU) */
static HmsFile *s_vid_fp = NULL;
static int s_vid_is_ps = 0;
static int s_vid_eof = 0;
static unsigned char *s_vid_dma_buf = NULL;
static unsigned char *s_vid_frame = NULL;
static int s_vid_w = 0;
static int s_vid_h = 0;
static int s_vid_ms_per_frame = 33;
static float s_vid_accum_ms = 0.0f;
static s64 s_vid_pts = 0;
static int s_mpeg_active = 0;
static HmsAviPlayer *s_avi_player = NULL;
static unsigned char *s_avi_rgba = NULL;

/* Estado interno para parser MPEG-PS */
static unsigned char s_ps_pes_buf[4096];
static int s_ps_pes_rem = 0;

static void lock_st(void) {
    if (s_sema >= 0) WaitSema(s_sema);
}

static void unlock_st(void) {
    if (s_sema >= 0) SignalSema(s_sema);
}

static const char *path_basename_ptr(const char *p) {
    const char *s1 = strrchr(p, '/');
    const char *s2 = strrchr(p, ':');
    const char *b = p;
    if (s1 && s1 + 1 > b) b = s1 + 1;
    if (s2 && s2 + 1 > b) b = s2 + 1;
    return b;
}

static void strip_ext(char *dst, size_t max_len, const char *name) {
    snprintf(dst, max_len, "%s", name);
    char *dot = strrchr(dst, '.');
    if (dot && dot != dst) *dot = '\0';
}

HmsFormat hms_detect_format(const char *path) {
    if (!path) return HMS_FMT_NONE;
    const char *dot = strrchr(path, '.');
    if (!dot) return HMS_FMT_NONE;
    if (strcasecmp(dot, ".mp3") == 0) return HMS_FMT_MP3;
    if (strcasecmp(dot, ".ogg") == 0) return HMS_FMT_OGG;
    if (strcasecmp(dot, ".wav") == 0) return HMS_FMT_WAV;
    if (strcasecmp(dot, ".mpg") == 0 || strcasecmp(dot, ".mpeg") == 0 ||
        strcasecmp(dot, ".m2v") == 0 || strcasecmp(dot, ".mpv") == 0 ||
        strcasecmp(dot, ".vob") == 0) {
        return HMS_FMT_MPEG_VIDEO;
    }
    if (strcasecmp(dot, ".avi") == 0 || strcasecmp(dot, ".divx") == 0 ||
        strcasecmp(dot, ".xvid") == 0) {
        return HMS_FMT_AVI;
    }
    return HMS_FMT_NONE;
}

int hms_is_media_file(const char *path) {
    return hms_detect_format(path) != HMS_FMT_NONE;
}

int hms_is_playlist_file(const char *path) {
    if (!path) return 0;
    const char *dot = strrchr(path, '.');
    if (!dot) return 0;
    return (strcasecmp(dot, ".m3u") == 0 || strcasecmp(dot, ".m3u8") == 0);
}

/* Atualiza espectro 16 bandas a partir de PCM 16-bit stereo/mono */
static void update_spectrum_from_pcm(const short *pcm, int frames, int channels) {
    if (!pcm || frames <= 0) return;
    float bands[16];
    for (int b = 0; b < 16; b++) bands[b] = 0.0f;

    int step = frames / 32;
    if (step < 1) step = 1;
    int ch = (channels >= 2) ? 2 : 1;

    for (int b = 0; b < 16; b++) {
        int start = (b * frames) / 16;
        int end = ((b + 1) * frames) / 16;
        if (end <= start) end = start + 1;
        if (end > frames) end = frames;
        long acc = 0;
        int cnt = 0;
        for (int i = start; i < end; i += step) {
            int idx = i * ch;
            int v = pcm[idx];
            if (v < 0) v = -v;
            if (ch == 2) {
                int v2 = pcm[idx + 1];
                if (v2 < 0) v2 = -v2;
                v = (v + v2) >> 1;
            }
            acc += v;
            cnt++;
        }
        float norm = cnt > 0 ? ((float)acc / (float)(cnt * 24000)) : 0.0f;
        /* Enfase visual nas frequencias medias/altas */
        norm *= (1.0f + (float)b * 0.03f);
        if (norm > 1.0f) norm = 1.0f;
        bands[b] = norm;
    }

    lock_st();
    for (int b = 0; b < 16; b++) {
        if (bands[b] > s_st.spectrum[b]) {
            s_st.spectrum[b] = bands[b];
        } else {
            s_st.spectrum[b] = s_st.spectrum[b] * 0.72f + bands[b] * 0.28f;
        }
    }
    unlock_st();
}

static void apply_audsrv_volume(int vol_0_100) {
    if (vol_0_100 < 0) vol_0_100 = 0;
    if (vol_0_100 > 100) vol_0_100 = 100;
    int av = (MAX_VOLUME * vol_0_100) / 100;
    audsrv_set_volume(av);
}

/* ─── Thread de Reproducao de Audio (MP3 / OGG / WAV) ─────────────────────── */

static inline short mad_scale_s16(mad_fixed_t sample) {
    sample += (1L << (MAD_F_FRACBITS - 16));
    if (sample >= MAD_F_ONE) sample = MAD_F_ONE - 1;
    else if (sample < -MAD_F_ONE) sample = -MAD_F_ONE;
    return (short)(sample >> (MAD_F_FRACBITS + 1 - 16));
}

static void read_id3_field(struct id3_tag const *tag, const char *frame_id, char *dst, size_t max_len) {
    struct id3_frame const *frame = id3_tag_findframe(tag, frame_id, 0);
    if (!frame || frame->nfields < 2) return;
    id3_ucs4_t const *ucs4 = id3_field_getstrings(&frame->fields[1], 0);
    if (!ucs4) return;
    id3_utf8_t *utf8 = id3_ucs4_utf8duplicate(ucs4);
    if (utf8) {
        if (utf8[0]) snprintf(dst, max_len, "%s", (const char *)utf8);
        free(utf8);
    }
}

#define HMS_MP3_INBUF_SIZE 16384

static void play_mp3_loop(const char *path) {
    /* 1. Leitura de tags ID3v1/ID3v2 via libid3tag (arquivos locais) */
    char title[128] = {0}, artist[128] = {0}, album[128] = {0};
    int is_smb = (strncmp(path, "smb:", 4) == 0);
    if (!is_smb) {
        struct id3_file *id3f = id3_file_open(path, ID3_FILE_MODE_READONLY);
        if (id3f) {
            struct id3_tag const *tag = id3_file_tag(id3f);
            if (tag) {
                read_id3_field(tag, ID3_FRAME_TITLE,  title,  sizeof(title));
                read_id3_field(tag, ID3_FRAME_ARTIST, artist, sizeof(artist));
                read_id3_field(tag, ID3_FRAME_ALBUM,  album,  sizeof(album));
            }
            id3_file_close(id3f);
        }
    }

    HmsFile *fp = hms_fopen(path);
    if (!fp) {
        log_warn("HMS MP3: nao abriu '%s'", path);
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Erro ao abrir MP3");
        unlock_st();
        return;
    }

    long file_size = fp->size;
    log_info("HMS MP3: aberto '%s' (%ld bytes)", path, file_size);

    /* Fallback ID3v1 para arquivos em rede (ultimos 128 bytes) */
    if (is_smb && file_size > 128) {
        unsigned char id3v1[128];
        if (hms_fseek(fp, file_size - 128, SEEK_SET) == 0 &&
            hms_fread(id3v1, 1, 128, fp) == 128 &&
            memcmp(id3v1, "TAG", 3) == 0) {
            if (id3v1[3])  snprintf(title,  sizeof(title),  "%.30s", (char *)&id3v1[3]);
            if (id3v1[33]) snprintf(artist, sizeof(artist), "%.30s", (char *)&id3v1[33]);
            if (id3v1[63]) snprintf(album,  sizeof(album),  "%.30s", (char *)&id3v1[63]);
        }
        hms_fseek(fp, 0, SEEK_SET);
    }

    /* Pula cabecalho ID3v2 se presente no inicio */
    long data_start = 0;
    unsigned char id3hdr[10];
    if (hms_fread(id3hdr, 1, 10, fp) == 10 && memcmp(id3hdr, "ID3", 3) == 0) {
        long tsz = ((long)(id3hdr[6] & 0x7F) << 21) |
                   ((long)(id3hdr[7] & 0x7F) << 14) |
                   ((long)(id3hdr[8] & 0x7F) << 7)  |
                   ((long)(id3hdr[9] & 0x7F));
        data_start = 10 + tsz;
        if (data_start >= file_size) data_start = 0;
    }
    hms_fseek(fp, data_start, SEEK_SET);

    lock_st();
    if (title[0])  snprintf(s_st.title,  sizeof(s_st.title),  "%s", title);
    if (artist[0]) snprintf(s_st.artist, sizeof(s_st.artist), "%s", artist);
    if (album[0])  snprintf(s_st.album,  sizeof(s_st.album),  "%s", album);
    unlock_st();

    unsigned char *inbuf = (unsigned char *)memalign(64, HMS_MP3_INBUF_SIZE + MAD_BUFFER_GUARD);
    short *pcm_out = (short *)memalign(64, 1152 * 2 * sizeof(short));
    if (!inbuf || !pcm_out) {
        if (inbuf) free(inbuf);
        if (pcm_out) free(pcm_out);
        hms_fclose(fp);
        return;
    }

    struct mad_stream *stream = (struct mad_stream *)calloc(1, sizeof(struct mad_stream));
    struct mad_frame  *frame  = (struct mad_frame  *)calloc(1, sizeof(struct mad_frame));
    struct mad_synth  *synth  = (struct mad_synth  *)calloc(1, sizeof(struct mad_synth));
    if (!stream || !frame || !synth) {
        if (stream) free(stream);
        if (frame)  free(frame);
        if (synth)  free(synth);
        free(pcm_out);
        free(inbuf);
        hms_fclose(fp);
        return;
    }
    mad_stream_init(stream);
    mad_frame_init(frame);
    mad_synth_init(synth);

    int aud_configured = 0;
    int cur_rate = 0;
    int cur_ch = 0;
    int cur_kbps = 128;
    long total_bytes = file_size - data_start;
    if (total_bytes < 1) total_bytes = 1;
    mad_timer_t timer = mad_timer_zero;
    long frames_ok = 0;
    long bytes_out = 0;
    log_info("HMS MP3: dados a partir de %ld; decodificando", data_start);

    size_t remaining = 0;
    int eof = 0;

    while (!s_stop_req) {
        if (s_seek_req_sec != 0 && aud_configured) {
            int delta = s_seek_req_sec;
            s_seek_req_sec = 0;
            long cur_pos = hms_ftell(fp) - (long)remaining;
            long bytes_per_sec = (cur_kbps > 0 ? cur_kbps : 128) * 125;
            long target = cur_pos + (long)delta * bytes_per_sec;
            if (target < data_start) target = data_start;
            if (target >= file_size) target = file_size - 1;
            hms_fseek(fp, target, SEEK_SET);
            remaining = 0;
            eof = 0;
            mad_stream_finish(stream);
            mad_frame_finish(frame);
            mad_synth_finish(synth);
            mad_stream_init(stream);
            mad_frame_init(frame);
            mad_synth_init(synth);

            long approx_sec = bytes_per_sec > 0 ? (target - data_start) / bytes_per_sec : 0;
            mad_timer_set(&timer, (unsigned long)approx_sec, 0, 1);
            lock_st();
            s_st.elapsed_sec = (int)approx_sec;
            unlock_st();
        }

        if (s_pause_req) {
            usleep(20000);
            continue;
        }

        if (stream->buffer == NULL || stream->error == MAD_ERROR_BUFLEN) {
            size_t read_size = HMS_MP3_INBUF_SIZE - remaining;
            if (remaining > 0 && stream->next_frame) {
                memmove(inbuf, stream->next_frame, remaining);
            }
            size_t rd = hms_fread(inbuf + remaining, 1, read_size, fp);
            if (rd == 0) {
                if (remaining == 0 || eof) {
                    lock_st();
                    s_st.eof_reached = 1;
                    unlock_st();
                    break;
                }
                memset(inbuf + remaining, 0, MAD_BUFFER_GUARD);
                rd = MAD_BUFFER_GUARD;
                eof = 1;
            }
            mad_stream_buffer(stream, inbuf, remaining + rd);
            stream->error = MAD_ERROR_NONE;
        }

        if (mad_frame_decode(frame, stream) == -1) {
            if (MAD_RECOVERABLE(stream->error)) {
                continue;
            }
            if (stream->error == MAD_ERROR_BUFLEN) {
                remaining = (stream->next_frame) ? (size_t)(stream->bufend - stream->next_frame) : 0;
                if (eof) {
                    lock_st();
                    s_st.eof_reached = 1;
                    unlock_st();
                    break;
                }
                continue;
            }
            /* Ate a 1.0.90 este erro saia sem mensagem: a tela ficava parada sem som */
            log_warn("HMS MP3: erro do libmad 0x%04x (%s) depois de %ld quadros", (unsigned)stream->error,
                     mad_stream_errorstr(stream), frames_ok);
            lock_st();
            snprintf(s_st.error_msg, sizeof(s_st.error_msg), "MP3: erro 0x%04x ao decodificar",
                     (unsigned)stream->error);
            unlock_st();
            break;
        }
        frames_ok++;

        remaining = (stream->next_frame) ? (size_t)(stream->bufend - stream->next_frame) : 0;
        mad_timer_add(&timer, frame->header.duration);
        mad_synth_frame(synth, frame);

        int rate = (int)synth->pcm.samplerate;
        int ch = (int)synth->pcm.channels;
        int samples = (int)synth->pcm.length;
        int kbps = (int)(frame->header.bitrate / 1000);
        if (kbps > 0) cur_kbps = kbps;

        if (!aud_configured || rate != cur_rate || ch != cur_ch) {
            struct audsrv_fmt_t fmt = { .bits = 16, .freq = rate, .channels = ch };
            int fr = audsrv_set_format(&fmt);
            log_info("HMS MP3: %d Hz, %d canais, %d kbps; audsrv_set_format=%d", rate, ch, cur_kbps, fr);
            if (fr != 0) {
                log_warn("HMS MP3: audsrv_set_format falhou: %s", audsrv_get_error_string());
                lock_st();
                snprintf(s_st.error_msg, sizeof(s_st.error_msg), "audsrv_set_format falhou");
                unlock_st();
                break;
            }
            apply_audsrv_volume(s_st.volume);
            aud_configured = 1;
            cur_rate = rate;
            cur_ch = ch;

            long bps = (cur_kbps > 0 ? cur_kbps : 128) * 125;
            lock_st();
            s_st.sample_rate = rate;
            s_st.channels = ch;
            s_st.bitrate_kbps = cur_kbps;
            s_st.total_sec = bps > 0 ? (int)(total_bytes / bps) : 0;
            unlock_st();
        }

        mad_fixed_t const *left_ch = synth->pcm.samples[0];
        mad_fixed_t const *right_ch = synth->pcm.samples[1];
        int out_idx = 0;
        for (int i = 0; i < samples; i++) {
            pcm_out[out_idx++] = mad_scale_s16(left_ch[i]);
            if (ch == 2) {
                pcm_out[out_idx++] = mad_scale_s16(right_ch[i]);
            }
        }

        int out_bytes = samples * ch * (int)sizeof(short);
        update_spectrum_from_pcm(pcm_out, samples, ch);
        audsrv_wait_audio(out_bytes);
        int pr = audsrv_play_audio((const char *)pcm_out, out_bytes);
        if (pr > 0) bytes_out += pr;
        if (frames_ok == 1)
            log_info("HMS MP3: primeiro quadro enviado ao audsrv (%d de %d bytes)", pr, out_bytes);

        lock_st();
        s_st.elapsed_sec = (int)mad_timer_count(timer, MAD_UNITS_SECONDS);
        unlock_st();
    }
    log_info("HMS MP3: fim (%ld quadros, %ld bytes de som, parada=%d)", frames_ok, bytes_out, (int)s_stop_req);

    mad_synth_finish(synth);
    mad_frame_finish(frame);
    mad_stream_finish(stream);
    free(synth);
    free(frame);
    free(stream);
    free(pcm_out);
    free(inbuf);
    audsrv_stop_audio();
    hms_fclose(fp);
}

static void ogg_extract_comment(const vorbis_comment *vc, const char *key, char *dst, size_t max_len) {
    if (!vc || !key || !dst || max_len == 0) return;
    size_t klen = strlen(key);
    for (int i = 0; i < vc->comments; i++) {
        const char *c = vc->user_comments[i];
        int clen = vc->comment_lengths[i];
        if (!c || clen <= (int)klen + 1) continue;
        if (strncasecmp(c, key, klen) == 0 && c[klen] == '=') {
            int vlen = clen - (int)klen - 1;
            if (vlen >= (int)max_len) vlen = (int)max_len - 1;
            memcpy(dst, c + klen + 1, (size_t)vlen);
            dst[vlen] = '\0';
            return;
        }
    }
}

static void ogg_float_to_s16(short *dst, float **pcm_f, int samples, int channels) {
    if (channels == 1) {
        const float *ch0 = pcm_f[0];
        for (int i = 0; i < samples; i++) {
            int v = (int)(ch0[i] * 32767.0f);
            if (v > 32767) v = 32767;
            else if (v < -32768) v = -32768;
            dst[i] = (short)v;
        }
    } else {
        const float *ch0 = pcm_f[0];
        const float *ch1 = pcm_f[1];
        for (int i = 0; i < samples; i++) {
            int l = (int)(ch0[i] * 32767.0f);
            int r = (int)(ch1[i] * 32767.0f);
            if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
            if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
            dst[i * 2]     = (short)l;
            dst[i * 2 + 1] = (short)r;
        }
    }
}

static void play_ogg_loop(const char *path) {
    HmsFile *hf = hms_fopen(path);
    if (!hf) {
        log_warn("HMS OGG: hms_fopen falhou para '%s'", path);
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Erro ao abrir arquivo OGG");
        unlock_st();
        return;
    }

    ogg_sync_state   oy;
    ogg_stream_state os;
    ogg_page         og;
    ogg_packet       op;
    vorbis_info      vi;
    vorbis_comment   vc;
    vorbis_dsp_state vd;
    vorbis_block     vb;
    int os_inited = 0, vi_inited = 0, vd_inited = 0, vb_inited = 0;

    ogg_sync_init(&oy);

    int hdr_ok = 0;
    while (!s_stop_req) {
        char *buf = ogg_sync_buffer(&oy, 4096);
        size_t rd = hms_fread(buf, 1, 4096, hf);
        if (rd == 0) break;
        ogg_sync_wrote(&oy, (int)rd);

        if (ogg_sync_pageout(&oy, &og) == 1) {
            ogg_stream_init(&os, ogg_page_serialno(&og));
            os_inited = 1;
            vorbis_info_init(&vi);
            vorbis_comment_init(&vc);
            vi_inited = 1;

            if (ogg_stream_pagein(&os, &og) == 0 &&
                ogg_stream_packetout(&os, &op) == 1 &&
                vorbis_synthesis_headerin(&vi, &vc, &op) == 0) {
                int hdr_pkts = 0;
                while (hdr_pkts < 2 && !s_stop_req) {
                    while (hdr_pkts < 2) {
                        int res = ogg_sync_pageout(&oy, &og);
                        if (res == 0) break;
                        if (res == 1) {
                            ogg_stream_pagein(&os, &og);
                            while (hdr_pkts < 2) {
                                res = ogg_stream_packetout(&os, &op);
                                if (res == 0) break;
                                if (res < 0) goto ogg_hdr_fail;
                                if (vorbis_synthesis_headerin(&vi, &vc, &op) != 0) goto ogg_hdr_fail;
                                hdr_pkts++;
                            }
                        }
                    }
                    if (hdr_pkts < 2) {
                        buf = ogg_sync_buffer(&oy, 4096);
                        rd = hms_fread(buf, 1, 4096, hf);
                        if (rd == 0) goto ogg_hdr_fail;
                        ogg_sync_wrote(&oy, (int)rd);
                    }
                }
                if (hdr_pkts == 2) hdr_ok = 1;
            }
            break;
        }
    }

ogg_hdr_fail:
    if (!hdr_ok || vi.rate <= 0 || vi.channels <= 0) {
        log_warn("HMS OGG: cabecalho Vorbis invalido (SMS_OGG) em '%s'", path);
        if (vi_inited) { vorbis_comment_clear(&vc); vorbis_info_clear(&vi); }
        if (os_inited) ogg_stream_clear(&os);
        ogg_sync_clear(&oy);
        hms_fclose(hf);
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Erro ao decodificar OGG");
        unlock_st();
        return;
    }

    int rate = vi.rate;
    int channels = vi.channels > 2 ? 2 : vi.channels;
    int total_sec = (vi.bitrate_nominal > 0 && hf->size > 0)
                    ? (int)(((long long)hf->size * 8LL) / (long long)vi.bitrate_nominal)
                    : 0;

    char title[128] = {0}, artist[128] = {0}, album[128] = {0};
    ogg_extract_comment(&vc, "TITLE", title, sizeof(title));
    ogg_extract_comment(&vc, "ARTIST", artist, sizeof(artist));
    ogg_extract_comment(&vc, "ALBUM", album, sizeof(album));

    lock_st();
    if (title[0]) snprintf(s_st.title, sizeof(s_st.title), "%s", title);
    if (artist[0]) snprintf(s_st.artist, sizeof(s_st.artist), "%s", artist);
    if (album[0]) snprintf(s_st.album, sizeof(s_st.album), "%s", album);
    s_st.sample_rate = rate;
    s_st.channels = channels;
    s_st.bitrate_kbps = (int)(vi.bitrate_nominal / 1000);
    s_st.total_sec = total_sec;
    unlock_st();

    log_info("HMS OGG: SMS_OGG aberto %d Hz %d ch %d kbps (dur~%ds)",
             rate, channels, s_st.bitrate_kbps, total_sec);

    if (vorbis_synthesis_init(&vd, &vi) != 0) {
        vorbis_comment_clear(&vc);
        vorbis_info_clear(&vi);
        ogg_stream_clear(&os);
        ogg_sync_clear(&oy);
        hms_fclose(hf);
        return;
    }
    vd_inited = 1;
    vorbis_block_init(&vd, &vb);
    vb_inited = 1;

    struct audsrv_fmt_t fmt = { .bits = 16, .freq = rate, .channels = channels };
    if (audsrv_set_format(&fmt) != 0) {
        goto ogg_cleanup;
    }
    apply_audsrv_volume(s_st.volume);

    short *pcm = (short *)memalign(64, 1024 * 2 * sizeof(short));
    if (!pcm) goto ogg_cleanup;

    long long decoded_samples = 0;
    int eos = 0;
    while (!s_stop_req && !eos) {
        while (!s_stop_req) {
            int res = ogg_sync_pageout(&oy, &og);
            if (res == 0) break;
            if (res > 0) {
                ogg_stream_pagein(&os, &og);
                while (!s_stop_req) {
                    res = ogg_stream_packetout(&os, &op);
                    if (res == 0) break;
                    if (res > 0) {
                        if (vorbis_synthesis(&vb, &op) == 0) {
                            vorbis_synthesis_blockin(&vd, &vb);
                        }
                        float **pcm_f = NULL;
                        int samples = 0;
                        while (!s_stop_req && (samples = vorbis_synthesis_pcmout(&vd, &pcm_f)) > 0) {
                            while (s_pause_req && !s_stop_req) usleep(20000);
                            if (s_stop_req) break;
                            if (samples > 1024) samples = 1024;
                            ogg_float_to_s16(pcm, pcm_f, samples, channels);
                            int bytes = samples * channels * (int)sizeof(short);
                            update_spectrum_from_pcm(pcm, samples, channels);
                            audsrv_wait_audio(bytes);
                            audsrv_play_audio((const char *)pcm, bytes);
                            vorbis_synthesis_read(&vd, samples);
                            decoded_samples += samples;
                            lock_st();
                            s_st.elapsed_sec = rate > 0 ? (int)(decoded_samples / rate) : 0;
                            unlock_st();
                        }
                    }
                }
                if (ogg_page_eos(&og)) eos = 1;
            }
        }
        if (!eos && !s_stop_req) {
            if (s_pause_req) {
                usleep(20000);
                continue;
            }
            char *buf = ogg_sync_buffer(&oy, 4096);
            size_t rd = hms_fread(buf, 1, 4096, hf);
            if (rd == 0) {
                eos = 1;
            } else {
                ogg_sync_wrote(&oy, (int)rd);
            }
        }
    }

    if (!s_stop_req && eos) {
        lock_st();
        s_st.eof_reached = 1;
        unlock_st();
    }

    free(pcm);
    audsrv_stop_audio();

ogg_cleanup:
    if (vb_inited) vorbis_block_clear(&vb);
    if (vd_inited) vorbis_dsp_clear(&vd);
    if (vi_inited) { vorbis_comment_clear(&vc); vorbis_info_clear(&vi); }
    if (os_inited) ogg_stream_clear(&os);
    ogg_sync_clear(&oy);
    hms_fclose(hf);
}

static unsigned int read_le32(const unsigned char *p) {
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

static unsigned short read_le16(const unsigned char *p) {
    return (unsigned short)p[0] | ((unsigned short)p[1] << 8);
}

static void play_wav_loop(const char *path) {
    HmsFile *fp = hms_fopen(path);
    if (!fp) {
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Erro ao abrir WAV");
        unlock_st();
        return;
    }

    unsigned char hdr[12];
    if (hms_fread(hdr, 1, 12, fp) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        hms_fclose(fp);
        return;
    }

    int rate = 44100, channels = 2, bits = 16;
    long data_offset = 0;
    unsigned int data_size = 0;

    unsigned char chdr[8];
    while (hms_fread(chdr, 1, 8, fp) == 8) {
        unsigned int csize = read_le32(chdr + 4);
        if (memcmp(chdr, "fmt ", 4) == 0 && csize >= 16) {
            unsigned char fmtbuf[16];
            if (hms_fread(fmtbuf, 1, 16, fp) != 16) break;
            channels = read_le16(fmtbuf + 2);
            rate = (int)read_le32(fmtbuf + 4);
            bits = read_le16(fmtbuf + 14);
            if (csize > 16) hms_fseek(fp, (long)(csize - 16), SEEK_CUR);
        } else if (memcmp(chdr, "data", 4) == 0) {
            data_offset = hms_ftell(fp);
            data_size = csize;
            break;
        } else {
            hms_fseek(fp, (long)csize, SEEK_CUR);
        }
    }

    if (data_offset <= 0 || data_size == 0 || (bits != 16 && bits != 8)) {
        hms_fclose(fp);
        return;
    }

    int bytes_per_sec = rate * channels * (bits / 8);
    int total_sec = bytes_per_sec > 0 ? (int)(data_size / (unsigned int)bytes_per_sec) : 0;

    lock_st();
    s_st.sample_rate = rate;
    s_st.channels = channels;
    s_st.bitrate_kbps = (bytes_per_sec * 8) / 1000;
    s_st.total_sec = total_sec;
    unlock_st();

    struct audsrv_fmt_t fmt = { .bits = bits, .freq = rate, .channels = channels };
    if (audsrv_set_format(&fmt) != 0) {
        hms_fclose(fp);
        return;
    }
    apply_audsrv_volume(s_st.volume);

    char *pcm = (char *)memalign(64, HMS_PCM_BUF_SIZE);
    if (!pcm) {
        hms_fclose(fp);
        return;
    }

    unsigned int played = 0;
    while (!s_stop_req && played < data_size) {
        if (s_seek_req_sec != 0) {
            int delta = s_seek_req_sec;
            s_seek_req_sec = 0;
            long new_pos = (long)played + (long)delta * bytes_per_sec;
            if (new_pos < 0) new_pos = 0;
            if ((unsigned int)new_pos >= data_size) new_pos = (long)data_size;
            new_pos &= ~3L;
            played = (unsigned int)new_pos;
            hms_fseek(fp, data_offset + new_pos, SEEK_SET);
        }

        if (s_pause_req) {
            usleep(20000);
            continue;
        }

        unsigned int to_read = HMS_PCM_BUF_SIZE;
        if (to_read > data_size - played) to_read = data_size - played;
        size_t rd = hms_fread(pcm, 1, to_read, fp);
        if (rd == 0) break;

        if (bits == 16) {
            int frames = (int)(rd / (size_t)(2 * channels));
            update_spectrum_from_pcm((const short *)pcm, frames, channels);
        }
        audsrv_wait_audio((int)rd);
        audsrv_play_audio(pcm, (int)rd);
        played += (unsigned int)rd;

        lock_st();
        s_st.elapsed_sec = bytes_per_sec > 0 ? (int)(played / (unsigned int)bytes_per_sec) : 0;
        unlock_st();
    }

    if (!s_stop_req && played >= data_size) {
        lock_st();
        s_st.eof_reached = 1;
        unlock_st();
    }

    free(pcm);
    audsrv_stop_audio();
    hms_fclose(fp);
}

static int audio_thread_entry(void *arg) {
    (void)arg;
    char path[512];
    HmsFormat fmt;

    lock_st();
    snprintf(path, sizeof(path), "%s", s_st.path);
    fmt = s_st.format;
    unlock_st();

    s_thread_running = 1;
    if (fmt == HMS_FMT_MP3) {
        play_mp3_loop(path);
    } else if (fmt == HMS_FMT_OGG) {
        play_ogg_loop(path);
    } else if (fmt == HMS_FMT_WAV) {
        play_wav_loop(path);
    }

    lock_st();
    s_st.playing = 0;
    s_st.paused = 0;
    unlock_st();
    s_thread_running = 0;
    return 0;
}

/* ─── Video MPEG-1/2 via libmpeg + gfx_mb32 ───────────────────────────────── */

static int read_mpeg_ps_video_bytes(HmsFile *fp, unsigned char *dst, int max_bytes) {
    int written = 0;
    while (written < max_bytes) {
        if (s_ps_pes_rem > 0) {
            int take = s_ps_pes_rem < (max_bytes - written) ? s_ps_pes_rem : (max_bytes - written);
            size_t rd = hms_fread(dst + written, 1, (size_t)take, fp);
            if (rd == 0) return written;
            written += (int)rd;
            s_ps_pes_rem -= (int)rd;
            continue;
        }

        /* Procura proximo start code 0x000001xx */
        int state = 0;
        int c;
        int found = 0;
        while ((c = hms_fgetc(fp)) != EOF) {
            if (state == 0 && c == 0) state = 1;
            else if (state == 1 && c == 0) state = 2;
            else if (state == 2 && c == 1) { found = 1; break; }
            else if (c != 0) state = 0;
        }
        if (!found) break;

        int sid = hms_fgetc(fp);
        if (sid == EOF) break;

        if (sid == 0xBA) {
            /* Pack header (MPEG-1: 8 bytes extras; MPEG-2: 10 + stuffing) */
            int b4 = hms_fgetc(fp);
            if (b4 == EOF) break;
            if ((b4 & 0xC0) == 0x40) {
                /* MPEG-2 pack header */
                unsigned char tmp[9];
                if (hms_fread(tmp, 1, 9, fp) != 9) break;
                int stuff = tmp[8] & 0x07;
                if (stuff > 0) hms_fseek(fp, stuff, SEEK_CUR);
            } else {
                /* MPEG-1 pack header */
                hms_fseek(fp, 7, SEEK_CUR);
            }
        } else if (sid == 0xBB || sid == 0xBE || sid == 0xBF ||
                   (sid >= 0xC0 && sid <= 0xDF) || sid == 0xBD) {
            /* System header, padding ou stream de audio/private: pula */
            int hi = hms_fgetc(fp);
            int lo = hms_fgetc(fp);
            if (hi == EOF || lo == EOF) break;
            int len = (hi << 8) | lo;
            if (len > 0) hms_fseek(fp, len, SEEK_CUR);
        } else if (sid >= 0xE0 && sid <= 0xEF) {
            /* Pacote PES de Video */
            int hi = hms_fgetc(fp);
            int lo = hms_fgetc(fp);
            if (hi == EOF || lo == EOF) break;
            int pes_len = (hi << 8) | lo;
            if (pes_len <= 0) continue;

            /* Pula flags/PTS do PES header */
            int hdr_skip = 0;
            int flg1 = hms_fgetc(fp);
            if (flg1 == EOF) break;
            hdr_skip = 1;
            if ((flg1 & 0xC0) == 0x80) {
                /* MPEG-2 PES */
                int flg2 = hms_fgetc(fp);
                int hlen = hms_fgetc(fp);
                if (flg2 == EOF || hlen == EOF) break;
                hdr_skip = 3 + hlen;
                if (hlen > 0) hms_fseek(fp, hlen, SEEK_CUR);
            } else {
                /* MPEG-1 PES stuffing */
                while (flg1 == 0xFF) {
                    flg1 = hms_fgetc(fp);
                    if (flg1 == EOF) break;
                    hdr_skip++;
                }
                if ((flg1 & 0xC0) == 0x40) {
                    hms_fgetc(fp);
                    flg1 = hms_fgetc(fp);
                    hdr_skip += 2;
                }
                if ((flg1 & 0xF0) == 0x20) {
                    hms_fseek(fp, 4, SEEK_CUR);
                    hdr_skip += 4;
                } else if ((flg1 & 0xF0) == 0x30) {
                    hms_fseek(fp, 9, SEEK_CUR);
                    hdr_skip += 9;
                }
            }
            int payload = pes_len - hdr_skip;
            if (payload > 0) s_ps_pes_rem = payload;
        }
    }
    (void)s_ps_pes_buf;
    return written;
}

static int mpeg_data_cb(void *userdata) {
    (void)userdata;
    if (!s_vid_fp || s_vid_eof || !s_vid_dma_buf) return 0;

    int rd = 0;
    if (s_vid_is_ps) {
        rd = read_mpeg_ps_video_bytes(s_vid_fp, s_vid_dma_buf, HMS_MPEG_DMA_CHUNK);
    } else {
        rd = (int)hms_fread(s_vid_dma_buf, 1, HMS_MPEG_DMA_CHUNK, s_vid_fp);
    }
    if (rd <= 0) {
        s_vid_eof = 1;
        return 0;
    }

    /* Alinha para multiplo de 16 bytes para DMA_CHANNEL_toIPU */
    int padded = (rd + 15) & ~15;
    if (padded > rd) memset(s_vid_dma_buf + rd, 0, (size_t)(padded - rd));
    SyncDCache(s_vid_dma_buf, s_vid_dma_buf + padded);

    dma_channel_wait(DMA_CHANNEL_toIPU, 0);
    dma_channel_send_normal(DMA_CHANNEL_toIPU, s_vid_dma_buf, padded >> 4, 0, 0);
    return 1;
}

static void *mpeg_init_cb(void *userdata, MPEGSequenceInfo *si) {
    (void)userdata;
    if (!si || si->m_Width <= 0 || si->m_Height <= 0) return NULL;

    int mb_w = (si->m_Width + 15) & ~15;
    int mb_h = (si->m_Height + 15) & ~15;
    size_t sz = (size_t)mb_w * (size_t)mb_h * 4;

    if (s_vid_frame) {
        free(s_vid_frame);
        s_vid_frame = NULL;
    }
    s_vid_frame = (unsigned char *)memalign(64, sz);
    if (!s_vid_frame) return NULL;
    memset(s_vid_frame, 0, sz);
    SyncDCache(s_vid_frame, s_vid_frame + sz);

    s_vid_w = mb_w;
    s_vid_h = mb_h;
    s_vid_ms_per_frame = (si->m_MSPerFrame > 0 && si->m_MSPerFrame < 200) ? si->m_MSPerFrame : 33;

    lock_st();
    s_st.video_w = si->m_Width;
    s_st.video_h = si->m_Height;
    unlock_st();

    return s_vid_frame;
}

static void stop_video_internal(void) {
    if (s_avi_player) {
        hms_avi_close(s_avi_player);
        s_avi_player = NULL;
        s_avi_rgba = NULL;
    }
    if (s_mpeg_active) {
        MPEG_Destroy();
        s_mpeg_active = 0;
    }
    if (s_vid_fp) {
        hms_fclose(s_vid_fp);
        s_vid_fp = NULL;
    }
    if (s_vid_dma_buf) {
        free(s_vid_dma_buf);
        s_vid_dma_buf = NULL;
    }
    if (s_vid_frame) {
        free(s_vid_frame);
        s_vid_frame = NULL;
    }
    s_vid_w = 0;
    s_vid_h = 0;
    s_vid_eof = 0;
    s_ps_pes_rem = 0;
}

static size_t avi_io_read(void *dst, size_t size, size_t nmemb, void *ctx) {
    return hms_fread(dst, size, nmemb, (HmsFile *)ctx);
}
static int avi_io_seek(void *ctx, long offset, int whence) {
    return hms_fseek((HmsFile *)ctx, offset, whence);
}
static long avi_io_tell(void *ctx) {
    return hms_ftell((HmsFile *)ctx);
}

static int start_avi_video(const char *path) {
    HmsFile *fp = hms_fopen(path);
    if (!fp) {
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Erro ao abrir AVI");
        unlock_st();
        return -1;
    }
    s_vid_fp = fp;

    HmsAviIo io = {
        .ctx = fp,
        .size = fp->size,
        .read = avi_io_read,
        .seek = avi_io_seek,
        .tell = avi_io_tell
    };
    char err[128] = {0};
    s_avi_player = hms_avi_open(&io, err, sizeof(err));
    if (!s_avi_player) {
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "%s", err[0] ? err : "AVI nao suportado");
        unlock_st();
        hms_fclose(fp);
        s_vid_fp = NULL;
        return -1;
    }

    int w = 0, h = 0, mb_w = 0, mb_h = 0, tot = 0, sr = 0, ch = 0;
    hms_avi_get_info(s_avi_player, &w, &h, &mb_w, &mb_h, &tot, &sr, &ch);
    s_vid_w = mb_w;
    s_vid_h = mb_h;

    lock_st();
    s_st.video_w = w;
    s_st.video_h = h;
    s_st.total_sec = tot;
    s_st.sample_rate = sr;
    s_st.channels = ch;
    unlock_st();

    int el = 0;
    hms_avi_step_video(s_avi_player, 0.05f, &s_avi_rgba, &el);
    return 0;
}

static int start_mpeg_video(const char *path) {
    HmsFile *fp = hms_fopen(path);
    if (!fp) {
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Erro ao abrir video");
        unlock_st();
        return -1;
    }

    unsigned char probe[4] = {0};
    size_t pr = hms_fread(probe, 1, 4, fp);
    hms_fseek(fp, 0, SEEK_SET);

    s_vid_is_ps = (pr == 4 && probe[0] == 0x00 && probe[1] == 0x00 &&
                   probe[2] == 0x01 && probe[3] == 0xBA) ? 1 : 0;

    s_vid_dma_buf = (unsigned char *)memalign(64, HMS_MPEG_DMA_CHUNK);
    if (!s_vid_dma_buf) {
        hms_fclose(fp);
        return -1;
    }

    s_vid_fp = fp;
    s_vid_eof = 0;
    s_ps_pes_rem = 0;
    s_vid_accum_ms = 0.0f;
    s_vid_pts = 0;

    MPEG_Initialize(mpeg_data_cb, NULL, mpeg_init_cb, NULL, &s_vid_pts);
    s_mpeg_active = 1;

    /* Decodifica o primeiro frame imediatamente para exibir na tela */
    if (!MPEG_Picture(s_vid_frame, &s_vid_pts)) {
        lock_st();
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Stream MPEG nao suportado");
        unlock_st();
        stop_video_internal();
        return -1;
    }
    return 0;
}

/* ─── API Publica HMS ─────────────────────────────────────────────────────── */

void hms_engine_init(void) {
    if (s_inited) return;
    memset(&s_st, 0, sizeof(s_st));
    s_st.volume = 90;

    ee_sema_t sem = { .init_count = 1, .max_count = 1, .option = 0 };
    s_sema = CreateSema(&sem);

    s_inited = 1;
    log_info("HMS: Engine inicializada (libmad + id3tag + vorbis + libmpeg)");
}

void hms_engine_stop(void) {
    s_stop_req = 1;
    s_pause_req = 0;

    int wait_ms = 0;
    while (s_thread_running && wait_ms < 1500) {
        usleep(10000);
        wait_ms += 10;
    }
    if (s_thread_id >= 0) {
        TerminateThread(s_thread_id);
        DeleteThread(s_thread_id);
        s_thread_id = -1;
    }

    stop_video_internal();
    audsrv_stop_audio();

    lock_st();
    s_st.active = 0;
    s_st.playing = 0;
    s_st.paused = 0;
    s_st.is_video = 0;
    s_st.eof_reached = 0;
    for (int i = 0; i < 16; i++) s_st.spectrum[i] = 0.0f;
    unlock_st();
}

void hms_engine_shutdown(void) {
    if (!s_inited) return;
    hms_engine_stop();
    if (s_sema >= 0) {
        DeleteSema(s_sema);
        s_sema = -1;
    }
    s_inited = 0;
}

int hms_engine_play(const char *path) {
    if (!s_inited) hms_engine_init();
    hms_engine_stop();

    HmsFormat fmt = hms_detect_format(path);
    if (fmt == HMS_FMT_NONE) return -1;

    char clean_name[128];
    strip_ext(clean_name, sizeof(clean_name), path_basename_ptr(path));

    lock_st();
    s_st.active = 1;
    s_st.playing = 1;
    s_st.paused = 0;
    s_st.eof_reached = 0;
    s_st.is_video = (fmt == HMS_FMT_MPEG_VIDEO || fmt == HMS_FMT_AVI) ? 1 : 0;
    s_st.format = fmt;
    snprintf(s_st.path, sizeof(s_st.path), "%s", path);
    snprintf(s_st.title, sizeof(s_st.title), "%s", clean_name);
    snprintf(s_st.artist, sizeof(s_st.artist), "Desconhecido");
    snprintf(s_st.album, sizeof(s_st.album), "HMS Media Library");
    s_st.sample_rate = 0;
    s_st.channels = 0;
    s_st.bitrate_kbps = 0;
    s_st.elapsed_sec = 0;
    s_st.total_sec = 0;
    s_st.video_w = 0;
    s_st.video_h = 0;
    s_st.error_msg[0] = '\0';
    unlock_st();

    s_stop_req = 0;
    s_pause_req = 0;
    s_seek_req_sec = 0;

    if (fmt == HMS_FMT_AVI) {
        if (start_avi_video(path) != 0) {
            lock_st();
            s_st.playing = 0;
            unlock_st();
            return -1;
        }
        return 0;
    }

    if (fmt == HMS_FMT_MPEG_VIDEO) {
        if (start_mpeg_video(path) != 0) {
            lock_st();
            s_st.playing = 0;
            unlock_st();
            return -1;
        }
        return 0;
    }

    ee_thread_t th = {0};
    th.func = (void *)audio_thread_entry;
    th.stack = s_audio_stack;
    th.stack_size = HMS_AUDIO_STACK_SIZE;
    th.gp_reg = &_gp;
    th.initial_priority = 72; /* Abaixo da thread principal de UI (64) */

    s_thread_id = CreateThread(&th);
    if (s_thread_id < 0) {
        lock_st();
        s_st.playing = 0;
        snprintf(s_st.error_msg, sizeof(s_st.error_msg), "Falha ao criar thread de audio");
        unlock_st();
        return -1;
    }
    StartThread(s_thread_id, NULL);
    return 0;
}

void hms_engine_toggle_pause(void) {
    if (!s_st.active) return;
    s_pause_req = !s_pause_req;
    if (s_avi_player) hms_avi_set_paused(s_avi_player, s_pause_req);
    lock_st();
    s_st.paused = s_pause_req;
    unlock_st();
}

void hms_engine_seek_delta(int delta_sec) {
    if (!s_st.active || s_st.is_video) return;
    s_seek_req_sec += delta_sec;
}

void hms_engine_set_volume(int vol_0_100) {
    if (vol_0_100 < 0) vol_0_100 = 0;
    if (vol_0_100 > 100) vol_0_100 = 100;
    lock_st();
    s_st.volume = vol_0_100;
    unlock_st();
    apply_audsrv_volume(vol_0_100);
}

void hms_engine_tick(float dt) {
    if (!s_inited) return;

    if (s_st.active && s_avi_player && !s_st.paused && !s_st.eof_reached) {
        int el = 0;
        if (!hms_avi_step_video(s_avi_player, dt, &s_avi_rgba, &el)) {
            lock_st();
            s_st.eof_reached = 1;
            s_st.playing = 0;
            unlock_st();
        } else {
            lock_st();
            s_st.elapsed_sec = el;
            unlock_st();
        }
    } else if (s_st.active && s_st.is_video && s_mpeg_active && !s_st.paused && !s_st.eof_reached) {
        s_vid_accum_ms += dt * 1000.0f;
        if (s_vid_accum_ms >= (float)s_vid_ms_per_frame) {
            s_vid_accum_ms -= (float)s_vid_ms_per_frame;
            if (!MPEG_Picture(s_vid_frame, &s_vid_pts)) {
                lock_st();
                s_st.eof_reached = 1;
                s_st.playing = 0;
                unlock_st();
            } else {
                lock_st();
                s_st.elapsed_sec = (int)(s_vid_pts / 90000);
                unlock_st();
            }
        }
    } else if (!s_st.playing || s_st.paused) {
        lock_st();
        for (int i = 0; i < 16; i++) {
            s_st.spectrum[i] *= 0.85f;
        }
        unlock_st();
    }
}

void hms_engine_draw_video(int x, int y, int w, int h) {
    unsigned char *frame = s_avi_player ? s_avi_rgba : s_vid_frame;
    if (!s_st.is_video || !frame || s_vid_w <= 0 || s_vid_h <= 0) return;

    int src_w = s_st.video_w > 0 ? s_st.video_w : s_vid_w;
    int src_h = s_st.video_h > 0 ? s_st.video_h : s_vid_h;

    int dw = w;
    int dh = (src_h * w) / src_w;
    if (dh > h) {
        dh = h;
        dw = (src_w * h) / src_h;
    }
    int dx = x + (w - dw) / 2;
    int dy = y + (h - dh) / 2;

    gfx_mb32(frame, s_vid_w, s_vid_h, dx, dy, dw, dh);
}

void hms_engine_get_status(HmsStatus *out) {
    if (!out) return;
    lock_st();
    *out = s_st;
    unlock_st();
}
