#ifndef PS2L_NEUTRINO_H
#define PS2L_NEUTRINO_H

#include "games/game.h"
#include "games/config.h"

/* Localiza o executável neutrino.elf seguindo a ordem de precedência do nhddl */
int neutrino_find_elf(char *out_path, int max_len);

/* Verifica se o neutrino.elf encontrado suporta a flag -gsm= */
int neutrino_supports_gsm(void);

/* Prepara os argumentos e inicia o jogo via Neutrino. Diferente de 0: o jogo nao foi iniciado e o HUB segue
 * funcionando (motivo em neutrino_last_error) */
int neutrino_launch(const GameItem *game, const GameConfig *cfg);

/* Textos para a janela de erro depois de uma recusa de neutrino_launch; title vazio = sem explicacao */
typedef struct {
    char title[40];
    char line1[80];
    char line2[80];
    char line3[80];
} NeutrinoError;
const NeutrinoError *neutrino_last_error(void);

/* Localiza o executável OPNPS2LD.ELF (OPL) nos dispositivos suportados */
int opl_find_elf(char *out_path, int max_len);
/* OPL de menu (SYS-LOAD/opl/RIPTOPL.ELF), sem o lancador SMB. 0 se achou. */
int opl_gui_find_elf(char *out_path, int max_len);

/* Prepara argumentos BDM/mini, CFG/<ID>.cfg, CHT e executa o jogo via OPL */
int opl_launch(const GameItem *game, const GameConfig *cfg);

/* 1 se o Neutrino pode abrir este jogo da rede (SMB). Se nao, why diz o motivo, para a tela */
int neutrino_smb_can_run(const GameItem *game, char *why, int max_len);

#endif
