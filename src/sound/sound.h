#ifndef PS2L_SOUND_H
#define PS2L_SOUND_H

typedef enum {
    SFX_SPLASH = 0,
    SFX_MOVE,
    SFX_EDGE,
    SFX_CONFIRM,
    SFX_PANEL,
    SFX_COUNT
} SoundEffect;

/* Inicializa o subsistema de som SPU2 via audsrv e carrega os efeitos ADPCM na RAM de áudio */
int sound_init(void);

/* Toca um efeito sonoro na SPU2 com volume de 0 a 100 */
void sound_play(SoundEffect id, int vol);

/* Finaliza o subsistema de áudio antes de iniciar jogos */
void sound_shutdown(void);

#endif /* PS2L_SOUND_H */
