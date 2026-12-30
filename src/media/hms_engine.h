#ifndef PS2L_HMS_ENGINE_H
#define PS2L_HMS_ENGINE_H

#include <tamtypes.h>

typedef enum {
    HMS_FMT_NONE = 0,
    HMS_FMT_MP3,
    HMS_FMT_OGG,
    HMS_FMT_WAV,
    HMS_FMT_MPEG_VIDEO,
    HMS_FMT_AVI
} HmsFormat;

typedef enum {
    HMS_REPEAT_OFF = 0,
    HMS_REPEAT_ONE,
    HMS_REPEAT_ALL
} HmsRepeatMode;

typedef struct {
    int       active;
    int       playing;
    int       paused;
    int       eof_reached;
    int       buffering;     /* video a espera do dispositivo ou da rede */
    int       is_video;
    HmsFormat format;
    char      path[512];
    char      title[128];
    char      artist[128];
    char      album[128];
    int       sample_rate;
    int       channels;
    int       bitrate_kbps;
    int       elapsed_sec;
    int       total_sec;
    int       volume;        /* 0..100 */
    int       video_w;
    int       video_h;
    float     spectrum[16];  /* 0.0f .. 1.0f */
    char      error_msg[128];
} HmsStatus;

/* Inicializa e finaliza o subsistema HMS */
void hms_engine_init(void);
void hms_engine_shutdown(void);

/* Controle de reproducao */
int  hms_engine_play(const char *path);
void hms_engine_stop(void);
void hms_engine_toggle_pause(void);
void hms_engine_seek_delta(int delta_sec);
void hms_engine_set_volume(int vol_0_100);

/* Atualizacao por frame (avanca video MPEG se ativo e decai espectro) */
void hms_engine_tick(float dt);

/* Desenha o frame de video atual (se is_video == 1) mantendo proporcao dentro de (x, y, w, h) */
void hms_engine_draw_video(int x, int y, int w, int h);

/* Copia segura do estado atual */
void hms_engine_get_status(HmsStatus *out);

/* Utilitario de extensao */
HmsFormat hms_detect_format(const char *path);
int       hms_is_media_file(const char *path);
int       hms_is_playlist_file(const char *path);

#endif
