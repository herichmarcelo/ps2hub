#ifndef PS2L_BOOTTIME_H
#define PS2L_BOOTTIME_H

/* Medida do boot: cada etapa chama boot_mark("nome") quando termina. O log mostra
 * "BOOT-TEMPO: <etapa> <ms da etapa> ms (total <ms desde o inicio do main> ms)" e, no primeiro quadro,
 * boot_mark_done() escreve uma linha so com todas as etapas, para comparar um boot com outro. */
void boot_mark(const char *stage);
void boot_mark_done(void);

#endif
