#ifndef PS2L_GAME_CONFIG_H
#define PS2L_GAME_CONFIG_H

#include "games/game.h"
#include <tamtypes.h>

typedef struct {
    char game_id[GAME_ID_LEN];
    int  runner;         /* 0 = Neutrino (default), 1 = OPL */
    int  runner_set;     /* 1 = o arquivo do jogo diz o motor; 0 = vale o motor padrao */
    int  cheats_enabled; /* 0 = Desativado, 1 = Ativado (somente com OPL) */
    int  video_mode;     /* 0=Predet. (480p), 1=Nativo, 2=480p, 3=1080i */
    int  video_compat;   /* 0=Nao, 1=Sim */
    int  mc_mode;        /* 0=Predet. (Virtual do jogo), 1=Virtual do jogo, 2=Fisica (slot 1), 3=Virtual compartilhada */
    int  gc_fast_read;   /* 0=Nao, 1=Sim (Neutrino flag 0) */
    int  gc_sync_read;   /* 0=Nao, 1=Sim (Neutrino flag 2) */
    int  gc_unhook;      /* 0=Nao, 1=Sim (Neutrino flag 3) */
    int  gc_emul_dl;     /* 0=Nao, 1=Sim (Neutrino flag 5) */
    int  gc_fix_overrun; /* 0=Nao, 1=Sim (Neutrino flag 7) */
    int  fast_boot;      /* 1 = -qb ativado, 0 = desativado */

    char gc_modes[16];   /* Modos de compatibilidade: ex "02", "3", etc. */
    char gsm_mode[16];   /* Modo GSM de vídeo: ex "fp2", "fp2:1", "1080ix2", etc. */
} GameConfig;

/* Carrega as configurações do jogo a partir do arquivo juegos.ini (ou CFG/<ID>.cfg) */
void game_config_load(const char *game_id, GameConfig *cfg);

/* Jogo de PS2 sem motor escolhido: usa o motor padrao das Configuracoes (runner_ps2). Chamar depois do load. */
void game_config_apply_ps2_default(GameConfig *cfg);

/* Salva as configurações do jogo em juegos.ini */
int game_config_save(const GameConfig *cfg);

/* Constrói os argumentos de GSM e GC baseados nas opções */
void game_config_build_args(const GameConfig *cfg, char *out_gsm, int gsm_len, char *out_gc, int gc_len);

#endif
