#include "games/ember.h"
#include "games/launch.h"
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
#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <elf-loader.h>

static const char *s_ember_candidates[] = {
    "mmce0:/SYS-LOAD/ember/ember.elf",
    "mmce0:/SYS-LOAD/ember/launcher.elf",
    "mass:/SYS-LOAD/ember/ember.elf",
    "mass0:/SYS-LOAD/ember/ember.elf",
    "mass1:/SYS-LOAD/ember/ember.elf",
    "host:SYS-LOAD/ember/ember.elf",
    "mass:/SYS-LOAD/ember/launcher.elf",
    "mass0:/SYS-LOAD/ember/launcher.elf",
    "mass:/EMBER/ember.elf",
    "mass0:/EMBER/ember.elf",
    "mc0:/SYS-LOAD/ember/ember.elf",
    "mc1:/SYS-LOAD/ember/ember.elf",
    NULL
};

static int ensure_bios_exists(const char *ember_dir)
{
    char bios_path[320];
    snprintf(bios_path, sizeof(bios_path), "%s/bios.bin", ember_dir);
    FILE *fb = fopen(bios_path, "rb");
    if (fb) {
        fclose(fb);
        return 0; /* bios.bin já existe e está pronto */
    }

    /* Se não existe, procura alternativas conhecidas como Scph7003.bin, scph1001.bin, etc */
    static const char *alt_names[] = {
        "Scph7003.bin", "scph7003.bin", "SCPH7003.BIN",
        "scph1001.bin", "SCPH1001.BIN", "scph5501.bin",
        "SCPH5501.BIN", "scph7001.bin", "SCPH7001.BIN",
        "scph1002.bin", "SCPH1002.BIN", "scph7502.bin",
        "SCPH7502.BIN", "ps1_bios.bin", "PS1_BIOS.BIN",
        NULL
    };

    for (int i = 0; alt_names[i]; i++) {
        char alt_path[320];
        snprintf(alt_path, sizeof(alt_path), "%s/%s", ember_dir, alt_names[i]);
        FILE *fa = fopen(alt_path, "rb");
        if (fa) {
            log_info("Ember: Encontrada BIOS alternativa %s. Copiando para bios.bin...", alt_names[i]);
            FILE *fout = fopen(bios_path, "wb");
            if (fout) {
                char buf[4096];
                size_t n;
                while ((n = fread(buf, 1, sizeof(buf), fa)) > 0) {
                    fwrite(buf, 1, n, fout);
                }
                fclose(fout);
                fclose(fa);
                log_info("Ember: bios.bin gerado com sucesso a partir de %s!", alt_names[i]);
                return 0;
            }
            fclose(fa);
        }
    }

    log_error("Ember: bios.bin NAO encontrado em %s!", ember_dir);
    return -1;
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

/* 1 se o ember.elf ainda tem algum dos bytes originais que ensure_ember_elf_unlocked troca */
static int ember_elf_needs_patch(const char *elf_path)
{
    static const struct { long off; unsigned char b[4]; } orig[] = {
        {0x106584, {0x2b, 0x0c, 0x40, 0x10}},
        {0x1bbc28, {'g', 'a', 'm', 'e'}},
        {0x156cc8, {0x21, 0x10, 0x62, 0x02}},
        {0x157cf8, {0x30, 0x03, 0xa4, 0x8f}},
        {0x15804c, {0x30, 0x03, 0xa4, 0x8f}},
    };
    FILE *f = fopen(elf_path, "rb");
    if (!f) return 0;
    int need = 0;
    for (unsigned i = 0; i < sizeof(orig) / sizeof(orig[0]); i++) {
        unsigned char b[4];
        if (fseek(f, orig[i].off, SEEK_SET) == 0 && fread(b, 1, 4, f) == 4 && memcmp(b, orig[i].b, 4) == 0)
            need = 1;
    }
    fclose(f);
    return need;
}

static int ensure_ember_elf_unlocked(const char *elf_path)
{
    if (!elf_path) return -1;
    /* O ember.elf do pacote ja vem com as trocas. So abre para escrita se faltar alguma: no console de teste o
     * ember.elf fica no cartao do MMCE, e nao escrever nele sem necessidade tira um risco (doc
     * itens_correcao_1.0.90.md, item 4). */
    if (!ember_elf_needs_patch(elf_path)) {
        log_info("Ember: ember.elf ja tem as trocas; nada gravado em %s", elf_path);
        return 0;
    }
    log_info("Ember: ember.elf sem as trocas; gravando em %s", elf_path);
    FILE *f = fopen(elf_path, "r+b");
    if (!f) return -1;

    /* 1. Remove restrição de validação de argumentos em 0x106584 (nop) */
    fseek(f, 0x106584, SEEK_SET);
    unsigned char inst[4];
    if (fread(inst, 1, 4, f) == 4) {
        /* 0x10400c2b em little-endian é 2b 0c 40 10 */
        if (inst[0] == 0x2b && inst[1] == 0x0c && inst[2] == 0x40 && inst[3] == 0x10) {
            log_info("Ember: Destravando checagem de argumentos em 0x106584...");
            unsigned char nop[4] = {0, 0, 0, 0};
            fseek(f, 0x106584, SEEK_SET);
            fwrite(nop, 1, 4, f);
        }
    }

    /* 2. Remove prefixo 'games/%s' em 0x1bbc28, substituindo por '%s' */
    fseek(f, 0x1bbc28, SEEK_SET);
    char prefix[8];
    if (fread(prefix, 1, 6, f) == 6) {
        if (strncmp(prefix, "games/", 6) == 0) {
            log_info("Ember: Removendo restricao da pasta games/ em 0x1bbc28...");
            char unlocked_fmt[10] = {'%', 's', 0, 0, 0, 0, 0, 0, 0, 0};
            fseek(f, 0x1bbc28, SEEK_SET);
            fwrite(unlocked_fmt, 1, sizeof(unlocked_fmt), f);
        }
    }

    /* 3. Patch Site 1 (0x156cc8): Suporte a caminhos absolutos em make_full_path */
    static const unsigned char site1_expected[4] = {0x21, 0x10, 0x62, 0x02};
    fseek(f, 0x156cc8, SEEK_SET);
    unsigned char s1_check[4];
    if (fread(s1_check, 1, 4, f) == 4 && memcmp(s1_check, site1_expected, 4) == 0) {
        log_info("Ember: Aplicando patch de caminhos absolutos em make_full_path (0x156cc8)...");
        static const unsigned int site1_patch[] = {
            0x92220004, /* lbu v0, 4(s1) */
            0x2403003a, /* addiu v1, zero, 0x3a (':') */
            0x10430003, /* beq v0, v1, 0x156ce0 (+3) */
            0x92220005, /* lbu v0, 5(s1) (delay slot) */
            0x1443000c, /* bne v0, v1, 0x156d0c (+12) */
            0x00000000  /* nop */
        };
        fseek(f, 0x156cc8, SEEK_SET);
        fwrite(site1_patch, 1, sizeof(site1_patch), f);
    }

    /* 4. Patch Site 2 (0x157cf8): Suporte a caminhos absolutos em load_game_image (CUE/BIN) */
    static const unsigned char site2_expected[4] = {0x30, 0x03, 0xa4, 0x8f};
    fseek(f, 0x157cf8, SEEK_SET);
    unsigned char s2_check[4];
    if (fread(s2_check, 1, 4, f) == 4 && memcmp(s2_check, site2_expected, 4) == 0) {
        log_info("Ember: Aplicando patch de caminhos absolutos em load_game_image (0x157cf8)...");
        static const unsigned int site2_patch[] = {
            0x8fa80330, /* lw t0, 0x330(sp) */
            0x91020004, /* lbu v0, 4(t0) */
            0x3842003a, /* xori v0, v0, 0x3a */
            0x91030005, /* lbu v1, 5(t0) */
            0x3863003a, /* xori v1, v1, 0x3a */
            0x00431024, /* and v0, v0, v1 */
            0x3c06001c, /* lui a2, 0x1c */
            0x27c7aa00, /* addiu a3, s8, -0x5600 (root) */
            0x24c6b2b0, /* addiu a2, a2, -0x4d50 (0x1bb2b0 '%s%s') */
            0x24c3f8a8, /* addiu v1, a2, -0x758 (0x1bab58 '%s') */
            0x0102380a, /* movz a3, t0, v0 */
            0x0062300a, /* movz a2, v1, v0 */
            0x24050100, /* li a1, 256 */
            0x0c04dcf6, /* jal snprintf */
            0x02202025  /* move a0, s1 */
        };
        fseek(f, 0x157cf8, SEEK_SET);
        fwrite(site2_patch, 1, sizeof(site2_patch), f);
    }

    /* 5. Patch Site 3 (0x15804c): Suporte a caminhos absolutos em read_game_sector (BIN) */
    static const unsigned char site3_expected[4] = {0x30, 0x03, 0xa4, 0x8f};
    fseek(f, 0x15804c, SEEK_SET);
    unsigned char s3_check[4];
    if (fread(s3_check, 1, 4, f) == 4 && memcmp(s3_check, site3_expected, 4) == 0) {
        log_info("Ember: Aplicando patch de caminhos absolutos em read_game_sector (0x15804c)...");
        static const unsigned int site3_patch[] = {
            0x8fa80330, /* lw t0, 0x330(sp) */
            0x91020004, /* lbu v0, 4(t0) */
            0x3842003a, /* xori v0, v0, 0x3a */
            0x91030005, /* lbu v1, 5(t0) */
            0x3863003a, /* xori v1, v1, 0x3a */
            0x00431024, /* and v0, v0, v1 */
            0x3c06001c, /* lui a2, 0x1c */
            0x27c7aa00, /* addiu a3, s8, -0x5600 (root) */
            0x24c6b2b0, /* addiu a2, a2, -0x4d50 (0x1bb2b0 '%s%s') */
            0x24c3f8a8, /* addiu v1, a2, -0x758 (0x1bab58 '%s') */
            0x0102380a, /* movz a3, t0, v0 */
            0x0062300a, /* movz a2, v1, v0 */
            0x24050100, /* li a1, 256 */
            0x0c04dcf6, /* jal snprintf */
            0x02a02025  /* move a0, s5 */
        };
        fseek(f, 0x15804c, SEEK_SET);
        fwrite(site3_patch, 1, sizeof(site3_patch), f);
    }

    fclose(f);
    return 0;
}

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

    static const char starting[] = "INICIANDO PLAYSTATION (EMBER)...";
    launch_show(game->title, starting);
    launch_stop_tasks("Ember");

    /* 1. Garante que a BIOS bios.bin exista no diretório do Ember */
    if (ensure_bios_exists(ember_dir) != 0) {
        log_error("Ember: Impossivel iniciar sem bios.bin (512 KB)");
    }

    /* 2. Garante que o executável ember.elf esteja destravado para caminhos arbitrários */
    ensure_ember_elf_unlocked(elf_path);

    /* 3. Programa de volta ao HUB no memory card (mc0:/BOOT/BOOT.ELF) */
    launch_prepare_return(game->title, starting);

    /*
     * 4. Caminho absoluto direto do jogo:
     * O executável ember.elf agora possui suporte nativo a caminhos absolutos
     * (mass:/ ou host:), abrindo diretamente CUE, BIN e setores de CD sem
     * tentar navegar por caminhos relativos (../..) que o driver FatFs rejeitava.
     * Os jogos permanecem 100% centralizados na pasta de ROMs do usuário.
     */
    char game_arg[256];
    strncpy(game_arg, game->path, sizeof(game_arg) - 1);
    game_arg[sizeof(game_arg) - 1] = '\0';
    for (char *c = game_arg; *c; c++) {
        if (*c == '\\') *c = '/';
    }

    log_info("Argumento passado ao Ember (argv[1]): %s", game_arg);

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

    /* Monta argumentos para o run_loader:
       argv[0] = executável ELF a carregar na EE (elf_path)
       argv[1] = argv[0] passado para o Ember (elf_path para o Ember localizar a pasta raiz)
       argv[2] = argv[1] passado para o Ember (caminho relativo à pasta games/) */
    char *loader_argv[4];
    loader_argv[0] = elf_path;
    loader_argv[1] = elf_path;
    loader_argv[2] = game_arg;
    loader_argv[3] = NULL;

    log_info("Ember: Iniciando via run_loader (preservando drivers IOP e USB)...");
    run_loader(3, loader_argv);

    /* Fallback através de LoadELFFromFile / LoadExecPS2 caso run_loader retorne */
    char *exec_argv[3];
    exec_argv[0] = elf_path;
    exec_argv[1] = game_arg;
    exec_argv[2] = NULL;

    int ret = LoadELFFromFile(elf_path, 2, exec_argv);
    if (ret <= 0) {
        char alt_path[320];
        if (strncmp(elf_path, "mass:/", 6) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass0:/%s", elf_path + 6);
            LoadELFFromFile(alt_path, 2, exec_argv);
        } else if (strncmp(elf_path, "mass0:/", 7) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass:/%s", elf_path + 7);
            LoadELFFromFile(alt_path, 2, exec_argv);
        }
        sceSifExitRpc();
        LoadExecPS2(elf_path, 2, exec_argv);
    }

    return 0;
}
