#ifndef PS2L_POPSTARTER_H
#define PS2L_POPSTARTER_H

#include "games/game.h"

/* Estrutura de validação e diagnóstico para execução do POPS */
typedef struct {
    int  popstarter_elf_ok;
    char popstarter_elf_path[256];

    int  pops_elf_ok;
    char pops_elf_path[256];

    int  ioprp_ok;
    char ioprp_path[256];

    int  pops_iox_ok;
    int  has_wrong_pak; /* 1 se foi encontrado POPS.PAK ao invés de POPS_IOX.PAK */
    char pops_iox_path[256];

    int  vcd_ok;
    int  is_vcd_format; /* 1 se .vcd, 0 se formato incompatível (ex: .bin, .cue, .iso) */
    char vcd_path[256];

    char error_msg[128];
} PopsValidation;

/* Valida os arquivos de suporte do POPStarter e opcionalmente o arquivo VCD do jogo */
int popstarter_validate(const GameItem *game, PopsValidation *v);

/* Localiza o POPSTARTER.ELF base */
int popstarter_find_base_elf(char *out_path, int max_len);

/* Inicia o jogo de PS1 via POPStarter seguindo o PLANO A (argv[0] fictício, zero cópias em disco) */
int popstarter_launch(const GameItem *game);

/* Exibe tela de depuração interativa antes do lançamento quando debug_pops = 1 */
int popstarter_show_debug_screen(const char *real_elf, const char *fake_argv, const PopsValidation *v);

/* Exibe modal de erro na interface caso falte algum arquivo ou o formato seja inválido */
void popstarter_show_error_modal(const char *title, const char *msg);

#endif
