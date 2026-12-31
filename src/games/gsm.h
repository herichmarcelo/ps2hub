#ifndef PS2L_GSM_H
#define PS2L_GSM_H

typedef enum {
    GSM_VIDEO_OFF = 0,
    GSM_VIDEO_FP1,      /* 240p/288p */
    GSM_VIDEO_FP2,      /* 480p/576p */
    GSM_VIDEO_1080IX1,
    GSM_VIDEO_1080IX2,
    GSM_VIDEO_1080IX3,
    GSM_VIDEO_COUNT
} GsmVideoMode;

typedef struct {
    GsmVideoMode video;
    int          compat; /* 0 = nenhuma, 1..3 = field flipping */
} GsmSetting;

typedef enum {
    GSM_OVR_DEFAULT = 0, /* Usar padrao global */
    GSM_OVR_OFF,         /* Forcar desligado mesmo com global ligado */
    GSM_OVR_FP1,
    GSM_OVR_FP2,
    GSM_OVR_1080IX1,
    GSM_OVR_1080IX2,
    GSM_OVR_1080IX3,
    GSM_OVR_COUNT
} GsmGameOverride;

typedef struct {
    GsmGameOverride video;
    int             compat; /* -1 = usar padrao global, 0..3 = override */
} GsmGameSetting;

/* Faz parse seguro de string INI (ex: "fp2:1", "1080ix2", "off"). Valor desconhecido = OFF. */
void gsm_parse_setting(const char *val, GsmSetting *out);

/* Formata valor sem prefixo ("fp2", "fp2:1", "" se OFF) sempre via tabela fixa. Retorna 1 se ativo, 0 se OFF. */
int gsm_format_value(const GsmSetting *s, char *out, int max_len);

/* Formata argumento completo ("-gsm=fp2", "-gsm=fp2:1", "" se OFF) sempre via tabela fixa. Retorna 1 se ativo, 0 se OFF. */
int gsm_format_arg(const GsmSetting *s, char *out, int max_len);

/* Resolve configuracao efetiva: override do jogo > padrao global > desligado. */
void gsm_resolve(const GsmSetting *global_def, const GsmGameSetting *game_ovr, GsmSetting *out);

/* Modo de video para o OPL (indice de $GSMVMode, docs/GSM.md do RiptOPL). O OPL nao escolhe PAL/NTSC sozinho: pal vem do
 * codigo do jogo. *field recebe 1 se a compatibilidade (field flipping) esta ligada. Retorna -1 se OFF. */
int gsm_opl_mode(const GsmSetting *s, int pal, int *field);
int gsm_id_is_pal(const char *game_id); /* SLES, SCES, SLED, SCED = Europa */

/* Carrega/salva override por jogo em gsm.ini (nuld/gsm.ini ou SYS-CONF/gsm.ini). */
void gsm_game_load(const char *game_key, GsmGameSetting *out);
int  gsm_game_save(const char *game_key, const GsmGameSetting *in);

#endif
