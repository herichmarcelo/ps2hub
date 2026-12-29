#ifndef PS2L_BOOT_INSTALLER_H
#define PS2L_BOOT_INSTALLER_H

#ifdef __cplusplus
extern "C" {
#endif

/* Verifica se o inicializador rapido esta instalado no Memory Card */
int boot_installer_is_installed(int port);
/* Dono de mcN:/BOOT/BOOT.ELF: 0 = nao existe, 1 = HUB, 2 = outro programa (wLaunchELF, por exemplo) */
int boot_installer_owner(int port);
/* 1 = o usuario deixou trocar o BOOT.ELF de outro programa (o antigo vira BOOT_OLD.ELF). Sem isso,
 * boot_installer_prepare_return nao grava por cima dele. */
void boot_installer_allow_foreign(int allow);

/* Instala o forwarder mc%d:/BOOT/BOOT.ELF (~400 KB) e opcionalmente configura o FMCB.
 * port: 0 para mc0:, 1 para mc1:
 * set_fmcb_autoboot: 1 para definir LK_Auto_E1 = mc?:/BOOT/BOOT.ELF
 * set_fmcb_menu: 1 para adicionar ao menu OSDSYS do FMCB
 * out_msg: buffer para receber mensagem de resultado (ex: "Instalado com sucesso!")
 * msg_len: tamanho do buffer out_msg
 * Retorna 1 em caso de sucesso, 0 em caso de falha. */
int boot_installer_install(int port, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len);

/* Deixa pronta a volta ao HUB durante o jogo (L1+L2+R1+R2+START+SELECT): mcN:/BOOT/BOOT.ELF igual ao desta versao
 * e, ao lado, PS2HUB.TXT com o lugar de onde o HUB foi aberto (src/boot/boot.c le esse arquivo). Grava so o que
 * mudou; on_write recebe o andamento para mostrar na tela: 0 antes de comecar, 100 quando so falta conferir.
 * Retorna 1 se mcN:/BOOT/BOOT.ELF pode ser usado. */
int boot_installer_prepare_return(int port, void (*on_write)(int pct));

/* Grava data em path em blocos pequenos (o driver do MMCE perde dados em gravacoes grandes) e confere relendo.
 * Retorna 1 se o arquivo ficou identico. O arquivo anterior e apagado antes: guarde-o se precisar dele. */
int boot_installer_write_file(const char *path, const unsigned char *data, unsigned int size);

/* Instala o forwarder <dev_root>/BOOT/BOOT.ELF em qualquer dispositivo gravável
 * (ex.: "mc0:", "mc1:", "mass0:", "mass1:", "mmce0:", "mmce1:").
 * FMCB só é configurado quando dev_root é "mc0:" ou "mc1:". */
int boot_installer_install_dev(const char *dev_root, int set_fmcb_autoboot, int set_fmcb_menu, char *out_msg, int msg_len);

#ifdef __cplusplus
}
#endif

#endif
