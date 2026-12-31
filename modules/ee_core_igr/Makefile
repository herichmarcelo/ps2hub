# Gera o ee_core.elf do pacote com a volta direta ao PS2 HUB (restart.c e exit.c) a partir do original do NULD.
# Uso: make -C modules/ee_core_igr EE_CORE=/caminho/ee_core.elf OUT=/pasta/novo.elf
EE_CORE_SHA256 = 5b15a1bc8ce22a6bde0aa108580385ad25389e19d5e4ba85dae7a1cefc6d26e4

PREFIX ?= mips64r5900el-ps2-elf-
EECC = $(PREFIX)gcc
EECFLAGS = -Os -G0 -ffreestanding -fno-builtin -Wall -Wextra -Werror -D_EE -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include
EELDFLAGS = -nostdlib -nostartfiles -Wl,-T,link.ld -Wl,-z,max-page-size=128 -Wl,--build-id=none -s
OUT ?= ee_core_hub.elf

.PHONY: all check
all: check
	$(EECC) $(EECFLAGS) -c exit.c -o exit.o
	$(EECC) $(EECFLAGS) -c restart.c -o restart.o
	$(EECC) $(EECFLAGS) -c screen.c -o screen.o
	$(EECC) $(EECFLAGS) -I. -ffunction-sections -fno-jump-tables -fno-strict-aliasing -c gsm_access.c -o gsm_access.o
	$(EECC) -G0 -DEE_CORE='"$(EE_CORE)"' -c core.S -o core.o
	$(EECC) $(EELDFLAGS) -o $(OUT) core.o exit.o restart.o screen.o gsm_access.o -L$(PS2SDK)/ee/lib -lpatches

check:
	@echo "$(EE_CORE_SHA256)  $(EE_CORE)" | sha256sum -c - >/dev/null 2>&1 || { \
		echo "ERRO: $(EE_CORE) nao e o arquivo para o qual esta correcao foi feita (SHA-256 diferente)."; exit 1; }
