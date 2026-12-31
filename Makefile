# PS2 Launcher & Homebrew Hub — NULD High-Performance Native GS Engine (720p HD)
# Compila com a toolchain ps2dev (Docker: ver scripts/build.ps1 / build.sh).

EE_BIN = launcher.elf

EE_OBJS = \
	src/main.o \
	src/app.o \
	src/irx/irx_loader.o \
	src/irx/sio2man_irx.o \
	src/irx/mcman_irx.o \
	src/irx/mcserv_irx.o \
	src/irx/padman_irx.o \
	src/irx/ps2_bdm_irx.o \
	src/irx/bdmfs_fatfs_irx.o \
	src/irx/usbd_irx.o \
	src/irx/usbmass_bd_irx.o \
	src/irx/ds34usb_irx.o \
	src/irx/mx4sio_bd_irx.o \
	src/irx/mmceman_irx.o \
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
	src/net/sif0_guard.o \
	src/net/smb_manager.o \
	src/net/http_client.o \
	src/net/hublink_server.o \
	src/net/ftp_server.o \
	src/net/sha256.o \
	src/net/update.o \
	src/net/update_sig.o \
	src/gfx/gfx.o \
	src/gfx/font_data.o \
	src/gfx/font_data_sd.o \
	src/gfx/font_data_480p.o \
	src/gfx/ui_data.o \
	src/gfx/hub_icons_data.o \
	src/gfx/sly_hub_icons_data.o \
	src/gfx/splash.o \
	src/gfx/logo_data.o \
	src/gfx/cover.o \
	src/gfx/theme.o \
	src/input/pad.o \
	src/input/padfile.o \
	src/input/libds34usb.o \
	src/input/usb_pad_mgr.o \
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
	src/games/iso_cache.o \
	src/games/scan.o \
	src/games/covers_mgr.o \
	src/games/boxart_index.o \
	src/games/config.o \
	src/games/favorites.o \
	src/games/gsm.o \
	src/games/save_icon.o \
	src/games/launch.o \
	src/games/ra_client.o \
	src/games/igr.o \
	src/games/ee_core_hub.o \
	src/games/mx4sio_auto.o \
	src/games/neutrino.o \
	src/games/opl_smb.o \
	src/games/popstarter.o \
	src/games/ember.o \
	src/games/emu_manager.o \
	src/media/hms_engine.o \
	src/media/hms_file.o \
	src/media/hms_pcm.o \
	src/media/hms_mdct.o \
	src/media/hms_avi.o \
	ref_SMS3.0/src/SMS_ContainerAVI.o \
	ref_SMS3.0/src/SMS_MPEG4.o \
	ref_SMS3.0/src/SMS_MSMPEG4.o \
	ref_SMS3.0/src/SMS_H263.o \
	ref_SMS3.0/src/SMS_MPEG.o \
	ref_SMS3.0/src/SMS_MPEGInit.o \
	ref_SMS3.0/src/SMS_VLC.o \
	ref_SMS3.0/src/SMS_DSP.o \
	ref_SMS3.0/src/SMS_DSP_MMI.o \
	ref_SMS3.0/src/SMS_DSP_QPel.o \
	ref_SMS3.0/src/SMS_Utils.o \
	ref_SMS3.0/src/SMS_DMA_0.o \
	ref_SMS3.0/src/SMS_IPU_0.o \
	ref_SMS3.0/src/SMS_RingBuffer.o \
	ref_SMS3.0/src/SMS_VideoBuffer.o \
	ref_SMS3.0/src/SMS_Data.o \
	ref_SMS3.0/src/SMS_OGG.o \
	src/ui/ui_text.o \
	src/ui/hub.o \
	src/ui/intro.o \
	src/ui/games.o \
	src/ui/emulators.o \
	src/ui/filemanager.o \
	src/ui/store.o \
	src/ui/downloads.o \
	src/ui/settings.o \
	src/ui/credits_icons_data.o \
	src/ui/utilities.o \
	src/ui/text_editor.o \
	src/ui/wizard.o \
	src/ui/pad_art.o \
	src/ui/usb_pad_wizard.o \
	src/ui/hms.o \
	src/ui/hublink.o \
	src/ui/ftp.o \
	src/ui/update.o \
	src/loader.o \
	src/loader_elf.o \
	src/util/log.o \
	src/util/boottime.o \
	src/util/watchdog.o \
	src/util/sysinfo.o \
	src/util/ini.o \
	src/util/i18n.o

VERSION_FILE ?= VERSION
APP_VERSION_RAW := $(shell cat $(VERSION_FILE) 2>/dev/null || echo "1.0.0")
APP_VERSION ?= $(strip $(APP_VERSION_RAW))
BUILD_NUM_FILE = debug/.build_number

ifeq ($(MAKECMDGOALS),release)
  # Release orquestra debug e do_release separadamente
else ifeq ($(MODE),release)
  EE_OPTFLAGS ?= -O2
  EE_DBGINFOFLAGS ?=
  EE_CFLAGS += -std=gnu99 -DAPP_VERSION=\"$(APP_VERSION)\" -DRELEASE_BUILD -DLOG_LEVEL=1 -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -Isrc/sound -I$(PS2SDK)/ports/include
  EE_LDFLAGS += -s
else
  # Debug build (padrão)
  BUILD_NUM := $(shell if [ -f $(BUILD_NUM_FILE) ]; then expr $$(cat $(BUILD_NUM_FILE)) + 1; else echo 1; fi)
  EE_OPTFLAGS ?= -Og
  EE_DBGINFOFLAGS ?= -g
  DEBUG_VER = $(APP_VERSION)-dev.$(BUILD_NUM)
  EE_CFLAGS += -std=gnu99 -DAPP_VERSION=\"$(DEBUG_VER)\" -DAPP_BUILD=$(BUILD_NUM) -DDEBUG_BUILD -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -Isrc/sound -I$(PS2SDK)/ports/include
endif

EE_INCS    += -Isrc -Isrc/gfx -Isrc/irx -Isrc/net -Isrc/sound -Iref_SMS3.0/include -I$(PS2SDK)/ports/include
EE_LIBS    += -L$(PS2SDK)/ports/lib -ljpeg -lpng -lz -lmad -lid3tag -lsmb2 -lwolfssl -lps2_drivers -lhdd -lfileXio -lnetman -lps2ip -lpacket -ldma -lgraph -ldraw -lpad -lmc -lpatches -L$(PS2SDK)/ee/lib -lmpeg -laudsrv -lelf-loader2 -ldebug -lc -lm -Xlinker --wrap=open -Xlinker --wrap=read -Xlinker --wrap=_open -Xlinker --wrap=_read -Xlinker --wrap=_write -Xlinker --wrap=_close -Xlinker --wrap=_stat -Xlinker --wrap=AddDmacHandler -Xlinker --wrap=isceSifSetDChain
# Mapa de simbolos (o ELF sai sem simbolos): traduz o f=0x... do retrato do vigia em nome de funcao
EE_LDFLAGS += -Wl,-Map=launcher.map

.PHONY: all debug release do_release clean clean_objs clean_all
.DEFAULT_GOAL := debug

sfx/sfx_%.c: sfx/%.wav
	adpenc $< sfx/$*.adp && bin2c sfx/$*.adp $@ sfx_$*

BOOT_BIN = boot.elf
BOOT_OBJS = \
	src/boot/boot.o \
	src/irx/sio2man_irx.o \
	src/irx/mcman_irx.o \
	src/irx/mcserv_irx.o \
	src/irx/ps2_bdm_irx.o \
	src/irx/bdmfs_fatfs_irx.o \
	src/irx/usbd_irx.o \
	src/irx/usbmass_bd_irx.o \
	src/irx/mx4sio_bd_irx.o \
	src/irx/mmceman_irx.o \
	src/loader.o \
	src/loader_elf.o

all: debug

debug: $(BOOT_BIN) $(EE_BIN)
	@mkdir -p debug/SYS-CONF debug/BOOT debug/PADS/GAMES
	@echo $(BUILD_NUM) > $(BUILD_NUM_FILE)
	cp -f $(EE_BIN) debug/$(EE_BIN)
	cp -f $(BOOT_BIN) debug/BOOT/BOOT.ELF
	@cp -rf SYS-CONF/* debug/SYS-CONF/ 2>/dev/null || true
	@if [ -d "PADS" ]; then cp -rf PADS/* debug/PADS/ 2>/dev/null || true; fi
	@echo "=========================================================="
	@echo "PS2 HUB Debug compilado: debug/launcher.elf ($(DEBUG_VER))"
	@echo "=========================================================="

release:
	@if [ -d "Release/$(APP_VERSION)" ]; then \
		echo "=========================================================="; \
		echo "ERRO: Release $(APP_VERSION) ja existe em Release/$(APP_VERSION)/!"; \
		echo "Para gerar uma nova release, altere a versao em VERSION."; \
		echo "Abortando sem sobrescrever."; \
		echo "=========================================================="; \
		exit 1; \
	fi
	@echo "--- [1/3] Compilando Debug primeiro para manter sincronizado ---"
	$(MAKE) debug
	@echo "--- [2/3] Limpando objetos intermediarios ---"
	$(MAKE) clean_objs
	@echo "--- [3/3] Compilando Release $(APP_VERSION) (-O2, stripped, logs reduzidos) ---"
	$(MAKE) do_release MODE=release

# ee_core.elf do Neutrino com a volta direta ao HUB durante o jogo (modules/ee_core_igr), feito do original
EE_CORE_ORIG = debug/SYS-LOAD/neutrino/modules/ee_core.elf
EE_CORE_HUB = modules/ee_core_igr/ee_core_hub.elf
$(EE_CORE_HUB): $(EE_CORE_ORIG) modules/ee_core_igr/Makefile $(wildcard modules/ee_core_igr/*.c modules/ee_core_igr/*.h) modules/ee_core_igr/core.S modules/ee_core_igr/link.ld src/games/igr_report.h
	$(MAKE) -C modules/ee_core_igr EE_CORE=$(CURDIR)/$(EE_CORE_ORIG) OUT=ee_core_hub.elf

# O launcher.elf leva uma copia para trocar o arquivo antigo do cartao (src/games/igr.c). Sem o original, vai vazia.
ifneq ($(wildcard $(EE_CORE_ORIG)),)
src/games/ee_core_hub.c: $(EE_CORE_HUB)
	bin2c $< $@ ee_core_hub_elf
else
src/games/ee_core_hub.c:
	printf 'unsigned int size_ee_core_hub_elf = 0;\nunsigned char ee_core_hub_elf[1];\n' > $@
endif

# O pacote nao leva arquivos da Sony: os do POPS e as BIOS do PS1 (o README promete isso).
# O debug/SYS-LOAD tem esses arquivos para os testes; eles saem do Release/ antes do zip.
SEM_SONY = -iname POPS.ELF -o -iname POPS.PAK -o -iname POPS_IOX.PAK -o -iname 'IOPRP*.IMG' -o -iname 'scph*.bin' -o -iname 'bios*.bin'

do_release: $(BOOT_BIN) $(EE_BIN) $(if $(wildcard $(EE_CORE_ORIG)),$(EE_CORE_HUB))
	@mkdir -p Release/$(APP_VERSION)/BOOT Release/$(APP_VERSION)/PADS/GAMES
	$(EE_STRIP) --strip-all -o Release/$(APP_VERSION)/launcher_full.elf $(EE_BIN)
	# Comprimido com o ps2-packer (5,3 MB -> 1,7 MB): menos tempo lendo do MMCE/pendrive. PACK=0 desliga.
	if [ "$(PACK)" != "0" ]; then ps2-packer Release/$(APP_VERSION)/launcher_full.elf Release/$(APP_VERSION)/launcher.elf; \
	else cp Release/$(APP_VERSION)/launcher_full.elf Release/$(APP_VERSION)/launcher.elf; fi
	rm -f Release/$(APP_VERSION)/launcher_full.elf
	$(EE_STRIP) --strip-all -o Release/$(APP_VERSION)/BOOT/BOOT.ELF $(BOOT_BIN)
	@mkdir -p Release/$(APP_VERSION)/SYS-CONF
	@cp -rf SYS-CONF/* Release/$(APP_VERSION)/SYS-CONF/ 2>/dev/null || true
	@if [ -d "PADS" ]; then cp -rf PADS/* Release/$(APP_VERSION)/PADS/ 2>/dev/null || true; fi
	@if [ -d "debug/SYS-LOAD" ]; then cp -rf debug/SYS-LOAD Release/$(APP_VERSION)/; fi
	@# Fora do pacote: o Neutrino novo (nao abriu jogos no console) e o bsd-smb.toml, que guarda a senha da rede de quem compilou
	@rm -rf Release/$(APP_VERSION)/SYS-LOAD/neutrino16 Release/$(APP_VERSION)/SYS-LOAD/neutrino/config/bsd-smb.toml
	@if [ -f "$(EE_CORE_HUB)" ]; then cp -f $(EE_CORE_HUB) Release/$(APP_VERSION)/SYS-LOAD/neutrino/modules/ee_core.elf; fi
	@if [ -d "debug/THEMES" ]; then cp -rf debug/THEMES Release/$(APP_VERSION)/; fi
	@if [ -d "debug/ART" ]; then cp -rf debug/ART Release/$(APP_VERSION)/; fi
	@if [ -d "debug/covers" ]; then mkdir -p Release/$(APP_VERSION)/COVER && cp -rf debug/covers/. Release/$(APP_VERSION)/COVER/; fi
	@if [ -f "debug/LEIAME.txt" ]; then cp -f debug/LEIAME.txt Release/$(APP_VERSION)/; fi
	@# O pacote e publico: rede e SMB saem com os valores de fabrica do HUB, nao com os de quem compilou
	@if [ -f "debug/launcher.ini" ]; then \
		sed -e 's/^net_mode=.*/net_mode=0/' -e 's/^ip_addr=.*/ip_addr=192.168.1.10/' -e 's/^smb_server=.*/smb_server=192.168.1.100/' \
			-e 's/^smb_user=.*/smb_user=guest/' -e 's/^smb_password=.*/smb_password=/' \
			debug/launcher.ini > Release/$(APP_VERSION)/launcher.ini; fi
	@if [ -f "CHANGELOG.md" ]; then \
		sed -n '/## \[$(APP_VERSION)\]/,/## \[/p' CHANGELOG.md | sed '$$d' > Release/$(APP_VERSION)/CHANGELOG.md 2>/dev/null || true; \
		if [ ! -s Release/$(APP_VERSION)/CHANGELOG.md ]; then cp -f CHANGELOG.md Release/$(APP_VERSION)/CHANGELOG.md; fi; \
	fi
	@echo "Arquivos da Sony que ficam fora do pacote:"
	@find Release/$(APP_VERSION) -type f \( $(SEM_SONY) \) -print -delete
	cd Release/$(APP_VERSION) && sha256sum launcher.elf BOOT/BOOT.ELF > SHA256SUMS.txt
	cd Release/$(APP_VERSION) && zip -r -q ps2hub-$(APP_VERSION).zip . -x "ps2hub-$(APP_VERSION).zip" "SHA256SUMS.txt"
	cd Release/$(APP_VERSION) && sha256sum ps2hub-$(APP_VERSION).zip >> SHA256SUMS.txt
	@echo "=========================================================="
	@echo "Release $(APP_VERSION) gerada com sucesso em Release/$(APP_VERSION)/"
	@echo "Arquivo ZIP pronto para USB: Release/$(APP_VERSION)/ps2hub-$(APP_VERSION).zip"
	@echo "=========================================================="

# O decodificador de video (SMS) so funciona com as opcoes do Makefile dele. As rotinas em assembly usam v0/v1 sem
# avisar o compilador, e sem -G8192 ele poe nesses registradores o endereco das variaveis: todo AVI derrubava o HUB
# (TLB Miss em SMS_MPEG_SetQScale). As -fno-* existem porque essas rotinas tambem apagam registradores sem avisar: o
# GCC 15 juntava ou reaproveitava funcoes e a imagem saia corrompida. hms_avi.c define variaveis que essas rotinas leem, entao vai junto.
SMS_VIDEO_OBJS := $(filter ref_SMS3.0/src/%.o,$(EE_OBJS)) src/media/hms_avi.o
$(SMS_VIDEO_OBJS): EE_CFLAGS += -O2 -mno-abicalls -G8192 -mgpopt -mno-check-zero-division \
	-fno-inline -fno-ipa-ra -fno-ipa-sra -fno-ipa-cp -fno-ipa-icf -fno-strict-aliasing -fwrapv -fno-tree-vectorize

# A transformada do SMS em assembly devolve silencio nos OGG: o decodificador usa a do hms_mdct.c
ref_SMS3.0/src/SMS_OGG.o: EE_CFLAGS += -DDSP_IMDCT=hms_imdct -DDSP_MDCTInit=hms_mdct_init -DDSP_MDCTDestroy=hms_mdct_destroy

ref_SMS3.0/src/%.o: ref_SMS3.0/src/%.c
	$(EE_CC) $(EE_CFLAGS) $(EE_INCS) -DPS2_HUB_EMBEDDED -include ctype.h -Wno-unused-but-set-variable -Wno-unused-variable -Wno-pointer-sign -c $< -o $@

ref_SMS3.0/src/%.o: ref_SMS3.0/src/%.S
	$(EE_CC) $(EE_CFLAGS) $(EE_INCS) -c $< -o $@

ref_SMS3.0/src/%.o: ref_SMS3.0/src/%.s
	$(EE_AS) $(EE_ASFLAGS) $< -o $@

$(BOOT_BIN): $(BOOT_OBJS)
	$(EE_CC) -T$(PS2SDK)/ee/startup/linkfile -O2 -s -o $@ $(BOOT_OBJS) -L$(PS2SDK)/ee/lib -Wl,-zmax-page-size=128 -L$(PS2SDK)/ports/lib -lps2_drivers -lfileXio -lpatches -ldebug -lc

src/boot_stub_elf.c: $(BOOT_BIN)
	bin2c $(BOOT_BIN) $@ boot_stub_elf

clean_objs:
	rm -f $(EE_BIN) $(EE_OBJS) $(BOOT_BIN) $(BOOT_OBJS) src/boot_stub_elf.c src/games/ee_core_hub.c

clean: clean_objs
	rm -f debug/$(EE_BIN) debug/BOOT/BOOT.ELF

clean_all: clean
	rm -rf Release

src/irx/sio2man_irx.c: $(PS2SDK)/iop/irx/sio2man.irx
	@mkdir -p src/irx
	bin2c $< $@ sio2man_irx

src/irx/mcman_irx.c: $(PS2SDK)/iop/irx/mcman.irx
	@mkdir -p src/irx
	bin2c $< $@ mcman_irx

src/irx/mcserv_irx.c: $(PS2SDK)/iop/irx/mcserv.irx
	@mkdir -p src/irx
	bin2c $< $@ mcserv_irx

src/irx/padman_irx.c: $(PS2SDK)/iop/irx/padman.irx
	@mkdir -p src/irx
	bin2c $< $@ padman_irx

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

# Driver do MX4SIO compilado aqui (modules/mx4sio_bd, ver ORIGIN.md), e nao o pronto do PS2SDK
modules/mx4sio_bd/mx4sio_bd.irx: $(wildcard modules/mx4sio_bd/src/*.c modules/mx4sio_bd/src/*.h) modules/mx4sio_bd/src/imports.lst modules/mx4sio_bd/Makefile
	$(MAKE) -C modules/mx4sio_bd mx4sio_bd.irx

src/irx/mx4sio_bd_irx.c: modules/mx4sio_bd/mx4sio_bd.irx
	@mkdir -p src/irx
	bin2c $< $@ mx4sio_bd_irx

src/irx/mmceman_irx.c: $(PS2SDK)/iop/irx/mmceman.irx
	@mkdir -p src/irx
	bin2c $< $@ mmceman_irx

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

.PHONY: .FORCE
.FORCE:
src/ui/settings.o: .FORCE
