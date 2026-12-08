#include "games/neutrino.h"
#include "games/covers_mgr.h"
#include "games/gsm.h"
#include "games/save_icon.h"
#include "loader.h"
#include "util/log.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "input/usb_pad_mgr.h"
#include "sound/sound.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "fs/hdd_manager.h"
#include "fs/vmc.h"
#include "fs/boot_installer.h"
#include "irx/irx_modules.h"
#include "util/ini.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <kernel.h>
#include <libpad.h>
#include <sifrpc.h>
#include <sbv_patches.h>
#include <elf-loader.h>

#define MAX_ARGS 24
#define MAX_ARG_LEN 256
#define MAX_TOTAL_ARGS_LEN 255

static const char *s_neutrino_search_paths[] = {
    /* Prioridade 1: Estrutura oficial SYS-LOAD (pasta neutrino/ ou raiz de SYS-LOAD/) */
    "mmce0:/SYS-LOAD/neutrino/neutrino.elf",
    "mmce0:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mmce0:/SYS-LOAD/neutrino.elf",
    "mmce0:/SYS-LOAD/NEUTRINO.ELF",

    "mass:/SYS-LOAD/neutrino/neutrino.elf",
    "mass:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mass:/SYS-LOAD/neutrino.elf",
    "mass:/SYS-LOAD/NEUTRINO.ELF",

    "mass0:/SYS-LOAD/neutrino/neutrino.elf",
    "mass0:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mass0:/SYS-LOAD/neutrino.elf",
    "mass0:/SYS-LOAD/NEUTRINO.ELF",

    "mass1:/SYS-LOAD/neutrino/neutrino.elf",
    "mass1:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mass1:/SYS-LOAD/neutrino.elf",
    "mass1:/SYS-LOAD/NEUTRINO.ELF",

    "mc0:/SYS-LOAD/neutrino/neutrino.elf",
    "mc0:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mc0:/SYS-LOAD/neutrino.elf",
    "mc0:/SYS-LOAD/NEUTRINO.ELF",

    "mc1:/SYS-LOAD/neutrino/neutrino.elf",
    "mc1:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mc1:/SYS-LOAD/neutrino.elf",
    "mc1:/SYS-LOAD/NEUTRINO.ELF",

    "hdd0:+OPL/SYS-LOAD/neutrino/neutrino.elf",
    "hdd0:+OPL/SYS-LOAD/neutrino.elf",
    "hdd0:__common/SYS-LOAD/neutrino/neutrino.elf",
    "hdd0:__common/SYS-LOAD/neutrino.elf",

    "host:SYS-LOAD/neutrino/neutrino.elf",
    "host:SYS-LOAD/neutrino/NEUTRINO.ELF",
    "host:SYS-LOAD/neutrino.elf",
    "host:SYS-LOAD/NEUTRINO.ELF",
#ifdef DEBUG_BUILD
    "host:debug/SYS-LOAD/neutrino/neutrino.elf",
    "host:debug/SYS-LOAD/neutrino.elf",
#endif

    "SYS-LOAD/neutrino/neutrino.elf",
    "SYS-LOAD/neutrino/NEUTRINO.ELF",
    "SYS-LOAD/neutrino.elf",
    "SYS-LOAD/NEUTRINO.ELF",

    "./SYS-LOAD/neutrino/neutrino.elf",
    "./SYS-LOAD/neutrino.elf",

    /* Fallbacks legados e locais */
    "mass:/neutrino/neutrino.elf",
    "mass:/neutrino/NEUTRINO.ELF",
    "mass:/NEUTRINO/neutrino.elf",
    "mass:/NEUTRINO/NEUTRINO.ELF",
    "mass:/APPS/neutrino/neutrino.elf",
    "mass:/APPS/neutrino/NEUTRINO.ELF",
    "mass:/APPS/NEUTRINO/neutrino.elf",
    "mass:/APPS/NEUTRINO/NEUTRINO.ELF",

    "mass0:/neutrino/neutrino.elf",
    "mass0:/neutrino/NEUTRINO.ELF",
    "mass0:/NEUTRINO/neutrino.elf",
    "mass0:/NEUTRINO/NEUTRINO.ELF",
    "mass0:/APPS/neutrino/neutrino.elf",
    "mass0:/APPS/neutrino/NEUTRINO.ELF",
    "mass0:/APPS/NEUTRINO/neutrino.elf",
    "mass0:/APPS/NEUTRINO/NEUTRINO.ELF",

    "mass1:/neutrino/neutrino.elf",
    "hdd0:+OPL/neutrino/neutrino.elf",
    "hdd0:OPL/neutrino/neutrino.elf",
    "hdd0:__common/neutrino/neutrino.elf",
    "mmce0:/neutrino/neutrino.elf",
    "mc0:/APPS/neutrino/neutrino.elf",
    "mc1:/APPS/neutrino/neutrino.elf",
    "mc0:/NEUTRINO/NEUTRINO.ELF",
    "mc0:/NEUTRINO/neutrino.elf",
    "mc1:/NEUTRINO/NEUTRINO.ELF",
    "mc1:/NEUTRINO/neutrino.elf",
    "host:neutrino.elf",
    "host:neutrino/neutrino.elf",
    "neutrino.elf",
    "./neutrino.elf",
    NULL
};

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    unsigned char header[52];
    int rd = fread(header, 1, sizeof(header), f);
    if (rd < 52) {
        fclose(f);
        return 0;
    }
    /* Valida assinatura ELF do PS2: 0x7F 'E' 'L' 'F' */
    if (header[0] != 0x7F || header[1] != 'E' || header[2] != 'L' || header[3] != 'F') {
        fclose(f);
        return 0;
    }

    /* Evita stubs vazios de 64 bytes (o executável real do Neutrino possui mais de 100 KB) */
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fclose(f);

    if (sz > 0 && sz <= 512) {
        log_warn("neutrino: '%s' possui apenas %ld bytes (stub de placeholder)", path, sz);
        return 0;
    }

    return 1;
}

int neutrino_find_elf(char *out_path, int max_len)
{
    int i;
    for (i = 0; s_neutrino_search_paths[i]; i++) {
        if (file_exists(s_neutrino_search_paths[i])) {
            if (out_path && max_len > 0) {
                snprintf(out_path, max_len, "%s", s_neutrino_search_paths[i]);
            }
            log_info("neutrino.elf localizado em: %s", s_neutrino_search_paths[i]);
            return 0;
        }
    }
    log_warn("neutrino.elf nao foi encontrado na pasta SYS-LOAD nem nos caminhos padrao");
    return -1;
}

int neutrino_supports_gsm(void)
{
    static int s_cached = -1;
    if (s_cached >= 0) return s_cached;

    char elf_path[256];
    if (neutrino_find_elf(elf_path, sizeof(elf_path)) != 0) {
        return 0;
    }

    FILE *f = fopen(elf_path, "rb");
    if (!f) {
        s_cached = 0;
        return 0;
    }

    /* Procura a assinatura "-gsm=" no binario ELF do neutrino */
    const char *needle = "-gsm=";
    size_t nlen = 5;
    size_t match = 0;
    unsigned char buf[1024];
    size_t rd;
    int found = 0;

    while ((rd = fread(buf, 1, sizeof(buf), f)) > 0) {
        for (size_t i = 0; i < rd; i++) {
            if (buf[i] == (unsigned char)needle[match]) {
                match++;
                if (match == nlen) {
                    found = 1;
                    break;
                }
            } else {
                match = (buf[i] == (unsigned char)needle[0]) ? 1 : 0;
            }
        }
        if (found) break;
    }
    fclose(f);
    s_cached = found ? 1 : 0;
    log_info("Neutrino: suporte a -gsm= %s em '%s'", s_cached ? "CONFIRMADO" : "AUSENTE", elf_path);
    return s_cached;
}

static const char *s_opl_search_paths[] = {
    /* Prioridade 1: Estrutura oficial SYS-LOAD (pasta SYS-LOAD/opl/) */
    "mass:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mass:/SYS-LOAD/opl/opnps2ld.elf",
    "mass0:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mass0:/SYS-LOAD/opl/opnps2ld.elf",
    "mass1:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mass1:/SYS-LOAD/opl/opnps2ld.elf",
    "mc0:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mc0:/SYS-LOAD/opl/opnps2ld.elf",
    "mc1:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mc1:/SYS-LOAD/opl/opnps2ld.elf",
    "hdd0:+OPL/SYS-LOAD/opl/OPNPS2LD.ELF",
    "hdd0:+OPL/SYS-LOAD/opl/opnps2ld.elf",
    "pfs1:SYS-LOAD/opl/OPNPS2LD.ELF",
    "pfs1:SYS-LOAD/opl/opnps2ld.elf",
    "host:SYS-LOAD/opl/OPNPS2LD.ELF",
    "host:SYS-LOAD/opl/opnps2ld.elf",
    "host:debug/SYS-LOAD/opl/OPNPS2LD.ELF",
    "host:debug/SYS-LOAD/opl/opnps2ld.elf",
    "SYS-LOAD/opl/OPNPS2LD.ELF",
    "SYS-LOAD/opl/opnps2ld.elf",
    "./SYS-LOAD/opl/OPNPS2LD.ELF",
    "./SYS-LOAD/opl/opnps2ld.elf",

    /* Fallbacks legados e tradicionais */
    "mass:/APPS/OPNPS2LD.ELF",
    "mass0:/APPS/OPNPS2LD.ELF",
    "mass:/APPS/opnps2ld.elf",
    "mass0:/APPS/opnps2ld.elf",
    "mass:/OPNPS2LD.ELF",
    "mass0:/OPNPS2LD.ELF",
    "mc0:/APPS/OPNPS2LD.ELF",
    "mc0:/APPS/opnps2ld.elf",
    "mc1:/APPS/OPNPS2LD.ELF",
    "hdd0:+OPL/APPS/OPNPS2LD.ELF",
    "hdd0:+OPL/OPNPS2LD.ELF",
    "pfs1:APPS/OPNPS2LD.ELF",
    "pfs1:OPNPS2LD.ELF",
    "host:APPS/OPNPS2LD.ELF",
    "host:OPNPS2LD.ELF",
    NULL
};

int opl_find_elf(char *out_path, int max_len)
{
    int i;
    for (i = 0; s_opl_search_paths[i]; i++) {
        if (file_exists(s_opl_search_paths[i])) {
            if (out_path && max_len > 0) {
                snprintf(out_path, max_len, "%s", s_opl_search_paths[i]);
            }
            log_info("OPNPS2LD.ELF (OPL) localizado em: %s", s_opl_search_paths[i]);
            return 0;
        }
    }
    log_warn("OPNPS2LD.ELF (OPL) nao foi encontrado nos dispositivos padrao");
    return -1;
}

static void convert_to_neutrino_dvd_arg(const char *full_path, GameDevice dev, char *out_arg, int max_len)
{
    /* Converte mass[N]:/DVD/Game.iso -> usb:DVD/Game.iso ou mx4sio:DVD/Game.iso */
    if (strncmp(full_path, "mass", 4) == 0) {
        const char *p = full_path + 4;
        if (*p >= '0' && *p <= '9') p++;
        if (*p == ':') {
            p++;
            if (*p == '/') p++;
            const char *drv = (dev == DEV_MX4SIO) ? "mx4sio" : "usb";
            snprintf(out_arg, max_len, "-dvd=%s:%s", drv, p);
            return;
        }
    }
    /* mmce0:/DVD/Game.iso -> mmce:DVD/Game.iso */
    if (strncmp(full_path, "mmce", 4) == 0) {
        const char *p = strchr(full_path, ':');
        if (p) {
            p++;
            if (*p == '/') p++;
            snprintf(out_arg, max_len, "-dvd=mmce:%s", p);
            return;
        }
    }
    if (strncmp(full_path, "host:", 5) == 0) {
        snprintf(out_arg, max_len, "-dvd=host:%s", full_path + 5);
    } else if (strncmp(full_path, "smb:/", 5) == 0) {
        snprintf(out_arg, max_len, "-dvd=udpbd:%s", full_path + 5);
    } else {
        snprintf(out_arg, max_len, "-dvd=%.*s", max_len - 6, full_path);
    }
}

int neutrino_launch(const GameItem *game, const GameConfig *cfg)
{
    char elf_path[256];
    char args_storage[MAX_ARGS][MAX_ARG_LEN];
    char *argv[MAX_ARGS + 1];
    int argc = 0;
    int total_len = 0;
    int i;

    if (!game)
        return -1;

    save_icon_set_paused(1);

    if (neutrino_find_elf(elf_path, sizeof(elf_path)) != 0) {
        log_error("Impossivel iniciar: neutrino.elf nao encontrado!");
        return -1;
    }

    if (!boot_installer_is_installed(0)) {
        log_info("Neutrino: BOOT.ELF nao detectado no mc0:. Gravando atalho no Memory Card...");
        boot_installer_install(0, 1, 1, NULL, 0);
    }

    /* argv[0] = caminho do executável para o SifLoadElf carregar */
    strncpy(args_storage[argc], elf_path, MAX_ARG_LEN - 1);
    args_storage[argc][MAX_ARG_LEN - 1] = '\0';
    argv[argc] = args_storage[argc];
    argc++;

    /* argv[1] = argv[0] do Neutrino ("" significa herdar o mesmo do arquivo) */
    strncpy(args_storage[argc], "", MAX_ARG_LEN - 1);
    args_storage[argc][MAX_ARG_LEN - 1] = '\0';
    argv[argc] = args_storage[argc];
    argc++;

    /* -bsd= e -bsdfs= */
    const char *bsd = "usb";
    if (strncmp(game->path, "mmce", 4) == 0 || game->device == DEV_MMCE)
        bsd = "mmce"; /* sistema de arquivos: sem -bsdfs */
    else if (strncmp(game->path, "hdd0:", 5) == 0 || game->device == DEV_HDD)
        bsd = "ata";
    else if (strncmp(game->path, "smb:", 4) == 0 || game->device == DEV_SMB)
        bsd = "udpbd";
    else if (strncmp(game->path, "mass1:", 6) == 0 || game->device == DEV_MX4SIO)
        bsd = "mx4sio";
    else if (strncmp(game->path, "mass:", 5) == 0 || strncmp(game->path, "mass0:", 6) == 0 || game->device == DEV_USB)
        bsd = "usb";
    else if (strncmp(game->path, "host:", 5) == 0 || game->device == DEV_HOST)
        bsd = "host";

    snprintf(args_storage[argc], MAX_ARG_LEN, "-bsd=%s", bsd);
    argv[argc] = args_storage[argc];
    argc++;

    if (strcmp(bsd, "mmce") != 0) { /* -bsdfs so vale para dispositivos de bloco (README do Neutrino) */
        snprintf(args_storage[argc], MAX_ARG_LEN, "-bsdfs=exfat");
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* -dvd=<driver>:<caminho> */
    convert_to_neutrino_dvd_arg(game->path, game->device, args_storage[argc], MAX_ARG_LEN);
    argv[argc] = args_storage[argc];
    argc++;

    /* -mc0=<device>:VMC/<file> (Virtual Memory Card no Slot 1 via mc_emu) */
    LauncherConfig *sys_cfg = ini_get();
    VmcMode vmc_mode = VMC_MODE_PER_GAME;
    if (sys_cfg) {
        vmc_mode = (VmcMode)sys_cfg->vmc_mode;
    }
    if (cfg) {
        if (cfg->mc_mode == 1) vmc_mode = VMC_MODE_PER_GAME;
        else if (cfg->mc_mode == 2) vmc_mode = VMC_MODE_DISABLED;
        else if (cfg->mc_mode == 3) vmc_mode = VMC_MODE_SHARED;
    }

    if (vmc_mode != VMC_MODE_DISABLED &&
        (game->device == DEV_USB || game->device == DEV_MX4SIO || game->device == DEV_HOST)) {
        char vmc_arg[128];
        char root_dev_buf[16] = "mass:";
        const char *root_dev = root_dev_buf;
        if (game->device == DEV_HOST) {
            root_dev = "host:";
        } else if (strncmp(game->path, "mass", 4) == 0 &&
                   game->path[4] >= '0' && game->path[4] <= '3' && game->path[5] == ':') {
            snprintf(root_dev_buf, sizeof(root_dev_buf), "mass%c:", game->path[4]);
        } else if (game->device == DEV_MX4SIO) {
            int mx_unit = mx4sio_get_unit();
            snprintf(root_dev_buf, sizeof(root_dev_buf), "mass%d:", mx_unit >= 0 ? mx_unit : 1);
        }

        int vmc_res = vmc_prepare_for_game(root_dev, game->game_id, game->title,
                                           vmc_mode, vmc_arg, sizeof(vmc_arg));
        if (vmc_res == 1) {
            snprintf(args_storage[argc], MAX_ARG_LEN, "-mc0=%s", vmc_arg);
            argv[argc] = args_storage[argc];
            argc++;
            log_info("Neutrino VMC mapeada: -mc0=%s (Slot 1 virtual, Slot 2 fisico)", vmc_arg);
        } else if (vmc_res < 0) {
            log_warn("Neutrino: falha ao preparar VMC. Prosseguindo com Memory Card fisico.");
        }
    } else if (vmc_mode == VMC_MODE_DISABLED) {
        log_info("Neutrino: Memory Card fisico selecionado (nenhum -mc0 passado)");
    }

    /* -qb (Quick Boot) */
    if (!cfg || cfg->fast_boot) {
        snprintf(args_storage[argc], MAX_ARG_LEN, "-qb");
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* Deriva argumentos de GC */
    char eff_gc[16] = {0};
    if (cfg) {
        char dummy_gsm[32];
        game_config_build_args(cfg, dummy_gsm, sizeof(dummy_gsm), eff_gc, sizeof(eff_gc));
    }

    /* -gc=<modos de compatibilidade> */
    if (eff_gc[0] != '\0') {
        snprintf(args_storage[argc], MAX_ARG_LEN, "-gc=%s", eff_gc);
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* In-Game Reset (IGR) e Menu Suspenso In-Game (Neutrino NULD Fork) */
    /* -igrmenu: combo L1+L2+R1+R2+START+SELECT (0x0F09) pausa o jogo e abre o menu suspenso */
    snprintf(args_storage[argc], MAX_ARG_LEN, "-igrmenu=0x0f09");
    argv[argc] = args_storage[argc];
    argc++;

    /* -igrexit: destino ao selecionar "REINICIAR" no menu in-game */
    char igr_exit_path[64];
    if (boot_installer_is_installed(0)) {
        snprintf(igr_exit_path, sizeof(igr_exit_path), "mc0:/BOOT/BOOT.ELF");
    } else if (boot_installer_is_installed(1)) {
        snprintf(igr_exit_path, sizeof(igr_exit_path), "mc1:/BOOT/BOOT.ELF");
    } else {
        snprintf(igr_exit_path, sizeof(igr_exit_path), "rom0:OSDSYS");
    }
    snprintf(args_storage[argc], MAX_ARG_LEN, "-igrexit=%s", igr_exit_path);
    argv[argc] = args_storage[argc];
    argc++;

    /* -igroff: combo de desligamento do console (L1+L2+R1+R2+L3+R3 = 0x0F06) */
    snprintf(args_storage[argc], MAX_ARG_LEN, "-igroff=0x0f06");
    argv[argc] = args_storage[argc];
    argc++;

    /* -igrlang: idioma do menu in-game (pt, en ou es) */
    const char *igrlang = "pt";
    if (sys_cfg) {
        if (sys_cfg->lang == 1) igrlang = "en";
        else if (sys_cfg->lang == 2) igrlang = "es";
    }
    snprintf(args_storage[argc], MAX_ARG_LEN, "-igrlang=%s", igrlang);
    argv[argc] = args_storage[argc];
    argc++;

    /* Calcula tamanho atual antes de decidir adicionar -gsm= */
    for (i = 1; i < argc; i++) {
        total_len += (int)strlen(argv[i]) + 1;
    }

    /* -gsm=<v>[:<c>] somente para jogos PS2, se suportado pelo neutrino.elf e dentro do limite de 255 chars */
    if (game->platform == PLATFORM_PS2 && neutrino_supports_gsm()) {
        const char *gkey = (game->game_id[0]) ? game->game_id : game->filename;
        GsmGameSetting game_gsm;
        gsm_game_load(gkey, &game_gsm);

        GsmSetting eff_gsm_set;
        gsm_resolve(sys_cfg ? &sys_cfg->gsm_global : NULL, &game_gsm, &eff_gsm_set);

        char gsm_arg[24] = {0};
        if (gsm_format_arg(&eff_gsm_set, gsm_arg, sizeof(gsm_arg))) {
            int gsm_len = (int)strlen(gsm_arg) + 1;
            if (total_len + gsm_len <= MAX_TOTAL_ARGS_LEN && argc < MAX_ARGS) {
                snprintf(args_storage[argc], MAX_ARG_LEN, "%s", gsm_arg);
                argv[argc] = args_storage[argc];
                argc++;
                total_len += gsm_len;
            } else {
                log_warn("Neutrino: linha de comando excederia %d chars (%d + %d). Lancando SEM %s!",
                         MAX_TOTAL_ARGS_LEN, total_len, gsm_len, gsm_arg);
            }
        }
    }

    argv[argc] = NULL;

    if (total_len > MAX_TOTAL_ARGS_LEN) {
        log_warn("Argumentos do Neutrino excedem %d caracteres (%d).",
                 MAX_TOTAL_ARGS_LEN, total_len);
    }

    log_info("Iniciando Neutrino com %d argumentos:", argc);
    for (i = 0; i < argc; i++) {
        log_info("  argv[%d] = %s", i, argv[i]);
    }

    if (usb_pad_mgr_get_profile_count() > 0) {
        log_info("PADEMU: Aviso - Neutrino nao suporta PADEMU diretamente. Para jogar com controle USB, selecione o runner OPL nas opcoes do jogo.");
    }

    /* Feedback visual de boot antes de desligar os subsistemas */
    int gw = gfx_w(), gh = gfx_h();
    gfx_begin();
    gfx_rect(0, 0, gw, gh, BG);
    int tw = gfx_text_width(&gfx_font_title, game->title);
    gfx_text(&gfx_font_title, (gw - tw) / 2, gh / 2 - 40, game->title, TEXT);
    const char *launch_str = "INICIANDO COM NEUTRINO...";
    int lw = gfx_text_width(&gfx_font_mono, launch_str);
    gfx_text(&gfx_font_mono, (gw - lw) / 2, gh / 2 + 12, launch_str, ACID);
    gfx_end();
    gfx_flip();

    /* Desliga threads de capas, icones, rede, SMB e HD antes do boot */
    covers_shutdown();
    save_icon_shutdown();
    smb_manager_shutdown();
    net_manager_shutdown();

    if (hdd_manager_is_present() && hdd_manager_get_state() != HDD_STATE_IDLE) {
        if (hdd_manager_wait_idle(20000) == 0) {
            hdd_manager_shutdown();
        }
    }

    /* ATENÇÃO: NÃO reiniciar a IOP!
     * O Neutrino com -qb depende dos drivers de armazenamento USB (usbd, usbmass_bd, bdm, fatfs)
     * e do fileXio permanecerem carregados e ativos no IOP da fase de boot.
     */
    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    log_info("Neutrino: Executando run_loader com %d argumentos (IOP preservado)...", argc);
    run_loader(argc, argv);

    /* Se o run_loader retornar, tenta fallback com LoadELFFromFile */
    log_warn("Neutrino: run_loader retornou. Tentando fallback LoadELFFromFile...");
    sbv_patch_disable_prefix_check();
    int ret = LoadELFFromFile(elf_path, argc - 1, argv + 1);
    if (ret <= 0) {
        char alt_path[320];
        if (strncmp(elf_path, "mass:/", 6) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass0:/%s", elf_path + 6);
            LoadELFFromFile(alt_path, argc - 1, argv + 1);
        } else if (strncmp(elf_path, "mass0:/", 7) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass:/%s", elf_path + 7);
            LoadELFFromFile(alt_path, argc - 1, argv + 1);
        }
        LoadExecPS2(elf_path, argc - 1, argv + 1);
    }
    return 0;
}

int opl_launch(const GameItem *game, const GameConfig *cfg)
{
    char elf_path[256];

    if (!game)
        return -1;

    save_icon_set_paused(1);

    if (opl_find_elf(elf_path, sizeof(elf_path)) != 0) {
        log_error("Impossivel iniciar: OPNPS2LD.ELF (OPL) nao encontrado!");
        return -1;
    }

    /* 1. Identifica prefixo do dispositivo (ex.: "mass:", "mass0:", "mass1:", "mass2:", "host:") */
    char dev_prefix[32] = "mass:";
    if (strncmp(game->path, "mass", 4) == 0 &&
        game->path[4] >= '0' && game->path[4] <= '3' && game->path[5] == ':') {
        snprintf(dev_prefix, sizeof(dev_prefix), "mass%c:", game->path[4]);
    }
    else if (strncmp(game->path, "host:", 5) == 0)  strncpy(dev_prefix, "host:", sizeof(dev_prefix) - 1);
    else if (strncmp(game->path, "hdd0:", 5) == 0)  strncpy(dev_prefix, "hdd0:", sizeof(dev_prefix) - 1);

    /* 2. Grava/atualiza CFG/<ID>.cfg no mesmo dispositivo */
    char cfg_dir[64];
    snprintf(cfg_dir, sizeof(cfg_dir), "%s/CFG", dev_prefix);
    mkdir(cfg_dir, 0777);

    char cfg_path[128];
    snprintf(cfg_path, sizeof(cfg_path), "%s/CFG/%s.cfg", dev_prefix, game->game_id);

    /* Backup preventivo se o arquivo existir e não houver .bak */
    char bak_path[136];
    snprintf(bak_path, sizeof(bak_path), "%s.bak", cfg_path);
    FILE *exist_f = fopen(cfg_path, "r");
    char *old_cfg_data = NULL;
    long old_sz = 0;
    if (exist_f) {
        fseek(exist_f, 0, SEEK_END);
        old_sz = ftell(exist_f);
        fseek(exist_f, 0, SEEK_SET);
        if (old_sz > 0 && old_sz < 64 * 1024) {
            old_cfg_data = (char *)malloc(old_sz + 1);
            if (old_cfg_data) {
                fread(old_cfg_data, 1, old_sz, exist_f);
                old_cfg_data[old_sz] = '\0';
            }
        }
        fclose(exist_f);

        FILE *bf = fopen(bak_path, "r");
        if (!bf && old_cfg_data) {
            bf = fopen(bak_path, "w");
            if (bf) {
                fwrite(old_cfg_data, 1, old_sz, bf);
                fclose(bf);
                log_info("OPL: Backup de seguranca criado em %s", bak_path);
            }
        } else if (bf) {
            fclose(bf);
        }
    }

    /* VMC: prepara pasta VMC e define nome do VMC */
    char vmc_dir[64];
    snprintf(vmc_dir, sizeof(vmc_dir), "%s/VMC", dev_prefix);
    mkdir(vmc_dir, 0777);

    char vmc_name[64] = "";
    int use_vmc = 0;
    if (cfg && cfg->mc_mode == 2) {
        /* Física / Slot 1 - VMC desativada */
        use_vmc = 0;
    } else {
        use_vmc = 1;
        if (cfg && cfg->mc_mode == 3) {
            snprintf(vmc_name, sizeof(vmc_name), "shared");
        } else {
            snprintf(vmc_name, sizeof(vmc_name), "%s", game->game_id);
        }
    }

    /* PADEMU: se houver perfis USB .pad, prepara bloco e ativa PADEMU no OPL */
    int pademu_en = 0;
    if (usb_pad_mgr_get_profile_count() > 0) {
        unsigned char pad_block[180];
        if (usb_pad_mgr_get_block(game->game_id, pad_block) == 0) {
            pademu_en = 1;
            log_info("PADEMU: Perfis USB ativos e bloco de 180 bytes gerado para %s", game->game_id);

            /* Garante pastas PADS e PADS/GAMES no dispositivo de boot do jogo */
            char pads_dir[64];
            snprintf(pads_dir, sizeof(pads_dir), "%s/PADS", dev_prefix);
            mkdir(pads_dir, 0777);
            char pads_games_dir[80];
            snprintf(pads_games_dir, sizeof(pads_games_dir), "%s/PADS/GAMES", dev_prefix);
            mkdir(pads_games_dir, 0777);
        }
    }

    /* Reescreve CFG/<ID>.cfg preservando chaves não gerenciadas */
    FILE *out_cfg = fopen(cfg_path, "w");
    if (out_cfg) {
        if (old_cfg_data) {
            char *line = strtok(old_cfg_data, "\r\n");
            while (line) {
                while (*line == ' ' || *line == '\t') line++;
                if (strncasecmp(line, "$EnableCheat", 12) != 0 &&
                    strncasecmp(line, "$CheatMode", 10) != 0 &&
                    strncasecmp(line, "$VMC_0", 6) != 0 &&
                    strncasecmp(line, "$EnablePadEmu", 13) != 0 &&
                    strncasecmp(line, "$PADEMUSource", 13) != 0 &&
                    strncasecmp(line, "$PadEmuSettings", 15) != 0) {
                    fputs(line, out_cfg);
                    fputc('\n', out_cfg);
                }
                line = strtok(NULL, "\r\n");
            }
            free(old_cfg_data);
        }
        /* Grava chaves confirmadas do OPL */
        int cheat_en = (cfg && cfg->cheats_enabled) ? 1 : 0;
        fprintf(out_cfg, "$EnableCheat=%d\n", cheat_en);
        fprintf(out_cfg, "$CheatMode=0\n");
        if (use_vmc && vmc_name[0]) {
            fprintf(out_cfg, "$VMC_0=%s\n", vmc_name);
        }
        if (pademu_en) {
            fprintf(out_cfg, "$EnablePadEmu=1\n");
            fprintf(out_cfg, "$PADEMUSource=1\n");
            fprintf(out_cfg, "$PadEmuSettings=1\n");
            log_info("OPL: PADEMU ativado na configuracao do jogo ($EnablePadEmu=1, $PADEMUSource=1)");
        }
        fclose(out_cfg);
        log_info("OPL: Config gravada em %s (Cheats=%d, VMC=%s, PADEMU=%d)", cfg_path, cheat_en, vmc_name, pademu_en);
    } else {
        if (old_cfg_data) free(old_cfg_data);
    }

    /* 3. CHT/<ID>.cht: garante que a pasta CHT exista */
    char cht_dir[64];
    snprintf(cht_dir, sizeof(cht_dir), "%s/CHT", dev_prefix);
    mkdir(cht_dir, 0777);

    char cht_path[128];
    snprintf(cht_path, sizeof(cht_path), "%s/CHT/%s.cht", dev_prefix, game->game_id);
    FILE *test_cht = fopen(cht_path, "r");
    if (test_cht) {
        fclose(test_cht);
        log_info("OPL: Arquivo CHT existente preservado: %s", cht_path);
    }

    /* 4. Atualiza conf_last.cfg e conf_opl.cfg para auto-execução nativa no OPL */
    char clean_name[128];
    strncpy(clean_name, game->filename, sizeof(clean_name) - 1);
    clean_name[sizeof(clean_name) - 1] = '\0';
    char *dot = strrchr(clean_name, '.');
    if (dot) *dot = '\0';

    static const char *last_paths[] = {
        "%s/conf_last.cfg",
        "%s/OPL/conf_last.cfg",
        "mc0:/OPL/conf_last.cfg",
        NULL
    };
    for (int p = 0; last_paths[p]; p++) {
        char lp[128];
        snprintf(lp, sizeof(lp), last_paths[p], dev_prefix);
        FILE *clf = fopen(lp, "w");
        if (clf) {
            fprintf(clf, "last_played=%s\n", clean_name);
            fclose(clf);
            log_info("OPL: conf_last.cfg atualizado em %s com last_played='%s'", lp, clean_name);
        }
    }

    static const char *opl_cfg_paths[] = {
        "%s/conf_opl.cfg",
        "%s/OPL/conf_opl.cfg",
        "mc0:/OPL/conf_opl.cfg",
        NULL
    };
    for (int p = 0; opl_cfg_paths[p]; p++) {
        char op[128];
        snprintf(op, sizeof(op), opl_cfg_paths[p], dev_prefix);
        FILE *exist_f = fopen(op, "r");
        char *content = NULL;
        long sz = 0;
        if (exist_f) {
            fseek(exist_f, 0, SEEK_END);
            sz = ftell(exist_f);
            fseek(exist_f, 0, SEEK_SET);
            if (sz > 0 && sz < 64 * 1024) {
                content = (char *)malloc(sz + 1);
                if (content) {
                    fread(content, 1, sz, exist_f);
                    content[sz] = '\0';
                }
            }
            fclose(exist_f);
        }

        FILE *out_f = fopen(op, "w");
        if (out_f) {
            if (content) {
                char *line = strtok(content, "\r\n");
                while (line) {
                    while (*line == ' ' || *line == '\t') line++;
                    if (strncasecmp(line, "remember_last_game", 18) != 0 &&
                        strncasecmp(line, "auto_start_last", 15) != 0 &&
                        strncasecmp(line, "auto_start", 10) != 0) {
                        fputs(line, out_f);
                        fputc('\n', out_f);
                    }
                    line = strtok(NULL, "\r\n");
                }
                free(content);
            }
            fprintf(out_f, "remember_last_game=1\n");
            fprintf(out_f, "auto_start_last=1\n");
            fprintf(out_f, "auto_start=0\n");
            fclose(out_f);
            log_info("OPL: conf_opl.cfg atualizado em %s (remember_last_game=1, auto_start_last=1)", op);
        } else {
            if (content) free(content);
        }
    }

    /* Feedback visual de boot */
    gfx_begin();
    gfx_rect(0, 0, GFX_W, GFX_H, BG);
    int tw = gfx_text_width(&gfx_font_title, game->title);
    gfx_text(&gfx_font_title, (gfx_w() - tw) / 2, gfx_h() * 320 / GFX_H, game->title, TEXT);
    const char *launch_str = "INICIANDO COM OPL...";
    int lw = gfx_text_width(&gfx_font_mono, launch_str);
    gfx_text(&gfx_font_mono, (gfx_w() - lw) / 2, gfx_h() * 370 / GFX_H, launch_str, 0x4ADE80);
    gfx_end();
    gfx_flip();

    /* Desliga a rede, SMB e HD antes do boot */
    smb_manager_shutdown();
    net_manager_shutdown();
    if (hdd_manager_is_present() && hdd_manager_get_state() != HDD_STATE_IDLE) {
        if (hdd_manager_wait_idle(20000) == 0) {
            hdd_manager_shutdown();
        }
    }

    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    /* OPL requer inicialização limpa de IOP (não compatível com run_loader/IOP preservado).
     * O auto-lançamento ocorre de forma transparente via conf_opl.cfg / conf_last.cfg.
     */
    log_info("OPL: Executando LoadELFFromFile com %s...", elf_path);
    sbv_patch_disable_prefix_check();
    sceSifExitRpc();

    char *argv_clean[2];
    argv_clean[0] = elf_path;
    argv_clean[1] = NULL;

    int ret = LoadELFFromFile(elf_path, 1, argv_clean);
    if (ret <= 0) {
        char alt_path[320];
        if (strncmp(elf_path, "mass:/", 6) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass0:/%s", elf_path + 6);
            argv_clean[0] = alt_path;
            ret = LoadELFFromFile(alt_path, 1, argv_clean);
        } else if (strncmp(elf_path, "mass0:/", 7) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass:/%s", elf_path + 7);
            argv_clean[0] = alt_path;
            ret = LoadELFFromFile(alt_path, 1, argv_clean);
        }
        if (ret <= 0) {
            LoadExecPS2(elf_path, 1, argv_clean);
        }
    }
    return 0;
}
