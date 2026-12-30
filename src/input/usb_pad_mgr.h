#ifndef PS2L_USB_PAD_MGR_H
#define PS2L_USB_PAD_MGR_H

#include <stdint.h>
#include "input/padfile.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t status;
    uint8_t type;
    uint16_t vid;
    uint16_t pid;
    uint8_t raw_len;
    uint8_t raw_seq;
    uint8_t data[64];
} pad_raw_report_t;

/* Inicializa o subsistema de controles USB e carrega os arquivos .pad */
int usb_pad_mgr_init(void);

/* Desinicializa o subsistema de controles USB */
void usb_pad_mgr_shutdown(void);

/* Recarrega os perfis da pasta PADS/ (ex: apos calibrar ou salvar novo .pad) */
int usb_pad_mgr_reload_profiles(void);

/* Ativa/desativa o modo aprendizado promíscuo (1 = tela de calibração aberta, 0 = menu normal) */
void usb_pad_mgr_set_learn(int on);

/* Obtém o relatório bruto (raw HID) de uma porta (0..1) ou metadados de detecção (port = 2) */
int usb_pad_mgr_get_raw(int port, pad_raw_report_t *report);

/* Faz o polling dos controles USB e retorna a máscara de botões digitais (PAD_CROSS, etc.) */
int usb_pad_mgr_poll(uint32_t *out_mask);

/* Obtém o bloco empacotado de 180 bytes para o jogo atual (opcionalmente aplicando gameId remap) */
int usb_pad_mgr_get_block(const char *game_id, uint8_t *out_block_180);

/* Retorna 1 se um controle USB com perfil .pad esta ligado agora */
int usb_pad_mgr_connected(void);

/* Retorna a quantidade de perfis .pad carregados atualmente */
int usb_pad_mgr_get_profile_count(void);

/* Retorna o caminho da pasta PADS/ detectada ou preferencial */
const char *usb_pad_mgr_get_pads_dir(void);

/* Retorna 1 se o driver USB estiver inicializado e pronto, 0 caso contrário */
int usb_pad_mgr_is_ready(void);

#ifdef __cplusplus
}
#endif

#endif /* PS2L_USB_PAD_MGR_H */
