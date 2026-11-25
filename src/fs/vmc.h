#ifndef PS2L_VMC_H
#define PS2L_VMC_H

#include <tamtypes.h>

/* Tamanho de um Memory Card PS2 oficial de 8 MB sem ECC (layout Neutrino mc_emu / OPL genvmc) */
#define VMC_SIZE (8 << 20) /* 8,388,608 bytes */

typedef enum {
    VMC_MODE_PER_GAME = 0,    /* Por jogo: mass:/VMC/<Serial>.bin (ex: SLUS_213.76.bin) */
    VMC_MODE_SHARED   = 1,    /* Compartilhado: mass:/VMC/PS2HUB.bin */
    VMC_MODE_DISABLED = 2     /* Desativado: usa apenas o Memory Card físico no Slot 1 e Slot 2 */
} VmcMode;

typedef void (*vmc_progress_fn)(int percent, const char *msg, void *userdata);

/* Cria e formata uma imagem de VMC de 8MB no caminho fornecido.
 * Retorna 1 em caso de sucesso, 0 se falhar.
 */
int vmc_create(const char *full_path, vmc_progress_fn progress_cb, void *userdata);

/* Cria e formata uma imagem de VMC com capacidade selecionável em MB (8, 16, 32, 64).
 * Retorna 1 em caso de sucesso, 0 se falhar.
 */
int vmc_create_sized(const char *full_path, int size_mb, vmc_progress_fn progress_cb, void *userdata);

/* Prepara a VMC para o jogo atual.
 * Verifica existência, cria pasta VMC se necessário, cria/formata imagem de 8MB com feedback visual.
 *
 * root_dev: Dispositivo de montagem (ex: "mass:", "mass0:", "mass1:")
 * game_id: ID extraído do jogo (ex: "SLUS_213.76")
 * game_title: Título do jogo para exibição na tela de progresso
 * mode: Modo de VMC (VMC_MODE_PER_GAME, VMC_MODE_SHARED, VMC_MODE_DISABLED)
 * out_neutrino_arg: Recebe o argumento formatado para o Neutrino (ex: "usb:VMC/SLUS_213.76.bin")
 * max_arg_len: Tamanho do buffer out_neutrino_arg
 *
 * Retorna:
 *   1 se uma VMC foi preparada e deve ser passada ao Neutrino (-mc0=<out_neutrino_arg>)
 *   0 se a VMC estiver desativada (usar memory card físico, não passar -mc0)
 *  -1 em caso de erro crítico ao criar a VMC
 */
int vmc_prepare_for_game(const char *root_dev, const char *game_id, const char *game_title,
                         VmcMode mode, char *out_neutrino_arg, int max_arg_len);

#endif /* PS2L_VMC_H */
