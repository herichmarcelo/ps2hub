# PS2 Launcher & Homebrew Hub — NULD High-Performance Native GS Engine (720p HD)
# Compila com a toolchain ps2dev (Docker: ver scripts/build.ps1 / build.sh).

EE_BIN = launcher.elf

EE_OBJS = \
	src/main.o \
	src/app.o \
	src/irx/irx_loader.o \
	src/irx/ps2_bdm_irx.o \
	src/irx/bdmfs_fatfs_irx.o \
	src/irx/usbd_irx.o \
	src/irx/usbmass_bd_irx.o \
	src/irx/mx4sio_bd_irx.o \
	src/irx/netman_irx.o \
	src/irx/smap_irx.o \
	src/irx/smbman_irx.o \
	src/irx/libsd_irx.o \
	src/irx/audsrv_irx.o \
	src/sound/sound.o \
	sfx/sfx_splash.o \
	sfx/sfx_move.o \
	sfx/sfx_edge.o \
	sfx/sfx_confirm.o \
	sfx/sfx_panel.o \
	src/net/net_manager.o \
	src/net/smb_manager.o \
	src/net/http_client.o \
	src/gfx/gfx.o \
	src/gfx/font_data.o \
	src/gfx/ui_data.o \
	src/gfx/splash.o \
	src/gfx/logo_data.o \
	src/gfx/cover.o \
	src/gfx/theme.o \
	src/input/pad.o \
	src/fs/filer.o \
	src/fs/filer_ops.o \
	src/fs/hdd_manager.o \
	src/fs/vmc.o \
	src/fs/vmc_ecc.o \
	src/fs/vmc_manager.o \
	src/fs/vmc_fs.o \
	src/fs/fmcb.o \
	src/fs/boot_installer.o \
	src/boot_stub_elf.o \
	src/games/iso9660.o \
	src/games/scan.o \
	src/games/covers_mgr.o \
	src/games/config.o \
	src/games/neutrino.o \
	src/games/popstarter.o \
	src/games/emu_manager.o \
	src/ui/hub.o \
	src/ui/games.o \
	src/ui/emulators.o \
	src/ui/filemanager.o \
	src/ui/store.o \
	src/ui/downloads.o \
	src/ui/settings.o \
	src/ui/utilities.o \
	src/ui/text_editor.o \
	src/ui/wizard.o \
	src/loader.o \
	src/loader_elf.o \
	src/util/log.o \
	src/util/ini.o \
	src/util/i18n.o

EE_CFLAGS  += -std=gnu99 -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -Isrc/sound -I$(PS2SDK)/ports/include
EE_INCS    += -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -Isrc/sound -I$(PS2SDK)/ports/include
EE_LIBS    += -L$(PS2SDK)/ports/lib -ljpeg -lpng -lz -lsmb2 -lwolfssl -lps2_drivers -lhdd -lfileXio -lnetman -lps2ip -lpacket -ldma -lgraph -ldraw -lpad -lmc -lpatches -L$(PS2SDK)/ee/lib -laudsrv -lelf-loader2 -lc -lm -Xlinker --wrap=open -Xlinker --wrap=read

.PHONY: all clean
.DEFAULT_GOAL := all

sfx/sfx_%.c: sfx/%.wav
	adpenc $< sfx/$*.adp && bin2c sfx/$*.adp $@ sfx_$*

BOOT_BIN = boot.elf
BOOT_OBJS = \
	src/boot/boot.o \
	src/irx/ps2_bdm_irx.o \
	src/irx/bdmfs_fatfs_irx.o \
	src/irx/usbd_irx.o \
	src/irx/usbmass_bd_irx.o \
	src/loader.o \
	src/loader_elf.o

all: $(BOOT_BIN) $(EE_BIN)
	@mkdir -p compilado/SYS-CONF compilado/BOOT
	cp -f $(EE_BIN) compilado/$(EE_BIN)
	cp -f $(BOOT_BIN) compilado/BOOT/BOOT.ELF
	@cp -rf SYS-CONF/* compilado/SYS-CONF/ 2>/dev/null || true

$(BOOT_BIN): $(BOOT_OBJS)
	$(EE_CC) -T$(PS2SDK)/ee/startup/linkfile -O2 -s -o $@ $(BOOT_OBJS) -L$(PS2SDK)/ee/lib -Wl,-zmax-page-size=128 -L$(PS2SDK)/ports/lib -lps2_drivers -lfileXio -lpatches -ldebug -lc

src/boot_stub_elf.c: $(BOOT_BIN)
	bin2c $(BOOT_BIN) $@ boot_stub_elf

clean:
	rm -f $(EE_BIN) $(EE_OBJS) $(BOOT_BIN) $(BOOT_OBJS) compilado/$(EE_BIN) compilado/BOOT/BOOT.ELF

src/irx/ps2_bdm_irx.c: $(PS2SDK)/iop/irx/bdm.irx
	@mkdir -p src/irx
	bin2c $< $@ ps2_bdm_irx

src/irx/bdmfs_fatfs_irx.c: $(PS2SDK)/iop/irx/bdmfs_fatfs.irx
	@mkdir -p src/irx
	bin2c $< $@ bdmfs_fatfs_irx

src/irx/usbd_irx.c: $(PS2SDK)/iop/irx/usbd.irx
	@mkdir -p src/irx
	bin2c $< $@ usbd_irx

src/irx/usbmass_bd_irx.c: $(PS2SDK)/iop/irx/usbmass_bd.irx
	@mkdir -p src/irx
	bin2c $< $@ usbmass_bd_irx

src/irx/mx4sio_bd_irx.c: $(PS2SDK)/iop/irx/mx4sio_bd.irx
	@mkdir -p src/irx
	bin2c $< $@ mx4sio_bd_irx

src/irx/netman_irx.c: $(PS2SDK)/iop/irx/netman.irx
	@mkdir -p src/irx
	bin2c $< $@ netman_irx

src/irx/smap_irx.c: $(PS2SDK)/iop/irx/smap.irx
	@mkdir -p src/irx
	bin2c $< $@ smap_irx

src/irx/smbman_irx.c: $(PS2SDK)/iop/irx/smbman.irx
	@mkdir -p src/irx
	bin2c $< $@ smbman_irx

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
