#ifndef PS2L_IRX_MODULES_H
#define PS2L_IRX_MODULES_H

#include <tamtypes.h>

/* Módulos SIO2/MC/PAD do ps2sdk (freesio2 compatível com mx4sio_bd.irx) */
extern unsigned char sio2man_irx[];
extern unsigned int  size_sio2man_irx;
extern unsigned char mcman_irx[];
extern unsigned int  size_mcman_irx;
extern unsigned char mcserv_irx[];
extern unsigned int  size_mcserv_irx;
extern unsigned char padman_irx[];
extern unsigned int  size_padman_irx;

/* BDM Core (ps2_bdm.irx / bdm.irx) */
extern unsigned char ps2_bdm_irx[];
extern unsigned int  size_ps2_bdm_irx;

/* BDM FAT/exFAT Filesystem (bdmfs_fatfs.irx) */
extern unsigned char bdmfs_fatfs_irx[];
extern unsigned int  size_bdmfs_fatfs_irx;

/* USBD Base USB Stack (usbd.irx) */
extern unsigned char usbd_irx[];
extern unsigned int  size_usbd_irx;

/* BDM USB Mass Storage Driver (usbmass_bd.irx) */
extern unsigned char usbmass_bd_irx[];
extern unsigned int  size_usbmass_bd_irx;

/* DS34USB Menu Pad Driver (ds34usb.irx) */
extern unsigned char ds34usb_irx[];
extern unsigned int  size_ds34usb_irx;

/* BDM MX4SIO Driver (mx4sio_bd.irx) */
extern unsigned char mx4sio_bd_irx[];
extern unsigned int  size_mx4sio_bd_irx;

/* MMCE Driver (mmceman.irx -> mmce0:/ e mmce1:/) */
extern unsigned char mmceman_irx[];
extern unsigned int  size_mmceman_irx;

/* Network Modules: Network Manager, SMAP Ethernet
 * (DEV9 agora vem unificado via libps2_drivers / init_dev9_driver) */
extern unsigned char netman_irx[];
extern unsigned int  size_netman_irx;

extern unsigned char smap_irx[];
extern unsigned int  size_smap_irx;

/* SMB1 Legacy IOP Driver (smbman.irx) */
extern unsigned char smbman_irx[];
extern unsigned int  size_smbman_irx;

/* Controle de Concorrência: Semáforo único para carga de IRX no IOP */
void iop_mod_lock(void);
/* Trava do barramento SIO2 (MMCE, MX4SIO, Memory Card). Nao reentrante: so em funcoes folha. */
void sio2_lock(void);
void sio2_unlock(void);
int sio2_sema_id(void); /* diagnostico (vigia) */
int sio2_path_uses_bus(const char *path);
void iop_mod_unlock(void);
int iop_mod_is_free(void); /* 0 enquanto outra tarefa carrega drivers */

/* Inicialização idempotente do subsistema DEV9 (compartilhado entre HDD e Rede) */
int dev9_ensure_loaded(void);

/* Carrega o driver do MX4SIO (slot 2), uma vez so. Nao espera o cartao SD. Devolve -1 no PCSX2, com Memory
 * Card de verdade no slot 2 ou se o driver falhar. Depois dele, mc1: nao responde mais ate reiniciar. */
int mx4sio_ensure_loaded(void);
int mx4sio_is_loaded(void);

/* As duas metades de mx4sio_ensure_loaded, para gravar uma marca entre elas (games/mx4sio_auto.c): a primeira
 * nao toca no slot 2; a segunda confere se ha um Memory Card nele e carrega o driver */
int mx4sio_can_load(void);
int mx4sio_load(void);

/* Procura o cartao SD sem esperar: 1 quando ele aparece (uma vez so), 0 se nada mudou */
int mx4sio_poll(void);

/* Espera o cartao SD ate max_ms depois da carga do driver. Devolve a unidade massN: ou -1 */
int mx4sio_wait_card(int max_ms);

/* Frase curta para a tela enquanto nao ha cartao do MX4SIO */
const char *mx4sio_status_text(void);

/* Retorna 1 se a unidade mass<unit>: (0..3) pertence ao MX4SIO, 0 caso contrário */
int mx4sio_is_mass_unit(int unit);

/* Retorna o índice da unidade massN: (0..3) montada pelo MX4SIO, ou -1 se ausente */
int mx4sio_get_unit(void);

/* Inicialização idempotente do driver MMCE (mmce0:/ e mmce1:/). Convive com o MX4SIO quando entra primeiro
 * (portas diferentes, mesma trava); com o MX4SIO ja carregado devolve -1 */
int mmce_ensure_loaded(void);
int mmce_is_loaded(void);

/* 0 quando o slot 2 pertence ao MX4SIO: ai nenhum codigo pode abrir mmce1: */
int mmce1_allowed(void);

/* Inicializa subsistema SIF, IOP heap, patches SBV e drivers essenciais de ROM e fileXio */
void init_ps2_hardware_pre(void);

/* Inicializa os módulos BDM embutidos (BDM Core, FATFS, USBD, USB Mass) e, vindo do MMCE, o mmceman */
void init_ps2_hardware_bdm(void);

#endif /* PS2L_IRX_MODULES_H */
