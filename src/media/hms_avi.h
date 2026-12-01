#ifndef PS2L_HMS_AVI_H
#define PS2L_HMS_AVI_H

#include <stddef.h>

typedef struct HmsAviPlayer HmsAviPlayer;

/* Callbacks de leitura generica (fornecidos por HmsFile em hms_engine.c) */
typedef struct {
    void *ctx;
    long  size;
    size_t (*read)(void *dst, size_t size, size_t nmemb, void *ctx);
    int    (*seek)(void *ctx, long offset, int whence);
    long   (*tell)(void *ctx);
} HmsAviIo;

HmsAviPlayer *hms_avi_open(const HmsAviIo *io, char *err_buf, size_t err_len);
void          hms_avi_close(HmsAviPlayer *p);

void          hms_avi_get_info(HmsAviPlayer *p, int *w, int *h, int *mb_w, int *mb_h,
                               int *total_sec, int *sample_rate, int *channels);
int           hms_avi_step_video(HmsAviPlayer *p, float dt, unsigned char **out_rgba, int *out_elapsed_sec);
int           hms_avi_pump_audio(HmsAviPlayer *p, short *pcm_tmp, int max_pcm_bytes,
                                 void (*on_pcm)(const short *pcm, int samples, int ch, void *u), void *u);
void          hms_avi_set_paused(HmsAviPlayer *p, int paused);

#endif
