#include "games/ember.h"
#include "games/launch.h"
#include "games/popstarter.h"
#include "loader.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "sound/sound.h"
#include "gfx/gfx.h"
#include "input/pad.h"
#include "util/log.h"
#include "util/ini.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <sbv_patches.h>

static const char *s_ember_candidates[] = {
    "mmce0:/SYS-LOAD/ember/ember.elf",
    "mmce1:/SYS-LOAD/ember/ember.elf",
    "mass:/SYS-LOAD/ember/ember.elf",
    "mass0:/SYS-LOAD/ember/ember.elf",
    "mass1:/SYS-LOAD/ember/ember.elf",
    "host:SYS-LOAD/ember/ember.elf",
    "mmce0:/EMBER/ember.elf",
    "mmce1:/EMBER/ember.elf",
    "mass:/EMBER/ember.elf",
    "mass0:/EMBER/ember.elf",
    "mass1:/EMBER/ember.elf",
    "mc0:/SYS-LOAD/ember/ember.elf",
    "mc1:/SYS-LOAD/ember/ember.elf",
    NULL
};

#define EMBER_BIOS_SIZE (512 * 1024)

static long file_size(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

/* Copia a BIOS do usuario. Uma copia cortada nao pode ficar com o nome bios.bin: apaga se falhar. */
static int copy_bios(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    static char buf[16384] __attribute__((aligned(64)));
    long total = 0;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) break;
        total += (long)n;
    }
    fclose(in);
    if (fclose(out) != 0 || total != EMBER_BIOS_SIZE || file_size(dst) != EMBER_BIOS_SIZE) {
        remove(dst);
        return -1;
    }
    log_info("Ember: BIOS copiada de %s para %s", src, dst);
    return 0;
}

/* O Ember le bios.bin na pasta-base (a que contem games/). Se faltar, copia a que o usuario ja tem: na propria base ou
 * na pasta do ember.elf, com o nome bios.bin ou com o nome original. */
static int ensure_bios(const char *base, const char *ember_dir)
{
    static const char *const names[] = {
        "bios.bin", "Scph7003.bin", "scph7003.bin", "SCPH7003.BIN", "scph1001.bin", "SCPH1001.BIN", "scph5501.bin",
        "SCPH5501.BIN", "scph7001.bin", "SCPH7001.BIN", "scph1002.bin", "SCPH1002.BIN", "scph7502.bin", "SCPH7502.BIN",
        "ps1_bios.bin", "PS1_BIOS.BIN", NULL
    };
    char dst[320], src[320];
    snprintf(dst, sizeof(dst), "%s/bios.bin", base);
    if (file_size(dst) == EMBER_BIOS_SIZE) return 0;

    const char *dirs[2] = { base, ember_dir };
    for (int d = 0; d < 2; d++) {
        for (int i = 0; names[i]; i++) {
            snprintf(src, sizeof(src), "%s/%s", dirs[d], names[i]);
            if (strcmp(src, dst) != 0 && file_size(src) == EMBER_BIOS_SIZE && copy_bios(src, dst) == 0) return 0;
        }
    }
    log_error("Ember: bios.bin de 512 KB nao encontrado em %s nem em %s", base, ember_dir);
    return -1;
}

/* settings.txt e do usuario: so cria se nao existe. A imagem segue a do menu do HUB, que o usuario ja esta vendo:
 * progressiva se o HUB esta em 480p ou mais, entrelacada nos modos 480i, 576i e automatico. */
static void ensure_settings(const char *base, int can_return)
{
    char path[320];
    snprintf(path, sizeof(path), "%s/settings.txt", base);
    if (file_size(path) >= 0) {
        log_info("Ember: %s ja existe; nada mudado", path);
        return;
    }
    FILE *f = fopen(path, "w");
    if (!f) {
        log_warn("Ember: nao criou %s", path);
        return;
    }
    const char *display = GFX_VIDEO_IS_SD(gfx_get_video_mode()) ? "480" : "480p";
    fprintf(f, "# Criado pelo PS2 HUB. Pode mudar: o HUB nao altera mais este arquivo.\n"
               "# display: 480 (entrelacado), 480p (progressivo) ou 240\n"
               "display: %s\n"
               "# debug: on mostra na TV os passos do Ember\n"
               "debug: off\n", display);
    if (can_return)
        fprintf(f, "# Exit Game (L1+L2+R1+R2+SELECT+START, System) volta ao HUB\nexit path: mc0:/BOOT/BOOT.ELF\n");
    fclose(f);
    log_info("Ember: criou %s (display %s)", path, display);
}

/* O Ember so abre <base>/games/<pasta do jogo>/<arquivo>. Separa o caminho do jogo em base e "<pasta>/<arquivo>".
 * Retorna 0 se o jogo esta nessa organizacao. */
static int split_game_path(const char *path, char *base, size_t base_len, char *arg, size_t arg_len)
{
    char tmp[256];
    if (strlen(path) >= sizeof(tmp)) return -1;
    strcpy(tmp, path);
    for (char *c = tmp; *c; c++) if (*c == '\\') *c = '/';

    char *file = strrchr(tmp, '/');
    if (!file) return -1;
    *file = '\0';
    char *folder = strrchr(tmp, '/');
    if (!folder) return -1;
    *folder = '\0';
    char *games = strrchr(tmp, '/');
    const char *colon = strchr(tmp, ':');
    char *name = games ? games + 1 : (colon ? tmp + (colon - tmp) + 1 : tmp);
    if (strcasecmp(name, "games") != 0) return -1;
    if (games) *games = '\0';
    else *name = '\0';

    if (strchr(tmp, ':') && !strchr(strchr(tmp, ':'), '/')) return -1; /* games na raiz: sem pasta-base */
    if (snprintf(base, base_len, "%s", tmp) >= (int)base_len) return -1;
    if (snprintf(arg, arg_len, "%s/%s", folder + 1, file + 1) >= (int)arg_len) return -1;
    return 0;
}

/* Ate a 2.1.3 o pacote levava um ember.elf antigo com bytes trocados, que nao entende os argumentos de agora. */
static int is_old_modified_elf(const char *elf_path)
{
    unsigned char b[4] = {0};
    FILE *f = fopen(elf_path, "rb");
    if (!f) return 0;
    int old = 0;
    if (fseek(f, 0x1bbc28, SEEK_SET) == 0 && fread(b, 1, 4, f) == 4)
        old = (b[0] == '%' && b[1] == 's' && b[2] == 0 && b[3] == 0);
    fclose(f);
    return old;
}

int ember_find_elf(char *out_path, int max_len)
{
    if (!out_path || max_len <= 0) return -1;

    /* 1. Escolhido a mao com SELECT na Central de Emuladores */
    const char *pick = ini_emu_motor("EMBER");
    if (pick && pick[0]) {
        FILE *fp = fopen(pick, "rb");
        if (fp) {
            fclose(fp);
            strncpy(out_path, pick, max_len - 1);
            out_path[max_len - 1] = '\0';
            return 0;
        }
    }

    for (int i = 0; s_ember_candidates[i]; i++) {
        FILE *f = fopen(s_ember_candidates[i], "rb");
        if (f) {
            fclose(f);
            strncpy(out_path, s_ember_candidates[i], max_len - 1);
            out_path[max_len - 1] = '\0';
            return 0;
        }
    }
    return -1;
}

int ember_is_available(void)
{
    char tmp[256];
    return (ember_find_elf(tmp, sizeof(tmp)) == 0);
}

/* Contrato oficial do Ember (README da versao 0.81, "Launching Ember from homebrew"): argv[0] = caminho do ember.elf,
 * que define a pasta-base; argv[1] = "<pasta>/<arquivo>" dentro de games/; sem reiniciar o IOP. O ember.elf vai como o
 * autor publicou: a licenca dele so permite distribuir sem mudancas. */
int ember_launch(const GameItem *game)
{
    if (!game) return -1;

    char elf_path[256];
    if (ember_find_elf(elf_path, sizeof(elf_path)) != 0) {
        log_error("Ember: Executavel ember.elf nao encontrado em SYS-LOAD/ember/");
        return -1;
    }

    /* Obtém diretório do Ember */
    char ember_dir[256];
    strncpy(ember_dir, elf_path, sizeof(ember_dir) - 1);
    ember_dir[sizeof(ember_dir) - 1] = '\0';
    char *last_s = strrchr(ember_dir, '/');
    if (last_s) *last_s = '\0';

    log_info("================ [EMBER LAUNCH DIAGNOSTICO] ================");
    log_info("Jogo selecionado:  %s (%s)", game->title, game->game_id);
    log_info("Caminho da imagem: %s", game->path);
    log_info("Executavel Ember:  %s", elf_path);
    log_info("Diretorio Ember:   %s", ember_dir);

    char base[256], game_arg[200], argv0[280];
    if (split_game_path(game->path, base, sizeof(base), game_arg, sizeof(game_arg)) != 0) {
        char unit[16] = "mass0:", msg[200];
        const char *colon = strchr(game->path, ':');
        if (colon && colon - game->path < (int)sizeof(unit) - 1) snprintf(unit, sizeof(unit), "%.*s", (int)(colon - game->path) + 1, game->path);
        snprintf(msg, sizeof(msg), "O Ember so abre jogos da pasta dele. No PC, mova a pasta do jogo (com .cue e .bin) para "
                                   "%s/EMBER/games/ e abra de novo.", unit);
        log_error("Ember: jogo fora de uma pasta games/: %s", game->path);
        popstarter_show_error_modal("MUDE O JOGO DE PASTA", msg);
        return 1;
    }
    if (is_old_modified_elf(elf_path)) {
        log_error("Ember: ember.elf antigo e modificado em %s", elf_path);
        popstarter_show_error_modal("EMBER ANTIGO", "Este ember.elf e de um pacote antigo. Copie a pasta SYS-LOAD/ember do "
                                                    "pacote novo do HUB por cima da antiga.");
        return 1;
    }

    static const char starting[] = "INICIANDO PLAYSTATION (EMBER)...";
    launch_show(game->title, starting);
    if (ensure_bios(base, ember_dir) != 0) {
        popstarter_show_error_modal("FALTA A BIOS DO PS1", "Copie a BIOS do seu PlayStation 1, de 512 KB, para SYS-LOAD/ember "
                                                           "com o nome bios.bin.");
        return 1;
    }
    launch_stop_tasks("Ember");

    /* Programa de volta ao HUB no memory card (mc0:/BOOT/BOOT.ELF) */
    int can_return = launch_prepare_return(game->title, starting);
    ensure_settings(base, can_return);

    /* O caminho em argv[0] so diz ao Ember qual e a pasta-base; quem le o programa e o run_loader, de elf_path */
    snprintf(argv0, sizeof(argv0), "%s/ember.elf", base);
    log_info("Ember: pasta-base %s, argumento '%s'", base, game_arg);

    /* Desliga SMB, rede, áudio e subsistema gráfico do PS2 HUB. O run_loader mantém o IOP ligado: sem isso a
     * rede do HUB continuaria ativa por baixo do Ember. */
    smb_manager_shutdown();
    net_manager_shutdown();
    launch_wait_hdd(game->title);
    sound_shutdown();
    /* Fecha a porta do controle, como Neutrino, POPS e emuladores ja faziam antes do run_loader. Sem isso o padman
     * do IOP, que continua ligado, segue gravando o estado do controle na memoria que agora e do Ember. */
    pad_shutdown();
    gfx_shutdown();

    sbv_patch_disable_prefix_check();

    /* run_loader: [0] = programa a carregar; [1] em diante = argumentos dele */
    char *loader_argv[4] = { elf_path, argv0, game_arg, NULL };
    log_info("Ember: Iniciando via run_loader (preservando drivers IOP e USB)...");
    run_loader(3, loader_argv);

    /* Nao ha outro caminho: LoadELFFromFile reinicia o IOP, e o Ember ficaria sem ler os proprios arquivos */
    return -1;
}
