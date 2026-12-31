#ifndef PS2L_EMU_MANAGER_H
#define PS2L_EMU_MANAGER_H

#include "games/game.h"
#include <stddef.h>

#define MAX_EMU_CONSOLES 16
#define MAX_EMU_ROMS     512

typedef struct {
    char id[32];          /* e.g. "SNES" */
    char name[64];        /* e.g. "Super Nintendo" */
    char exts[128];       /* e.g. "sfc,smc,swc,fig,zip,gz" */
    char motor_spec[128]; /* ex: SYS-LOAD/snesticle/star.elf */
    char motor_elf[256];  /* Caminho absoluto resolvido para o executável ELF */
    char dir_path[256];   /* Caminho base da pasta do console (ex: mass0:/EMULADORES/SNES) */
    char roms_dir[256];   /* Caminho de ROMs (ex: mass0:/EMULADORES/SNES/ROMS) */
    char cover_dir[256];  /* Caminho de capas (ex: mass0:/EMULADORES/SNES/COVER) */
    char boxart_url[256]; /* capas= do sistema.ini: link das capas so deste console (vazio = launcher.ini) */
    int  game_count;
    int  is_available;    /* 1 se motor e ROMs foram encontrados */
} EmuConsole;

/* Inicialização e escaneamento de consoles e ROMs */
void emu_manager_init(void);
void emu_manager_rescan(void);
void emu_scan_console(const char *console_id);
/* HD, MX4SIO ou rede ficaram prontos: a tela dos emuladores le as unidades de novo (emu_manager_refresh, 1 = leu) */
void emu_manager_storage_changed(void);
int  emu_manager_refresh(void);

/* Consultas de consoles */
int emu_get_console_count(void);
int emu_boot_rom_total(void); /* ROMs contadas na ultima varredura dos consoles (pode ser lido de outra thread) */
const EmuConsole *emu_get_console(int index);
const EmuConsole *emu_find_console(const char *id);
const char *emu_get_console_name(const char *id);

/* Consultas de jogos do console */
int emu_get_game_count(const char *console_id);
void emu_load_console_roms(const char *console_id);
const GameItem *emu_get_game_at(const char *console_id, int index);

/* Lançamento do emulador com a ROM selecionada */
int emu_launch_game(const char *console_id, const GameItem *game);

/* Checagem do stub de memory card mc0:/BOOT/BOOT.ELF */
int emu_check_boot_stub(void);

/* Utilitários de título e identificador de capa */
void emu_clean_title(const char *filename, char *out_title, size_t max_len);
void emu_get_cover_id(const char *console_id, const char *filename, char *out_id, size_t max_len);

/* Iteração sobre todas as ROMs de todos os consoles (usado pelo downloader de capas) */
typedef void (*EmuRomCallback)(const EmuConsole *c, const char *rom_filename, const char *game_id, const char *clean_title, void *userdata);
void emu_for_each_rom(EmuRomCallback cb, void *userdata);
void emu_for_each_rom_console(const char *console_id, EmuRomCallback cb, void *userdata);
/* Igual, com a pasta da ROM ('/' no fim): pasta + rom_filename = caminho da ROM. PS1/POPS inclui as pastas do Ember. */
typedef void (*EmuRomDirCallback)(const EmuConsole *c, const char *dir, const char *rom_filename, const char *game_id,
                                  const char *clean_title, void *userdata);
void emu_for_each_rom_console_dir(const char *console_id, EmuRomDirCallback cb, void *userdata);

#endif
