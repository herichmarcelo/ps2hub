#ifndef PS2L_BOOT_INSTALLER_H
#define PS2L_BOOT_INSTALLER_H

#ifdef __cplusplus
extern "C" {
#endif

/* Verifica se o inicializador rapido esta instalado no Memory Card */
int boot_installer_is_installed(int port);

/* Instala o forwarder mc%d:/BOOT/BOOT.ELF (~280 KB) e opcionalmente configura o FMCB.
 * port: 0 para mc0:, 1 para mc1:
 * set_fmcb_autoboot: 1 para definir LK_Auto_E1 = mc?:/BOOT/BOOT.ELF
 * set_fmcb_menu: 1 para adicionar ao menu OSDSYS do FMCB
 * out_msg: buffer para receber mensagem de resultado (ex: "Instalado com sucesso!")
 * msg_len: tamanho do buffer out_msg
 * Retorna 1 em caso de sucesso, 0 em caso de falha. */
int boot_installer_install(int port, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len);

/* Instala o forwarder <dev_root>/BOOT/BOOT.ELF em qualquer dispositivo gravável
 * (ex.: "mc0:", "mc1:", "mass0:", "mass1:", "mmce0:", "mmce1:").
 * FMCB só é configurado quando dev_root é "mc0:" ou "mc1:". */
int boot_installer_install_dev(const char *dev_root, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len);

#ifdef __cplusplus
}
#endif

#endif
