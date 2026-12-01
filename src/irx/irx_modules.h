#ifndef PS2L_IRX_MODULES_H
#define PS2L_IRX_MODULES_H

#include <tamtypes.h>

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
void iop_mod_unlock(void);

/* Inicialização idempotente do subsistema DEV9 (compartilhado entre HDD e Rede) */
int dev9_ensure_loaded(void);

/* Inicialização sob demanda do driver MX4SIO (evita deadlocks de SIO2 SPI no PCSX2 / boot) */
int mx4sio_ensure_loaded(void);

/* Inicializa subsistema SIF, IOP heap, patches SBV e drivers essenciais de ROM e fileXio */
void init_ps2_hardware_pre(void);

/* Inicializa os módulos BDM embutidos (BDM Core, FATFS, USBD, USB Mass, MX4SIO) */
void init_ps2_hardware_bdm(void);

#endif /* PS2L_IRX_MODULES_H */
