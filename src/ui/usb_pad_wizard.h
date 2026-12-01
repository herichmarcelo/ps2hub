#ifndef PS2L_USB_PAD_WIZARD_H
#define PS2L_USB_PAD_WIZARD_H

#ifdef __cplusplus
extern "C" {
#endif

/* Inicializa o módulo do assistente de configuração USB */
void usb_pad_wizard_init(void);

/* Abre o assistente de calibração e mapeamento (ativa modo learn no driver) */
void usb_pad_wizard_open(void);

/* Fecha o assistente (restaura modo normal e perfis salvos) */
void usb_pad_wizard_close(void);

/* Retorna 1 se o assistente estiver ativo na tela, 0 caso contrário */
int usb_pad_wizard_is_open(void);

/* Atualização por quadro do assistente (amostragem, debounce e transições de estado) */
void usb_pad_wizard_update(float dt);

/* Renderização visual completa em 720p HD do assistente */
void usb_pad_wizard_draw(void);

#ifdef __cplusplus
}
#endif

#endif /* PS2L_USB_PAD_WIZARD_H */
