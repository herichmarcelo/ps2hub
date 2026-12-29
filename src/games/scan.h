#ifndef PS2L_SCAN_H
#define PS2L_SCAN_H

#include "games/game.h"

/* Inicializa o subsistema de jogos e carrega o cache local */
void games_scan_init(void);

/* Realiza a varredura rápida de boot (USB mass:, MX4SIO, HostFS) */
int games_scan_quick(void);

/* Realiza a varredura exclusiva de mídias e partições do HDD (quando READY) */
int games_scan_hdd_only(void);

/* Junta a lista os jogos do cartao SD do MX4SIO (quando ele aparece, depois do boot) */
int games_scan_mx4sio_only(void);

/* Realiza a varredura exclusiva do compartilhamento de rede SMB (quando CONNECTED) */
int games_scan_smb_only(void);

/* Realiza a varredura completa em todos os dispositivos disponíveis */
int games_scan_all(void);

/* Jogos achados ate agora num dispositivo (zera a cada varredura de boot); pode ser lido de outra thread */
int games_scan_dev_count(GameDevice dev);

/* Retorna o total de jogos encontrados */
int games_get_count(GamePlatform filter);

/* Retorna o jogo pelo índice filtrado */
const GameItem *games_get_at(GamePlatform filter, int index);

#endif
