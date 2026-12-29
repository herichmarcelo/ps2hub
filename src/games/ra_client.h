#ifndef PS2L_RA_CLIENT_H
#define PS2L_RA_CLIENT_H
/*
 * Conquistas (RetroAchievements) pelo celular.
 *
 * O PS2 so diz qual e o jogo e, durante o jogo, o agente do Neutrino manda a memoria. Quem fala com o site do RA e
 * o cliente na rede de casa: o app HUB Link no celular (ou o xeRAbora). Protocolo do xeRAbora, UDP 18194
 * (github.com/hacan359/xerabora protocol/PROTOCOL.md). Ideia e trechos do NULD (ref_nuld/achievements.c, GPL-3.0).
 */
#include "games/game.h"

#define RA_PORT 18194
#define RA_PAGE_PORT 18280 /* pagina do cliente: GET /state traz o conjunto carregado, com o hash e a lista */

enum {
    RA_ST_NONE = 0,  /* ainda nao perguntado, ou conquistas desligadas */
    RA_ST_WORKING,   /* calculando o hash ou perguntando */
    RA_ST_SET,       /* o jogo tem conjunto: count conquistas */
    RA_ST_NOSET,     /* o RA nao conhece este jogo */
    RA_ST_NOSERVER,  /* nenhum cliente respondeu na rede */
    RA_ST_FAIL       /* nao deu para ler o jogo ou a rede caiu */
};

typedef struct {
    char title[64];
    char desc[128];
    int  id;
    short points;
    char earned;
} RaAchievement;

/* Pede, em segundo plano, o hash e a pergunta ao cliente para este jogo. Nao trava a tela. */
void ra_client_request(const GameItem *g);
/* Estado do jogo (pelo caminho). count e title so valem com RA_ST_SET. */
int  ra_client_status(const char *path, int *count, char *title, int tn);
/* Aviso curto para a tela (ex.: "celular nao encontrado"), uma vez; NULL se nada novo. */
const char *ra_client_take_notice(void);

/* Partida pelo Neutrino (thread principal, com a rede ainda ligada): grava a lista de enderecos e o ra.toml ao lado
 * do neutrino.elf e devolve "-cfg=ra" e "-ra=<lista>". 1 = conquistas ligadas neste jogo, 0 = jogo sem conquistas. */
int  ra_client_prepare_launch(const GameItem *g, const char *neutrino_elf, char *cfg_arg, int cn, char *ra_arg, int rn);

/* Lista de conquistas do jogo, pedida a pagina do cliente (porta 18280, /state). Chamar ate devolver != 0:
 * > 0 quantas leu, < 0 falhou. */
int  ra_client_game_list(const char *path, RaAchievement *out, int max);

/* Hash de um jogo para o HUB Link (lista de conquistas no app). Pode ser chamada de outra thread.
 * Devolve RA_HASH_READY (hash em out, 33 bytes), RA_HASH_PENDING (entrou na fila; a tarefa de fundo calcula quando
 * estiver livre e grava em <casa>/RA/<serial>.txt), RA_HASH_FAILED (nao deu para ler o jogo) ou RA_HASH_NONE (nao
 * e ISO de PS2 no pendrive, MMCE ou MX4SIO). serial: 16 bytes, preenchido sempre que o jogo tem codigo. */
enum { RA_HASH_NONE = -2, RA_HASH_FAILED = -1, RA_HASH_PENDING = 0, RA_HASH_READY = 1 };
int  ra_client_hash_for(const GameItem *g, char *out, char *serial);
/* Quantos hashes ainda estao na fila */
int  ra_client_hash_pending(void);

/* Partida: para a tarefa de fundo (ate 1,5 s) e solta a porta. resume religa. */
void ra_client_stop(void);
void ra_client_resume(void);

/* Hash do jogo pelo metodo do rcheevos para PS2 (MD5 do nome do executavel do SYSTEM.CNF e do executavel, ate
 * 64 MB). out: 33 bytes. 1 = feito. abort: quando vira 1, desiste. */
int  ra_hash_iso(const char *iso_path, char *out, unsigned *exe_size, volatile int *abort);
/* PS1 em .VCD (POPStarter), regra do rcheevos rc_hash_psx. 1 = ok. */
int  ra_hash_vcd(const char *vcd_path, char *out, unsigned *exe_size);

/* "SLUS-21376" ou "SLUS_213.76" -> "SLUS_213.76" (o nome que o agente manda e o cliente compara) */
void ra_serial(const char *game_id, char *out, int n);

#endif
