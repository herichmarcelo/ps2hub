#include "ui/screens.h"
#include "ui/text_editor.h"
#include "ui/utilities.h"
#include "app.h"
#include "fs/filer.h"
#include "fs/filer_ops.h"
#include "fs/hdd_manager.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/log.h"

#include <libpad.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define PANE_LEFT 0
#define PANE_RIGHT 1
#define VISIBLE_ROWS 10
#define ROW_H 40.0f

typedef enum {
    MODAL_NONE = 0,
    MODAL_ACTION_MENU,
    MODAL_KEYBOARD,
    MODAL_DELETE_CONFIRM,
    MODAL_PSU_RESTORE_CONFIRM,
    MODAL_PROGRESS
} ModalType;

typedef enum {
    KBD_MKDIR = 0,
    KBD_RENAME
} KeyboardMode;

static FilePane s_panes[2];
static int s_active_pane = PANE_LEFT;
static ModalType s_modal = MODAL_NONE;
static int s_action_idx = 0;

static const char *s_action_labels[] = {
    "1. Copiar para o outro lado",
    "2. Mover para o outro lado",
    "3. Criar Nova Pasta",
    "4. Renomear selecionado",
    "5. Excluir selecionado(s)",
    "6. Abrir no Editor de Texto",
    "7. Marcar / Desmarcar todos",
    "8. Cancelar"
};
#define ACTION_COUNT 8

/* Teclado Virtual (OSK) */
static KeyboardMode s_kbd_mode = KBD_MKDIR;
static char s_kbd_text[64];
static int s_kbd_len = 0;
static int s_kbd_cur = 0;
static int s_kbd_row = 1;
static int s_kbd_col = 0;
static int s_kbd_shift = 0;

static const char s_kbd_matrix_lower[4][14] = {
    "1234567890-=_",
    "qwertyuiop[]/",
    "asdfghjkl;'.\\",
    "zxcvbnm,()!+#"
};

static const char s_kbd_matrix_upper[4][14] = {
    "1234567890-=_",
    "QWERTYUIOP{}/",
    "ASDFGHJKL:\".\\",
    "ZXCVBNM<>?!+#"
};

static const char *s_kbd_btn_labels[6] = {
    "Espaco",
    "CAPS",
    "Apagar",
    "Limpar",
    "OK",
    "Cancelar"
};
static const int s_kbd_btn_w[6] = { 120, 90, 90, 80, 110, 110 };

/* Modal de Exclusão */
static int s_del_choice = 0; /* 0 = Não/Cancelar, 1 = Sim/Excluir */

/* Modal de Restauração de Save (.PSU) */
static char s_psu_file_path[PATH_MAX_LEN];
static char s_psu_file_name[NAME_MAX_LEN];
static char s_psu_save_dir[36];
static int s_psu_target_slot = 0; /* 0 = mc0:/, 1 = mc1:/ */
static int s_psu_choice = 0;      /* 0 = Restaurar, 1 = Cancelar */

/* Modal de Progresso de Cópia/Movimentação/Restauração */
static struct {
    char filename[64];
    u64 bytes_done;
    u64 bytes_total;
    float speed_kbps;
    int is_move;
    int is_psu;
} s_progress;

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x, y, w, 1, rgb);
    gfx_rect(x, y + h - 1, w, 1, rgb);
    gfx_rect(x, y, 1, h, rgb);
    gfx_rect(x + w - 1, y, 1, h, rgb);
}

static void frame2(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x, y, w, 2, rgb);
    gfx_rect(x, y + h - 2, w, 2, rgb);
    gfx_rect(x, y, 2, h, rgb);
    gfx_rect(x + w - 2, y, 2, h, rgb);
}

static void sel_row(int x, int y, int w, int h)
{
    if (theme_is_curved()) {
        gfx_rrect(x, y, w, h, 6, ROW, ROW);
        gfx_rrect(x, y, 4, h, 2, ACID, ACID);
    } else {
        gfx_rect(x, y, w, h, ROW);
        gfx_rect(x, y, 4, h, ACID);
    }
}

static int hint_at(int x, int y, int key_icon, const char *key_text, const char *label, int gap)
{
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 8;
    if (key_icon >= 0) {
        float cx = (float)(x - 12), cy = (float)(y + 12);
        theme_draw_ps_hint_icon(key_icon, cx, cy, LABEL, ACID);
        x -= 24;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 14;
        frame1(x - kw, y + 1, kw, 22, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 7, y + 4, key_text, ACID);
        x -= kw;
    }
    return x - gap;
}

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int y = (gh < 600) ? (gh - 34) : 652;
    int gap = (gw < 800) ? 12 : 28;
    return hint_at(x, y, key_icon, key_text, label, gap);
}

static void kbd_insert_char(char c)
{
    if (s_kbd_len >= 48)
        return;

    for (int i = s_kbd_len; i >= s_kbd_cur; i--) {
        s_kbd_text[i + 1] = s_kbd_text[i];
    }
    s_kbd_text[s_kbd_cur] = c;
    s_kbd_cur++;
    s_kbd_len++;
    s_kbd_text[s_kbd_len] = '\0';
}

static void kbd_backspace(void)
{
    if (s_kbd_cur > 0 && s_kbd_len > 0) {
        for (int i = s_kbd_cur - 1; i < s_kbd_len; i++) {
            s_kbd_text[i] = s_kbd_text[i + 1];
        }
        s_kbd_cur--;
        s_kbd_len--;
    }
}

static void kbd_clear(void)
{
    s_kbd_text[0] = '\0';
    s_kbd_len = 0;
    s_kbd_cur = 0;
}

static void kbd_confirm(void)
{
    FilePane *act = &s_panes[s_active_pane];
    if (s_kbd_len > 0) {
        if (s_kbd_mode == KBD_MKDIR) {
            filer_create_folder(act, s_kbd_text);
        } else if (s_kbd_mode == KBD_RENAME) {
            filer_rename_selected(act, s_kbd_text);
        }
    }
    s_modal = MODAL_NONE;
}

static void draw_progress_modal(void);

static void on_filer_progress_cb(const char *filename, u64 bytes_done, u64 bytes_total, float speed_kbps)
{
    strncpy(s_progress.filename, filename, sizeof(s_progress.filename) - 1);
    s_progress.filename[sizeof(s_progress.filename) - 1] = '\0';
    s_progress.bytes_done = bytes_done;
    s_progress.bytes_total = bytes_total;
    s_progress.speed_kbps = speed_kbps;

    gfx_begin();
    filemanager_draw();
    draw_progress_modal();
    gfx_end();
    gfx_flip();
}

void filemanager_init(void)
{
    s_panes[PANE_LEFT].pane_id = 0;
    s_panes[PANE_RIGHT].pane_id = 1;

    filer_init_pane(&s_panes[PANE_LEFT], 0);  /* mc0: */

    /* Se host: estiver acessível (ex: PCSX2 / Dev), abre host: no painel direito; senão USB */
    DIR *d = opendir("host:/");
    if (!d) d = opendir("host:");
    if (!d) d = opendir(".");
    if (d) {
        closedir(d);
        filer_init_pane(&s_panes[PANE_RIGHT], 4); /* host: */
    } else {
        filer_init_pane(&s_panes[PANE_RIGHT], 2); /* USB (mass:) */
    }
    s_active_pane = PANE_LEFT;
    s_modal = MODAL_NONE;
    s_action_idx = 0;
}

void filemanager_update(float dt)
{
    (void)dt;
    FilePane *act = &s_panes[s_active_pane];
    FilePane *other = &s_panes[1 - s_active_pane];

    /* START volta para o menu principal quando não houver modal */
    if (s_modal == MODAL_NONE && pad_pressed(PAD_START)) {
        app_goto(SCREEN_HOME);
        return;
    }

    /* Modal: Exclusão */
    if (s_modal == MODAL_DELETE_CONFIRM) {
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_RIGHT)) {
            s_del_choice = 1 - s_del_choice;
        }
        if (pad_pressed(PAD_CROSS)) {
            if (s_del_choice == 1) {
                filer_delete(act);
            }
            s_modal = MODAL_NONE;
            return;
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_modal = MODAL_NONE;
            return;
        }
        return;
    }

    /* Modal: Restaurar Save (.PSU) */
    if (s_modal == MODAL_PSU_RESTORE_CONFIRM) {
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_RIGHT)) {
            sound_play(SFX_MOVE, 70);
            s_psu_choice = 1 - s_psu_choice;
        }
        if (pad_pressed(PAD_SQUARE) || pad_pressed(PAD_L1) || pad_pressed(PAD_R1)) {
            sound_play(SFX_PANEL, 70);
            s_psu_target_slot = 1 - s_psu_target_slot;
        }
        if (pad_pressed(PAD_CROSS)) {
            if (s_psu_choice == 0) {
                sound_play(SFX_CONFIRM, 85);
                const char *dst_root = (s_psu_target_slot == 1) ? "mc1:/" : "mc0:/";
                s_modal = MODAL_PROGRESS;
                s_progress.is_move = 0;
                s_progress.is_psu = 1;
                filer_op_restore_psu(s_psu_file_path, dst_root, on_filer_progress_cb);
                filer_refresh_pane(&s_panes[PANE_LEFT]);
                filer_refresh_pane(&s_panes[PANE_RIGHT]);
                s_modal = MODAL_NONE;
                return;
            } else {
                sound_play(SFX_PANEL, 70);
                s_modal = MODAL_NONE;
                return;
            }
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            sound_play(SFX_PANEL, 70);
            s_modal = MODAL_NONE;
            return;
        }
        return;
    }

    /* Modal: Teclado Virtual (OSK) */
    if (s_modal == MODAL_KEYBOARD) {
        /* Atalhos rápidos no controle */
        if (pad_pressed(PAD_START)) {
            kbd_confirm();
            return;
        }
        if (pad_pressed(PAD_CIRCLE)) {
            s_modal = MODAL_NONE;
            return;
        }
        if (pad_pressed(PAD_SQUARE)) {
            kbd_insert_char(' ');
            return;
        }
        if (pad_pressed(PAD_TRIANGLE)) {
            kbd_backspace();
            return;
        }
        if (pad_pressed(PAD_L2) || pad_pressed(PAD_R2) || pad_pressed(PAD_SELECT)) {
            s_kbd_shift = !s_kbd_shift;
            sound_play(SFX_MOVE, 70);
            return;
        }
        if (pad_pressed(PAD_L1)) {
            if (s_kbd_cur > 0) {
                s_kbd_cur--;
                sound_play(SFX_MOVE, 60);
            }
            return;
        }
        if (pad_pressed(PAD_R1)) {
            if (s_kbd_cur < s_kbd_len) {
                s_kbd_cur++;
                sound_play(SFX_MOVE, 60);
            }
            return;
        }

        /* Navegação D-Pad */
        if (pad_pressed(PAD_UP)) {
            if (s_kbd_row > 0) {
                s_kbd_row--;
                if (s_kbd_row == 3) {
                    s_kbd_col = (s_kbd_col * 13) / 6;
                    if (s_kbd_col > 12) s_kbd_col = 12;
                }
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_kbd_row < 4) {
                s_kbd_row++;
                if (s_kbd_row == 4) {
                    s_kbd_col = (s_kbd_col * 6) / 13;
                    if (s_kbd_col > 5) s_kbd_col = 5;
                }
            }
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_kbd_col > 0)
                s_kbd_col--;
        }
        if (pad_pressed(PAD_RIGHT)) {
            int max_col = (s_kbd_row == 4) ? 5 : 12;
            if (s_kbd_col < max_col)
                s_kbd_col++;
        }

        /* [X] Digitar caractere selecionado ou acionar botão */
        if (pad_pressed(PAD_CROSS)) {
            if (s_kbd_row < 4) {
                char ch = s_kbd_shift ? s_kbd_matrix_upper[s_kbd_row][s_kbd_col]
                                      : s_kbd_matrix_lower[s_kbd_row][s_kbd_col];
                kbd_insert_char(ch);
            } else {
                switch (s_kbd_col) {
                case 0: kbd_insert_char(' '); sound_play(SFX_MOVE, 60); break;
                case 1:
                    s_kbd_shift = !s_kbd_shift;
                    sound_play(SFX_MOVE, 70);
                    break;
                case 2: kbd_backspace(); sound_play(SFX_MOVE, 60); break;
                case 3: kbd_clear(); sound_play(SFX_MOVE, 60); break;
                case 4: kbd_confirm(); sound_play(SFX_CONFIRM, 85); break;
                case 5: s_modal = MODAL_NONE; sound_play(SFX_EDGE, 75); break;
                }
            }
        }
        return;
    }

    /* Modal: Menu de Ações */
    if (s_modal == MODAL_ACTION_MENU) {
        if (pad_pressed(PAD_UP) && s_action_idx > 0)
            s_action_idx--;
        if (pad_pressed(PAD_DOWN) && s_action_idx < ACTION_COUNT - 1)
            s_action_idx++;

        if (pad_pressed(PAD_CROSS)) {
            if (s_action_idx == 0) {
                /* Copiar */
                if (other->device_idx == 5 && hdd_manager_get_state() != HDD_STATE_READY) {
                    log_warn("Filemanager: Impossivel copiar - HDD destino nao esta READY");
                    s_modal = MODAL_NONE;
                    return;
                }
                if (other->device_idx == 5 && (strcmp(other->current_path, "hdd0:/") == 0 || strcmp(other->current_path, "hdd0:") == 0)) {
                    log_warn("Filemanager: Impossivel copiar para raiz hdd0:/. Entre em uma particao formatada primeiro.");
                    s_modal = MODAL_NONE;
                    return;
                }
                s_modal = MODAL_PROGRESS;
                s_progress.is_move = 0;
                filer_copy(act, other, on_filer_progress_cb);
                s_modal = MODAL_NONE;
            } else if (s_action_idx == 1) {
                /* Mover */
                if (other->device_idx == 5 && hdd_manager_get_state() != HDD_STATE_READY) {
                    log_warn("Filemanager: Impossivel mover - HDD destino nao esta READY");
                    s_modal = MODAL_NONE;
                    return;
                }
                if (other->device_idx == 5 && (strcmp(other->current_path, "hdd0:/") == 0 || strcmp(other->current_path, "hdd0:") == 0)) {
                    log_warn("Filemanager: Impossivel mover para raiz hdd0:/. Entre em uma particao formatada primeiro.");
                    s_modal = MODAL_NONE;
                    return;
                }
                s_modal = MODAL_PROGRESS;
                s_progress.is_move = 1;
                filer_move(act, other, on_filer_progress_cb);
                s_modal = MODAL_NONE;
            } else if (s_action_idx == 2) {
                /* Criar Nova Pasta */
                if (act->device_idx == 5 && (strcmp(act->current_path, "hdd0:/") == 0 || strcmp(act->current_path, "hdd0:") == 0)) {
                    log_warn("Filemanager: Impossivel criar pasta diretamente na tabela de particoes (hdd0:). Entre em uma particao primeiro.");
                    s_modal = MODAL_NONE;
                    return;
                }
                s_modal = MODAL_KEYBOARD;
                s_kbd_mode = KBD_MKDIR;
                s_kbd_text[0] = '\0';
                s_kbd_len = 0;
                s_kbd_cur = 0;
                s_kbd_row = 1;
                s_kbd_col = 0;
                s_kbd_shift = 0;
            } else if (s_action_idx == 3) {
                /* Renomear selecionado */
                if (act->device_idx == 5 && (strcmp(act->current_path, "hdd0:/") == 0 || strcmp(act->current_path, "hdd0:") == 0)) {
                    log_warn("Filemanager: Nao e permitido renomear particoes do sistema.");
                    s_modal = MODAL_NONE;
                    return;
                }
                if (act->count > 0 && act->selected >= 0 && act->selected < act->count) {
                    s_modal = MODAL_KEYBOARD;
                    s_kbd_mode = KBD_RENAME;
                    char clean_name[NAME_MAX_LEN];
                    strncpy(clean_name, act->items[act->selected].name, sizeof(clean_name) - 1);
                    clean_name[sizeof(clean_name) - 1] = '\0';
                    int clen = strlen(clean_name);
                    if (clen > 0 && clean_name[clen - 1] == '/') clean_name[clen - 1] = '\0';
                    strncpy(s_kbd_text, clean_name, sizeof(s_kbd_text) - 1);
                    s_kbd_text[sizeof(s_kbd_text) - 1] = '\0';
                    s_kbd_len = strlen(s_kbd_text);
                    s_kbd_cur = s_kbd_len;
                    s_kbd_row = 1;
                    s_kbd_col = 0;
                    s_kbd_shift = 0;
                } else {
                    s_modal = MODAL_NONE;
                }
            } else if (s_action_idx == 4) {
                /* Excluir selecionado(s) */
                if (act->device_idx == 5 && (strcmp(act->current_path, "hdd0:/") == 0 || strcmp(act->current_path, "hdd0:") == 0)) {
                    log_warn("Filemanager: Nao e permitido excluir particoes diretamente por este menu.");
                    s_modal = MODAL_NONE;
                    return;
                }
                s_modal = MODAL_DELETE_CONFIRM;
                s_del_choice = 0; /* 0 = Não/Cancelar por segurança */
            } else if (s_action_idx == 5) {
                /* Abrir no Editor de Texto ou Restaurar Save (.PSU) */
                if (act->count > 0 && act->selected >= 0 && act->selected < act->count) {
                    FileEntry *ent = &act->items[act->selected];
                    if (ent->type == FT_VMC) {
                        utilities_set_tab(3);
                        s_modal = MODAL_NONE;
                        app_goto(SCREEN_UTILITIES);
                        return;
                    }
                    if (ent->type == FT_PSU) {
                        strncpy(s_psu_file_path, ent->full_path, sizeof(s_psu_file_path) - 1);
                        s_psu_file_path[sizeof(s_psu_file_path) - 1] = '\0';
                        strncpy(s_psu_file_name, ent->name, sizeof(s_psu_file_name) - 1);
                        s_psu_file_name[sizeof(s_psu_file_name) - 1] = '\0';

                        if (filer_op_peek_psu(s_psu_file_path, s_psu_save_dir, sizeof(s_psu_save_dir)) != 0) {
                            snprintf(s_psu_save_dir, sizeof(s_psu_save_dir), "%.32s", ent->name);
                        }

                        if (other->device_idx == 1) {
                            s_psu_target_slot = 1;
                        } else {
                            s_psu_target_slot = 0;
                        }
                        s_psu_choice = 0;
                        s_modal = MODAL_PSU_RESTORE_CONFIRM;
                        return;
                    } else if (ent->type != FT_DIR) {
                        char real_path[PATH_MAX_LEN];
                        filer_translate_path(ent->full_path, real_path, sizeof(real_path), filer_get_pane_mountpoint(act));
                        text_editor_open(real_path, ent->name);
                        s_modal = MODAL_NONE;
                        app_goto(SCREEN_TEXT_EDITOR);
                        return;
                    }
                }
                s_modal = MODAL_NONE;
            } else if (s_action_idx == 6) {
                /* Marcar / Desmarcar todos */
                filer_toggle_mark_all(act);
                s_modal = MODAL_NONE;
            } else {
                /* Cancelar */
                s_modal = MODAL_NONE;
            }
        }

        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE))
            s_modal = MODAL_NONE;

        return;
    }

    /* Auto-refresh do painel HDD: disparado uma única vez na transição para READY */
    static HddState s_fm_last_hdd_state = HDD_STATE_IDLE;
    HddState cur_h_st = hdd_manager_get_state();
    if (s_fm_last_hdd_state != HDD_STATE_READY && cur_h_st == HDD_STATE_READY) {
        if (s_panes[PANE_LEFT].device_idx == 5) {
            filer_refresh_pane(&s_panes[PANE_LEFT]);
        }
        if (s_panes[PANE_RIGHT].device_idx == 5) {
            filer_refresh_pane(&s_panes[PANE_RIGHT]);
        }
    }
    s_fm_last_hdd_state = cur_h_st;

    /* L1 e R1 alternam o painel ativo */
    if (pad_pressed(PAD_L1) || pad_pressed(PAD_R1)) {
        sound_play(SFX_PANEL, 70);
        s_active_pane = 1 - s_active_pane;
        return;
    }

    /* L2 e R2 ciclam dispositivos do painel ativo */
    if (pad_pressed(PAD_L2)) {
        sound_play(SFX_PANEL, 70);
        int next_dev = (act->device_idx + 7) % 8;
        filer_switch_device(act, next_dev);
    }
    if (pad_pressed(PAD_R2)) {
        sound_play(SFX_PANEL, 70);
        int next_dev = (act->device_idx + 1) % 8;
        filer_switch_device(act, next_dev);
    }

    /* Navegação vertical no painel ativo */
    if (pad_pressed(PAD_DOWN)) {
        if (act->selected < act->count - 1) {
            act->selected++;
            sound_play(SFX_MOVE, 70);
            if (act->selected >= act->scroll + VISIBLE_ROWS)
                act->scroll = act->selected - VISIBLE_ROWS + 1;
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }
    if (pad_pressed(PAD_UP)) {
        if (act->selected > 0) {
            act->selected--;
            sound_play(SFX_MOVE, 70);
            if (act->selected < act->scroll)
                act->scroll = act->selected;
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }

    /* Se o painel ativo for hdd0: e ainda não estiver READY, bloqueia operações de arquivo */
    if (act->device_idx == 5) {
        HddState h_st = hdd_manager_get_state();
        if ((h_st == HDD_STATE_IDLE || h_st == HDD_STATE_NO_DISK || h_st == HDD_STATE_ERROR) && pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            hdd_manager_request_load();
            return;
        }
        if (h_st != HDD_STATE_READY) {
            /* Bloqueia entrar, marcar e menu de ações */
            return;
        }
    }

    /* [X] Abrir pasta, executar ELF, abrir texto (.ini/.txt/.cfg) ou restaurar save (.psu) */
    if (pad_pressed(PAD_CROSS)) {
        sound_play(SFX_CONFIRM, 85);
        if (act->count > 0 && act->selected >= 0 && act->selected < act->count) {
            FileEntry *ent = &act->items[act->selected];
            if (ent->type == FT_VMC) {
                utilities_set_tab(3);
                app_goto(SCREEN_UTILITIES);
                return;
            }
            if (ent->type == FT_PSU) {
                strncpy(s_psu_file_path, ent->full_path, sizeof(s_psu_file_path) - 1);
                s_psu_file_path[sizeof(s_psu_file_path) - 1] = '\0';
                strncpy(s_psu_file_name, ent->name, sizeof(s_psu_file_name) - 1);
                s_psu_file_name[sizeof(s_psu_file_name) - 1] = '\0';

                if (filer_op_peek_psu(s_psu_file_path, s_psu_save_dir, sizeof(s_psu_save_dir)) != 0) {
                    snprintf(s_psu_save_dir, sizeof(s_psu_save_dir), "%.32s", ent->name);
                }

                if (other->device_idx == 1) {
                    s_psu_target_slot = 1;
                } else {
                    s_psu_target_slot = 0;
                }
                s_psu_choice = 0;
                s_modal = MODAL_PSU_RESTORE_CONFIRM;
                return;
            }
            if (ent->type == FT_CFG || ent->type == FT_TXT) {
                char real_path[PATH_MAX_LEN];
                filer_translate_path(ent->full_path, real_path, sizeof(real_path), filer_get_pane_mountpoint(act));
                text_editor_open(real_path, ent->name);
                app_goto(SCREEN_TEXT_EDITOR);
                return;
            }
        }
        filer_enter_selected(act);
    }

    /* [△] Voltar de pasta */
    if (pad_pressed(PAD_TRIANGLE)) {
        sound_play(SFX_PANEL, 70);
        filer_go_up(act);
    }

    /* [□] Marcar arquivo */
    if (pad_pressed(PAD_SQUARE)) {
        sound_play(SFX_CONFIRM, 70);
        filer_toggle_mark(act);
    }

    /* [○] Menu de ações */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        s_modal = MODAL_ACTION_MENU;
        s_action_idx = 0;
    }
}

static void draw_header(void)
{
    /* Barras verticais estilizadas à esquerda */
    gfx_rect(64, 34, 4, 18, 0x29B6F6);
    gfx_rect(71, 34, 4, 18, 0x26C6DA);
    gfx_rect(78, 34, 4, 18, 0xFFCA28);
    gfx_rect(85, 34, 4, 18, 0xFF7043);

    /* Título do wLaunchELF Modern */
    gfx_text(&gfx_font_ui, 100, 32, "wLaunchELF Modern  v4.43x_MX4", TEXT);

    /* Status do sistema à direita (relógio RTC real com fallback seguro) */
    char status_str[48];
    time_t now_t = time(NULL);
    struct tm *tm_now = (now_t != (time_t)-1) ? localtime(&now_t) : NULL;
    if (tm_now && tm_now->tm_year >= 100) {
        snprintf(status_str, sizeof(status_str), "%02d:%02d:%02d   IOP: 36.8MHz",
                 tm_now->tm_hour, tm_now->tm_min, tm_now->tm_sec);
    } else {
        snprintf(status_str, sizeof(status_str), "v%s   IOP: 36.8MHz", APP_VERSION);
    }
    int gw = gfx_w();
    int margin = (gw < 1000) ? ((gw < 800) ? 16 : 36) : 64;
    int sw = gfx_text_width(&gfx_font_mono, status_str);
    gfx_text(&gfx_font_mono, gw - margin - sw, 34, status_str, TEXT2);
}

static void draw_file_badge(FileType type, int x, int y)
{
    switch (type) {
    case FT_DIR:
        /* Pasta amarela/ouro */
        gfx_rect(x, y + 3, 16, 12, 0xFFA000);
        gfx_rect(x, y, 7, 4, 0xFFA000);
        break;
    case FT_ELF:
        /* Badge verde esmeralda ELF */
        gfx_rect(x - 2, y + 1, 28, 16, 0x00E676);
        gfx_text(&gfx_font_mono, x + 2, y + 2, "ELF", BG);
        break;
    case FT_ISO:
        /* Badge vermelho ISO */
        gfx_rect(x - 2, y + 1, 28, 16, 0xFF5252);
        gfx_text(&gfx_font_mono, x + 2, y + 2, "ISO", TEXT);
        break;
    case FT_CFG:
        /* Badge ciano CFG */
        gfx_rect(x - 2, y + 1, 28, 16, 0x00E5FF);
        gfx_text(&gfx_font_mono, x + 2, y + 2, "CFG", BG);
        break;
    case FT_TXT:
        /* Badge âmbar TXT */
        gfx_rect(x - 2, y + 1, 28, 16, 0xF59E0B);
        gfx_text(&gfx_font_mono, x + 2, y + 2, "TXT", BG);
        break;
    case FT_PSU:
        /* Badge roxo PSU */
        gfx_rect(x - 2, y + 1, 28, 16, 0xAB47BC);
        gfx_text(&gfx_font_mono, x + 2, y + 2, "PSU", TEXT);
        break;
    case FT_VMC:
        /* Badge azul VMC */
        gfx_rect(x - 2, y + 1, 28, 16, 0x38BDF8);
        gfx_text(&gfx_font_mono, x + 2, y + 2, "VMC", BG);
        break;
    default:
        /* Arquivo genérico cinza */
        gfx_rect(x, y + 2, 14, 14, 0x78909C);
        break;
    }
}

static void draw_pane(const FilePane *pane, int px, int py, int pw, int ph, int is_active)
{
    int i;
    unsigned border_col = is_active ? ACID : EDGE;

    /* Caixa de fundo do painel */
    if (theme_is_curved()) {
        gfx_rrect(px, py, pw, ph, 14, 0x080B10, 0x080B10);
        gfx_alpha(0x80);
        gfx_rrect(px, py, pw, ph, 14, border_col, border_col);
        gfx_rrect(px + 1, py + 1, pw - 2, ph - 2, 13, 0x080B10, 0x080B10);
        if (is_active) {
            theme_halo(px, py, pw, ph, ACID, 4);
        }
    } else {
        gfx_rect(px, py, pw, ph, 0x080B10);
        if (is_active)
            frame2(px, py, pw, ph, border_col);
        else
            frame1(px, py, pw, ph, border_col);
    }

    /* Abas de dispositivos no topo */
    /* 8 abas; em telas estreitas (480i) usa nomes curtos para nao sobrepor */
    static const char *devs_long[8]  = {"mc0:", "mc1:", "USB", "MX4SIO", "SMB", "hdd0:", "DEVS", "MMCE"};
    static const char *devs_short[8] = {"MC0", "MC1", "USB", "MX4", "SMB", "HDD", "DEV", "MMC"};
    int tab_w = (pw - 24) / 8;
    int tab_y = py + 12;
    const gfx_font *tab_font = (tab_w < 64) ? &gfx_font_mono : &gfx_font_ui;
    const char *const *devs = (tab_w < 56) ? devs_short : devs_long;

    for (i = 0; i < 8; i++) {
        int tx = px + 12 + i * (tab_w + 1);
        int is_sel_dev = (pane->device_idx == i);

        if (theme_is_curved()) {
            if (is_sel_dev) {
                unsigned tab_bg = is_active ? ACID : 0xE8ECF6;
                unsigned tab_fg = is_active ? theme_accent_contrast_text() : BG;
                gfx_rrect(tx, tab_y, tab_w, 24, 11, tab_bg, tab_bg);
                int tw = gfx_text_width(tab_font, devs[i]);
                gfx_text(tab_font, tx + (tab_w - tw) / 2, tab_y + 3, devs[i], tab_fg);
            } else {
                gfx_rrect(tx, tab_y, tab_w, 24, 11, EDGE, EDGE);
                gfx_rrect(tx + 1, tab_y + 1, tab_w - 2, 22, 10, 0x080B10, 0x080B10);
                int tw = gfx_text_width(tab_font, devs[i]);
                gfx_text(tab_font, tx + (tab_w - tw) / 2, tab_y + 3, devs[i], TEXT2);
            }
        } else {
            if (is_sel_dev) {
                unsigned tab_bg = is_active ? ACID : 0xE8ECF6;
                unsigned tab_fg = BG;
                gfx_rect(tx, tab_y, tab_w, 24, tab_bg);
                int tw = gfx_text_width(tab_font, devs[i]);
                gfx_text(tab_font, tx + (tab_w - tw) / 2, tab_y + 3, devs[i], tab_fg);
            } else {
                frame1(tx, tab_y, tab_w, 24, EDGE);
                int tw = gfx_text_width(tab_font, devs[i]);
                gfx_text(tab_font, tx + (tab_w - tw) / 2, tab_y + 3, devs[i], TEXT2);
            }
        }
    }

    /* Linha de caminho atual em amarelo ouro (com scissor para não vazar ao outro painel) */
    int path_y = tab_y + 34;
    gfx_scissor(px + 10, path_y - 2, px + pw - 10, path_y + 24);
    gfx_text(&gfx_font_ui, px + 14, path_y, pane->current_path, 0xFFCA28);
    gfx_scissor(0, 0, gfx_w() - 1, gfx_h() - 1);

    /* Linhas de arquivos */
    int list_y = path_y + 26;
    if (pane->device_idx == 5) {
        HddState h_st = hdd_manager_get_state();
        if (h_st == HDD_STATE_IDLE) {
            gfx_icon(UI_CHIP_18, px + 24, list_y + 36, 0x38BDF8);
            gfx_text(&gfx_font_ui, px + 52, list_y + 34, "Disco Rigido em repouso (Modo Lazy)", TEXT);
            gfx_text(&gfx_font_mono, px + 24, list_y + 68, "Pressione [X] para carregar drivers e acessar", 0x38BDF8);
            return;
        } else if (h_st == HDD_STATE_LOADING) {
            static int s_spin_tick = 0;
            s_spin_tick = (s_spin_tick + 4) % 360;
            float rad = (float)s_spin_tick * 0.0174533f;
            float cx = (float)(px + 36), cy = (float)(list_y + 44);
            float sx = cx + cosf(rad) * 12.0f;
            float sy = cy + sinf(rad) * 12.0f;
            gfx_rect((int)cx - 10, (int)cy - 10, 20, 20, 0x182436);
            gfx_rect((int)sx - 3, (int)sy - 3, 6, 6, ACID);
            gfx_text(&gfx_font_ui, px + 64, list_y + 34, "Inicializando HDD e montando particoes...", 0x38BDF8);
            gfx_text(&gfx_font_mono, px + 64, list_y + 64, "Aguarde o spin-up do disco ATA...", TEXT2);
            return;
        } else if (h_st == HDD_STATE_NO_DISK) {
            gfx_rect(px + 24, list_y + 38, 16, 16, 0xFF5252);
            gfx_text(&gfx_font_ui, px + 50, list_y + 34, "Nenhum disco ATA conectado", 0xFF5252);
            gfx_text(&gfx_font_mono, px + 24, list_y + 68, "Conecte o adaptador com um HD IDE/SATA", TEXT2);
            return;
        } else if (h_st == HDD_STATE_UNFORMATTED) {
            gfx_rect(px + 24, list_y + 38, 16, 16, 0xFFA000);
            gfx_text(&gfx_font_ui, px + 50, list_y + 34, "Disco NAO formatado no padrao APA", 0xFFA000);
            gfx_text(&gfx_font_mono, px + 24, list_y + 68, "Formate em Utilidades > HDD Manager", TEXT2);
            return;
        } else if (h_st == HDD_STATE_ERROR) {
            gfx_rect(px + 24, list_y + 38, 16, 16, 0xFF1744);
            gfx_text(&gfx_font_ui, px + 50, list_y + 34, "Erro ao iniciar controladores ATA/DEV9", 0xFF1744);
            gfx_text(&gfx_font_mono, px + 24, list_y + 68, "Verifique o adaptador e alimentacao do HD", TEXT2);
            return;
        }
    }

    if (pane->count == 0) {
        gfx_text(&gfx_font_ui, px + 24, list_y + 40, "(Diretorio vazio ou dispositivo desconectado)", LABEL);
        gfx_text(&gfx_font_mono, px + 24, list_y + 68, "Pressione L2 / R2 para alternar dispositivos", TEXT2);
    }

    int end_row = pane->scroll + VISIBLE_ROWS;
    if (end_row > pane->count)
        end_row = pane->count;

    for (i = pane->scroll; i < end_row; i++) {
        int ry = list_y + (int)((i - pane->scroll) * ROW_H);
        int is_sel = (is_active && i == pane->selected);
        const FileEntry *ent = &pane->items[i];

        /* Destaque do item selecionado */
        if (is_sel) {
            sel_row(px + 8, ry - 3, pw - 16, (int)ROW_H - 4);
        }

        /* Checkbox */
        int cb_x = px + 18;
        int cb_y = ry + 8;
        frame1(cb_x, cb_y, 14, 14, ent->is_marked ? ACID : LABEL);
        if (ent->is_marked) {
            gfx_rect(cb_x + 3, cb_y + 3, 8, 8, ACID);
        }

        /* Ícone ou Badge do arquivo */
        int is_hdd_root = (pane->device_idx == 5 && (strcmp(pane->current_path, "hdd0:/") == 0 || strcmp(pane->current_path, "hdd0:") == 0));
        if (is_hdd_root) {
            int is_sys = (strncmp(ent->name, "__", 2) == 0);
            unsigned badge_col = is_sys ? 0xF87171 : ACID;
            const char *badge_str = is_sys ? "SYS" : "PFS";
            gfx_rect(px + 40, ry + 7, 28, 16, badge_col);
            gfx_text(&gfx_font_mono, px + 44, ry + 8, badge_str, BG);
        } else {
            draw_file_badge(ent->type, px + 42, ry + 6);
        }

        /* Nome do arquivo */
        char short_name[40];
        snprintf(short_name, sizeof(short_name), "%.36s", ent->name);
        unsigned name_col = is_sel ? TEXT : (is_hdd_root && strncmp(ent->name, "__", 2) == 0 ? 0xF87171 : 0xD0D6E2);
        gfx_text(&gfx_font_ui, px + 76, ry + 5, short_name, name_col);

        /* Tipo/Tamanho à direita */
        if (is_hdd_root && ent->size_bytes > 0) {
            char sz_buf[16];
            filer_format_size(ent->size_bytes, sz_buf, sizeof(sz_buf));
            int sw = gfx_text_width(&gfx_font_mono, sz_buf);
            gfx_text(&gfx_font_mono, px + pw - 20 - sw, ry + 6, sz_buf, ACID);
        } else if (ent->type == FT_DIR) {
            int dw = gfx_text_width(&gfx_font_mono, "DIR");
            gfx_text(&gfx_font_mono, px + pw - 20 - dw, ry + 6, "DIR", 0xFFCA28);
        } else {
            char sz_buf[16];
            filer_format_size(ent->size_bytes, sz_buf, sizeof(sz_buf));
            int sw = gfx_text_width(&gfx_font_mono, sz_buf);
            gfx_text(&gfx_font_mono, px + pw - 20 - sw, ry + 6, sz_buf, TEXT2);
        }
    }

    /* Rodapé do painel: espaço livre e contagem */
    int foot_y = py + ph - 28;
    char free_str[32];
    char count_str[32];

    filer_format_size(pane->free_bytes, free_str, sizeof(free_str));
    char free_msg[48];
    snprintf(free_msg, sizeof(free_msg), "%s livres", free_str);
    int marked = filer_count_marked(pane);
    if (marked > 0) {
        snprintf(count_str, sizeof(count_str), "%d itens (%d marcados)", pane->count, marked);
    } else {
        snprintf(count_str, sizeof(count_str), "%d itens", pane->count);
    }

    gfx_text(&gfx_font_mono, px + 14, foot_y, free_msg, LABEL);
    int cw = gfx_text_width(&gfx_font_mono, count_str);
    gfx_text(&gfx_font_mono, px + pw - 14 - cw, foot_y, count_str, LABEL);
}

static void draw_footer(void)
{
    int gw = gfx_w();
    int margin = (gw < 1000) ? ((gw < 800) ? 16 : 36) : 64;
    int rx = gw - margin;
    if (gw >= 720) rx = hint(rx, -1, "START", "Sair");
    rx = hint(rx, -1, "L1/R1", "Lado");
    rx = hint(rx, UI_CIRCLE_14, NULL, "Acoes");
    rx = hint(rx, UI_SQUARE_14, NULL, "Marcar");
    rx = hint(rx, UI_TRIANGLE_14, NULL, "Voltar");
    hint(rx, UI_CROSS_14, NULL, "Abrir");
}

static void draw_action_menu(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int dw = (gw < 480) ? (gw - 24) : 450;
    int dh = (gh < 420) ? (gh - 40) : 380;
    int dx = (gw - dw) / 2;
    int dy = (gh - dh) / 2;
    int i;

    /* Escurece fundo */
    gfx_alpha(0x60);
    gfx_rect(0, 0, gw, gh, BG);
    gfx_alpha(0x80);

    /* Caixa */
    if (theme_is_curved()) {
        theme_halo(dx, dy, dw, dh, ACID, 6);
        gfx_rrect(dx, dy, dw, dh, 14, PANEL, PANEL);
        gfx_rrect(dx, dy, dw, dh, 14, ACID, ACID);
        gfx_rrect(dx + 1, dy + 1, dw - 2, dh - 2, 13, PANEL, PANEL);
    } else {
        gfx_rect(dx, dy, dw, dh, PANEL);
        frame2(dx, dy, dw, dh, ACID);
    }

    gfx_icon(UI_GEAR_18, dx + 24, dy + 20, ACID);
    gfx_text(&gfx_font_ui, dx + 52, dy + 18, "Menu de Acoes wLaunchELF", TEXT);
    gfx_rect(dx + 24, dy + 52, dw - 48, 1, EDGE);

    FilePane *act = &s_panes[s_active_pane];
    int is_cur_psu = (act->count > 0 && act->selected >= 0 && act->selected < act->count && act->items[act->selected].type == FT_PSU);
    int is_cur_vmc = (act->count > 0 && act->selected >= 0 && act->selected < act->count && act->items[act->selected].type == FT_VMC);

    for (i = 0; i < ACTION_COUNT; i++) {
        int my = dy + 66 + i * 36;
        int is_sel = (i == s_action_idx);

        if (is_sel) {
            sel_row(dx + 16, my - 3, dw - 32, 30);
        }

        const char *label = s_action_labels[i];
        if (i == 5 && is_cur_psu) {
            label = "6. Restaurar Save (.PSU) no MC";
        } else if (i == 5 && is_cur_vmc) {
            label = "6. Abrir no VMC Manager";
        }

        gfx_text(&gfx_font_ui, dx + 32, my + 2, label, is_sel ? TEXT : TEXT2);
    }
}

static void draw_keyboard_modal(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int dw = (gw < 804) ? (gw - 24) : 780;
    int dh = (gh < 450) ? (gh - 40) : 410;
    int dx = (gw - dw) / 2;
    int dy = (gh - dh) / 2;

    /* Escurece fundo */
    gfx_alpha(0x60);
    gfx_rect(0, 0, gw, gh, BG);
    gfx_alpha(0x80);

    /* Caixa principal do OSK */
    if (theme_is_curved()) {
        theme_halo(dx, dy, dw, dh, ACID, 6);
        gfx_rrect(dx, dy, dw, dh, 14, PANEL, PANEL);
        gfx_rrect(dx, dy, dw, dh, 14, ACID, ACID);
        gfx_rrect(dx + 1, dy + 1, dw - 2, dh - 2, 13, PANEL, PANEL);
    } else {
        gfx_rect(dx, dy, dw, dh, PANEL);
        frame2(dx, dy, dw, dh, ACID);
    }

    /* Cabeçalho */
    const char *title = (s_kbd_mode == KBD_MKDIR) ? "Criar Nova Pasta" : "Renomear Item Selecionado";
    gfx_icon(UI_GEAR_18, dx + 24, dy + 18, ACID);
    gfx_text(&gfx_font_ui, dx + 52, dy + 16, title, TEXT);

    /* Caixa de texto de entrada */
    int ib_x = dx + 24;
    int ib_y = dy + 48;
    int ib_w = dw - 48;
    int ib_h = 36;
    gfx_rect(ib_x, ib_y, ib_w, ib_h, 0x080B10);
    frame1(ib_x, ib_y, ib_w, ib_h, ACID);

    /* Texto digitado */
    gfx_text(&gfx_font_ui, ib_x + 12, ib_y + 6, s_kbd_text, TEXT);

    /* Cursor de texto piscante */
    char prefix[64];
    strncpy(prefix, s_kbd_text, s_kbd_cur);
    prefix[s_kbd_cur] = '\0';
    int cur_x = ib_x + 12 + gfx_text_width(&gfx_font_ui, prefix);
    gfx_rect(cur_x, ib_y + 6, 2, 24, ACID);

    /* Contador de caracteres à direita */
    char cnt_str[16];
    snprintf(cnt_str, sizeof(cnt_str), "[%d/48]", s_kbd_len);
    int cw = gfx_text_width(&gfx_font_mono, cnt_str);
    gfx_text(&gfx_font_mono, ib_x + ib_w - 12 - cw, ib_y + 8, cnt_str, LABEL);

    /* Matriz de teclas (Linhas 0 a 3) */
    int gap_x = (dw < 700) ? 4 : 6;
    int gap_y = (dh < 370) ? 4 : 6;
    int key_w = (dw < 700) ? ((dw - 24 - 12 * gap_x) / 13) : 48;
    int key_h = (dh < 370) ? 30 : 36;
    int start_x = dx + (dw - (13 * key_w + 12 * gap_x)) / 2;
    int start_y = dy + 98;

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 13; c++) {
            int kx = start_x + c * (key_w + gap_x);
            int ky = start_y + r * (key_h + gap_y);
            int is_sel = (s_kbd_row == r && s_kbd_col == c);

            char ch = s_kbd_shift ? s_kbd_matrix_upper[r][c] : s_kbd_matrix_lower[r][c];
            char ch_str[2] = { ch, '\0' };

            if (is_sel) {
                gfx_rect(kx, ky, key_w, key_h, ACID);
                int tw = gfx_text_width(&gfx_font_ui, ch_str);
                gfx_text(&gfx_font_ui, kx + (key_w - tw) / 2, ky + 6, ch_str, BG);
            } else {
                gfx_rect(kx, ky, key_w, key_h, ROW);
                frame1(kx, ky, key_w, key_h, EDGE);
                int tw = gfx_text_width(&gfx_font_ui, ch_str);
                gfx_text(&gfx_font_ui, kx + (key_w - tw) / 2, ky + 6, ch_str, TEXT);
            }
        }
    }

    /* Linha 4: Botões de Ação Especiais */
    int btn_y = start_y + 4 * (key_h + gap_y) + 6;
    int btn_gap = (dw < 700) ? 6 : 10;
    int total_btns_w = 0;
    for (int i = 0; i < 6; i++) {
        int bw = (dw < 700) ? (s_kbd_btn_w[i] * (dw - 40) / 700) : s_kbd_btn_w[i];
        total_btns_w += bw;
    }
    total_btns_w += 5 * btn_gap;
    int btn_cur_x = dx + (dw - total_btns_w) / 2;

    for (int i = 0; i < 6; i++) {
        int bw = (dw < 700) ? (s_kbd_btn_w[i] * (dw - 40) / 700) : s_kbd_btn_w[i];
        int is_sel = (s_kbd_row == 4 && s_kbd_col == i);
        const char *label = (i == 1) ? (s_kbd_shift ? "CAPS" : "caps") : s_kbd_btn_labels[i];

        if (is_sel) {
            gfx_rect(btn_cur_x, btn_y, bw, 34, ACID);
            int tw = gfx_text_width(&gfx_font_ui, label);
            gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw) / 2, btn_y + 5, label, BG);
            if (i == 1) {
                /* Indicador de estado ativo/inativo quando focado */
                unsigned dot_col = s_kbd_shift ? BG : 0x080B10;
                gfx_rect(btn_cur_x + bw - 14, btn_y + 14, 6, 6, dot_col);
            }
        } else {
            if (i == 1 && s_kbd_shift) {
                /* CAPS Ativo: destaque verde esmeralda com moldura e LED neon ACID */
                gfx_rect(btn_cur_x, btn_y, bw, 34, 0x14331C);
                frame1(btn_cur_x, btn_y, bw, 34, ACID);
                int tw = gfx_text_width(&gfx_font_ui, label);
                gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw) / 2, btn_y + 5, label, ACID);
                gfx_rect(btn_cur_x + bw - 14, btn_y + 14, 6, 6, ACID);
            } else {
                gfx_rect(btn_cur_x, btn_y, bw, 34, ROW);
                frame1(btn_cur_x, btn_y, bw, 34, EDGE);
                int tw = gfx_text_width(&gfx_font_ui, label);
                unsigned txt_col = (i == 1) ? TEXT2 : TEXT;
                gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw) / 2, btn_y + 5, label, txt_col);
                if (i == 1) {
                    /* LED inativo discreto */
                    gfx_rect(btn_cur_x + bw - 14, btn_y + 14, 6, 6, LABEL);
                }
            }
        }

        btn_cur_x += bw + 10;
    }

    /* Divisor e Rodapé com atalhos de controle diretamente DENTRO da janela do teclado */
    int div_y = dy + 322;
    gfx_rect(dx + 24, div_y, dw - 48, 1, EDGE);

    int hy = dy + 342;
    int rx = dx + dw - 32;
    rx = hint_at(rx, hy, UI_CIRCLE_14, NULL, "Cancelar", 18);
    rx = hint_at(rx, hy, -1, "L1/R1", "Cursor", 18);
    rx = hint_at(rx, hy, -1, "L2/R2", "Caps", 18);
    rx = hint_at(rx, hy, UI_TRIANGLE_14, NULL, "Apagar", 18);
    rx = hint_at(rx, hy, UI_SQUARE_14, NULL, "Espaco", 18);
    hint_at(rx, hy, -1, "START", "Confirmar", 18);
}

static void draw_delete_modal(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int dw = (gw < 584) ? (gw - 24) : 560;
    int dh = 240;
    int dx = (gw - dw) / 2;
    int dy = (gh - dh) / 2;
    FilePane *act = &s_panes[s_active_pane];

    /* Escurece fundo */
    gfx_alpha(0x60);
    gfx_rect(0, 0, gw, gh, BG);
    gfx_alpha(0x80);

    /* Caixa */
    gfx_rect(dx, dy, dw, dh, PANEL);
    frame2(dx, dy, dw, dh, 0xFF5252);

    /* Cabeçalho de Alerta */
    gfx_text(&gfx_font_ui, dx + 24, dy + 20, "Confirmar Exclusao de Arquivos", 0xFF5252);
    gfx_rect(dx + 24, dy + 52, dw - 48, 1, EDGE);

    /* Mensagem */
    int marked = filer_count_marked(act);
    char msg[128];
    if (marked > 0) {
        snprintf(msg, sizeof(msg), "Deseja excluir permanentemente os %d itens marcados?", marked);
    } else if (act->count > 0 && act->selected >= 0 && act->selected < act->count) {
        snprintf(msg, sizeof(msg), "Deseja excluir permanentemente: %.36s?", act->items[act->selected].name);
    } else {
        snprintf(msg, sizeof(msg), "Nenhum arquivo selecionado.");
    }

    gfx_text(&gfx_font_ui, dx + 24, dy + 70, msg, TEXT);
    gfx_text(&gfx_font_mono, dx + 24, dy + 104, "ATENCAO: Esta acao e irreversivel e nao pode ser desfeita!", 0xFFCA28);

    /* Botões: Não / Sim */
    int bw = 160;
    int bh = 36;
    int b1_x = dx + 80;
    int b2_x = dx + dw - 80 - bw;
    int by = dy + 160;

    /* Botão 0: Não, Cancelar (padrão) */
    if (s_del_choice == 0) {
        gfx_rect(b1_x, by, bw, bh, ACID);
        int tw = gfx_text_width(&gfx_font_ui, "Nao, Cancelar");
        gfx_text(&gfx_font_ui, b1_x + (bw - tw) / 2, by + 6, "Nao, Cancelar", BG);
    } else {
        gfx_rect(b1_x, by, bw, bh, ROW);
        frame1(b1_x, by, bw, bh, EDGE);
        int tw = gfx_text_width(&gfx_font_ui, "Nao, Cancelar");
        gfx_text(&gfx_font_ui, b1_x + (bw - tw) / 2, by + 6, "Nao, Cancelar", TEXT);
    }

    /* Botão 1: Sim, Excluir */
    if (s_del_choice == 1) {
        gfx_rect(b2_x, by, bw, bh, 0xFF5252);
        int tw = gfx_text_width(&gfx_font_ui, "Sim, Excluir");
        gfx_text(&gfx_font_ui, b2_x + (bw - tw) / 2, by + 6, "Sim, Excluir", TEXT);
    } else {
        gfx_rect(b2_x, by, bw, bh, ROW);
        frame1(b2_x, by, bw, bh, EDGE);
        int tw = gfx_text_width(&gfx_font_ui, "Sim, Excluir");
        gfx_text(&gfx_font_ui, b2_x + (bw - tw) / 2, by + 6, "Sim, Excluir", TEXT2);
    }
}

static void draw_progress_modal(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int dw = (gw < 624) ? (gw - 24) : 600;
    int dh = 220;
    int dx = (gw - dw) / 2;
    int dy = (gh - dh) / 2;

    /* Escurece fundo */
    gfx_alpha(0x70);
    gfx_rect(0, 0, gw, gh, BG);
    gfx_alpha(0x80);

    /* Caixa */
    gfx_rect(dx, dy, dw, dh, PANEL);
    frame2(dx, dy, dw, dh, 0x29B6F6);

    /* Cabeçalho */
    const char *title = s_progress.is_psu ? "Restaurando Save (.PSU)..." : (s_progress.is_move ? "Movendo Arquivos..." : "Copiando Arquivos...");
    int p_icon = s_progress.is_psu ? UI_CHIP_18 : UI_GEAR_18;
    gfx_icon(p_icon, dx + 24, dy + 20, 0x29B6F6);
    gfx_text(&gfx_font_ui, dx + 52, dy + 18, title, TEXT);
    gfx_rect(dx + 24, dy + 52, dw - 48, 1, EDGE);

    /* Nome do arquivo em transferência */
    char fn_str[80];
    snprintf(fn_str, sizeof(fn_str), "Arquivo: %.48s", s_progress.filename);
    gfx_text(&gfx_font_ui, dx + 24, dy + 68, fn_str, 0xFFCA28);

    /* Barra de Progresso */
    int bx = dx + 24;
    int by = dy + 104;
    int bw = dw - 48;
    int bh = 22;
    gfx_rect(bx, by, bw, bh, 0x080B10);
    frame1(bx, by, bw, bh, EDGE);

    float pct = (s_progress.bytes_total > 0) ? (float)s_progress.bytes_done / (float)s_progress.bytes_total : 0.0f;
    if (pct > 1.0f) pct = 1.0f;
    int fill_w = (int)(pct * (bw - 4));
    if (fill_w > 0) {
        gfx_rect(bx + 2, by + 2, fill_w, bh - 4, ACID);
    }

    /* Informações de bytes e velocidade */
    char done_buf[32], total_buf[32], stats_str[96], speed_str[48];
    filer_format_size(s_progress.bytes_done, done_buf, sizeof(done_buf));
    filer_format_size(s_progress.bytes_total, total_buf, sizeof(total_buf));
    snprintf(stats_str, sizeof(stats_str), "%s / %s (%d%%)", done_buf, total_buf, (int)(pct * 100.0f));

    if (s_progress.speed_kbps >= 1024.0f) {
        snprintf(speed_str, sizeof(speed_str), "Velocidade: %.2f MB/s", s_progress.speed_kbps / 1024.0f);
    } else {
        snprintf(speed_str, sizeof(speed_str), "Velocidade: %.0f KB/s", s_progress.speed_kbps);
    }

    gfx_text(&gfx_font_mono, bx, by + bh + 10, stats_str, TEXT);
    int spw = gfx_text_width(&gfx_font_mono, speed_str);
    gfx_text(&gfx_font_mono, bx + bw - spw, by + bh + 10, speed_str, TEXT2);
}

static void draw_psu_restore_modal(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int dw = (gw < 604) ? (gw - 24) : 580;
    int dh = 270;
    int dx = (gw - dw) / 2;
    int dy = (gh - dh) / 2;

    /* Escurece fundo */
    gfx_alpha(0x60);
    gfx_rect(0, 0, gw, gh, BG);
    gfx_alpha(0x80);

    /* Caixa */
    gfx_rect(dx, dy, dw, dh, PANEL);
    frame2(dx, dy, dw, dh, 0xAB47BC);

    /* Cabeçalho */
    gfx_icon(UI_CHIP_18, dx + 24, dy + 20, 0xAB47BC);
    gfx_text(&gfx_font_ui, dx + 52, dy + 18, "Restaurar Save (.PSU) no Memory Card", TEXT);
    gfx_rect(dx + 24, dy + 52, dw - 48, 1, EDGE);

    /* Linhas informativas */
    char fn_str[96], dir_str[96], dest_str[96];
    snprintf(fn_str, sizeof(fn_str), "Arquivo: %.44s", s_psu_file_name);
    snprintf(dir_str, sizeof(dir_str), "Pasta MC: %.32s", s_psu_save_dir);
    snprintf(dest_str, sizeof(dest_str), "Destino: [ %s ]  (Pressione [[]] para alternar)",
             (s_psu_target_slot == 1) ? "mc1:/" : "mc0:/");

    gfx_text(&gfx_font_ui, dx + 24, dy + 66, fn_str, TEXT);
    gfx_text(&gfx_font_ui, dx + 24, dy + 94, dir_str, 0xFFCA28);
    gfx_text(&gfx_font_mono, dx + 24, dy + 124, dest_str, 0x38BDF8);
    gfx_text(&gfx_font_mono, dx + 24, dy + 152, "Nota: Se a pasta ja existir no MC, sera limpa antes de gravar.", TEXT2);

    /* Botões: Restaurar / Cancelar */
    int bw = 170;
    int bh = 36;
    int b1_x = dx + 70;
    int b2_x = dx + dw - 70 - bw;
    int by = dy + 196;

    /* Botão 0: Restaurar Save */
    if (s_psu_choice == 0) {
        gfx_rect(b1_x, by, bw, bh, ACID);
        int tw = gfx_text_width(&gfx_font_ui, "Restaurar Save");
        gfx_text(&gfx_font_ui, b1_x + (bw - tw) / 2, by + 6, "Restaurar Save", BG);
    } else {
        gfx_rect(b1_x, by, bw, bh, ROW);
        frame1(b1_x, by, bw, bh, EDGE);
        int tw = gfx_text_width(&gfx_font_ui, "Restaurar Save");
        gfx_text(&gfx_font_ui, b1_x + (bw - tw) / 2, by + 6, "Restaurar Save", TEXT);
    }

    /* Botão 1: Cancelar */
    if (s_psu_choice == 1) {
        gfx_rect(b2_x, by, bw, bh, ACID);
        int tw = gfx_text_width(&gfx_font_ui, "Cancelar");
        gfx_text(&gfx_font_ui, b2_x + (bw - tw) / 2, by + 6, "Cancelar", BG);
    } else {
        gfx_rect(b2_x, by, bw, bh, ROW);
        frame1(b2_x, by, bw, bh, EDGE);
        int tw = gfx_text_width(&gfx_font_ui, "Cancelar");
        gfx_text(&gfx_font_ui, b2_x + (bw - tw) / 2, by + 6, "Cancelar", TEXT2);
    }
}

void filemanager_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 16 : 36) : 64;
    int footer_y = compact ? (gh - 48) : 636;

    /* Fundo OLED profundo com grid 3D */
    splash_floor(0.0f, TEXT, 0x08);

    /* 1. Barra de Topo */
    draw_header();

    /* 2. Dual-Pane Lado a Lado */
    int gap = compact ? 12 : 32;
    int total_w = gw - margin * 2;
    int pane_w = (total_w - gap) / 2;
    int top_y = compact ? 58 : 70;
    int pane_h = compact ? (footer_y - top_y - 6) : 560;

    draw_pane(&s_panes[PANE_LEFT], margin, top_y, pane_w, pane_h, s_active_pane == PANE_LEFT);
    draw_pane(&s_panes[PANE_RIGHT], margin + pane_w + gap, top_y, pane_w, pane_h, s_active_pane == PANE_RIGHT);

    /* Barra inferior translúcida do tema Aurora */
    if (theme_has_footer_bar()) {
        gfx_alpha(0x70);
        gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_line(0, footer_y, gw, footer_y, EDGE, 0.4f, 0.4f);
    }

    /* 3. Rodapé principal (quando não há modal aberto) */
    if (s_modal == MODAL_NONE) {
        draw_footer();
    }

    /* 4. Modais */
    if (s_modal == MODAL_ACTION_MENU) {
        draw_action_menu();
    } else if (s_modal == MODAL_KEYBOARD) {
        draw_keyboard_modal();
    } else if (s_modal == MODAL_DELETE_CONFIRM) {
        draw_delete_modal();
    } else if (s_modal == MODAL_PSU_RESTORE_CONFIRM) {
        draw_psu_restore_modal();
    } else if (s_modal == MODAL_PROGRESS) {
        draw_progress_modal();
    }
}
