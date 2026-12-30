#ifndef PS2L_HMS_PCM_H
#define PS2L_HMS_PCM_H

/* Som dos videos. O arquivo entrega o som adiantado e em pedacos; ele espera numa fila e vai para o audsrv so
 * quando ha espaco, sem parar a tela. Antes o que nao cabia no audsrv era descartado. */
void hms_pcm_begin(int volume_0_100);
void hms_pcm_push(const short *pcm, int samples, int rate, int channels);
void hms_pcm_push_mpa(const unsigned char *data, int len); /* MP2/MP3 em qualquer pedaco */
void hms_pcm_pump(void);                                   /* uma vez por quadro */
int  hms_pcm_pending(void);                                /* bytes na fila */
int  hms_pcm_rate(void);                                   /* 0 enquanto nao chegou som */
int  hms_pcm_channels(void);
void hms_pcm_end(void);

#endif
