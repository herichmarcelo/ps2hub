#include "games/popstarter.h"
#include "games/launch.h"
#include "loader.h"
#include "sound/sound.h"
#include "ui/ui_text.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "util/log.h"
#include "util/ini.h"
#include "util/watchdog.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "fs/hdd_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <kernel.h>
#include <libpad.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <elf-loader.h>

/* Copia src para dst em blocos; devolve os bytes gravados, ou -1 */
static long pops_copy_file(const char *src, const char *dst)
{
    static unsigned char buf[16384] __attribute__((aligned(64)));
    int in = open(src, O_RDONLY);
    if (in < 0)
        return -1;
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    long total = 0;
    int r;
    while (out >= 0 && (r = read(in, buf, sizeof(buf))) > 0) {
        if (write(out, buf, r) != r) {
            total = -1;
            break;
        }
        total += r;
    }
    close(in);
    if (out < 0)
        return -1;
    close(out);
    if (total < 0)
        remove(dst); /* copia pela metade: o POPStarter leria lixo */
    return total;
}

static int check_file_exists(const char *path)
{
    if (!path || !path[0])
        return 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    return 0;
}

static int find_file_in_candidate_paths(const char *filename, const char *alt_filename,
                                       const char *custom_dir, char *out_path, size_t max_len)
{
    /* 1. Verifica no diretório customizado (se fornecido) */
    if (custom_dir && custom_dir[0]) {
        char test[320];
        size_t dlen = strlen(custom_dir);
        const char *sep = (dlen > 0 && custom_dir[dlen - 1] == '/') ? "" : "/";

        snprintf(test, sizeof(test), "%s%s%s", custom_dir, sep, filename);
        if (check_file_exists(test)) {
            strncpy(out_path, test, max_len - 1);
            out_path[max_len - 1] = '\0';
            return 1;
        }
        if (alt_filename && alt_filename[0]) {
            snprintf(test, sizeof(test), "%s%s%s", custom_dir, sep, alt_filename);
            if (check_file_exists(test)) {
                strncpy(out_path, test, max_len - 1);
                out_path[max_len - 1] = '\0';
                return 1;
            }
        }
    }

    /* 2. Diretórios padrão do sistema e fallbacks */
    static const char *s_search_dirs[] = {
        "mass:/SYS-LOAD/pops",
        "mass0:/SYS-LOAD/pops",
        "host:SYS-LOAD/pops",
#ifdef DEBUG_BUILD
        "debug/SYS-LOAD/pops",
#endif
        "mc0:/SYS-LOAD/pops",
        "mc1:/SYS-LOAD/pops",
        "mass:/POPS",
        "mass0:/POPS",
        "host:POPS",
#ifdef DEBUG_BUILD
        "debug/POPS",
#endif
        "mass:/EMULADORES/POPS",
        "mass0:/EMULADORES/POPS",
        "mass:/EMULADORES/PS1",
        "mass0:/EMULADORES/PS1",
        "mass:/SYS-LOAD",
        "mass0:/SYS-LOAD",
        NULL
    };

    for (int i = 0; s_search_dirs[i] != NULL; i++) {
        char test[320];
        snprintf(test, sizeof(test), "%s/%s", s_search_dirs[i], filename);
        if (check_file_exists(test)) {
            strncpy(out_path, test, max_len - 1);
            out_path[max_len - 1] = '\0';
            return 1;
        }
        if (alt_filename && alt_filename[0]) {
            snprintf(test, sizeof(test), "%s/%s", s_search_dirs[i], alt_filename);
            if (check_file_exists(test)) {
                strncpy(out_path, test, max_len - 1);
                out_path[max_len - 1] = '\0';
                return 1;
            }
        }
    }

    return 0;
}

int popstarter_validate(const GameItem *game, PopsValidation *v)
{
    if (!v)
        return -1;

    memset(v, 0, sizeof(PopsValidation));
    const LauncherConfig *cfg = ini_get();
    const char *custom_engine = (cfg && cfg->pops_engine_dir[0]) ? cfg->pops_engine_dir : NULL;

    /* 1. Validação do executável POPSTARTER.ELF (motor real a carregar) */
    if (find_file_in_candidate_paths("POPSTARTER.ELF", "popstarter.elf", custom_engine,
                                     v->popstarter_elf_path, sizeof(v->popstarter_elf_path))) {
        v->popstarter_elf_ok = 1;
    } else {
        v->popstarter_elf_ok = 0;
        snprintf(v->popstarter_elf_path, sizeof(v->popstarter_elf_path), "mass:/SYS-LOAD/pops/POPSTARTER.ELF");
    }

    /* 2. Validação do emulador interno POPS.ELF */
    if (find_file_in_candidate_paths("POPS.ELF", "pops.elf", custom_engine,
                                     v->pops_elf_path, sizeof(v->pops_elf_path))) {
        v->pops_elf_ok = 1;
    } else {
        v->pops_elf_ok = 0;
        snprintf(v->pops_elf_path, sizeof(v->pops_elf_path), "mass:/SYS-LOAD/pops/POPS.ELF");
    }

    /* 3. Validação do módulo IOPRP252.IMG */
    if (find_file_in_candidate_paths("IOPRP252.IMG", "ioprp252.img", custom_engine,
                                     v->ioprp_path, sizeof(v->ioprp_path))) {
        v->ioprp_ok = 1;
    } else {
        v->ioprp_ok = 0;
        snprintf(v->ioprp_path, sizeof(v->ioprp_path), "mass:/SYS-LOAD/pops/IOPRP252.IMG");
    }

    /* 4. Validação do arquivo de módulos POPS_IOX.PAK */
    if (find_file_in_candidate_paths("POPS_IOX.PAK", "pops_iox.pak", custom_engine,
                                     v->pops_iox_path, sizeof(v->pops_iox_path))) {
        v->pops_iox_ok = 1;
        v->has_wrong_pak = 0;
    } else {
        v->pops_iox_ok = 0;
        /* Verifica se o usuário tem o arquivo com nome incorreto POPS.PAK */
        if (find_file_in_candidate_paths("POPS.PAK", "pops.pak", custom_engine,
                                         v->pops_iox_path, sizeof(v->pops_iox_path))) {
            v->has_wrong_pak = 1;
        } else {
            v->has_wrong_pak = 0;
            snprintf(v->pops_iox_path, sizeof(v->pops_iox_path), "mass:/SYS-LOAD/pops/POPS_IOX.PAK");
        }
    }

    /* 5. Validação do arquivo do Jogo (VCD) */
    if (game) {
        strncpy(v->vcd_path, game->path, sizeof(v->vcd_path) - 1);
        v->vcd_path[sizeof(v->vcd_path) - 1] = '\0';

        /* Checa extensão .vcd */
        const char *dot = strrchr(game->path, '.');
        if (dot && strcasecmp(dot, ".vcd") == 0) {
            v->is_vcd_format = 1;
        } else {
            v->is_vcd_format = 0;
        }

        /* Checa existência física do arquivo */
        if (check_file_exists(game->path)) {
            v->vcd_ok = 1;
        } else {
            v->vcd_ok = 0;
        }
    } else {
        v->is_vcd_format = 1;
        v->vcd_ok = 1;
    }

    /* Define mensagens de erro específicas e padronizadas */
    if (game && !v->is_vcd_format) {
        snprintf(v->error_msg, sizeof(v->error_msg), "arquivo não é VCD (converta BIN/CUE)");
        return -1;
    }
    if (game && !v->vcd_ok) {
        snprintf(v->error_msg, sizeof(v->error_msg), "VCD não encontrado na pasta indicada");
        return -2;
    }
    if (!v->popstarter_elf_ok) {
        snprintf(v->error_msg, sizeof(v->error_msg), "POPSTARTER.ELF não encontrado");
        return -3;
    }
    if (!v->pops_elf_ok) {
        snprintf(v->error_msg, sizeof(v->error_msg), "POPS.ELF não encontrado");
        return -4;
    }
    if (!v->ioprp_ok) {
        snprintf(v->error_msg, sizeof(v->error_msg), "IOPRP252.IMG ausente");
        return -5;
    }
    if (!v->pops_iox_ok) {
        if (v->has_wrong_pak) {
            snprintf(v->error_msg, sizeof(v->error_msg), "POPS_IOX.PAK ausente (encontrado POPS.PAK: renomeie)");
        } else {
            snprintf(v->error_msg, sizeof(v->error_msg), "POPS_IOX.PAK ausente");
        }
        return -6;
    }

    v->error_msg[0] = '\0';
    return 0;
}

int popstarter_find_base_elf(char *out_path, int max_len)
{
    PopsValidation v;
    popstarter_validate(NULL, &v);
    if (v.popstarter_elf_ok) {
        if (out_path && max_len > 0) {
            strncpy(out_path, v.popstarter_elf_path, max_len - 1);
            out_path[max_len - 1] = '\0';
        }
        return 0;
    }
    return -1;
}

void popstarter_show_error_modal(const char *title, const char *msg)
{
    int mw = 740, mh = 220;
    if (mw > gfx_w() - 24) mw = gfx_w() - 24; /* cabe em 480i/576i */
    const int mx = (gfx_w() - mw) / 2;
    if (mh > gfx_h() - 24) mh = gfx_h() - 24;
    const int my = (gfx_h() - mh) / 2;

    sound_play(SFX_EDGE, 85);

    while (1) {
        pad_poll();
        if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_CONFIRM, 70);
            break;
        }

        gfx_begin();
        gfx_alpha(0x90);
        gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

        gfx_rect(mx, my, mw, mh, PANEL);
        gfx_rect(mx, my, mw, 1, 0xFF5252);
        gfx_rect(mx, my + mh - 1, mw, 1, 0xFF5252);
        gfx_rect(mx, my, 1, mh, 0xFF5252);
        gfx_rect(mx + mw - 1, my, 1, mh, 0xFF5252);

        gfx_rect(mx, my, mw, 40, BG);
        gfx_rect(mx, my + 40, mw, 1, 0xFF5252);
        gfx_icon(UI_CHIP_18, mx + 16, my + 11, 0xFF5252);
        ui_head(mx + 46, my + 8, mw - 60, title ? title : "Aviso POPS", TEXT);

        ui_text_wrap(&gfx_font_ui, mx + 30, my + 62, mw - 60, 24, 3, msg ? msg : "Erro desconhecido", 0xFF9FB0);

        gfx_rect(mx + 20, my + 140, mw - 40, 1, EDGE);
        gfx_text(&gfx_font_mono, mx + 30, my + 160, "Pressione [X] ou [O] para voltar ao Hub", LABEL);

        gfx_end();
        gfx_flip();
    }
}

int popstarter_show_debug_screen(const char *real_elf, const char *fake_argv, const PopsValidation *v)
{
    int mw = 860, mh = 430;
    if (mw > gfx_w() - 24) mw = gfx_w() - 24; /* cabe em 480i/576i */
    const int mx = (gfx_w() - mw) / 2;
    if (mh > gfx_h() - 24) mh = gfx_h() - 24;
    const int my = (gfx_h() - mh) / 2;

    sound_play(SFX_PANEL, 80);

    while (1) {
        pad_poll();
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            return 1; /* Iniciar */
        }
        if (pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_EDGE, 75);
            return 0; /* Cancelar */
        }

        gfx_begin();
        gfx_alpha(0x95);
        gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

        gfx_rect(mx, my, mw, mh, PANEL);
        gfx_rect(mx, my, mw, 2, ACID);
        gfx_rect(mx, my + mh - 2, mw, 2, ACID);
        gfx_rect(mx, my, 2, mh, ACID);
        gfx_rect(mx + mw - 2, my, 2, mh, ACID);

        /* Barra de topo */
        gfx_rect(mx, my, mw, 40, BG);
        gfx_rect(mx, my + 40, mw, 1, ACID);
        gfx_icon(UI_CHIP_18, mx + 16, my + 11, ACID);
        ui_head(mx + 46, my + 8, mw - 56, "DEPURACAO POPSTARTER (PLANO A)", ACID);

        int y = my + 54;
        gfx_text(&gfx_font_mono, mx + 24, y, "EXECUTAVEL REAL CARREGADO (EE):", LABEL);
        y += 22;
        ui_path(&gfx_font_mono, mx + 36, y, mw - 60, real_elf ? real_elf : "", TEXT);

        y += 32;
        gfx_text(&gfx_font_mono, mx + 24, y, "ARGUMENTO PASSADO AO POPSTARTER (ARGV[0] FICTICIO):", LABEL);
        y += 22;
        ui_path(&gfx_font_mono, mx + 36, y, mw - 60, fake_argv ? fake_argv : "", 0x4ADE80);

        y += 32;
        gfx_text(&gfx_font_mono, mx + 24, y, "ARQUIVOS DE SUPORTE NECESSARIOS:", LABEL);
        y += 22;
        char st_buf[256];
        snprintf(st_buf, sizeof(st_buf), "POPS.ELF: [%s]   IOPRP252.IMG: [%s]   POPS_IOX.PAK: [%s]",
                 v->pops_elf_ok ? "OK" : "FALTA",
                 v->ioprp_ok ? "OK" : "FALTA",
                 v->pops_iox_ok ? "OK" : (v->has_wrong_pak ? "RENOMEAR!" : "FALTA"));
        ui_text(&gfx_font_mono, mx + 36, y, mw - 60, st_buf, TEXT2);

        y += 32;
        gfx_text(&gfx_font_mono, mx + 24, y, "METODO DE CARREGAMENTO:", LABEL);
        y += 22;
        ui_text(&gfx_font_mono, mx + 36, y, mw - 60, "Plano A ativado: Zero copias de ELF em disco. Lançamento direto com argv[0].", TEXT);

        /* Rodapé com botões de confirmação */
        gfx_rect(mx + 20, my + mh - 54, mw - 40, 1, EDGE);
        gfx_text(&gfx_font_ui, mx + 30, my + mh - 38, "[X] Iniciar Jogo            [O] Cancelar e Voltar", ACID);

        gfx_end();
        gfx_flip();
    }
}

int popstarter_launch(const GameItem *game)
{
    if (!game)
        return -1;

    /* 1. Diagnóstico e validação pré-execução rigorosa */
    PopsValidation v;
    int val_ret = popstarter_validate(game, &v);

    if (val_ret != 0) {
        log_error("POPStarter: Validacao falhou: %s", v.error_msg);
        popstarter_show_error_modal("FALHA AO INICIAR POPSTARTER", v.error_msg);
        return -1;
    }

    const LauncherConfig *cfg = ini_get();

    /* 2. Extrai pasta e nome base do VCD (respeitando caixa exata de letras, acentos e espaços) */
    char vcd_dir[256] = {0};
    char vcd_base[128] = {0};

    const char *last_slash = strrchr(game->path, '/');
    if (!last_slash)
        last_slash = strrchr(game->path, '\\');

    if (last_slash) {
        int dir_len = (int)(last_slash - game->path + 1);
        if (dir_len >= (int)sizeof(vcd_dir))
            dir_len = (int)sizeof(vcd_dir) - 1;
        strncpy(vcd_dir, game->path, dir_len);
        vcd_dir[dir_len] = '\0';
        snprintf(vcd_base, sizeof(vcd_base), "%s", last_slash + 1);
    } else {
        strncpy(vcd_dir, "mass:/POPS/", sizeof(vcd_dir) - 1);
        vcd_dir[sizeof(vcd_dir) - 1] = '\0';
        snprintf(vcd_base, sizeof(vcd_base), "%s", game->path);
    }

    /* Remove a extensão final .VCD (preservando o nome original intacto) */
    char *dot = strrchr(vcd_base, '.');
    if (dot && strcasecmp(dot, ".vcd") == 0) {
        *dot = '\0';
    }

    /* 3. Determina a pasta a indicar no argv[0]:
     * Se pops_vcd_dir estiver configurado no launcher.ini, usa-a.
     * Caso contrário, usa a pasta onde o VCD realmente está.
     */
    char target_vcd_dir[256];
    if (cfg && cfg->pops_vcd_dir[0] != '\0') {
        strncpy(target_vcd_dir, cfg->pops_vcd_dir, sizeof(target_vcd_dir) - 1);
        target_vcd_dir[sizeof(target_vcd_dir) - 1] = '\0';
        size_t tlen = strlen(target_vcd_dir);
        if (tlen > 0 && target_vcd_dir[tlen - 1] != '/') {
            if (tlen + 1 < sizeof(target_vcd_dir)) {
                target_vcd_dir[tlen] = '/';
                target_vcd_dir[tlen + 1] = '\0';
            }
        }
    } else {
        strncpy(target_vcd_dir, vcd_dir, sizeof(target_vcd_dir) - 1);
        target_vcd_dir[sizeof(target_vcd_dir) - 1] = '\0';
    }

    /* 4. Constrói o argv[0] fictício seguindo a convenção oficial do POPStarter:
     * Exemplo: <pasta_vcd>/XX.<nome_do_vcd>.ELF
     * Sem criar NENHUMA cópia do executável no dispositivo de armazenamento (Plano A).
     */
    char fake_argv0[320];
    snprintf(fake_argv0, sizeof(fake_argv0), "%sXX.%s.ELF", target_vcd_dir, vcd_base);

    /* 5. Registra o diagnóstico completo no log */
    log_info("================ [POPSTARTER DIAGNOSTICO] ================");
    log_info("Jogo:                  %s", game->title);
    log_info("VCD Alvo:              %s (Existe: %s, Formato VCD: %s)",
             game->path, v.vcd_ok ? "SIM" : "NAO", v.is_vcd_format ? "SIM" : "NAO");
    log_info("POPSTARTER.ELF (Real): %s (%s)", v.popstarter_elf_path, v.popstarter_elf_ok ? "OK" : "AUSENTE");
    log_info("POPS.ELF:              %s (%s)", v.pops_elf_path, v.pops_elf_ok ? "OK" : "AUSENTE");
    log_info("IOPRP252.IMG:          %s (%s)", v.ioprp_path, v.ioprp_ok ? "OK" : "AUSENTE");
    log_info("POPS_IOX.PAK:          %s (%s)", v.pops_iox_path,
             v.pops_iox_ok ? "OK" : (v.has_wrong_pak ? "POPS.PAK ENCONTRADO - RENOMEAR!" : "AUSENTE"));
    log_info("Executavel real:       %s", v.popstarter_elf_path);
    log_info("Plano A (argv ficticio): argc=1");
    log_info("  argv[0] = '%s'", fake_argv0);
    log_info("==========================================================");

    /* 6. Modo de depuração: se debug_pops = 1 no launcher.ini, exibe tela e aguarda confirmação */
    if (cfg && cfg->debug_pops) {
        if (!popstarter_show_debug_screen(v.popstarter_elf_path, fake_argv0, &v)) {
            log_info("POPStarter: lancamento cancelado pelo usuario na tela de depuracao.");
            return 0;
        }
    }

    /* 6b. No modo USB o POPStarter so procura o POPS_IOX.PAK em mass:/POPS/ (documentacao do POPStarter, "usb mode").
     * Ate a 1.0.90 o HUB conferia o arquivo em SYS-LOAD/pops e nao o punha la: tela preta no PCSX2 e no console. */
    if (strncmp(fake_argv0, "mass", 4) == 0 && !check_file_exists("mass:/POPS/POPS_IOX.PAK")) {
        mkdir("mass:/POPS", 0777);
        long copied = pops_copy_file(v.pops_iox_path, "mass:/POPS/POPS_IOX.PAK");
        log_info("POPStarter: POPS_IOX.PAK copiado de %s para mass:/POPS/ (%ld bytes)", v.pops_iox_path, copied);
    }

    /* 7. Mensagem, tarefas de fundo paradas e programa de volta ao HUB no memory card (retorno do POPS com
     * L2+R2+START+SELECT) */
    static const char starting[] = "INICIANDO PLAYSTATION (POPS)...";
    launch_show(game->title, starting);
    launch_stop_tasks("POPStarter");
    launch_prepare_return(game->title, starting);

    /* 8. Desliga os subsistemas */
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

    /* 9. Execução: arquivo POPSTARTER.ELF com fake_argv0 em argv[0]. run_loader recebe {arquivo, argv[0] do programa}.
     * LoadELFFromFile nao serve: poe o caminho do arquivo em argv[0] e o nome do jogo em argv[1]; sem "XX." em
     * argv[0] o POPStarter entra no modo HD e desiste (docs/sources.md, "Abertura de jogos e programas"). */
    char *argv_loader[3];
    argv_loader[0] = v.popstarter_elf_path;
    argv_loader[1] = fake_argv0;
    argv_loader[2] = NULL;

    sbv_patch_disable_prefix_check();
    watchdog_stop(); /* o vigia nao age durante a troca de programa */
    run_loader(2, argv_loader);

    /* So chega aqui se o run_loader voltar */
    char *argv_fake[2];
    argv_fake[0] = fake_argv0;
    argv_fake[1] = NULL;
    int ret = LoadELFFromFile(v.popstarter_elf_path, 1, argv_fake);
    if (ret <= 0) {
        /* Fallback direto com LoadExecPS2 caso LoadELFFromFile retorne */
        char alt_path[320];
        if (strncmp(v.popstarter_elf_path, "mass:/", 6) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass0:/%s", v.popstarter_elf_path + 6);
            LoadELFFromFile(alt_path, 1, argv_fake);
        } else if (strncmp(v.popstarter_elf_path, "mass0:/", 7) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass:/%s", v.popstarter_elf_path + 7);
            LoadELFFromFile(alt_path, 1, argv_fake);
        }
        sceSifExitRpc();
        LoadExecPS2(v.popstarter_elf_path, 1, argv_fake);
    }

    return 0;
}
