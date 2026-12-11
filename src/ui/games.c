/*
 * games.c — Tela "Meus Jogos" (interface NULD com carrossel Cover Flow)
 *
 * Pressionando ○ (CIRCLE) → volta ao Hub principal (SCREEN_HOME).
 * Pressionando △ (TRIANGLE) → abre painel de Opções Neutrino (ou re-escaneia se vazio).
 * L1/R1 → troca filtro (ALL / PS2 / PS1 / APPS) com banner indicador.
 * X → lança o jogo ou aplicativo selecionado.
 */

#include "ui/games.h"
#include "ui/ui_text.h"
#include "app.h"
#include "games/scan.h"
#include "games/config.h"
#include "games/gsm.h"
#include "games/neutrino.h"
#include "games/opl_smb.h"
#include "games/popstarter.h"
#include "games/ember.h"
#include "games/covers_mgr.h"
#include "games/save_icon.h"
#include "games/emu_manager.h"
#include "net/net_manager.h"
#include "gfx/cover.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/snes_cart_data.h"
#include "gfx/md_cart_data.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "fs/hdd_manager.h"
#include "fs/filer.h"
#include "fs/vmc_fs.h"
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

static int            s_options_open = 0;
static int            s_opt_row      = 0;
static GameConfig     s_current_cfg;
static GsmGameSetting s_current_gsm;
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

static int s_tag_end = 0; /* onde termina o espaco dos selos: um que nao cabe inteiro nao e desenhado */

static int tag(int x, const char *t, int icon, unsigned edge, unsigned ink, int filled)
{
    const int y = ui_tag_y();
    if (theme_is_dragonball_z()) {
        const int h = 24;
        const int skew = 8;
        int tw = gfx_text_width(&gfx_font_mono, t);
        int w = tw + 20;
        if (x + w + skew > s_tag_end) return x;
        unsigned fill_col = filled ? edge : (edge == 0xE83020 ? 0x180505 :
                                            (edge == 0x1EB8FF ? 0x041A2E : 0x070B16));
        int fill_alpha = filled ? 0x80 : 0x6C;

        float xy[8] = {
            (float)x,              (float)(y + h),
            (float)(x + skew),     (float)y,
            (float)(x + w),        (float)(y + h),
            (float)(x + w + skew), (float)y
        };
        unsigned cols[4] = { fill_col, fill_col, fill_col, fill_col };
        gfx_alpha(fill_alpha);
        gfx_strip(xy, cols, 4);

        gfx_alpha(0x80);
        unsigned border_col = filled ? 0xFFE650 : edge;
        gfx_line((float)(x + skew),     (float)y,       (float)(x + w + skew), (float)y,       border_col, 0x80, 0x80);
        gfx_line((float)(x + w + skew), (float)y,       (float)(x + w),        (float)(y + h), border_col, 0x80, 0x80);
        gfx_line((float)(x + w),        (float)(y + h), (float)x,              (float)(y + h), border_col, 0x80, 0x80);
        gfx_line((float)x,              (float)(y + h), (float)(x + skew),     (float)y,       border_col, 0x80, 0x80);

        gfx_text(&gfx_font_mono, x + skew / 2 + (w - tw) / 2, y + 5, t, ink);
        return x + w + skew + 4;
    }

    int pad = (icon != -1) ? 8 + 18 + 6 : 12;
    int w   = pad + gfx_text_width(&gfx_font_mono, t) + 12;
    int is_curved = theme_is_curved();
    if (x + w > s_tag_end) return x;

    if (filled) {
        if (is_curved) {
            gfx_rrect(x, y, w, 26, 13, edge, edge);
        } else {
            gfx_rect(x, y, w, 26, edge);
        }
        ink = INVERSO;
    } else {
        if (is_curved) {
            gfx_alpha(0x60);
            gfx_rrect(x, y, w, 26, 13, PANEL, PANEL);
            gfx_alpha(0x80);
            gfx_rrect(x, y, w, 26, 13, edge, edge);
            gfx_rrect(x + 1, y + 1, w - 2, 24, 12, PANEL, PANEL);
        } else {
            frame1(x, y, w, 26, edge);
        }
    }
    if (icon >= 0)
        gfx_icon(icon, x + 8, y + 4, ink);
    gfx_text(&gfx_font_mono, x + pad, y + 5, t, ink);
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
    int gh = gfx_h();
    const int y = (gh < 600) ? (gh - 36) : 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float cx = (float)(x - 13), cy = (float)(y + 13);
        theme_draw_ps_hint_icon(key_icon, cx, cy, LABEL, ACID);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, theme_is_sly_cooper() ? 0x00A2FF : LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

int g_games_diag = 0;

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
    if (s_filter >= 0 && s_filter <= 3)
        return (GamePlatform)s_filter;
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
    /* A conferencia da pasta COVER e pedida por app_goto(SCREEN_GAMES), depois do teste do L1. */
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

    /* Rede e capas: pedidas uma vez por app_goto(SCREEN_GAMES), que sempre vem em seguida (emulators.c) */
}

int games_is_emulator_mode(void)
{
    return (s_games_mode == GAMES_MODE_EMU);
}

const char *games_get_emulator_console(void)
{
    return s_emu_console_id;
}

static inline int is_pops_mode(void)
{
    return (s_games_mode == GAMES_MODE_EMU &&
            (strcasecmp(s_emu_console_id, "POPS") == 0 || strcasecmp(s_emu_console_id, "PS1") == 0));
}

static inline int is_snes_mode(void)
{
    return (s_games_mode == GAMES_MODE_EMU && strcasecmp(s_emu_console_id, "SNES") == 0);
}

static inline int is_md_mode(void)
{
    return (s_games_mode == GAMES_MODE_EMU &&
            (strcasecmp(s_emu_console_id, "MEGADRIVE") == 0 ||
             strcasecmp(s_emu_console_id, "GENESIS") == 0 ||
             strcasecmp(s_emu_console_id, "MD") == 0));
}

int games_uses_start(void) { return s_error_modal_open; }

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
        const GameItem *sel_item = current_game_at(s_sel);
        int is_ps1 = (sel_item && (sel_item->platform == PLATFORM_PS1 || is_pops_mode()));
        int max_row = is_ps1 ? 2 : 10;

        if (pad_pressed(PAD_UP)) {
            if (s_opt_row > 0) { s_opt_row--; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_opt_row < max_row) { s_opt_row++; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }

        int dir = 0;
        if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_CROSS)) dir = 1;
        else if (pad_pressed(PAD_LEFT)) dir = -1;

        if (dir != 0) {
            sound_play(SFX_MOVE, 70);
            if (is_ps1) {
                switch (s_opt_row) {
                    case 0: /* Motor de Execução PS1 (0 = POPStarter, 1 = Ember) */
                        s_current_cfg.runner = !s_current_cfg.runner;
                        break;
                    case 1: /* Status do Motor (informativo) */
                        break;
                    case 2: /* Buscar Capa */
                        if (pad_pressed(PAD_CROSS) && sel_item) {
                            char res_msg[64] = "";
                            const char *gid = sel_item->game_id[0] ? sel_item->game_id : sel_item->filename;
                            covers_manual_search(gid, sel_item->platform, res_msg, sizeof(res_msg));
                            strncpy(s_opt_msg, res_msg, sizeof(s_opt_msg) - 1);
                            s_opt_msg[sizeof(s_opt_msg) - 1] = '\0';
                            s_opt_msg_timer = 180;
                            sound_play(SFX_CONFIRM, 85);
                        }
                        break;
                }
            } else {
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
                    case 2: /* Vídeo GSM (0=Usar padrao, 1=Desligado, 2..6=fp1..1080ix3) */
                        if (!neutrino_supports_gsm()) {
                            sound_play(SFX_EDGE, 80);
                        } else {
                            /* Ordem UI: 0=Padrao, 1=Desligado, 2=fp2, 3=fp1, 4=1080ix1, 5=1080ix2, 6=1080ix3 */
                            static const GsmGameOverride s_ui_order[7] = {
                                GSM_OVR_DEFAULT, GSM_OVR_OFF, GSM_OVR_FP2, GSM_OVR_FP1,
                                GSM_OVR_1080IX1, GSM_OVR_1080IX2, GSM_OVR_1080IX3
                            };
                            int cur_ui = 0;
                            for (int u = 0; u < 7; u++) {
                                if (s_ui_order[u] == s_current_gsm.video) { cur_ui = u; break; }
                            }
                            cur_ui = (cur_ui + dir + 7) % 7;
                            s_current_gsm.video = s_ui_order[cur_ui];
                        }
                        break;
                    case 3: /* Compatibilidade GSM (-1=Padrao, 0..3) */
                        if (!neutrino_supports_gsm()) {
                            sound_play(SFX_EDGE, 80);
                        } else {
                            int nc = s_current_gsm.compat + dir;
                            if (nc < -1) nc = 3;
                            if (nc > 3) nc = -1;
                            s_current_gsm.compat = nc;
                        }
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
                                covers_manual_search_game(sg, res_msg, sizeof(res_msg));
                                strncpy(s_opt_msg, res_msg, sizeof(s_opt_msg) - 1);
                                s_opt_msg[sizeof(s_opt_msg) - 1] = '\0';
                                s_opt_msg_timer = 180;
                                sound_play(SFX_CONFIRM, 85);
                            }
                        }
                        break;
                }
            }
        }

        /* Fechar e salvar com Círculo ou Triângulo */
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            sound_play(SFX_CONFIRM, 85);
            game_config_save(&s_current_cfg);
            if (!is_ps1) {
                gsm_game_save(s_current_cfg.game_id, &s_current_gsm);
            }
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
                if (g->device == DEV_SMB) {
                    const char *media = (strstr(g->path, "/CD/") != NULL) ? "CD" : "DVD";
                    int ret = launch_opl_smb(g->filename, g->game_id, media);
                    if (ret != 0) {
                        s_error_modal_open = 1;
                        sound_play(SFX_EDGE, 80);
                        snprintf(s_error_title, sizeof(s_error_title), "%s", "Erro OPL SMB");
                        snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%.79s", opl_smb_last_error());
                        snprintf(s_error_msg2,  sizeof(s_error_msg2),  "%s", "Esperado: <base_SYS-LOAD>/opl/OPNPS2LD.ELF");
                        snprintf(s_error_msg3,  sizeof(s_error_msg3),  "%s", "Sem fallback para outros modos.");
                    }
                    return;
                }

                game_config_load(g->game_id, &s_current_cfg);

                int is_zso = (strstr(g->filename, ".zso") != NULL || strstr(g->filename, ".ZSO") != NULL);
                int use_opl = (s_current_cfg.runner == 1 || is_zso);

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
                    const NeutrinoError *ne = neutrino_last_error();
                    s_error_modal_open = 1;
                    sound_play(SFX_EDGE, 80);
                    snprintf(s_error_title, sizeof(s_error_title), "%s", ne->title[0] ? ne->title : "Erro ao Iniciar");
                    snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%s",
                             ne->line1[0] ? ne->line1 : "Falha ao executar o Neutrino.");
                    snprintf(s_error_msg2,  sizeof(s_error_msg2),  "%s", ne->line2);
                    snprintf(s_error_msg3,  sizeof(s_error_msg3),  "%s", ne->line3);
                }
            } else if (g->platform == PLATFORM_PS1) {
                game_config_load(g->game_id[0] ? g->game_id : g->filename, &s_current_cfg);

                if (s_current_cfg.runner == 1) {
                    /* Motor Ember */
                    if (!ember_is_available()) {
                        s_error_modal_open = 1;
                        sound_play(SFX_EDGE, 80);
                        snprintf(s_error_title, sizeof(s_error_title), "Ember Requerido");
                        snprintf(s_error_msg1,  sizeof(s_error_msg1),  "Motor Ember nao encontrado.");
                        snprintf(s_error_msg2,  sizeof(s_error_msg2),  "%s", "mass:/SYS-LOAD/ember/ember.elf");
                        snprintf(s_error_msg3,  sizeof(s_error_msg3),  "Copie o Ember para SYS-LOAD/ember.");
                        return;
                    }
                    if (ember_launch(g) != 0) {
                        s_error_modal_open = 1;
                        sound_play(SFX_EDGE, 80);
                        snprintf(s_error_title, sizeof(s_error_title), "%s", "Erro ao Iniciar");
                        snprintf(s_error_msg1,  sizeof(s_error_msg1),  "%s", "Falha ao executar o Ember.");
                        s_error_msg2[0] = '\0';
                        s_error_msg3[0] = '\0';
                    }
                    return;
                }

                /* Motor POPStarter */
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

    /* △ → Opções do jogo selecionado (PS2 / PS1) ou re-escanear */
    if (pad_pressed(PAD_TRIANGLE)) {
        if (s_games_mode == GAMES_MODE_EMU) {
            if (is_pops_mode()) {
                const GameItem *g = current_game_at(s_sel);
                if (g) {
                    sound_play(SFX_PANEL, 70);
                    game_config_load(g->game_id[0] ? g->game_id : g->filename, &s_current_cfg);
                    s_options_open = 1;
                    s_opt_row      = 0;
                    return;
                }
            }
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
        if (g && (g->platform == PLATFORM_PS2 || g->platform == PLATFORM_PS1)) {
            const char *gkey = g->game_id[0] ? g->game_id : g->filename;
            sound_play(SFX_PANEL, 70);
            game_config_load(gkey, &s_current_cfg);
            gsm_game_load(gkey, &s_current_gsm);
            s_options_open = 1;
            s_opt_row      = 0;
        } else {
            sound_play(SFX_CONFIRM, 70);
            games_scan_all();
        }
    }
}

/* ─── Cache e Carregamento de Capas (.c16) ────────────────────────────────── */

void games_cover_key(const GameItem *g, char *out_key, size_t max_len)
{
    if (!g || !out_key || max_len == 0) return;
    out_key[0] = '\0';

    char stem[96] = "";
    if (g->filename[0] != '\0') {
        strncpy(stem, g->filename, sizeof(stem) - 1);
        stem[sizeof(stem) - 1] = '\0';
        char *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';
    } else if (g->title[0] != '\0') {
        strncpy(stem, g->title, sizeof(stem) - 1);
        stem[sizeof(stem) - 1] = '\0';
    }

    /* Trim leading and trailing whitespace de stem */
    char *s = stem;
    while (*s == ' ' || *s == '\t') s++;
    if (s != stem) memmove(stem, s, strlen(s) + 1);
    size_t slen = strlen(stem);
    while (slen > 0 && (stem[slen - 1] == ' ' || stem[slen - 1] == '\t')) stem[--slen] = '\0';

    /* Se temos game_id (serial ou slug) e stem diferente de game_id, cria chave composta "ID|STEM" */
    if (g->game_id[0] != '\0' && stem[0] != '\0' && strcasecmp(g->game_id, stem) != 0) {
        snprintf(out_key, max_len, "%s|%s", g->game_id, stem);
    } else if (g->game_id[0] != '\0') {
        strncpy(out_key, g->game_id, max_len - 1);
        out_key[max_len - 1] = '\0';
    } else if (stem[0] != '\0') {
        strncpy(out_key, stem, max_len - 1);
        out_key[max_len - 1] = '\0';
    } else if (g->title[0] != '\0') {
        strncpy(out_key, g->title, max_len - 1);
        out_key[max_len - 1] = '\0';
    }
}

/* ─── Desenho da capa ─────────────────────────────────────────────────────── */

/* Etiqueta de cartucho sem capa: a marca na faixa de cima (bar_h de altura) e o nome inteiro embaixo, em quantas
 * linhas couberem. Ate a 1.0.87 o nome era cortado em 20 letras, no meio da palavra, e saia da etiqueta. */
static void cart_label(int lx, int ly, int lw, int lh, int bar_h, const char *brand, unsigned brand_rgb, const GameItem *g)
{
    if (gfx_text_width(&gfx_font_mono, brand) + 8 <= lw)
        gfx_text(&gfx_font_mono, lx + 6, ui_mid(&gfx_font_mono, ly, bar_h), brand, brand_rgb);

    int top = ly + bar_h + 2, h = lh - bar_h - 2;
    if (g && g->title[0] != '\0')
        ui_text_block_mid(lx + 8, top, lw - 14, h, g->title, 0xEEF2FF);
    else
        ui_center(&gfx_font_ui, lx + 4, ui_mid(&gfx_font_ui, top, h), lw - 8, "NO CART", 0x7E88A6);
}

static void draw_cover_card(const GameItem *g, int x, int y, int w, int h, int is_sel)
{
    int is_snes = is_snes_mode();
    int is_md   = is_md_mode();
    int is_pops = is_pops_mode();
    int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
    int is_curved = theme_is_curved();

    if (theme_is_techstep_layout()) {
        theme_draw_techstep_sel(x, y, w, h, is_sel, 0);
    }

    /* No tema curvado/Aurora, se o card for o focado, desenha o Halo Cyan suave atrás */
    if (is_sel && is_curved) {
        int grow = 36 * w / 256;
        if (grow < 14) grow = 14;
        theme_halo(x, y, w, h, ACID, grow);
    }

    /* Caso especial exclusivo: Menu de Super Nintendo (Cartucho Base + Label Adesiva) */
    if (is_snes) {
        /* 1. Base plástica do Cartucho SNES (256x166 CT16) */
        gfx_image(snes_cart_texture, SNES_CART_W, SNES_CART_H, x, y, w, h);

        /* 2. Coordenadas da cavidade reentrante da etiqueta adesiva */
        int lx = x + (int)(w * SNES_LABEL_X_REL + 0.5f);
        int ly = y + (int)(h * SNES_LABEL_Y_REL + 0.5f);
        int lw = (int)(w * SNES_LABEL_W_REL + 0.5f);
        int lh = (int)(h * SNES_LABEL_H_REL + 0.5f);

        void *pix = NULL;
        int tex_w = 0, tex_h = 0;
        if (g && (g->game_id[0] != '\0' || g->filename[0] != '\0')) {
            char cover_key[GAMES_COVER_KEY_LEN];
            games_cover_key(g, cover_key, sizeof(cover_key));
            pix = covers_get_texture(cover_key, is_sel, 0, &tex_w, &tex_h);
        }

        if (pix) {
            if (is_sel) {
                theme_cover_update((const unsigned short *)pix, tex_w, tex_h);
            }
            /* Renderiza a arte da capa exatamente dentro da etiqueta do cartucho */
            gfx_image(pix, tex_w, tex_h, lx, ly, lw, lh);

            /* Recorte sutil nos 4 cantos para simular cantos arredondados da etiqueta */
            int cr = (lw >= 140) ? 4 : 2;
            if (cr >= 4) {
                unsigned cut_col = 0x555866;
                gfx_rect(lx, ly, 3, 1, cut_col);
                gfx_rect(lx, ly + 1, 2, 1, cut_col);
                gfx_rect(lx, ly + 2, 1, 2, cut_col);

                gfx_rect(lx + lw - 3, ly, 3, 1, cut_col);
                gfx_rect(lx + lw - 2, ly + 1, 2, 1, cut_col);
                gfx_rect(lx + lw - 1, ly + 2, 1, 2, cut_col);

                gfx_rect(lx, ly + lh - 1, 3, 1, cut_col);
                gfx_rect(lx, ly + lh - 2, 2, 1, cut_col);
                gfx_rect(lx, ly + lh - 4, 1, 2, cut_col);

                gfx_rect(lx + lw - 3, ly + lh - 1, 3, 1, cut_col);
                gfx_rect(lx + lw - 2, ly + lh - 2, 2, 1, cut_col);
                gfx_rect(lx + lw - 1, ly + lh - 4, 1, 2, cut_col);
            }
        } else {
            /* Sem capa em disco: desenha etiqueta padrão Super Nintendo com gradiente e título */
            int bar_h = (int)(22.0f * (float)lh / 92.0f);
            if (bar_h < 12) bar_h = 12;

            gfx_grad(lx, ly, lw, lh, 0x181C26, 0x0A0D14, 1);
            gfx_rect(lx, ly, lw, bar_h, 0x0D111A);
            gfx_rect(lx, ly + bar_h, lw, 2, 0xE52521);

            cart_label(lx, ly, lw, lh, bar_h, "SUPER NINTENDO", 0xCBD2EC, g);
        }

        /* Borda de profundidade da cavidade da etiqueta */
        gfx_rect(lx, ly, lw, 1, 0x222630);
        gfx_rect(lx, ly + lh - 1, lw, 1, 0x6E7488);
        gfx_rect(lx, ly, 1, lh, 0x222630);
        gfx_rect(lx + lw - 1, ly, 1, lh, 0x6E7488);

        /* Se selecionado, desenha borda de foco */
        if (is_sel) {
            unsigned hc = is_curved ? 0x7CF5D6 : 0xFFFFFF;
            gfx_alpha(is_curved ? 0x90 : 0xB0);
            gfx_rect(x + 8, y, w - 16, 1, hc);
            gfx_rect(x + 8, y + h - 1, w - 16, 1, hc);
            gfx_rect(x, y + 8, 1, h - 16, hc);
            gfx_rect(x + w - 1, y + 8, 1, h - 16, hc);
            gfx_alpha(0x80);
        }
        return;
    }

    /* Caso especial exclusivo: Menu de Mega Drive / Genesis (Cartucho Base + Label Adesiva) */
    if (is_md) {
        /* 1. Base plástica do Cartucho Mega Drive (256x170 CT16) */
        gfx_image(md_cart_texture, MD_CART_W, MD_CART_H, x, y, w, h);

        /* 2. Coordenadas da cavidade reentrante da etiqueta adesiva */
        int lx = x + (int)(w * MD_LABEL_X_REL + 0.5f);
        int ly = y + (int)(h * MD_LABEL_Y_REL + 0.5f);
        int lw = (int)(w * MD_LABEL_W_REL + 0.5f);
        int lh = (int)(h * MD_LABEL_H_REL + 0.5f);

        void *pix = NULL;
        int tex_w = 0, tex_h = 0;
        if (g && (g->game_id[0] != '\0' || g->filename[0] != '\0')) {
            char cover_key[GAMES_COVER_KEY_LEN];
            games_cover_key(g, cover_key, sizeof(cover_key));
            pix = covers_get_texture(cover_key, is_sel, 0, &tex_w, &tex_h);
        }

        if (pix) {
            if (is_sel) {
                theme_cover_update((const unsigned short *)pix, tex_w, tex_h);
            }
            /* Renderiza a arte da capa exatamente dentro da etiqueta do cartucho */
            gfx_image(pix, tex_w, tex_h, lx, ly, lw, lh);

            /* Recorte sutil nos 4 cantos da etiqueta adesiva */
            int cr = (lw >= 140) ? 4 : 2;
            if (cr >= 4) {
                unsigned cut_col = 0x222226;
                gfx_rect(lx, ly, 3, 1, cut_col);
                gfx_rect(lx, ly + 1, 2, 1, cut_col);
                gfx_rect(lx, ly + 2, 1, 2, cut_col);

                gfx_rect(lx + lw - 3, ly, 3, 1, cut_col);
                gfx_rect(lx + lw - 2, ly + 1, 2, 1, cut_col);
                gfx_rect(lx + lw - 1, ly + 2, 1, 2, cut_col);

                gfx_rect(lx, ly + lh - 1, 3, 1, cut_col);
                gfx_rect(lx, ly + lh - 2, 2, 1, cut_col);
                gfx_rect(lx, ly + lh - 4, 1, 2, cut_col);

                gfx_rect(lx + lw - 3, ly + lh - 1, 3, 1, cut_col);
                gfx_rect(lx + lw - 2, ly + lh - 2, 2, 1, cut_col);
                gfx_rect(lx + lw - 1, ly + lh - 4, 1, 2, cut_col);
            }
        } else {
            /* Sem capa em disco: desenha etiqueta clássica SEGA Mega Drive com faixa azul e gradiente */
            int bar_h = (int)(22.0f * (float)lh / 126.0f);
            if (bar_h < 12) bar_h = 12;

            gfx_grad(lx, ly, lw, lh, 0x0D1424, 0x060912, 1);
            gfx_rect(lx, ly, lw, bar_h, 0x001B3A);
            gfx_rect(lx, ly + bar_h, lw, 2, 0x0080FF);

            cart_label(lx, ly, lw, lh, bar_h, "SEGA MEGA DRIVE", 0xCCD4E4, g);
        }

        /* Borda de profundidade da cavidade da etiqueta */
        gfx_rect(lx, ly, lw, 1, 0x111114);
        gfx_rect(lx, ly + lh - 1, lw, 1, 0x333338);
        gfx_rect(lx, ly, 1, lh, 0x111114);
        gfx_rect(lx + lw - 1, ly, 1, lh, 0x333338);

        /* Se selecionado, desenha borda de foco */
        if (is_sel) {
            unsigned hc = is_curved ? 0x7CF5D6 : 0xFFFFFF;
            gfx_alpha(is_curved ? 0x90 : 0xB0);
            gfx_rect(x + 8, y, w - 16, 1, hc);
            gfx_rect(x + 8, y + h - 1, w - 16, 1, hc);
            gfx_rect(x, y + 8, 1, h - 16, hc);
            gfx_rect(x + w - 1, y + 8, 1, h - 16, hc);
            gfx_alpha(0x80);
        }
        return;
    }

    /* Se tiver jogo, desenha a capa real via covers_get_texture (funciona para card central e laterais) */
    if (g && (g->game_id[0] != '\0' || g->filename[0] != '\0')) {
        char cover_key[GAMES_COVER_KEY_LEN];
        games_cover_key(g, cover_key, sizeof(cover_key));

        int tex_w = 0, tex_h = 0;
        void *pix = covers_get_texture(cover_key, is_sel, sq, &tex_w, &tex_h);

        if (pix) {
            if (is_sel) {
                theme_cover_update((const unsigned short *)pix, tex_w, tex_h);
            }
            gfx_image(pix, tex_w, tex_h, x, y, w, h);

            if (theme_is_dragonball_z()) {
                if (is_sel) {
                    /* Aura dourada Super Saiyajin externa ao redor da capa selecionada */
                    for (int i = 1; i <= 7; i++) {
                        int a = (8 - i) * 10;
                        unsigned ac = (i <= 3) ? 0xFFD60A : 0xFF8C00;
                        gfx_alpha(a);
                        frame1(x - i, y - i, w + i * 2, h + i * 2, ac);
                    }
                    gfx_alpha(0x80);
                    frame2(x, y, w, h, 0xFFD60A);
                } else {
                    frame1(x, y, w, h, 0x182848);
                }
            } else if (theme_is_techstep_layout()) {
                theme_draw_techstep_sel(x, y, w, h, is_sel, 1);
            } else if (is_curved) {
                int cr = (w >= 200) ? 8 : (w >= 160) ? 6 : 4;
                unsigned cut_col = 0x060B1A;
                if (cr >= 6) {
                    gfx_rect(x, y, 4, 1, cut_col);
                    gfx_rect(x, y + 1, 2, 1, cut_col);
                    gfx_rect(x, y + 2, 1, 2, cut_col);
                    gfx_rect(x + w - 4, y, 4, 1, cut_col);
                    gfx_rect(x + w - 2, y + 1, 2, 1, cut_col);
                    gfx_rect(x + w - 1, y + 2, 1, 2, cut_col);
                    gfx_rect(x, y + h - 1, 4, 1, cut_col);
                    gfx_rect(x, y + h - 2, 2, 1, cut_col);
                    gfx_rect(x, y + h - 4, 1, 2, cut_col);
                    gfx_rect(x + w - 4, y + h - 1, 4, 1, cut_col);
                    gfx_rect(x + w - 2, y + h - 2, 2, 1, cut_col);
                    gfx_rect(x + w - 1, y + h - 4, 1, 2, cut_col);
                }
                unsigned fc = is_sel ? 0xFFFFFF : EDGE;
                if (is_sel) gfx_alpha(0x75);
                gfx_rect(x + cr, y, w - 2 * cr, 1, fc);
                gfx_rect(x + cr, y + h - 1, w - 2 * cr, 1, fc);
                gfx_rect(x, y + cr, 1, h - 2 * cr, fc);
                gfx_rect(x + w - 1, y + cr, 1, h - 2 * cr, fc);
                if (cr >= 6) {
                    gfx_rect(x + 2, y + 1, 2, 1, fc);
                    gfx_rect(x + 1, y + 2, 1, 2, fc);
                    gfx_rect(x + w - 4, y + 1, 2, 1, fc);
                    gfx_rect(x + w - 2, y + 2, 1, 2, fc);
                    gfx_rect(x + 2, y + h - 2, 2, 1, fc);
                    gfx_rect(x + 1, y + h - 4, 1, 2, fc);
                    gfx_rect(x + w - 4, y + h - 2, 2, 1, fc);
                    gfx_rect(x + w - 2, y + h - 4, 1, 2, fc);
                }
                if (is_sel) gfx_alpha(0x80);
            } else {
                frame1(x, y, w, h, is_sel ? 0x3A4150 : 0x232833);
            }
            return;
        }
    }

    int a = 0x80;
    gfx_alpha(a);
    gfx_rect(x, y, w, h, 0x11141A);
    gfx_scissor(x, y, x + w - 1, y + h - 1);

    for (int d = -h; d < w; d += 14)
        gfx_line(x + d, y + h, x + d + h, y, TEXT, a / 9, a / 9);

    gfx_scissor(0, 0, gfx_w() - 1, gfx_h() - 1);
    gfx_alpha(a);

    int top_bar_h = (int)(32.0f * (float)w / 256.0f);
    gfx_rect(x, y, w, top_bar_h, 0x06070A);

    if (theme_is_sly_cooper()) {
        int mx = x + w / 2;
        int my = y + h / 2 - 24;
        int mr = (int)((float)w * 0.16f);
        if (mr > 12) {
            gfx_alpha(0x60);
            gfx_rect(mx - mr, my - mr / 2, mr * 2, mr, 0x09142A);
            frame1(mx - mr, my - mr / 2, mr * 2, mr, 0x0077FF);
            /* Olhos da máscara */
            gfx_rect(mx - mr / 2, my - 2, mr / 3, mr / 3, 0x00E5FF);
            gfx_rect(mx + mr / 6, my - 2, mr / 3, mr / 3, 0x00E5FF);
            gfx_alpha(0x80);
        }
        /* Faixa dourada no rodapé do card, embaixo do código do jogo */
        gfx_rect(x + 12, y + h - 8, w - 24, 2, 0xFFCC00);
    }

    const char *header_label = "PlayStation.2", *header_short = "PS2";
    if (is_pops || (g && g->platform == PLATFORM_PS1)) header_label = "PlayStation", header_short = "PS1";
    else if (g && g->platform == PLATFORM_APPS) header_label = "PlayStation Homebrew", header_short = "APP";
    int label_w = gfx_text_width(&gfx_font_ui, header_label);
    if (label_w > w - 4) /* capa estreita (grade em 480i): nem no meio cabe */
        gfx_text(&gfx_font_ui, x + 10, y + 6, header_short, TEXT);
    else
        gfx_text(&gfx_font_ui, (label_w > w - 20) ? x + (w - label_w) / 2 : x + 10, y + 6, header_label, TEXT);

    if (g) {
        int ic = UI_DVD_18;
        if (is_pops || g->platform == PLATFORM_PS1) ic = UI_CD_18;
        else if (g->platform == PLATFORM_APPS) ic = UI_CHIP_18;

        if (!is_pops) {
            gfx_icon(ic, x + 12, y + h - 30, is_sel ? ACID : LABEL);
            if (w >= 160)
                gfx_text(&gfx_font_mono, x + 38, y + h - 28, g->game_id, LABEL);
        }

        int ty = y + h / 2 - 12;
        if (w < 160)
            ui_text(&gfx_font_ui, x + 10, ty, w - 20, g->title, TEXT);
        else
            ui_text_wrap(&gfx_font_ui, x + 16, ty, w - 32, 20, 2, g->title, TEXT);
    } else {
        if (!is_pops) {
            /* embaixo, como nos jogos sem capa: em cima fica o "PlayStation.2" (UI_DISC_24 e so um circulo cheio) */
            gfx_icon(UI_DVD_18, x + 12, y + h - 30, LABEL);
            if (w >= 160)
                gfx_text(&gfx_font_mono, x + 38, y + h - 28, "DISC", LABEL);
            gfx_text(&gfx_font_ui,
                     x + w / 2 - gfx_text_width(&gfx_font_ui, "No disc") / 2,
                     y + h / 2 - 6, "No disc", TEXT2);
        }
    }

    if (is_curved) {
        int cr = (w >= 200) ? 8 : (w >= 160) ? 6 : 4;
        unsigned cut_col = 0x060B1A;
        if (cr >= 6) {
            gfx_rect(x, y, 4, 1, cut_col);
            gfx_rect(x, y + 1, 2, 1, cut_col);
            gfx_rect(x, y + 2, 1, 2, cut_col);
            gfx_rect(x + w - 4, y, 4, 1, cut_col);
            gfx_rect(x + w - 2, y + 1, 2, 1, cut_col);
            gfx_rect(x + w - 1, y + 2, 1, 2, cut_col);
            gfx_rect(x, y + h - 1, 4, 1, cut_col);
            gfx_rect(x, y + h - 2, 2, 1, cut_col);
            gfx_rect(x, y + h - 4, 1, 2, cut_col);
            gfx_rect(x + w - 4, y + h - 1, 4, 1, cut_col);
            gfx_rect(x + w - 2, y + h - 2, 2, 1, cut_col);
            gfx_rect(x + w - 1, y + h - 4, 1, 2, cut_col);
        }
        unsigned fc = is_sel ? 0xFFFFFF : EDGE;
        if (is_sel) gfx_alpha(0x75);
        gfx_rect(x + cr, y, w - 2 * cr, 1, fc);
        gfx_rect(x + cr, y + h - 1, w - 2 * cr, 1, fc);
        gfx_rect(x, y + cr, 1, h - 2 * cr, fc);
        gfx_rect(x + w - 1, y + cr, 1, h - 2 * cr, fc);
        if (cr >= 6) {
            gfx_rect(x + 2, y + 1, 2, 1, fc);
            gfx_rect(x + 1, y + 2, 1, 2, fc);
            gfx_rect(x + w - 4, y + 1, 2, 1, fc);
            gfx_rect(x + w - 2, y + 2, 1, 2, fc);
            gfx_rect(x + 2, y + h - 2, 2, 1, fc);
            gfx_rect(x + 1, y + h - 4, 1, 2, fc);
            gfx_rect(x + w - 4, y + h - 2, 2, 1, fc);
            gfx_rect(x + w - 2, y + h - 4, 1, 2, fc);
        }
        if (is_sel) gfx_alpha(0x80);
    } else {
        frame1(x, y, w, h, is_sel ? 0x3A4150 : 0x232833);
    }
}

void games_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 40) : 64;
    int header_h = compact ? 84 : 138;
    int footer_y = compact ? (gh - 52) : 636;
    int footer_text_y = compact ? (gh - 34) : 658;

    int car_cy = compact ? (header_h + (footer_y - header_h) / 2) : CAROUSEL_CY;
    int car_d  = compact ? ((gw < 800) ? 165 : 220) : CAROUSEL_D;
    int cov_lw = compact ? ((gh < 500) ? 156 : 184) : COVER_LW;
    int cov_lh = compact ? (cov_lw * COVER_LH / COVER_LW) : COVER_LH;
    int cov_sw = compact ? (cov_lw * COVER_SW / COVER_LW) : COVER_SW;
    int cov_sh = compact ? (cov_sw * COVER_SH / COVER_SW) : COVER_SH;

    covers_frame_tick();

    int             total    = current_games_count();
    const GameItem *sel_game = current_game_at(s_sel);
    {   /* diagnostico: registra cada jogo selecionado (capa/VMC/icone sao lidos a partir dele) */
        static const GameItem *s_logged_sel = NULL;
        if (sel_game && sel_game != s_logged_sel) {
            s_logged_sel = sel_game;
            log_info("Jogos: selecionado '%.40s' dev=%d %.80s", sel_game->title, (int)sel_game->device, sel_game->path);
        }
    }

    /* 1. Fundo NULD */
    if (theme_is_dragonball() || theme_is_techstep_layout() || theme_has_bg_image() || theme_has_animated_bg()) {
        theme_draw_bg();
    } else {
        splash_floor(s_frame_cnt / 120.0f, TEXT, 0x12);
    }

    /* 2. Emblema + Título + Badges */
    splash_mark(compact ? (float)(margin + 16) : 92.0f,
                compact ? 42.0f : 73.0f,
                compact ? 16.0f : 24.0f);

    if (sel_game) {
        int is_dbz = theme_is_dragonball_z();

        static char s_vmc_key[64] = "";
        static int  s_vmc_saves   = 0;
        static int  s_vmc_kb      = 0;
        if (is_dbz && s_games_mode != GAMES_MODE_EMU) {
            const char *cur_key = sel_game->game_id[0] ? sel_game->game_id : sel_game->filename;
            if (strcmp(s_vmc_key, cur_key) != 0) {
                snprintf(s_vmc_key, sizeof(s_vmc_key), "%s", cur_key);
                s_vmc_saves = 0;
                s_vmc_kb    = 0;
                /* A VMC fica na unidade do jogo (USB e MX4SIO podem ser mass0: ou mass1:) */
                char unit_root[8] = "mass:/";
                if (strncmp(sel_game->path, "mass", 4) == 0 && sel_game->path[4] >= '0' && sel_game->path[4] <= '3')
                    snprintf(unit_root, sizeof(unit_root), "mass%c:/", sel_game->path[4]);
                const char *root = (sel_game->device == DEV_HOST) ? "host:" :
                                   (sel_game->device == DEV_MMCE) ?
                                   (strncmp(sel_game->path, "mmce1", 5) == 0 ? "mmce1:/" : "mmce0:/") : unit_root;
                char vpath[256];
                VmcFsHandle *vfs = NULL;
                if (sel_game->game_id[0]) {
                    snprintf(vpath, sizeof(vpath), "%sVMC/%s.bin", root, sel_game->game_id);
                    vfs = vmc_fs_open(vpath);
                }
                if (!vfs) {
                    snprintf(vpath, sizeof(vpath), "%sVMC/PS2HUB.bin", root);
                    vfs = vmc_fs_open(vpath);
                }
                if (vfs) {
                    VmcSaveEntry *saves = (VmcSaveEntry *)malloc(sizeof(VmcSaveEntry) * 64);
                    if (saves) {
                        int n = vmc_fs_list_saves(vfs, saves, 64);
                        if (n > 0) {
                            uint32_t tot_b = 0;
                            for (int si = 0; si < n; si++) tot_b += saves[si].total_size;
                            s_vmc_saves = n;
                            s_vmc_kb    = (int)((tot_b + 1023) / 1024);
                        }
                        free(saves);
                    }
                    vmc_fs_close(vfs);
                }
            }
        }

        char dbz_mc_sub[48];
        if (is_dbz && s_games_mode != GAMES_MODE_EMU) {
            snprintf(dbz_mc_sub, sizeof(dbz_mc_sub), "%d %s . %d KB",
                     s_vmc_saves, (s_vmc_saves == 1) ? "SAVE" : "SAVES", s_vmc_kb);
        }
        const char *mc_title = (s_games_mode == GAMES_MODE_EMU) ? i18n("games.emu_save_title") :
                               (is_dbz ? "Virtual memory card" : i18n("games.vmc_title"));
        const char *mc_sub   = (s_games_mode == GAMES_MODE_EMU) ? "L2+R2+START+SELECT -> HUB" :
                               (is_dbz ? dbz_mc_sub : i18n("games.vmc_sub"));
        int w_title = gfx_text_width(&gfx_font_ui, mc_title);
        int w_sub   = gfx_text_width(&gfx_font_mono, mc_sub);
        int max_w   = (w_title > w_sub) ? w_title : w_sub;
        int cw      = 18 + 64 + 14 + max_w + 18;
        int cx2     = gw - margin - cw;
        /* Quadro do Memory Card Virtual a direita, quando ha largura. Titulo e selos terminam antes dele. */
        int has_box = (gw >= 880);
        int bt      = compact ? 10 : 36, bh = compact ? 66 : 88;
        int sx      = cx2 + 18, sy = bt + (bh - 64) / 2;
        int bx      = compact ? (margin + 42) : 140;
        int head_w  = (has_box ? cx2 - (is_dbz ? 34 : 16) : gw - margin) - bx;

        char title_buf[96];
        ui_fit(&gfx_font_title, sel_game->title, head_w, title_buf, sizeof(title_buf));
        gfx_text(&gfx_font_title, bx, compact ? ui_title_y() : 34, title_buf, TEXT);

        s_tag_end = bx + head_w;
        if (sel_game->game_id[0])
            bx = tag(bx, sel_game->game_id, -1, is_dbz ? 0xE8EEF8 : EDGE, is_dbz ? 0xFFFFFF : TEXT2, 0);

        int media_ic = (sel_game->platform == PLATFORM_PS1) ? UI_CD_18 :
                       (sel_game->platform == PLATFORM_APPS) ? UI_CHIP_18 : UI_DVD_18;
        const char *media_lbl = (sel_game->platform == PLATFORM_PS1) ? "CD" :
                                (sel_game->platform == PLATFORM_APPS) ? "ELF" :
                                (is_dbz ? "PS2" : "DVD");
        if (s_games_mode == GAMES_MODE_EMU) {
            media_ic = UI_CHIP_18;
            media_lbl = "ROM";
        }
        bx = tag(bx, media_lbl, media_ic,
                 is_dbz ? 0xFFD60A : EDGE,
                 is_dbz ? 0x0A0A0A : TEXT,
                 is_dbz ? 1 : 0);

        const char *dev_lbl = "USB";
        if (s_games_mode == GAMES_MODE_EMU) {
            dev_lbl = emu_get_console_name(s_emu_console_id);
        } else {
            if (sel_game->device == DEV_MX4SIO) dev_lbl = "MX4SIO";
            else if (sel_game->device == DEV_HDD) dev_lbl = "HDD";
            else if (sel_game->device == DEV_HOST) dev_lbl = "HOST";
            else if (sel_game->device == DEV_OTHER) dev_lbl = "MC0";
            else if (sel_game->device == DEV_SMB) dev_lbl = "SMB";
            else if (sel_game->device == DEV_MMCE) dev_lbl = "MMCE";
        }
        bx = tag(bx, dev_lbl,  UI_USB_18,
                 is_dbz ? 0xE83020 : ACID,
                 is_dbz ? 0xF23A2A : ACID, 0);
        tag(bx, (s_games_mode == GAMES_MODE_EMU) ? "240p/480i" : (is_dbz ? "480P" : "480p"), UI_CHIP_18,
                 is_dbz ? 0x1EB8FF : EDGE,
                 is_dbz ? 0x39E6FF : TEXT, 0);

        if (has_box) {
            if (is_dbz) {
                const int cy = bt + 2, ch = bh - 8, skew = 18;
                int bx0 = cx2 - skew;
                float vxy[8] = {
                    (float)bx0,               (float)(cy + ch),
                    (float)(bx0 + skew),      (float)cy,
                    (float)(bx0 + cw),        (float)(cy + ch),
                    (float)(bx0 + cw + skew), (float)cy
                };
                unsigned vcol[4] = { 0xFFAE00, 0xFFE420, 0xFFAE00, 0xFFE420 };
                gfx_alpha(0x80);
                gfx_strip(vxy, vcol, 4);
                gfx_line((float)(bx0 + skew),      (float)cy,        (float)(bx0 + cw + skew), (float)cy,        0xFFF080, 0x80, 0x80);
                gfx_line((float)(bx0 + cw + skew), (float)cy,        (float)(bx0 + cw),        (float)(cy + ch), 0xFFF080, 0x80, 0x80);
                gfx_line((float)(bx0 + cw),        (float)(cy + ch), (float)bx0,               (float)(cy + ch), 0xFFF080, 0x80, 0x80);
                gfx_line((float)bx0,               (float)(cy + ch), (float)(bx0 + skew),      (float)cy,        0xFFF080, 0x80, 0x80);
                gfx_icon((s_games_mode == GAMES_MODE_EMU) ? UI_CHIP_18 : UI_MEMCARD_48, sx + 4, sy + 2, 0x0A0A0A);
                gfx_text(&gfx_font_ui,   cx2 + 88, bt + (compact ? 10 : 20), mc_title, 0x0A0A0A);
                gfx_text(&gfx_font_mono, cx2 + 88, bt + (compact ? 34 : 46), mc_sub,   0x0A0A0A);
            } else if (theme_is_techstep_layout()) {
                gfx_alpha(0x80);
                gfx_rect(cx2, bt, cw, bh, ACID);
                gfx_icon((s_games_mode == GAMES_MODE_EMU) ? UI_CHIP_18 : UI_MEMCARD_48, sx + 8, sy + 4, INVERSO);
                gfx_text(&gfx_font_ui,   cx2 + 96, bt + (compact ? 10 : 22), mc_title, INVERSO);
                gfx_text(&gfx_font_mono, cx2 + 96, bt + (compact ? 34 : 46), mc_sub, INVERSO);
            } else {
                if (theme_is_curved()) {
                    gfx_alpha(0x65);
                    gfx_rrect(cx2, bt, cw, bh, 14, PANEL, PANEL);
                    gfx_alpha(0x80);
                    gfx_rrect(cx2, bt, cw, bh, 14, EDGE, EDGE);
                    gfx_rrect(cx2 + 1, bt + 1, cw - 2, bh - 2, 13, PANEL, PANEL);
                } else {
                    gfx_rect(cx2, bt, cw, bh, PANEL);
                    frame1(cx2, bt, cw, bh, EDGE);
                }
                gfx_icon((s_games_mode == GAMES_MODE_EMU) ? UI_CHIP_18 : UI_MEMCARD_48, sx + 8, sy + 4, ACID);
                gfx_text(&gfx_font_ui,   cx2 + 96, bt + (compact ? 10 : 22), mc_title, TEXT);
                gfx_text(&gfx_font_mono, cx2 + 96, bt + (compact ? 34 : 46), mc_sub, LABEL);
            }
        }
    } else {
        int tx0 = compact ? (margin + 42) : 140;
        int ty0 = compact ? ui_title_y() : 34;
        int ty1 = compact ? 48 : 86;
        int tw0 = gw - margin - tx0;
        if (s_games_mode == GAMES_MODE_EMU) {
            gfx_text(&gfx_font_title, tx0, ty0, emu_get_console_name(s_emu_console_id), TEXT);
            ui_text_wrap(&gfx_font_mono, tx0, ty1, tw0, 16, 2,
                         "Nenhuma ROM encontrada na pasta do console em EMULADORES/.", LABEL);
        } else {
            gfx_text(&gfx_font_title, tx0, ty0, "Meus Jogos", TEXT);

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

            ui_text_wrap(&gfx_font_mono, tx0, ty1, tw0, 16, 2, empty_desc, LABEL);
        }
    }

    if (!theme_is_techstep_layout()) {
        gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);
    }

    /* 3. Desenho de acordo com a Vista Ativa (Carrossel, Grade, Lista) */
    int is_pops = is_pops_mode();
    int is_snes = is_snes_mode();
    int is_md   = is_md_mode();
    if (total == 0) {
        int ctx = gw / 2;
        int cy  = car_cy;
        int cur_w = cov_lw;
        int cur_h = is_snes ? (cur_w * SNES_CART_H / SNES_CART_W) :
                    is_md   ? (cur_w * MD_CART_H / MD_CART_W) :
                    (is_pops ? cov_lw : cov_lh);
        int cx3 = ctx - cur_w / 2;
        int cy_top = cy - cur_h / 2;
        if (!is_pops) {
            draw_cover_card(NULL, cx3, cy_top, cur_w, cur_h, 1);
        }
        const char *pre_r = "Pressione";
        const char *post_r = i18n("games.rescan_hint");
        int pw1 = gfx_text_width(&gfx_font_mono, pre_r);
        int pw2 = gfx_text_width(&gfx_font_mono, post_r);
        int tot_rw = pw1 + 8 + 14 + 8 + pw2;
        int rx0 = ctx - tot_rw / 2;
        int ry0 = cy_top + cur_h + 16;
        gfx_text(&gfx_font_mono, rx0, ry0, pre_r, LABEL);
        gfx_icon(UI_TRIANGLE_14, rx0 + pw1 + 8, ry0 + 2, ACID);
        gfx_text(&gfx_font_mono, rx0 + pw1 + 8 + 14 + 8, ry0, post_r, LABEL);
    } else if (s_view == VIEW_CAROUSEL) {
        /* ── Vista 1: Carrossel (Cover Flow Horizontal) ─────────────────── */
        if (theme_is_techstep_layout() || theme_is_dragonball_z()) {
            if (theme_is_techstep_layout()) {
                theme_draw_techstep_num(s_sel + 1, 44, 324, 270, PANEL);
            }
            char sel_tag[32];
            snprintf(sel_tag, sizeof(sel_tag), "SEL %02d / %02d", s_sel + 1, total);
            int stw = gfx_text_width(&gfx_font_mono, sel_tag) + 18;
            int sx_tag = (gw / 2) - (cov_lw / 2);
            int sy_tag = car_cy - (cov_lh / 2) - 26;
            gfx_rect(sx_tag, sy_tag, stw, 22, 0x0A0A0A);
            gfx_text(&gfx_font_mono, sx_tag + 9, sy_tag + 4, sel_tag, 0xFFD60A);
        }
        int cy  = car_cy;
        int ctx = gw / 2;

        int cur_sq = is_pops || (sel_game && (sel_game->platform == PLATFORM_PS1 || sel_game->platform == PLATFORM_APPS));
        int cur_w  = cov_lw;
        int cur_h  = is_snes ? (cur_w * SNES_CART_H / SNES_CART_W) :
                     is_md   ? (cur_w * MD_CART_H / MD_CART_W) :
                     (cur_sq ? cov_lw : cov_lh);
        int cy_top = cy - cur_h / 2;

        int side_w = cov_sw;
        int side_h = is_snes ? (side_w * SNES_CART_H / SNES_CART_W) :
                     is_md   ? (side_w * MD_CART_H / MD_CART_W) :
                     (is_pops ? cov_sw : cov_sh);
        int side_y = cy - side_h / 2;

        if (s_sel >= 2) {
            const GameItem *g = current_game_at(s_sel - 2);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = is_snes ? (side_w * SNES_CART_H / SNES_CART_W) :
                     is_md   ? (side_w * MD_CART_H / MD_CART_W) :
                     (sq ? cov_sw : cov_sh);
            draw_cover_card(g, ctx - car_d * 2 - side_w / 2, cy - sh / 2, side_w, sh, 0);
        }
        if (s_sel >= 1) {
            const GameItem *g = current_game_at(s_sel - 1);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = is_snes ? (side_w * SNES_CART_H / SNES_CART_W) :
                     is_md   ? (side_w * MD_CART_H / MD_CART_W) :
                     (sq ? cov_sw : cov_sh);
            draw_cover_card(g, ctx - car_d - side_w / 2, cy - sh / 2, side_w, sh, 0);
        } else if (!is_pops) {
            draw_cover_card(NULL, ctx - car_d - side_w / 2, side_y, side_w, side_h, 0);
        }

        if (s_sel + 1 < total) {
            const GameItem *g = current_game_at(s_sel + 1);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = is_snes ? (side_w * SNES_CART_H / SNES_CART_W) :
                     is_md   ? (side_w * MD_CART_H / MD_CART_W) :
                     (sq ? cov_sw : cov_sh);
            draw_cover_card(g, ctx + car_d - side_w / 2, cy - sh / 2, side_w, sh, 0);
        }
        if (s_sel + 2 < total) {
            const GameItem *g = current_game_at(s_sel + 2);
            int sq = is_pops || (g && (g->platform == PLATFORM_PS1 || g->platform == PLATFORM_APPS));
            int sh = is_snes ? (side_w * SNES_CART_H / SNES_CART_W) :
                     is_md   ? (side_w * MD_CART_H / MD_CART_W) :
                     (sq ? cov_sw : cov_sh);
            draw_cover_card(g, ctx + car_d * 2 - side_w / 2, cy - sh / 2, side_w, sh, 0);
        }

        if (sel_game) {
            int cx3    = ctx - cur_w / 2;
            if (!theme_is_curved() || theme_is_sly_cooper())
                splash_hud(cx3 - 8, cy_top - 8, cur_w + 16, cur_h + 16, 28);
            draw_cover_card(sel_game, cx3, cy_top, cur_w, cur_h, 1);
            if (sel_game->platform == PLATFORM_PS2 && sel_game->game_id[0]) {
                save_icon_request(sel_game->game_id);
                save_icon_draw(sel_game->game_id, cx3 - 20, cy_top + cur_h - 54, (float)s_frame_cnt * 0.03f);
            }
        }
    } else if (s_view == VIEW_GRID) {
        /* ── Vista 2: Grade / Cuadrícula (7 Colunas, 2 Linhas visíveis) ─── */
        int gpx  = compact ? ((gw - margin * 2 - 14) / GCOLS) : GPX;
        int gx0  = compact ? margin : GX0;
        int g_hw = compact ? (gpx - 10) : COVER_HW;
        int g_hh = compact ? (g_hw * COVER_HH / COVER_HW) : COVER_HH;
        int gpy  = compact ? (g_hh + 18) : GPY;
        /* no meio, entre a linha do cabecalho e o aviso das capas: a moldura da capa escolhida nao encosta em nenhum */
        int gy0  = compact ? (header_h + (footer_y - 18 - header_h - gpy - g_hh) / 2) : GY0;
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
                int w  = g_hw;
                int h  = is_snes ? (w * SNES_CART_H / SNES_CART_W) :
                         is_md   ? (w * MD_CART_H / MD_CART_W) :
                         (sq ? g_hw : g_hh);
                int x  = gx0 + col * gpx;
                int y  = gy0 + (r - s_gtop) * gpy + (g_hh - h) / 2;

                draw_cover_card(g, x, y, w, h, 0);
            }
        }

        /* Passo 2: Desenha o card focado em escala 1.12x */
        if (sel_game) {
            int sel_r = s_sel / GCOLS;
            int sel_c = s_sel % GCOLS;
            if (sel_r >= s_gtop && sel_r < s_gtop + 2) {
                int sq     = is_pops || (sel_game->platform == PLATFORM_PS1 || sel_game->platform == PLATFORM_APPS);
                int base_w = g_hw;
                int base_h = is_snes ? (base_w * SNES_CART_H / SNES_CART_W) :
                             is_md   ? (base_w * MD_CART_H / MD_CART_W) :
                             (sq ? g_hw : g_hh);
                int w      = (int)(base_w * 1.12f);
                int h      = (int)(base_h * 1.12f);
                int cell_x = gx0 + sel_c * gpx;
                int cell_y = gy0 + (sel_r - s_gtop) * gpy + (g_hh - base_h) / 2;
                int x      = cell_x + (base_w - w) / 2;
                int y      = cell_y + (base_h - h) / 2;

                if (!theme_is_curved())
                    splash_hud(x - 8, y - 8, w + 16, h + 16, 20);
                draw_cover_card(sel_game, x, y, w, h, 1);
                if (sel_game->platform == PLATFORM_PS2 && sel_game->game_id[0]) {
                    save_icon_request(sel_game->game_id);
                    save_icon_draw(sel_game->game_id, x - 16, y + h - 52, (float)s_frame_cnt * 0.03f);
                }
            }
        }

        /* Barra de rolagem lateral sutil para a Grade */
        int total_rows = (total + GCOLS - 1) / GCOLS;
        if (total_rows > 2) {
            int track_h = 2 * gpy - 36;
            int bar_h   = track_h * 2 / total_rows;
            if (bar_h < 24) bar_h = 24;
            int bar_y   = gy0 + (track_h - bar_h) * s_gtop / (total_rows - 2);
            int sb_x    = compact ? (gw - margin + 4) : (GX0 + GCOLS * GPX - 40 + 20);
            gfx_rect(sb_x, gy0, 2, track_h, EDGE);
            gfx_rect(sb_x, bar_y, 2, bar_h, ACID);
        }
    } else if (s_view == VIEW_LIST) {
        /* ── Vista 3: Lista (8 Linhas verticais + Capa grande à direita) ── */
        int lx   = compact ? margin : LX;
        int ly0  = compact ? (header_h + 10) : LY0;
        int lrow = compact ? ((footer_y - ly0 - 8) / LVIS) : LROW;
        if (lrow < 32) lrow = 32;
        int cw_r = cov_lw;
        int lwid = compact ? (gw - margin * 2 - cw_r - 36) : LWID;
        int lcx  = compact ? (lx + lwid + 32) : LCX; /* a moldura da capa nao encosta na barra de rolagem */
        int lcy  = compact ? (ly0 + 6) : LCY;

        int first = s_ltop;
        int last  = s_ltop + LVIS;

        for (int idx = first; idx < last && idx < total; idx++) {
            const GameItem *g = current_game_at(idx);
            if (!g) continue;

            int r           = idx - s_ltop;
            int y           = ly0 + r * lrow;
            int is_item_sel = (idx == s_sel);
            int cy_row      = y + (lrow - 6) / 2;

            if (theme_is_dragonball_z()) {
                if (is_item_sel) {
                    gfx_alpha(0x78);
                    gfx_rect(lx, y, lwid, lrow - 6, 0x0E3B8C);
                    gfx_alpha(0x80);
                    gfx_rect(lx, y, 4, lrow - 6, 0xFFD60A);
                    frame1(lx, y, lwid, lrow - 6, 0xFFD60A);
                } else {
                    gfx_alpha(0x70);
                    gfx_rect(lx, y, lwid, lrow - 6, 0xC84E00);
                    gfx_alpha(0x80);
                    frame1(lx, y, lwid, lrow - 6, 0xFF9D00);
                }
            } else if (is_item_sel) {
                if (theme_is_curved()) {
                    gfx_rrect(lx, y, lwid, lrow - 6, 8, ROW, ROW);
                    gfx_rrect(lx, y, 4, lrow - 6, 2, ACID, ACID);
                } else {
                    gfx_rect(lx, y, lwid, lrow - 6, ROW);
                    gfx_rect(lx, y, 4, lrow - 6, ACID);
                    frame1(lx, y, lwid, lrow - 6, EDGE);
                }
            } else {
                if (theme_has_bg_image() || theme_has_animated_bg()) { /* sobre a foto ou as ondas do tema o texto some nas partes claras */
                    gfx_alpha(0x68);
                    gfx_rect(lx, y, lwid, lrow - 6, PANEL);
                    gfx_alpha(0x80);
                }
                frame1(lx, y, lwid, lrow - 6, 0x161A22);
            }

            int ic = UI_DVD_18;
            if (g->platform == PLATFORM_PS1) ic = UI_CD_18;
            else if (g->platform == PLATFORM_APPS) ic = UI_CHIP_18;
            unsigned row_ic  = theme_is_dragonball_z() ? 0xFFD60A : (is_item_sel ? ACID : LABEL);
            unsigned row_txt = theme_is_dragonball_z() ? 0xFFFFFF : (is_item_sel ? TEXT : TEXT2);
            unsigned row_id  = theme_is_dragonball_z() ? (is_item_sel ? 0xDCEBFF : 0xFFE6B0) : (is_item_sel ? TEXT2 : LABEL);
            gfx_icon(ic, lx + 16, cy_row - 9, row_ic);

            /* o nome termina antes do codigo do jogo */
            int sw = (!compact || lwid > 340) ? gfx_text_width(&gfx_font_mono, g->game_id) : 0;
            int tw = lwid - 44 - 16 - (sw ? sw + 14 : 0);
            if (!compact && tw > lwid - 210) tw = lwid - 210;
            ui_text(&gfx_font_ui, lx + 44, cy_row - 10, tw, g->title, row_txt);
            if (sw)
                gfx_text(&gfx_font_mono, lx + lwid - 16 - sw, cy_row - 8, g->game_id, row_id);
        }

        /* Barra de rolagem sutil para a Lista */
        if (total > LVIS) {
            int track_h = LVIS * lrow - 6;
            int bar_h   = track_h * LVIS / total;
            if (bar_h < 24) bar_h = 24;
            int bar_y   = ly0 + (track_h - bar_h) * s_ltop / (total - LVIS);
            gfx_rect(lx + lwid + 6, ly0, 2, track_h, EDGE);
            gfx_rect(lx + lwid + 6, bar_y, 2, bar_h, ACID);
        }

        /* Capa grande do jogo selecionado à direita */
        if (sel_game) {
            int sq       = is_pops || (sel_game->platform == PLATFORM_PS1 || sel_game->platform == PLATFORM_APPS);
            int cw       = cov_lw;
            int ch       = is_snes ? (cw * SNES_CART_H / SNES_CART_W) :
                           is_md   ? (cw * MD_CART_H / MD_CART_W) :
                           (sq ? cov_lw : cov_lh);
            int cy_cover = lcy + (cov_lh - ch) / 2;
            if (!theme_is_curved())
                splash_hud(lcx - 12, cy_cover - 12, cw + 24, ch + 24, 30);
            draw_cover_card(sel_game, lcx, cy_cover, cw, ch, 1);
            if (sel_game->platform == PLATFORM_PS2 && sel_game->game_id[0]) {
                save_icon_request(sel_game->game_id);
                save_icon_draw(sel_game->game_id, lcx - 20, cy_cover + ch - 54, (float)s_frame_cnt * 0.03f);
            }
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
        gfx_text(&gfx_font_mono, compact ? margin : 64, compact ? (footer_y - 18) : 614, st, dl_state < 0 ? 0xFF9FB0 : LABEL);
        gfx_tracking(0);
    }

    /* 5. Rodapé de Navegação e Filtros */
    if (theme_has_footer_bar()) {
        if (theme_is_sly_cooper()) {
            gfx_alpha(0x75);
            gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
            gfx_alpha(0x90);
            gfx_rect(0, footer_y, gw, 1, 0x0077FF);

            /* Golden corner wing accents */
            gfx_rect(margin, footer_y, 120, 2, 0xFFCC00);
            gfx_rect(gw - margin - 120, footer_y, 120, 2, 0xFFCC00);
        } else {
            gfx_alpha(0x60);
            gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
            gfx_alpha(0x80);
            gfx_rect(0, footer_y, gw, 1, EDGE);
        }
    }

    char counter_str[32];
    snprintf(counter_str, sizeof(counter_str), "%02d / %02d", (total > 0) ? (s_sel + 1) : 0, total);
    if (!s_options_open || gw < 800) /* com as opcoes abertas, a dica D-Pad ocupa este lugar */
        gfx_text(&gfx_font_mono, margin, footer_text_y, counter_str, LABEL);

    int tx = margin + gfx_text_width(&gfx_font_mono, counter_str) + 16;
    int rx = gw - margin;

    if (s_options_open) {
        int is_ps1 = (sel_game && (sel_game->platform == PLATFORM_PS1 || is_pops_mode()));
        rx = hint(rx, UI_CIRCLE_14, NULL, i18n("hint.save"));
        rx = hint(rx, UI_TRIANGLE_14, NULL, i18n("hint.save"));
        if ((!is_ps1 && s_opt_row == 10) || (is_ps1 && s_opt_row == 2)) {
            rx = hint(rx, UI_CROSS_14, NULL, "Buscar Capa");
        } else {
            rx = hint(rx, -1, "<-/->", i18n("hint.change"));
        }
        if (gw >= 800) {
            int dpad_w = gfx_text_width(&gfx_font_mono, "D-Pad") + 16 + 10 + gfx_text_width(&gfx_font_ui, i18n("hint.navigate"));
            hint(margin + dpad_w, -1, "D-Pad", i18n("hint.navigate"));
        }
    } else if (!s_error_modal_open) {
        rx = hint(rx, UI_SQUARE_14,   NULL,     "Vista");
        rx = hint(rx, UI_TRIANGLE_14, NULL,     i18n("hint.options"));
        rx = hint(rx, UI_CIRCLE_14,   NULL,     i18n("hint.back"));
        rx = hint(rx, UI_CROSS_14, NULL, (total > 0) ? i18n("hint.launch") : i18n("hint.select"));
    }

    const char *cname = (s_games_mode == GAMES_MODE_EMU) ? emu_get_console_name(s_emu_console_id) : NULL;
    int pw = cname ? gfx_text_width(&gfx_font_mono, cname) + 24 : 0;
    if (cname && tx + pw <= rx + 16) { /* em 480i nao sobra lugar ao lado das dicas */
        if (theme_is_curved()) {
            gfx_rrect(tx, footer_text_y - 3, pw, 22, 11, ACID, ACID);
        } else {
            gfx_rect(tx, footer_text_y - 3, pw, 22, ACID);
        }
        gfx_text(&gfx_font_mono, tx + 12, footer_text_y, cname, INVERSO);
        tx += pw + 16;
    }
    if (theme_is_sly_cooper() && !compact && !s_options_open)
        ui_sly_emblem(tx, rx, footer_y + 20);

    /* 5. Banner Central Transitório ao Trocar de Filtro (Estilo NULD Orbit) */
    if (s_banner_timer > 0) {
        int bw = (gw < 500) ? (gw - 40) : 420, bh = 54;
        int bx = (gw - bw) / 2;
        int by = gh * 260 / GFX_H;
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
        int bx = (gw - bw) / 2;
        int by = footer_y - 48;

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
        int is_ps1 = (sel_game->platform == PLATFORM_PS1 || is_pops_mode());
        int pw = compact ? (gw - 32) : 740;
        if (pw > 740) pw = 740;
        int ph = is_ps1 ? 270 : (compact ? (gh - 80) : 540);
        if (ph > 540) ph = 540;
        int px = (gw - pw) / 2;
        int py = (gh - ph) / 2;

        /* Fundo escurecido */
        gfx_alpha(0x75);
        gfx_rect(0, 0, gw, gh, BG);
        gfx_alpha(0x80);

        /* Caixa principal do modal */
        if (theme_is_curved()) {
            gfx_rrect(px, py, pw, ph, 12, PANEL, PANEL);
            gfx_alpha(0x90);
            gfx_rrect(px, py, pw, ph, 12, ACID, ACID);
            gfx_rrect(px + 1, py + 1, pw - 2, ph - 2, 11, PANEL, PANEL);
            gfx_alpha(0x80);
        } else {
            gfx_rect(px, py, pw, ph, PANEL);
            frame2(px, py, pw, ph, ACID);
        }

        /* Barra de topo */
        gfx_rect(px, py, pw, 42, BG);
        gfx_rect(px, py + 42, pw, 1, ACID);

        gfx_icon(UI_GEAR_18, px + 20, py + 12, ACID);
        ui_text(&gfx_font_ui, px + 48, py + 10, pw - 240, sel_game->title, TEXT);

        const char *tag_id = sel_game->game_id[0] ? sel_game->game_id : (is_ps1 ? "PS1" : "PS2");
        int sw = gfx_text_width(&gfx_font_mono, tag_id);
        gfx_text(&gfx_font_mono, px + pw - 24 - sw, py + 12, tag_id, 0x4ADE80);

        if (is_ps1) {
            /* ─── Modal Compacto de Opções para PS1 (POPStarter / Ember) ─── */
            const char *ps1_labels[3] = {
                i18n("game_opt.ps1_runner"),
                i18n("game_opt.ps1_status"),
                i18n("game_opt.search_cover")
            };

            for (int r = 0; r < 3; r++) {
                int ry = py + 56 + r * 54;
                int is_r_sel = (r == s_opt_row);

                if (is_r_sel) {
                    if (theme_is_curved()) {
                        gfx_rrect(px + 16, ry - 3, pw - 32, 42, 8, ROW, ROW);
                        gfx_rrect(px + 16, ry - 3, 4, 42, 2, ACID, ACID);
                    } else {
                        gfx_rect(px + 16, ry - 3, pw - 32, 42, ROW);
                        gfx_rect(px + 16, ry - 3, 4, 42, ACID);
                    }
                }

                gfx_text(&gfx_font_ui, px + 30, ry + 10, ps1_labels[r],
                         is_r_sel ? (unsigned)TEXT : (unsigned)TEXT2);

                char val_buf[64] = "";
                unsigned val_color = ACID;

                if (r == 0) {
                    /* Motor Selecionado */
                    snprintf(val_buf, sizeof(val_buf), "%s", (s_current_cfg.runner == 1) ? "Ember" : "POPStarter");
                } else if (r == 1) {
                    /* Status do Motor Selecionado */
                    if (s_current_cfg.runner == 1) {
                        if (ember_is_available()) {
                            snprintf(val_buf, sizeof(val_buf), "Pronto (SYS-LOAD/ember)");
                            val_color = 0x4ADE80;
                        } else {
                            snprintf(val_buf, sizeof(val_buf), "Nao Encontrado (SYS-LOAD/ember)");
                            val_color = 0xFF5252;
                        }
                    } else {
                        FILE *pf = fopen("mass:/POPS/POPSTARTER.ELF", "rb");
                        if (!pf) pf = fopen("mass:/SYS-LOAD/pops/POPSTARTER.ELF", "rb");
                        if (pf) {
                            fclose(pf);
                            snprintf(val_buf, sizeof(val_buf), "Pronto (POPStarter)");
                            val_color = 0x4ADE80;
                        } else {
                            snprintf(val_buf, sizeof(val_buf), "Verificar POPS/POPSTARTER.ELF");
                            val_color = 0xFBBF24;
                        }
                    }
                } else if (r == 2) {
                    if (s_opt_msg_timer > 0) {
                        snprintf(val_buf, sizeof(val_buf), "%s", s_opt_msg);
                    }
                }

                int vw = gfx_text_width(&gfx_font_mono, val_buf);
                int vx = px + pw - 36 - vw;

                if (r == 2) {
                    if (s_opt_msg_timer > 0) {
                        gfx_text(&gfx_font_mono, vx, ry + 11, val_buf, 0x4ADE80);
                    } else {
                        int bw = 100, bh = 28;
                        int bx = px + pw - 36 - bw;
                        int by = ry + 6;
                        if (theme_is_curved()) {
                            gfx_rrect(bx, by, bw, bh, 6, is_r_sel ? ROW : PANEL, is_r_sel ? ROW : PANEL);
                            gfx_rrect(bx, by, bw, bh, 6, is_r_sel ? ACID : EDGE, is_r_sel ? ACID : EDGE);
                            gfx_rrect(bx + 1, by + 1, bw - 2, bh - 2, 5, is_r_sel ? ROW : PANEL, is_r_sel ? ROW : PANEL);
                        } else {
                            gfx_rect(bx, by, bw, bh, is_r_sel ? ROW : PANEL);
                            frame1(bx, by, bw, bh, is_r_sel ? ACID : EDGE);
                        }
                        gfx_icon(UI_CROSS_14, bx + 10, by + 7, is_r_sel ? ACID : TEXT2);
                        gfx_text(&gfx_font_mono, bx + 30, by + 7, "BUSCAR", is_r_sel ? ACID : TEXT2);
                    }
                } else if (r == 1) {
                    gfx_text(&gfx_font_mono, vx, ry + 11, val_buf, val_color);
                } else if (is_r_sel) {
                    gfx_text(&gfx_font_mono, vx - 18, ry + 11, "<", ACID);
                    gfx_text(&gfx_font_mono, vx, ry + 11, val_buf, ACID);
                    gfx_text(&gfx_font_mono, vx + vw + 8, ry + 11, ">", ACID);
                } else {
                    gfx_text(&gfx_font_mono, vx, ry + 11, val_buf, TEXT2);
                }
            }
        } else {
            /* Rótulos das opções PS2 */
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

            const char *mc_names[4] = {
                i18n("game_opt.mc_default"),
                i18n("game_opt.mc_game"),
                i18n("game_opt.mc_phys1"),
                i18n("game_opt.mc_shared")
            };

            /* As 11 linhas cabem sempre na caixa: em telas baixas elas ficam mais juntas */
            int rp = compact ? (ph - 48 - 18 - 6) / 11 : 38; /* distancia entre linhas */
            if (rp > 38) rp = 38;
            int rh = compact ? rp - 4 : 34;                  /* altura do destaque */
            int dy = compact ? (rh - 22) / 2 - 2 : 6;        /* texto dentro do destaque */

            for (int r = 0; r < 11; r++) {
                int ry = py + 48 + r * rp;
                if (r >= 5) {
                    ry += 18;
                }

                if (r == 5) {
                    int div_y = py + 48 + 5 * rp - 6;
                    gfx_rect(px + 20, div_y, pw - 40, 1, EDGE);
                    gfx_text(&gfx_font_mono, px + 24, div_y + 4, i18n("game_opt.gc_title"), LABEL);
                }

                int is_r_sel = (r == s_opt_row);
                if (is_r_sel) {
                    if (theme_is_curved()) {
                        gfx_rrect(px + 16, ry - 3, pw - 32, rh, 8, ROW, ROW);
                        gfx_rrect(px + 16, ry - 3, 4, rh, 2, ACID, ACID);
                    } else {
                        gfx_rect(px + 16, ry - 3, pw - 32, rh, ROW);
                        gfx_rect(px + 16, ry - 3, 4, rh, ACID);
                    }
                }

                gfx_text(&gfx_font_ui, px + 30, ry + dy, opt_labels[r],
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
                    if (!neutrino_supports_gsm()) {
                        snprintf(val_buf, sizeof(val_buf), "%s", i18n("gsm.unavailable"));
                    } else {
                        const char *g_lbl = i18n("gsm.use_default");
                        if (s_current_gsm.video == GSM_OVR_OFF)          g_lbl = i18n("gsm.off");
                        else if (s_current_gsm.video == GSM_OVR_FP2)     g_lbl = i18n("gsm.fp2");
                        else if (s_current_gsm.video == GSM_OVR_FP1)     g_lbl = i18n("gsm.fp1");
                        else if (s_current_gsm.video == GSM_OVR_1080IX1) g_lbl = i18n("gsm.1080x1");
                        else if (s_current_gsm.video == GSM_OVR_1080IX2) g_lbl = i18n("gsm.1080x2");
                        else if (s_current_gsm.video == GSM_OVR_1080IX3) g_lbl = i18n("gsm.1080x3");
                        snprintf(val_buf, sizeof(val_buf), "%s", g_lbl);
                    }
                } else if (r == 3) {
                    if (!neutrino_supports_gsm()) {
                        snprintf(val_buf, sizeof(val_buf), "%s", i18n("gsm.unavailable"));
                    } else {
                        const char *c_lbl = i18n("gsm.use_default");
                        if (s_current_gsm.compat == 0)      c_lbl = i18n("gsm.compat_none");
                        else if (s_current_gsm.compat == 1) c_lbl = i18n("gsm.compat_1");
                        else if (s_current_gsm.compat == 2) c_lbl = i18n("gsm.compat_2");
                        else if (s_current_gsm.compat == 3) c_lbl = i18n("gsm.compat_3");
                        snprintf(val_buf, sizeof(val_buf), "%s", c_lbl);
                    }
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
                        gfx_text(&gfx_font_mono, vx, ry + dy + 1, val_buf, 0x4ADE80);
                    } else {
                        /* Botão de Ação no padrão NULD */
                        int bw = 96, bh = (rh < 28) ? rh - 2 : 24;
                        int bx = px + pw - 36 - bw;
                        int by = compact ? ry - 3 + (rh - bh) / 2 : ry + 4;
                        if (theme_is_curved()) {
                            gfx_rrect(bx, by, bw, bh, 6, is_r_sel ? ROW : PANEL, is_r_sel ? ROW : PANEL);
                            gfx_rrect(bx, by, bw, bh, 6, is_r_sel ? ACID : EDGE, is_r_sel ? ACID : EDGE);
                            gfx_rrect(bx + 1, by + 1, bw - 2, bh - 2, 5, is_r_sel ? ROW : PANEL, is_r_sel ? ROW : PANEL);
                        } else {
                            gfx_rect(bx, by, bw, bh, is_r_sel ? ROW : PANEL);
                            frame1(bx, by, bw, bh, is_r_sel ? ACID : EDGE);
                        }

                        float rx_pts[34], ry_pts[34];
                        float cx = (float)(bx + 14);
                        float cy = (float)(by + bh / 2);
                        for (int i = 0; i < 34; i++) {
                            rx_pts[i] = cx + s_circ_dx[i] * 0.75f;
                            ry_pts[i] = cy + s_circ_dy[i] * 0.75f;
                        }
                        gfx_stroke(rx_pts, ry_pts, 34, 1.0f, is_r_sel ? ACID : LABEL);
                        gfx_icon(UI_CROSS_14, (int)cx - 7, (int)cy - 7, is_r_sel ? ACID : TEXT2);
                        gfx_text(&gfx_font_mono, bx + 28, by + (bh - 14) / 2, "BUSCAR", is_r_sel ? ACID : TEXT2);
                    }
                } else if (r == 1 && s_current_cfg.runner == 0) {
                    gfx_text(&gfx_font_mono, vx, ry + dy + 1, val_buf, TEXT2);
                } else if (is_r_sel) {
                    gfx_text(&gfx_font_mono, vx - 18, ry + dy + 1, "<", ACID);
                    gfx_text(&gfx_font_mono, vx, ry + dy + 1, val_buf, ACID);
                    gfx_text(&gfx_font_mono, vx + vw + 8, ry + dy + 1, ">", ACID);
                } else {
                    gfx_text(&gfx_font_mono, vx, ry + dy + 1, val_buf, TEXT2);
                }
            }

            if (s_opt_row == 2 || s_opt_row == 3) {
                const char *gw = i18n("gsm.warn_short");
                int gww = gfx_text_width(&gfx_font_mono, gw);
                if (gww > pw) {
                    char gl1[88] = {0}, gl2[88] = {0};
                    snprintf(gl1, sizeof(gl1), "%.80s", gw);
                    if (strlen(gw) > 80) snprintf(gl2, sizeof(gl2), "%.80s", gw + 80);
                    gfx_rect(px, py + ph + 6, pw, gl2[0] ? 40 : 24, BG);
                    gfx_text(&gfx_font_mono, px + 14, py + ph + 9, gl1, 0xFFCA28);
                    if (gl2[0]) gfx_text(&gfx_font_mono, px + 14, py + ph + 26, gl2, 0xFFCA28);
                } else {
                    gfx_rect(px, py + ph + 6, pw, 24, BG);
                    gfx_text(&gfx_font_mono, px + (pw - gww) / 2, py + ph + 9, gw, 0xFFCA28);
                }
            }
        }
    }

    /* 7. Modal de Alerta: Neutrino / Plugin Não Encontrado em SYS-LOAD */
    if (s_error_modal_open) {
        int mw = compact ? (gw - 32) : 760;
        if (mw > 760) mw = 760;
        int mh = 250;
        int mx = (gw - mw) / 2;
        int my = (gh - mh) / 2;

        /* Fundo escurecido OLED */
        gfx_alpha(0x90);
        gfx_rect(0, 0, gw, gh, BG);

        /* Caixa do modal NULD */
        gfx_rect(mx, my, mw, mh, PANEL);
        frame2(mx, my, mw, mh, 0xFF5252);
        splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

        /* Barra de topo */
        int top_mh = 42;
        gfx_rect(mx, my, mw, top_mh, BG);
        gfx_rect(mx, my + top_mh, mw, 1, 0xFF5252);

        gfx_icon(UI_CHIP_18, mx + 20, my + 12, 0xFF5252);
        ui_bar_head(mx + 52, my, top_mh, mw - 52 - 20, s_error_title, TEXT);

        /* Mensagens informativas */
        ui_text(&gfx_font_ui, mx + 28, my + 64, mw - 56, s_error_msg1, TEXT);

        if (s_error_msg2[0]) {
            gfx_rect(mx + 28, my + 98, mw - 56, 32, ROW);
            frame1(mx + 28, my + 98, mw - 56, 32, EDGE);
            gfx_icon(UI_USB_18, mx + 36, my + 105, ACID);
            ui_text(&gfx_font_mono, mx + 62, my + 104, mw - 62 - 36, s_error_msg2, ACID);
        }

        if (s_error_msg3[0]) {
            ui_text_wrap(&gfx_font_ui, mx + 28, my + 144, mw - 56, 22, 2, s_error_msg3, TEXT2);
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
