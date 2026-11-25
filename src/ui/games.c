/*
 * games.c — Tela "Meus Jogos" (interface NULD com carrossel Cover Flow)
 *
 * Pressionando ○ (CIRCLE) → volta ao Hub principal (SCREEN_HOME).
 * Pressionando △ (TRIANGLE) → abre painel de Opções Neutrino (ou re-escaneia se vazio).
 * L1/R1 → troca filtro (ALL / PS2 / PS1 / APPS) com banner indicador.
 * X → lança o jogo ou aplicativo selecionado.
 */

#include "ui/games.h"
#include "app.h"
#include "games/scan.h"
#include "games/config.h"
#include "games/neutrino.h"
#include "games/popstarter.h"
#include "games/covers_mgr.h"
#include "games/emu_manager.h"
#include "net/net_manager.h"
#include "gfx/cover.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "fs/hdd_manager.h"
#include "fs/filer.h"
#include "util/ini.h"
#include "util/log.h"
#include "util/i18n.h"

#include <libpad.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <kernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

/* ─── Estado ─────────────────────────────────────────────────────────────── */
typedef enum {
    GAMES_MODE_PS2 = 0,
    GAMES_MODE_EMU = 1
} GamesScreenMode;

static GamesScreenMode s_games_mode        = GAMES_MODE_PS2;
static char            s_emu_console_id[32] = {0};

static int   s_sel           = 0;
static int   s_filter        = 0;   /* 0=ALL 1=PS2 2=PS1 3=APPS */
static float s_anim_pos      = 0.0f;
static int   s_frame_cnt     = 0;
static int   s_banner_timer  = 0;   /* Banner temporário ao trocar de filtro */

/* ─── Modos de Visualização (Padrão NULD) ─────────────────────────────────── */
typedef enum {
    VIEW_CAROUSEL = 0,
    VIEW_GRID     = 1,
    VIEW_LIST     = 2,
    VIEW_COUNT    = 3
} GameViewMode;

static int s_view              = VIEW_CAROUSEL;
static int s_view_banner_timer = 0;
static int s_gtop              = 0; /* Primeira linha visível na Grade */
static int s_ltop              = 0; /* Primeira linha visível na Lista */

#define GCOLS 7      /* Grade: 7 colunas de tiles 128px */
#define GPX 168      /* Distância entre centros/início de colunas */
#define GX0 72       /* X inicial da Grade (centralizado para 1280px) */
#define GY0 176      /* Y inicial da Grade */
#define GPY 220      /* Distância vertical entre linhas da Grade */

#define LROW 52      /* Lista: altura de cada linha em pixels */
#define LX 64        /* Margem esquerda da Lista */
#define LWID 656     /* Largura da coluna de itens da Lista */
#define LY0 166      /* Y inicial da Lista */
#define LVIS 8       /* 8 linhas visíveis simultaneamente */
#define LCX 880      /* Posição X da capa grande na direita */
#define LCY 182      /* Posição Y da capa grande na direita */

static int        s_options_open = 0;
static int        s_opt_row      = 0;
static GameConfig s_current_cfg;
static char       s_opt_msg[64]  = {0};
static int        s_opt_msg_timer = 0;

static int  s_error_modal_open = 0;
static char s_error_title[64]  = {0};
static char s_error_msg1[128]  = {0};
static char s_error_msg2[128]  = {0};
static char s_error_msg3[128]  = {0};


static const char *s_filter_titles[] = {
    "TODOS OS JOGOS E APPS",
    "JOGOS PLAYSTATION 2",
    "JOGOS PLAYSTATION 1",
    "APLICATIVOS E HOMEBREWS"
};

/* ─── Helpers ────────────────────────────────────────────────────────────── */

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 1, rgb);
    gfx_rect(x,         y + h - 1, w, 1, rgb);
    gfx_rect(x,         y,         1, h, rgb);
    gfx_rect(x + w - 1, y,         1, h, rgb);
}

static void frame2(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 2, rgb);
    gfx_rect(x,         y + h - 2, w, 2, rgb);
    gfx_rect(x,         y,         2, h, rgb);
    gfx_rect(x + w - 2, y,         2, h, rgb);
}

static int tag(int x, const char *t, int icon, unsigned edge, unsigned ink, int filled)
{
    int pad = (icon != -1) ? 8 + 18 + 6 : 12;
    int w   = pad + gfx_text_width(&gfx_font_mono, t) + 12;
    if (filled) {
        gfx_rect(x, 86, w, 26, edge);
        ink = BG;
    } else {
        frame1(x, 86, w, 26, edge);
    }
    if (icon >= 0)
        gfx_icon(icon, x + 8, 90, ink);
    gfx_text(&gfx_font_mono, x + pad, 91, t, ink);
    return x + w + 10;
}

static const float s_circ_dx[34] = {
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f
};
static const float s_circ_dy[34] = {
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f
};

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    const int y = 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float rx[34], ry[34];
        float cx = (float)(x - 13), cy = (float)(y + 13);
        for (int i = 0; i < 34; i++) {
            rx[i] = cx + s_circ_dx[i];
            ry[i] = cy + s_circ_dy[i];
        }
        gfx_stroke(rx, ry, 34, 1.2f, LABEL);
        gfx_icon(key_icon, (int)cx - 7, (int)cy - 7, ACID);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

static void fit(const gfx_font *f, const char *s, int max_w, char *out, int n)
{
    snprintf(out, n, "%s", s ? s : "");
    for (int len = strlen(out); gfx_text_width(f, out) > max_w && len > 4; len--)
        strcpy(out + len - 4, "...");
}

/* ─── API pública ─────────────────────────────────────────────────────────── */

void games_init(void)
{
    covers_mgr_init();
    games_scan_init();
    s_sel               = 0;
    s_filter            = 0;
    s_gtop              = 0;
    s_ltop              = 0;
    s_anim_pos          = 0.0f;
    s_frame_cnt         = 0;
    s_banner_timer      = 0;
    s_view_banner_timer = 0;
    s_options_open      = 0;
    s_opt_row           = 0;
    log_info("Games: inicializado com suporte a Carrossel, Grade e Lista (NULD views)");
}

static GamePlatform active_filter(void)
{
    return PLATFORM_ALL;
}

static int current_games_count(void)
{
    if (s_games_mode == GAMES_MODE_EMU) {
        return emu_get_game_count(s_emu_console_id);
    }
    return games_get_count(active_filter());
}

static const GameItem *current_game_at(int idx)
{
    if (s_games_mode == GAMES_MODE_EMU) {
        return emu_get_game_at(s_emu_console_id, idx);
    }
    return games_get_at(active_filter(), idx);
}

void games_enter_normal(void)
{
    s_games_mode = GAMES_MODE_PS2;
    s_emu_console_id[0] = '\0';
    s_sel = 0;
    s_anim_pos = 0.0f;
    s_gtop = 0;
    s_ltop = 0;
}

void games_enter_emulator(const char *console_id)
{
    s_games_mode = GAMES_MODE_EMU;
    if (console_id) {
        strncpy(s_emu_console_id, console_id, sizeof(s_emu_console_id) - 1);
        s_emu_console_id[sizeof(s_emu_console_id) - 1] = '\0';
    } else {
        s_emu_console_id[0] = '\0';
    }
    covers_emu_session_clear(s_emu_console_id);
    covers_start_downloader();
    s_sel = 0;
    s_anim_pos = 0.0f;
    s_gtop = 0;
    s_ltop = 0;

    /* Carrega ROMs do console selecionado para a lista de exibição */
    emu_load_console_roms(s_emu_console_id);

    /* Restaura o último jogo se disponível */
    const LauncherConfig *cfg = ini_get();
    if (cfg && cfg->last_emu_game[0] != '\0' && strcasecmp(cfg->last_emu_console, s_emu_console_id) == 0) {
        int cnt = emu_get_game_count(s_emu_console_id);
        for (int i = 0; i < cnt; i++) {
            const GameItem *item = emu_get_game_at(s_emu_console_id, i);
            if (item && strcmp(item->filename, cfg->last_emu_game) == 0) {
                s_sel = i;
                s_anim_pos = (float)i;
                break;
            }
        }
    }

    /* Inicia rede e download automático de capas do emulador se configurado */
    if (cfg && cfg->cover_download) {
        covers_emu_session_clear(s_emu_console_id);
        net_manager_ensure_started();
        covers_start_downloader();
    }
}

int games_is_emulator_mode(void)
{
    return (s_games_mode == GAMES_MODE_EMU);
}

const char *games_get_emulator_console(void)
{
    return s_emu_console_id;
}

void games_update(float dt)
{
    (void)dt;
    s_frame_cnt++;
    if (s_banner_timer > 0)
        s_banner_timer--;
    if (s_view_banner_timer > 0)
        s_view_banner_timer--;
    if (s_opt_msg_timer > 0)
        s_opt_msg_timer--;

    /* 0. Modal de Erro / Alerta (ex: Neutrino não encontrado em SYS-LOAD) */
    if (s_error_modal_open) {
        if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_CIRCLE) ||
            pad_pressed(PAD_TRIANGLE) || pad_pressed(PAD_START)) {
            s_error_modal_open = 0;
            sound_play(SFX_PANEL, 70);
        }
        return;
    }

    /* ○ (CIRCLE) → Volta ao nível anterior */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        if (s_options_open) {
            s_options_open = 0;
            return;
        }
        if (s_games_mode == GAMES_MODE_EMU) {
            app_goto(SCREEN_EMULATORS);
        } else {
            app_goto(SCREEN_HOME);
        }
        return;
    }

    /* ── Painel de Opções por Jogo (Menu de Triângulo NULD) ─────────────────── */
    if (s_options_open) {
        if (pad_pressed(PAD_UP)) {
            if (s_opt_row > 0) { s_opt_row--; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_opt_row < 10) { s_opt_row++; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }

        int dir = 0;
        if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_CROSS)) dir = 1;
        else if (pad_pressed(PAD_LEFT)) dir = -1;

        if (dir != 0) {
            sound_play(SFX_MOVE, 70);
            switch (s_opt_row) {
                case 0: /* Motor de Lançamento (0 = Neutrino, 1 = OPL) */
                    s_current_cfg.runner = !s_current_cfg.runner;
                    break;
                case 1: /* Cheats (Ativo somente com motor OPL) */
                    if (s_current_cfg.runner == 1) {
                        s_current_cfg.cheats_enabled = !s_current_cfg.cheats_enabled;
                    } else {
                        sound_play(SFX_EDGE, 80);
                    }
                    break;
                case 2: /* Vídeo (0=Predet. 480p, 1=Nativo, 2=480p, 3=1080i) */
                    s_current_cfg.video_mode = (s_current_cfg.video_mode + dir + 4) % 4;
                    break;
                case 3: /* Compatibilidade de vídeo (0=Não, 1=Sim) */
                    s_current_cfg.video_compat = !s_current_cfg.video_compat;
                    break;
                case 4: /* Memory card (0=Predet., 1=Virtual jogo, 2=Física slot 1, 3=Virtual compart.) */
                    s_current_cfg.mc_mode = (s_current_cfg.mc_mode + dir + 4) % 4;
                    break;
                case 5: /* Leitura rápida (0) */
                    s_current_cfg.gc_fast_read = !s_current_cfg.gc_fast_read;
                    break;
                case 6: /* Leitura síncrona (2) */
                    s_current_cfg.gc_sync_read = !s_current_cfg.gc_sync_read;
                    break;
                case 7: /* Sem hooks de syscalls (3) */
                    s_current_cfg.gc_unhook = !s_current_cfg.gc_unhook;
                    break;
                case 8: /* Emular DVD-DL (5) */
                    s_current_cfg.gc_emul_dl = !s_current_cfg.gc_emul_dl;
                    break;
                case 9: /* Corrigir buffer overrun (7) */
                    s_current_cfg.gc_fix_overrun = !s_current_cfg.gc_fix_overrun;
                    break;
                case 10: /* Buscar Capa */
                    if (pad_pressed(PAD_CROSS)) {
                        const GameItem *sg = games_get_at(s_filter, s_sel);
                        if (sg) {
                            char res_msg[64] = "";
                            covers_manual_search(sg->game_id, sg->platform, res_msg, sizeof(res_msg));
                            strncpy(s_opt_msg, res_msg, sizeof(s_opt_msg) - 1);
                            s_opt_msg[sizeof(s_opt_msg) - 1] = '\0';
                            s_opt_msg_timer = 180;
                            sound_play(SFX_CONFIRM, 85);
                        }
                    }
                    break;
            }
        }

        /* Fechar e salvar com Círculo ou Triângulo */
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            sound_play(SFX_CONFIRM, 85);
            game_config_save(&s_current_cfg);
            s_options_open = 0;
            return;
        }
        return;
    }

    /* ── L1 / R1 Troca de Filtros (Desativado: Meus Jogos é exclusivo para jogos PS2) ── */

    int total = current_games_count();
    if (s_sel >= total && total > 0)
        s_sel = total - 1;

    /* ── Sem jogos no filtro atual ────────────────────────────────────────── */
    if (total == 0) {
        s_sel = 0;
        /* △ → Re-escanear dispositivos e pastas */
        if (pad_pressed(PAD_TRIANGLE)) {
            sound_play(SFX_CONFIRM, 70);
            if (s_games_mode == GAMES_MODE_EMU) {
                emu_manager_rescan();
            } else {
                games_scan_all();
            }
        }
        return;
    }

    /* ── Troca de Vista: [□] Quadrado (Carrossel -> Grade -> Lista) ────────── */
    if (pad_pressed(PAD_SQUARE)) {
        s_view = (s_view + 1) % VIEW_COUNT;
        s_view_banner_timer = 70;
        sound_play(SFX_PANEL, 70);

        /* Ajusta imediatamente os limites da nova visualização */
        if (s_sel / GCOLS < s_gtop)     s_gtop = s_sel / GCOLS;
        if (s_sel / GCOLS > s_gtop + 1) s_gtop = s_sel / GCOLS - 1;
        if (s_gtop < 0) s_gtop = 0;

        s_ltop = (s_sel - 4 > total - LVIS) ? (total - LVIS) : (s_sel - 4);
        if (s_ltop < 0) s_ltop = 0;
    }

    /* ── Navegação de Jogos (Específica por Vista, padrão NULD) ────────────── */
    int step = 0;
    if (s_view == VIEW_CAROUSEL) {
        if (pad_pressed(PAD_LEFT)) {
            if (s_sel > 0) step = -1;
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_RIGHT)) {
            if (s_sel < total - 1) step = 1;
            else sound_play(SFX_EDGE, 80);
        }
    } else if (s_view == VIEW_GRID) {
        if (pad_pressed(PAD_LEFT)) {
            if (s_sel > 0) step = -1;
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_RIGHT)) {
            if (s_sel < total - 1) step = 1;
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_UP)) {
            if (s_sel >= GCOLS) step = -GCOLS;
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_sel + GCOLS < total) {
                step = GCOLS;
            } else {
                int last_row_start = (total - 1) / GCOLS * GCOLS;
                if (s_sel < last_row_start)
                    step = (total - 1) - s_sel;
                else
                    sound_play(SFX_EDGE, 80);
            }
        }
    } else if (s_view == VIEW_LIST) {
        if (pad_pressed(PAD_UP)) {
            if (s_sel > 0) step = -1;
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_sel < total - 1) step = 1;
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_sel > 0) step = (s_sel >= LVIS) ? -LVIS : -s_sel;
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_RIGHT)) {
            if (s_sel < total - 1) step = (s_sel + LVIS < total) ? LVIS : (total - 1 - s_sel);
            else sound_play(SFX_EDGE, 80);
        }
    }

    if (step != 0) {
        s_sel += step;
        sound_play(SFX_MOVE, 70);
    }

    /* Atualiza limites de visualização da Grade e Lista */
    if (s_sel / GCOLS < s_gtop)     s_gtop = s_sel / GCOLS;
    if (s_sel / GCOLS > s_gtop + 1) s_gtop = s_sel / GCOLS - 1;
    if (s_gtop < 0) s_gtop = 0;

    s_ltop = (s_sel - 4 > total - LVIS) ? (total - LVIS) : (s_sel - 4);
    if (s_ltop < 0) s_ltop = 0;

    s_anim_pos += ((float)s_sel - s_anim_pos) * 0.25f;

    /* X → Lançar item selecionado */
    if (pad_pressed(PAD_CROSS)) {
        const GameItem *g = current_game_at(s_sel);
        if (g) {
            sound_play(SFX_CONFIRM, 85);
            if (s_games_mode == GAMES_MODE_EMU) {
                emu_launch_game(s_emu_console_id, g);
                return;
            }
            if (g->runner == RUNNER_ELF) {
                log_info("Games: executando App ELF: %s", g->path);
                filer_launch_elf(g->path);
                return;
            } else if (g->platform == PLATFORM_PS2) {
                game_config_load(g->game_id, &s_current_cfg);

                int is_zso = (strstr(g->filename, ".zso") != NULL || strstr(g->filename, ".ZSO") != NULL);
                int use_opl = (s_current_cfg.runner == 1 || g->device == DEV_SMB || is_zso);

                if (use_opl) {
                    char opl_path[256];
                    if (opl_find_elf(opl_path, sizeof(opl_path)) != 0) {
                        if (is_zso) {
                            s_error_modal_open = 1;
                            sound_play(SFX_EDGE, 80);
                            snprintf(s_error_title, sizeof(s_error_title), "OPL Requerido (ZSO)");
                            snprintf(s_error_msg1,  sizeof(s_error_msg1),  "Formato ZSO requer motor OPL.");
                            snprintf(s_error_msg2,  sizeof(s_error_msg2),  "%s", "mass:/SYS-LOAD/opl/OPNPS2LD.ELF");
                            snprintf(s_error_msg3,  sizeof(s_error_msg3),  "Copie o OPL para a pasta SYS-LOAD/opl.");
                            return;
                        } else if (g->device == DEV_SMB) {
                            s_error_modal_open = 1;
                            sound_play(SFX_EDGE, 80);
                            snprintf(s_error_title, sizeof(s_error_title), "Execucao SMB Requer OPL");
                            snprintf(s_error_msg1,  sizeof(s_error_msg1),  "Neutrino suporta apenas rede UDPBD.");
                            snprintf(s_error_msg2,  sizeof(s_error_msg2),  "%s", "mass:/SYS-LOAD/opl/OPNPS2LD.ELF");
                            snprintf(s_error_msg3,  sizeof(s_error_msg3),  "%s", "Copie o OPL para a pasta SYS-LOAD/opl.");
                            return;
                        } else {
                            log_warn("Motor OPL selecionado mas OPNPS2LD.ELF nao encontrado. Usando Neutrino como fallback...");
                            use_opl = 0;
                        }
                    }
                }

                if (use_opl) {
                    int ret = opl_launch(g, &s_current_cfg);
                    if (ret != 0) {
                        s_error_modal_open = 1;
                        sound_play(SFX_EDGE, 80);
                        snprintf(s_error_title, sizeof(s_error_title), "%s", "Erro ao Iniciar");
                        snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%s", "Falha ao executar o OPL.");
                        s_error_msg2[0] = '\0';
                        s_error_msg3[0] = '\0';
                    }
                    return;
                }

                /* Lançamento padrão com Neutrino */
                char elf_path[256];
                if (neutrino_find_elf(elf_path, sizeof(elf_path)) != 0) {
                    s_error_modal_open = 1;
                    sound_play(SFX_EDGE, 80);
                    snprintf(s_error_title, sizeof(s_error_title), "%s", i18n("err.neutrino_title"));
                    snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%s", i18n("err.neutrino_msg1"));
                    snprintf(s_error_msg2,  sizeof(s_error_msg2),  "%s", "mass:/SYS-LOAD/neutrino/neutrino.elf");
                    snprintf(s_error_msg3,  sizeof(s_error_msg3),  "%s", i18n("err.neutrino_msg3"));
                    return;
                }
                int ret = neutrino_launch(g, &s_current_cfg);
                if (ret != 0) {
                    s_error_modal_open = 1;
                    sound_play(SFX_EDGE, 80);
                    snprintf(s_error_title, sizeof(s_error_title), "%s", "Erro ao Iniciar");
                    snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%s", "Falha ao executar o Neutrino.");
                    s_error_msg2[0] = '\0';
                    s_error_msg3[0] = '\0';
                }
            } else if (g->platform == PLATFORM_PS1) {
                if (g->device == DEV_SMB) {
                    s_error_modal_open = 1;
                    sound_play(SFX_EDGE, 80);
                    snprintf(s_error_title, sizeof(s_error_title), "POPStarter SMB");
                    snprintf(s_error_msg1,  sizeof(s_error_msg1),  "Jogos de PS1 via rede SMB necessitam");
                    snprintf(s_error_msg2,  sizeof(s_error_msg2),  "de configuracao SMBCONFIG.DAT no POPS.");
                    snprintf(s_error_msg3,  sizeof(s_error_msg3),  "Copie os jogos PS1 para USB (mass:/POPS).");
                    return;
                }
                PopsValidation pv;
                if (popstarter_validate(g, &pv) != 0) {
                    s_error_modal_open = 1;
                    sound_play(SFX_EDGE, 80);
                    snprintf(s_error_title, sizeof(s_error_title), "POPStarter");
                    snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%s", pv.error_msg);
                    s_error_msg2[0] = '\0';
                    s_error_msg3[0] = '\0';
                    return;
                }
                if (popstarter_launch(g) != 0) {
                    s_error_modal_open = 1;
                    sound_play(SFX_EDGE, 80);
                    snprintf(s_error_title, sizeof(s_error_title), "%s", "Erro ao Iniciar");
                    snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%s", "Falha ao executar o POPStarter.");
                    s_error_msg2[0] = '\0';
                    s_error_msg3[0] = '\0';
                }
            }
        }
    }

    /* △ → Opções do jogo selecionado (se PS2) ou re-escanear */
    if (pad_pressed(PAD_TRIANGLE)) {
        if (s_games_mode == GAMES_MODE_EMU) {
            sound_play(SFX_CONFIRM, 70);
            covers_emu_session_clear(s_emu_console_id);
            emu_scan_console(s_emu_console_id);
            if (ini_get() && ini_get()->cover_download) {
                net_manager_ensure_started();
                covers_start_downloader();
            }
            return;
        }
        const GameItem *g = current_game_at(s_sel);
        if (g && g->platform == PLATFORM_PS2) {
            sound_play(SFX_PANEL, 70);
            game_config_load(g->game_id, &s_current_cfg);
            s_options_open = 1;
            s_opt_row      = 0;
        } else {
            sound_play(SFX_CONFIRM, 70);
            games_scan_all();
        }
    }
}

/* ─── Cache e Carregamento de Capas (.c16) ────────────────────────────────── */

static inline int is_pops_mode(void)
{
    return (s_games_mode == GAMES_MODE_EMU &&
            (strcasecmp(s_emu_console_id, "POPS") == 0 || strcasecmp(s_emu_console_id, "PS1") == 0));
}

/* ─── Desenho da capa ─────────────────────────────────────────────────────── */

static void draw_cover_card(const GameItem *g, int x, int y, int w, int h, int is_sel)
{
    int is_pops = is_pops_mode();
    int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));

    /* Se tiver jogo, desenha a capa real via covers_get_texture (funciona para card central e laterais) */
    if (g && (g->game_id[0] != '\0' || g->filename[0] != '\0')) {
        char cover_key[64];
        if (s_games_mode == GAMES_MODE_EMU && g->filename[0] != '\0') {
            /* Em emulador, a capa se relaciona diretamente com o nome do arquivo da ROM */
            /* Ex: "Fighting Force.VCD" -> stem "Fighting Force" */
            strncpy(cover_key, g->filename, sizeof(cover_key) - 1);
            cover_key[sizeof(cover_key) - 1] = '\0';
            char *dot = strrchr(cover_key, '.');
            if (dot) *dot = '\0';
        } else {
            strncpy(cover_key, g->game_id, sizeof(cover_key) - 1);
            cover_key[sizeof(cover_key) - 1] = '\0';
        }

        int tex_w = 0, tex_h = 0;
        void *pix = covers_get_texture(cover_key, is_sel, sq, &tex_w, &tex_h);

        if (pix) {
            if (is_sel) {
                theme_cover_update((const unsigned short *)pix, tex_w, tex_h);
            }
            gfx_image(pix, tex_w, tex_h, x, y, w, h);
            frame1(x, y, w, h, is_sel ? 0x3A4150 : 0x232833);
            return;
        }
    }

    int a = 0x80;
    gfx_alpha(a);
    gfx_rect(x, y, w, h, 0x11141A);
    gfx_scissor(x, y, x + w - 1, y + h - 1);

    for (int d = -h; d < w; d += 14)
        gfx_line(x + d, y + h, x + d + h, y, TEXT, a / 9, a / 9);

    gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);
    gfx_alpha(a);

    int top_bar_h = (int)(32.0f * (float)w / 256.0f);
    gfx_rect(x, y, w, top_bar_h, 0x06070A);

    const char *header_label = "PlayStation.2";
    if (is_pops || (g && g->platform == PLATFORM_PS1)) header_label = "PlayStation";
    else if (g && g->platform == PLATFORM_APPS) header_label = "PlayStation Homebrew";
    gfx_text(&gfx_font_ui, x + 10, y + 6, header_label, TEXT);

    if (g) {
        int ic = UI_DVD_18;
        if (is_pops || g->platform == PLATFORM_PS1) ic = UI_CD_18;
        else if (g->platform == PLATFORM_APPS) ic = UI_CHIP_18;

        if (!is_pops) {
            gfx_icon(ic, x + 12, y + h - 30, is_sel ? ACID : LABEL);
            if (w >= 160)
                gfx_text(&gfx_font_mono, x + 38, y + h - 28, g->game_id, LABEL);
        }

        char t1[32] = {0}, t2[32] = {0};
        if (w < 160) {
            fit(&gfx_font_ui, g->title, w - 20, t1, sizeof(t1));
        } else {
            snprintf(t1, sizeof(t1), "%.18s", g->title);
            if (strlen(g->title) > 18)
                snprintf(t2, sizeof(t2), "%.18s", g->title + 18);
        }

        int ty = y + h / 2 - 12;
        gfx_text(&gfx_font_ui, x + (w < 160 ? 10 : 16), ty, t1, TEXT);
        if (t2[0] && w >= 160)
            gfx_text(&gfx_font_ui, x + 16, ty + 20, t2, TEXT);
    } else {
        if (!is_pops) {
            gfx_icon(UI_DISC_24, x + 16, y + 16, LABEL);
            if (w >= 160)
                gfx_text(&gfx_font_mono, x + 44, y + 18, "DISC", LABEL);
            gfx_text(&gfx_font_ui,
                     x + w / 2 - gfx_text_width(&gfx_font_ui, "No disc") / 2,
                     y + h / 2 - 6, "No disc", TEXT2);
        }
    }

    frame1(x, y, w, h, is_sel ? 0x3A4150 : 0x232833);
}

void games_draw(void)
{
    covers_frame_tick();

    int             total    = current_games_count();
    const GameItem *sel_game = current_game_at(s_sel);

    /* 1. Fundo NULD */
    splash_floor(s_frame_cnt / 120.0f, TEXT, 0x12);

    /* 2. Emblema + Título + Badges */
    splash_mark(92.0f, 73.0f, 24.0f);

    if (sel_game) {
        char title_buf[64];
        snprintf(title_buf, sizeof(title_buf), "%.36s", sel_game->title);
        gfx_text(&gfx_font_title, 140, 34, title_buf, TEXT);

        int bx = 140;
        if (sel_game->game_id[0])
            bx = tag(bx, sel_game->game_id, -1, EDGE, TEXT2, 0);

        int media_ic = (sel_game->platform == PLATFORM_PS1) ? UI_CD_18 :
                       (sel_game->platform == PLATFORM_APPS) ? UI_CHIP_18 : UI_DVD_18;
        const char *media_lbl = (sel_game->platform == PLATFORM_PS1) ? "CD" :
                                (sel_game->platform == PLATFORM_APPS) ? "ELF" : "DVD";
        if (s_games_mode == GAMES_MODE_EMU) {
            media_ic = UI_CHIP_18;
            media_lbl = "ROM";
        }
        bx = tag(bx, media_lbl, media_ic, EDGE, TEXT, 0);

        const char *dev_lbl = "USB";
        if (s_games_mode == GAMES_MODE_EMU) {
            dev_lbl = emu_get_console_name(s_emu_console_id);
        } else {
            if (sel_game->device == DEV_MX4SIO) dev_lbl = "MX4SIO";
            else if (sel_game->device == DEV_HDD) dev_lbl = "HDD";
            else if (sel_game->device == DEV_HOST) dev_lbl = "HOST";
            else if (sel_game->device == DEV_OTHER) dev_lbl = "MC0";
            else if (sel_game->device == DEV_SMB) dev_lbl = "SMB";
        }
        bx = tag(bx, dev_lbl,  UI_USB_18,  ACID, ACID, 0);
        bx = tag(bx, (s_games_mode == GAMES_MODE_EMU) ? "240p/480i" : "480p", UI_CHIP_18, EDGE, TEXT, 0);
        (void)bx;

        const char *mc_title = (s_games_mode == GAMES_MODE_EMU) ? "Save & Retorno" : "Virtual memory card";
        const char *mc_sub   = (s_games_mode == GAMES_MODE_EMU) ? "L2+R2+START+SELECT -> HUB" : "CREATED ON FIRST PLAY (8 MB)";
        int w_title = gfx_text_width(&gfx_font_ui, mc_title);
        int w_sub   = gfx_text_width(&gfx_font_mono, mc_sub);
        int max_w   = (w_title > w_sub) ? w_title : w_sub;
        int cw      = 18 + 64 + 14 + max_w + 18;
        int cx2     = GFX_W - 64 - cw;
        int sx      = cx2 + 18, sy = 48;

        gfx_rect(cx2, 36, cw, 88, PANEL);
        frame1(cx2, 36, cw, 88, EDGE);
        gfx_icon((s_games_mode == GAMES_MODE_EMU) ? UI_CHIP_18 : UI_MEMCARD_48, sx + 8, sy + 4, ACID);
        gfx_text(&gfx_font_ui,   cx2 + 96, 58, mc_title, TEXT);
        gfx_text(&gfx_font_mono, cx2 + 96, 82, mc_sub, LABEL);
    } else {
        if (s_games_mode == GAMES_MODE_EMU) {
            gfx_text(&gfx_font_title, 140, 34, emu_get_console_name(s_emu_console_id), TEXT);
            gfx_text(&gfx_font_mono, 140, 86, "Nenhuma ROM encontrada na pasta do console em EMULADORES/.", LABEL);
        } else {
            gfx_text(&gfx_font_title, 140, 34, "Meus Jogos", TEXT);

            const char *empty_desc = "Nenhum jogo encontrado. Conecte USB ou aguarde o HDD.";
            HddState h_st = hdd_manager_get_state();
            if (h_st == HDD_STATE_IDLE) {
                empty_desc = "Disco Rigido em repouso. Insira dispositivo USB ou carregue o HDD.";
            } else if (h_st == HDD_STATE_LOADING) {
                empty_desc = "Carregando jogos do HDD ATA... Aguarde a conclusao.";
            } else if (h_st == HDD_STATE_NO_DISK) {
                empty_desc = "Nenhum disco ATA conectado. Insira um pendrive USB em /DVD ou /CD.";
            }
            if (s_filter == 1 && h_st == HDD_STATE_READY)      empty_desc = "Nenhum jogo de PS2 (.ISO/.ZSO) encontrado em USB ou HDD (+OPL/DVD).";
            else if (s_filter == 2 && h_st == HDD_STATE_READY) empty_desc = "Nenhum jogo de PS1 (.VCD / POPStarter) encontrado em USB ou HDD.";
            else if (s_filter == 3 && h_st == HDD_STATE_READY) empty_desc = "Nenhum aplicativo homebrew (.ELF) encontrado em /APPS.";

            gfx_text(&gfx_font_mono, 140, 86, empty_desc, LABEL);
        }
    }

    gfx_rect(64, 138, GFX_W - 128, 1, EDGE);

    /* 3. Desenho de acordo com a Vista Ativa (Carrossel, Grade, Lista) */
    int is_pops = is_pops_mode();
    if (total == 0) {
        int ctx = GFX_W / 2;
        int cy  = CAROUSEL_CY;
        int cur_w = COVER_LW;
        int cur_h = is_pops ? COVER_LW : COVER_LH;
        int cx3 = ctx - cur_w / 2;
        int cy_top = cy - cur_h / 2;
        if (!is_pops) {
            draw_cover_card(NULL, cx3, cy_top, cur_w, cur_h, 1);
        }
        gfx_text(&gfx_font_mono, ctx - 150, cy_top + cur_h + 16, "Pressione /\\ para re-escanear", LABEL);
    } else if (s_view == VIEW_CAROUSEL) {
        /* ── Vista 1: Carrossel (Cover Flow Horizontal) ─────────────────── */
        int cy  = CAROUSEL_CY;
        int ctx = GFX_W / 2;

        int cur_sq = is_pops || (sel_game && (sel_game->platform == PLATFORM_PS1 || sel_game->platform == PLATFORM_APPS));
        int cur_w  = COVER_LW;
        int cur_h  = cur_sq ? COVER_LW : COVER_LH;
        int cy_top = cy - cur_h / 2;

        int side_w = COVER_SW;
        int side_h = is_pops ? COVER_SW : COVER_SH;
        int side_y = cy - side_h / 2;

        if (s_sel >= 2) {
            const GameItem *g = current_game_at(s_sel - 2);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = sq ? COVER_SW : COVER_SH;
            draw_cover_card(g, ctx - CAROUSEL_D * 2 - side_w / 2, cy - sh / 2, side_w, sh, 0);
        }
        if (s_sel >= 1) {
            const GameItem *g = current_game_at(s_sel - 1);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = sq ? COVER_SW : COVER_SH;
            draw_cover_card(g, ctx - CAROUSEL_D - side_w / 2, cy - sh / 2, side_w, sh, 0);
        } else if (!is_pops) {
            draw_cover_card(NULL, ctx - CAROUSEL_D - side_w / 2, side_y, side_w, side_h, 0);
        }

        if (s_sel + 1 < total) {
            const GameItem *g = current_game_at(s_sel + 1);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = sq ? COVER_SW : COVER_SH;
            draw_cover_card(g, ctx + CAROUSEL_D - side_w / 2, cy - sh / 2, side_w, sh, 0);
        }
        if (s_sel + 2 < total) {
            const GameItem *g = current_game_at(s_sel + 2);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = sq ? COVER_SW : COVER_SH;
            draw_cover_card(g, ctx + CAROUSEL_D * 2 - side_w / 2, cy - sh / 2, side_w, sh, 0);
        }

        if (sel_game) {
            int cx3    = ctx - cur_w / 2;
            splash_hud(cx3 - 12, cy_top - 12, cur_w + 24, cur_h + 24, 30);
            draw_cover_card(sel_game, cx3, cy_top, cur_w, cur_h, 1);
        }
    } else if (s_view == VIEW_GRID) {
        /* ── Vista 2: Grade / Cuadrícula (7 Colunas, 2 Linhas visíveis) ─── */
        int start_row = s_gtop;
        int end_row   = s_gtop + 2;

        /* Passo 1: Desenha os cards normais (não focados) */
        for (int r = start_row; r < end_row; r++) {
            for (int col = 0; col < GCOLS; col++) {
                int idx = r * GCOLS + col;
                if (idx >= total) break;
                if (idx == s_sel) continue;

                const GameItem *g = current_game_at(idx);
                if (!g) continue;

                int sq = is_pops || (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS);
                int w  = COVER_HW;
                int h  = sq ? COVER_HW : COVER_HH;
                int x  = GX0 + col * GPX;
                int y  = GY0 + (r - s_gtop) * GPY + (COVER_HH - h) / 2;

                draw_cover_card(g, x, y, w, h, 0);
            }
        }

        /* Passo 2: Desenha o card focado em escala 1.12x com cantos HUD em Acid Neon */
        if (sel_game) {
            int sel_r = s_sel / GCOLS;
            int sel_c = s_sel % GCOLS;
            if (sel_r >= s_gtop && sel_r < s_gtop + 2) {
                int sq     = is_pops || (sel_game->platform == PLATFORM_PS1 || sel_game->platform == PLATFORM_APPS);
                int base_w = COVER_HW;
                int base_h = sq ? COVER_HW : COVER_HH;
                int w      = (int)(base_w * 1.12f);
                int h      = (int)(base_h * 1.12f);
                int cell_x = GX0 + sel_c * GPX;
                int cell_y = GY0 + (sel_r - s_gtop) * GPY + (COVER_HH - base_h) / 2;
                int x      = cell_x + (base_w - w) / 2;
                int y      = cell_y + (base_h - h) / 2;

                splash_hud(x - 8, y - 8, w + 16, h + 16, 20);
                draw_cover_card(sel_game, x, y, w, h, 1);
            }
        }

        /* Barra de rolagem lateral sutil para a Grade */
        int total_rows = (total + GCOLS - 1) / GCOLS;
        if (total_rows > 2) {
            int track_h = 2 * GPY - 36;
            int bar_h   = track_h * 2 / total_rows;
            if (bar_h < 24) bar_h = 24;
            int bar_y   = GY0 + (track_h - bar_h) * s_gtop / (total_rows - 2);
            gfx_rect(GX0 + GCOLS * GPX - 40 + 20, GY0, 2, track_h, EDGE);
            gfx_rect(GX0 + GCOLS * GPX - 40 + 20, bar_y, 2, bar_h, ACID);
        }
    } else if (s_view == VIEW_LIST) {
        /* ── Vista 3: Lista (8 Linhas verticais + Capa grande à direita) ── */
        int first = s_ltop;
        int last  = s_ltop + LVIS;

        for (int idx = first; idx < last && idx < total; idx++) {
            const GameItem *g = current_game_at(idx);
            if (!g) continue;

            int r           = idx - s_ltop;
            int y           = LY0 + r * LROW;
            int is_item_sel = (idx == s_sel);
            int cy_row      = y + (LROW - 6) / 2;

            if (is_item_sel) {
                gfx_rect(LX, y, LWID, LROW - 6, ROW);
                gfx_rect(LX, y, 4, LROW - 6, ACID);
                frame1(LX, y, LWID, LROW - 6, EDGE);
            } else {
                frame1(LX, y, LWID, LROW - 6, 0x161A22);
            }

            int ic = UI_DVD_18;
            if (g->platform == PLATFORM_PS1) ic = UI_CD_18;
            else if (g->platform == PLATFORM_APPS) ic = UI_CHIP_18;
            gfx_icon(ic, LX + 20, cy_row - 9, is_item_sel ? ACID : LABEL);

            char t[96];
            fit(&gfx_font_ui, g->title, LWID - 210, t, sizeof(t));
            gfx_text(&gfx_font_ui, LX + 52, cy_row - 11, t, is_item_sel ? TEXT : TEXT2);

            int sw = gfx_text_width(&gfx_font_mono, g->game_id);
            gfx_text(&gfx_font_mono, LX + LWID - 20 - sw, cy_row - 9, g->game_id, is_item_sel ? TEXT2 : LABEL);
        }

        /* Barra de rolagem sutil para a Lista */
        if (total > LVIS) {
            int track_h = LVIS * LROW - 6;
            int bar_h   = track_h * LVIS / total;
            if (bar_h < 24) bar_h = 24;
            int bar_y   = LY0 + (track_h - bar_h) * s_ltop / (total - LVIS);
            gfx_rect(LX + LWID + 6, LY0, 2, track_h, EDGE);
            gfx_rect(LX + LWID + 6, bar_y, 2, bar_h, ACID);
        }

        /* Capa grande do jogo selecionado à direita com cantos HUD */
        if (sel_game) {
            int sq       = is_pops || (sel_game->platform == PLATFORM_PS1 || sel_game->platform == PLATFORM_APPS);
            int cw       = COVER_LW;
            int ch       = sq ? COVER_LW : COVER_LH;
            int cy_cover = LCY + (COVER_LH - ch) / 2;
            splash_hud(LCX - 12, cy_cover - 12, cw + 24, ch + 24, 30);
            draw_cover_card(sel_game, LCX, cy_cover, cw, ch, 1);
        }
    }

    /* 4. Status do Downloader de Capas (Estilo NULD no rodape inferior esquerdo) */
    int dl_done = 0, dl_total = 0, dl_got = 0;
    int dl_state = covers_get_dl_status(&dl_done, &dl_total, &dl_got);
    static int dl_fade = 240;
    if (dl_state == 3 && dl_fade > 0) dl_fade--;
    if (dl_state && (dl_state != 3 || dl_fade > 0)) {
        char st[80];
        switch (dl_state) {
        case 1: snprintf(st, sizeof(st), "CAPAS: CONECTANDO A REDE"); break;
        case 2: snprintf(st, sizeof(st), "CAPAS: BAIXANDO  %d / %d", dl_done, dl_total); break;
        case 3: snprintf(st, sizeof(st), "CAPAS: %d BAIXADAS DE %d", dl_got, dl_total); break;
        default: snprintf(st, sizeof(st), "CAPAS: SEM CONEXAO DE REDE"); break;
        }
        gfx_alpha(dl_state == 3 && dl_fade < 30 ? dl_fade * 0x80 / 30 : 0x80);
        gfx_tracking(2);
        gfx_text(&gfx_font_mono, 64, 614, st, dl_state < 0 ? 0xFF9FB0 : LABEL);
        gfx_tracking(0);
    }

    /* 5. Rodapé de Navegação e Filtros */
    char counter_str[32];
    snprintf(counter_str, sizeof(counter_str), "%02d / %02d", (total > 0) ? (s_sel + 1) : 0, total);
    gfx_text(&gfx_font_mono, 64, 658, counter_str, LABEL);

    int tx = 64 + gfx_text_width(&gfx_font_mono, counter_str) + 16;

    if (s_games_mode == GAMES_MODE_EMU) {
        const char *cname = emu_get_console_name(s_emu_console_id);
        int pw = gfx_text_width(&gfx_font_mono, cname) + 24;
        gfx_rect(tx, 655, pw, 22, ACID);
        gfx_text(&gfx_font_mono, tx + 12, 658, cname, BG);
    } else {
        int pw = gfx_text_width(&gfx_font_mono, "PS2") + 18;
        gfx_rect(tx, 655, pw, 22, ACID);
        gfx_text(&gfx_font_mono, tx + 9, 658, "PS2", BG);
    }

    if (s_options_open) {
        int rx = GFX_W - 64;
        rx = hint(rx, UI_CIRCLE_14, NULL, i18n("hint.save"));
        rx = hint(rx, UI_TRIANGLE_14, NULL, i18n("hint.save"));
        if (s_opt_row == 10) {
            rx = hint(rx, UI_CROSS_14, NULL, "Buscar Capa");
        } else {
            rx = hint(rx, -1, "<-/->", i18n("hint.change"));
        }
        int dpad_w = gfx_text_width(&gfx_font_mono, "D-Pad") + 16 + 10 + gfx_text_width(&gfx_font_ui, i18n("hint.navigate"));
        hint(64 + dpad_w, -1, "D-Pad", i18n("hint.navigate"));
    } else if (!s_error_modal_open) {
        int rx = GFX_W - 64;
        rx = hint(rx, -1,             "SELECT", i18n("hint.filter"));
        rx = hint(rx, UI_SQUARE_14,   NULL,     "Vista");
        rx = hint(rx, UI_TRIANGLE_14, NULL,     i18n("hint.options"));
        rx = hint(rx, UI_CIRCLE_14,   NULL,     i18n("hint.back"));
        hint(rx, UI_CROSS_14, NULL, (total > 0) ? i18n("hint.launch") : i18n("hint.select"));
    }

    /* 5. Banner Central Transitório ao Trocar de Filtro (Estilo NULD Orbit) */
    if (s_banner_timer > 0) {
        int bw = 420, bh = 54;
        int bx = (GFX_W - bw) / 2;
        int by = 260;
        gfx_alpha(0x90);
        gfx_rect(bx, by, bw, bh, PANEL);
        frame1(bx, by, bw, bh, ACID);
        gfx_icon(UI_GRID_18, bx + 24, by + 18, ACID);
        gfx_text(&gfx_font_title, bx + 58, by + 14, s_filter_titles[s_filter], TEXT);
    }

    /* 6. Banner / Tag Transitória ao Trocar de Vista ([□] Quadrado) - Padrão NULD */
    if (s_view_banner_timer > 0) {
        const char *view_titles[3] = {"VISTA  CARROSSEL", "VISTA  GRADE", "VISTA  LISTA"};
        int view_icons[3] = {UI_CAROUSEL_18, UI_GRID_18, UI_LIST_18};

        gfx_tracking(3);
        int tw = gfx_text_width(&gfx_font_mono, view_titles[s_view]);
        int bw = 18 + 18 + 10 + tw + 20;
        int bx = (GFX_W - bw) / 2;
        int by = 588;

        float va = (s_view_banner_timer > 50)
                 ? ((70.0f - (float)s_view_banner_timer) / 20.0f)
                 : ((float)s_view_banner_timer / 50.0f);
        if (va < 0.0f) va = 0.0f;
        if (va > 1.0f) va = 1.0f;

        gfx_alpha((int)(0x80 * va));
        gfx_rect(bx, by, bw, 36, PANEL);
        frame1(bx, by, bw, 36, ACID);
        gfx_icon(view_icons[s_view], bx + 18, by + 9, ACID);
        gfx_text(&gfx_font_mono, bx + 46, by + 10, view_titles[s_view], TEXT);
        gfx_tracking(0);
    }

    /* 7. Painel Modal de Opções do Jogo (Menu de Triângulo NULD) */
    if (s_options_open && sel_game) {
        int pw = 740, ph = 540;
        int px = (GFX_W - pw) / 2;
        int py = (GFX_H - ph) / 2;

        /* Fundo escurecido */
        gfx_alpha(0x75);
        gfx_rect(0, 0, GFX_W, GFX_H, BG);
        gfx_alpha(0x80);

        /* Caixa principal do modal */
        gfx_rect(px, py, pw, ph, PANEL);
        frame2(px, py, pw, ph, ACID);

        /* Barra de topo */
        gfx_rect(px, py, pw, 42, BG);
        gfx_rect(px, py + 42, pw, 1, ACID);

        gfx_icon(UI_GEAR_18, px + 20, py + 12, ACID);
        char title_buf[64];
        fit(&gfx_font_ui, sel_game->title, pw - 240, title_buf, sizeof(title_buf));
        gfx_text(&gfx_font_ui, px + 48, py + 10, title_buf, TEXT);

        int sw = gfx_text_width(&gfx_font_mono, sel_game->game_id);
        gfx_text(&gfx_font_mono, px + pw - 24 - sw, py + 12, sel_game->game_id, 0x4ADE80);

        /* Rótulos das opções */
        const char *opt_labels[11] = {
            i18n("game_opt.runner"),
            i18n("game_opt.cheats"),
            i18n("game_opt.video"),
            i18n("game_opt.video_compat"),
            i18n("game_opt.mc"),
            i18n("game_opt.gc_fast_read"),
            i18n("game_opt.gc_sync_read"),
            i18n("game_opt.gc_unhook"),
            i18n("game_opt.gc_emul_dl"),
            i18n("game_opt.gc_fix_overrun"),
            i18n("game_opt.search_cover")
        };

        const char *vid_names[4] = {
            i18n("game_opt.vid_default"),
            i18n("game_opt.vid_native"),
            i18n("game_opt.vid_480p"),
            i18n("game_opt.vid_1080i")
        };

        const char *mc_names[4] = {
            i18n("game_opt.mc_default"),
            i18n("game_opt.mc_game"),
            i18n("game_opt.mc_phys1"),
            i18n("game_opt.mc_shared")
        };

        for (int r = 0; r < 11; r++) {
            int ry = py + 48 + r * 38;
            if (r >= 5) {
                ry += 18;
            }

            if (r == 5) {
                int div_y = py + 48 + 5 * 38 - 6;
                gfx_rect(px + 20, div_y, pw - 40, 1, EDGE);
                gfx_text(&gfx_font_mono, px + 24, div_y + 4, i18n("game_opt.gc_title"), LABEL);
            }

            int is_r_sel = (r == s_opt_row);
            if (is_r_sel) {
                gfx_rect(px + 16, ry - 3, pw - 32, 34, ROW);
                gfx_rect(px + 16, ry - 3, 4, 34, ACID);
            }

            gfx_text(&gfx_font_ui, px + 30, ry + 6, opt_labels[r],
                     is_r_sel ? (unsigned)TEXT : (unsigned)TEXT2);

            /* Obtém texto do valor */
            char val_buf[64];
            if (r == 0) {
                snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.runner == 1 ? "OPL" : "Neutrino");
            } else if (r == 1) {
                if (s_current_cfg.runner == 0) {
                    snprintf(val_buf, sizeof(val_buf), "%s", i18n("game_opt.cheats_na"));
                } else {
                    snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.cheats_enabled ? i18n("common.yes") : i18n("common.no"));
                }
            } else if (r == 2) {
                snprintf(val_buf, sizeof(val_buf), "%s", vid_names[s_current_cfg.video_mode % 4]);
            } else if (r == 3) {
                snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.video_compat ? i18n("common.yes") : i18n("common.no"));
            } else if (r == 4) {
                snprintf(val_buf, sizeof(val_buf), "%s", mc_names[s_current_cfg.mc_mode % 4]);
            } else if (r == 5) {
                snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.gc_fast_read ? i18n("common.yes") : i18n("common.no"));
            } else if (r == 6) {
                snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.gc_sync_read ? i18n("common.yes") : i18n("common.no"));
            } else if (r == 7) {
                snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.gc_unhook ? i18n("common.yes") : i18n("common.no"));
            } else if (r == 8) {
                snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.gc_emul_dl ? i18n("common.yes") : i18n("common.no"));
            } else if (r == 9) {
                snprintf(val_buf, sizeof(val_buf), "%s", s_current_cfg.gc_fix_overrun ? i18n("common.yes") : i18n("common.no"));
            } else if (r == 10) {
                if (s_opt_msg_timer > 0) {
                    snprintf(val_buf, sizeof(val_buf), "%s", s_opt_msg);
                } else {
                    val_buf[0] = '\0';
                }
            }

            int vw = gfx_text_width(&gfx_font_mono, val_buf);
            int vx = px + pw - 36 - vw;

            if (r == 10) {
                if (s_opt_msg_timer > 0) {
                    gfx_text(&gfx_font_mono, vx, ry + 7, val_buf, 0x4ADE80);
                } else {
                    /* Botão de Ação no padrão NULD */
                    int bw = 96, bh = 24;
                    int bx = px + pw - 36 - bw;
                    int by = ry + 4;
                    gfx_rect(bx, by, bw, bh, is_r_sel ? ROW : PANEL);
                    frame1(bx, by, bw, bh, is_r_sel ? ACID : EDGE);

                    float rx_pts[34], ry_pts[34];
                    float cx = (float)(bx + 14);
                    float cy = (float)(by + 12);
                    for (int i = 0; i < 34; i++) {
                        rx_pts[i] = cx + s_circ_dx[i] * 0.75f;
                        ry_pts[i] = cy + s_circ_dy[i] * 0.75f;
                    }
                    gfx_stroke(rx_pts, ry_pts, 34, 1.0f, is_r_sel ? ACID : LABEL);
                    gfx_icon(UI_CROSS_14, (int)cx - 7, (int)cy - 7, is_r_sel ? ACID : TEXT2);
                    gfx_text(&gfx_font_mono, bx + 28, by + 5, "BUSCAR", is_r_sel ? ACID : TEXT2);
                }
            } else if (r == 1 && s_current_cfg.runner == 0) {
                gfx_text(&gfx_font_mono, vx, ry + 7, val_buf, TEXT2);
            } else if (is_r_sel) {
                gfx_text(&gfx_font_mono, vx - 18, ry + 7, "<", ACID);
                gfx_text(&gfx_font_mono, vx, ry + 7, val_buf, ACID);
                gfx_text(&gfx_font_mono, vx + vw + 8, ry + 7, ">", ACID);
            } else {
                gfx_text(&gfx_font_mono, vx, ry + 7, val_buf, TEXT2);
            }
        }

    }

    /* 7. Modal de Alerta: Neutrino / Plugin Não Encontrado em SYS-LOAD */
    if (s_error_modal_open) {
        int mw = 760;
        int mh = 250;
        int mx = (GFX_W - mw) / 2;
        int my = (GFX_H - mh) / 2;

        /* Fundo escurecido OLED */
        gfx_alpha(0x90);
        gfx_rect(0, 0, GFX_W, GFX_H, BG);

        /* Caixa do modal NULD */
        gfx_rect(mx, my, mw, mh, PANEL);
        frame2(mx, my, mw, mh, 0xFF5252);
        splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

        /* Barra de topo */
        int top_mh = 42;
        gfx_rect(mx, my, mw, top_mh, BG);
        gfx_rect(mx, my + top_mh, mw, 1, 0xFF5252);

        gfx_icon(UI_CHIP_18, mx + 20, my + 12, 0xFF5252);
        gfx_text(&gfx_font_title, mx + 52, my + 8, s_error_title, TEXT);

        /* Mensagens informativas */
        gfx_text(&gfx_font_ui, mx + 28, my + 64, s_error_msg1, TEXT);

        if (s_error_msg2[0]) {
            gfx_rect(mx + 28, my + 98, mw - 56, 32, ROW);
            frame1(mx + 28, my + 98, mw - 56, 32, EDGE);
            gfx_icon(UI_USB_18, mx + 36, my + 105, ACID);
            gfx_text(&gfx_font_mono, mx + 62, my + 104, s_error_msg2, ACID);
        }

        if (s_error_msg3[0]) {
            gfx_text(&gfx_font_ui, mx + 28, my + 144, s_error_msg3, TEXT2);
        }

        /* Botão OK (Fechar) */
        int bw = 170, bh = 34;
        int bx = mx + (mw - bw) / 2;
        int by = my + mh - 48;
        gfx_rect(bx, by, bw, bh, ACID);
        frame1(bx, by, bw, bh, ACID);
        const char *btn_txt = i18n("err.ok");
        int tw = gfx_text_width(&gfx_font_ui, btn_txt);
        gfx_text(&gfx_font_ui, bx + (bw - tw) / 2, by + 5, btn_txt, BG);
    }
}
