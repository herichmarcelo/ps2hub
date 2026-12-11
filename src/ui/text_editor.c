/*
 * text_editor.c — Editor de Texto Leve e Funcional para PS2 HUB
 *
 * Inspirado no editor de texto nativo do wLaunchELF (editor.c),
 * totalmente integrado à engine gráfica NULD em 720p HD.
 * Suporta arquivos .ini, .txt, .cfg, .cnf e .log com visualização,
 * navegação de linhas, teclado virtual (OSK) permanentemente acessível,
 * atalhos rápidos e syntax highlighting.
 */

#include "ui/text_editor.h"
#include "ui/screens.h"
#include "ui/ui_text.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/log.h"
#include "util/i18n.h"
#include "fs/filer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <libpad.h>
#include <math.h>

#define MAX_EDITOR_LINES 2048
#define MAX_LINE_LEN     160
#define ROW_HEIGHT       24
#define MAX_VISIBLE_CHARS 95

/* Cores Semânticas NULD */
#define COLOR_COMMENT    0x64748B // Cinza ardósia para comentários
#define COLOR_SECTION    0xF59E0B // Âmbar para seções [secao]
#define COLOR_KEY        0x38BDF8 // Azul celeste para chaves de configuração
#define COLOR_MODIFIED   0xFF9F43 // Laranja pôr-do-sol para não salvo
#define COLOR_SAVED      0x3DD6A5 // Menta neon para arquivo salvo

/* Modos de Foco */
typedef enum {
    FOCUS_KEYBOARD = 0,
    FOCUS_TEXT
} EditorFocus;

/* Modais */
typedef enum {
    EMODAL_NONE = 0,
    EMODAL_EXIT_CONFIRM
} EditorModal;

/* Estado do Editor */
static char s_lines[MAX_EDITOR_LINES][MAX_LINE_LEN];
static int  s_line_count = 0;
static int  s_cur_row = 0;
static int  s_scroll_row = 0;
static int  s_scroll_col = 0;
static int  s_modified = 0;
static int  s_is_crlf = 1;
static char s_file_path[PATH_MAX_LEN] = {0};
static char s_display_name[NAME_MAX_LEN] = {0};
static u64  s_file_size = 0;
static int  s_is_open = 0;

/* Linha em Edição Ativa */
static char s_edit_buf[MAX_LINE_LEN];
static int  s_edit_len = 0;
static int  s_edit_cur = 0;

/* Teclado Virtual Integrado */
static int s_kb_row = 0;
static int s_kb_col = 0;
static int s_kb_caps = 0;
static EditorFocus s_focus = FOCUS_KEYBOARD;
static EditorModal s_modal = EMODAL_NONE;
static int s_exit_choice = 0; /* 0 = Salvar e Sair, 1 = Descartar e Sair, 2 = Cancelar */

/* Timer para Animação e Cursor */
static float s_anim_time = 0.0f;
static int   s_blink_timer = 0;

/* Matriz de Teclas (13 colunas x 4 linhas) */
static const char s_kb_lower[4][14] = {
    "1234567890-=_",
    "qwertyuiop[]/",
    "asdfghjkl;'.\\",
    "zxcvbnm,()!+#"
};

static const char s_kb_upper[4][14] = {
    "!@#$%^&*()_+~",
    "QWERTYUIOP{}/",
    "ASDFGHJKL:\".|",
    "ZXCVBNM<>?!*$"
};

/* Ações do Teclado (4 linhas x 3 colunas) */
typedef struct {
    const char *label;
    const char *brief; /* na tela estreita o nome inteiro nao cabe no botao */
    int id;
} KbActionBtn;

enum {
    ACT_SPACE = 0,
    ACT_BACKSPACE,
    ACT_CAPS,
    ACT_CLEAR_LINE,
    ACT_INS_ABOVE,
    ACT_INS_BELOW,
    ACT_DEL_LINE,
    ACT_SAVE,
    ACT_EXIT,
    ACT_RELOAD,
    ACT_HOME,
    ACT_END
};

static const KbActionBtn s_action_grid[4][3] = {
    { { "Espaco",       "Espaco", ACT_SPACE },      { "+ Linha Acima",   "+ Acima",  ACT_INS_ABOVE }, { "Sair",       "Sair",  ACT_EXIT } },
    { { "Apagar",       "Apagar", ACT_BACKSPACE },  { "+ Linha Abaixo",  "+ Abaixo", ACT_INS_BELOW }, { "Recarregar", "Reler", ACT_RELOAD } },
    { { "CAPS / Shift", "Caps",   ACT_CAPS },       { "- Excluir Linha", "- Linha",  ACT_DEL_LINE },  { "Topo",       "Topo",  ACT_HOME } },
    { { "Limpar Linha", "Limpar", ACT_CLEAR_LINE }, { "Salvar",          "Salvar",   ACT_SAVE },      { "Fim",        "Fim",   ACT_END } }
};

/* Altura do painel do teclado e linhas de texto que cabem acima dele: 13 em 720p, 9 em 960x540, 6 em 480i */
static int kb_height(void)
{
    return !ui_compact() ? 216 : (gfx_h() >= 540) ? 176 : 156;
}

static int visible_rows(void)
{
    int box_h = ui_compact() ? (gfx_h() - 48) - kb_height() - 14 - 64 : 328;
    return (box_h - 10) / ROW_HEIGHT;
}

/* Notificação Toast */
static char s_toast[64] = {0};
static int  s_toast_timer = 0;

/* Helpers Gráficos NULD */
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

/* ─── Manipulação da Linha Ativa ───────────────────────────────────────────── */

static void sync_buf_from_line(void)
{
    if (s_cur_row >= 0 && s_cur_row < s_line_count) {
        snprintf(s_edit_buf, sizeof(s_edit_buf), "%s", s_lines[s_cur_row]);
    } else {
        s_edit_buf[0] = '\0';
    }
    s_edit_len = strlen(s_edit_buf);
    s_edit_cur = s_edit_len;
}

static void sync_line_from_buf(void)
{
    if (s_cur_row >= 0 && s_cur_row < s_line_count) {
        if (strcmp(s_lines[s_cur_row], s_edit_buf) != 0) {
            snprintf(s_lines[s_cur_row], sizeof(s_lines[s_cur_row]), "%s", s_edit_buf);
            s_modified = 1;
        }
    }
}

static void edit_insert_char(char c)
{
    if (s_edit_len >= MAX_LINE_LEN - 2)
        return;

    for (int i = s_edit_len; i >= s_edit_cur; i--) {
        s_edit_buf[i + 1] = s_edit_buf[i];
    }
    s_edit_buf[s_edit_cur] = c;
    s_edit_cur++;
    s_edit_len++;
    s_edit_buf[s_edit_len] = '\0';
    sync_line_from_buf();
    sound_play(SFX_MOVE, 60);
}

static void edit_backspace(void)
{
    if (s_edit_cur <= 0 || s_edit_len <= 0)
        return;

    for (int i = s_edit_cur - 1; i < s_edit_len; i++) {
        s_edit_buf[i] = s_edit_buf[i + 1];
    }
    s_edit_cur--;
    s_edit_len--;
    s_edit_buf[s_edit_len] = '\0';
    sync_line_from_buf();
    sound_play(SFX_PANEL, 65);
}

static void edit_clear_line(void)
{
    s_edit_buf[0] = '\0';
    s_edit_len = 0;
    s_edit_cur = 0;
    sync_line_from_buf();
    sound_play(SFX_PANEL, 70);
}

static void insert_line_above(void)
{
    if (s_line_count >= MAX_EDITOR_LINES)
        return;

    sync_line_from_buf();
    for (int i = s_line_count; i > s_cur_row; i--) {
        snprintf(s_lines[i], sizeof(s_lines[i]), "%s", s_lines[i - 1]);
    }
    s_lines[s_cur_row][0] = '\0';
    s_line_count++;
    s_modified = 1;
    sync_buf_from_line();
    snprintf(s_toast, sizeof(s_toast), "Linha inserida acima");
    s_toast_timer = 90;
    sound_play(SFX_CONFIRM, 80);
}

static void insert_line_below(void)
{
    if (s_line_count >= MAX_EDITOR_LINES)
        return;

    sync_line_from_buf();
    int ins = s_cur_row + 1;
    for (int i = s_line_count; i > ins; i--) {
        snprintf(s_lines[i], sizeof(s_lines[i]), "%s", s_lines[i - 1]);
    }
    s_lines[ins][0] = '\0';
    s_line_count++;
    s_cur_row = ins;
    if (s_cur_row >= s_scroll_row + visible_rows())
        s_scroll_row = s_cur_row - visible_rows() + 1;
    s_modified = 1;
    sync_buf_from_line();
    snprintf(s_toast, sizeof(s_toast), "Linha inserida abaixo");
    s_toast_timer = 90;
    sound_play(SFX_CONFIRM, 80);
}

static void delete_current_line(void)
{
    if (s_line_count > 1 && s_cur_row >= 0 && s_cur_row < s_line_count) {
        for (int i = s_cur_row; i < s_line_count - 1; i++) {
            snprintf(s_lines[i], sizeof(s_lines[i]), "%s", s_lines[i + 1]);
        }
        s_line_count--;
        if (s_cur_row >= s_line_count)
            s_cur_row = s_line_count - 1;
        s_modified = 1;
        sync_buf_from_line();
        snprintf(s_toast, sizeof(s_toast), "Linha excluida");
        s_toast_timer = 90;
        sound_play(SFX_PANEL, 75);
    } else if (s_line_count == 1) {
        s_lines[0][0] = '\0';
        s_modified = 1;
        sync_buf_from_line();
    }
}

/* ─── Funções de I/O de Arquivo ────────────────────────────────────────────── */

int text_editor_open(const char *real_path, const char *display_name)
{
    if (!real_path || real_path[0] == '\0')
        return -1;

    text_editor_init();

    strncpy(s_file_path, real_path, sizeof(s_file_path) - 1);
    s_file_path[sizeof(s_file_path) - 1] = '\0';

    if (display_name && display_name[0] != '\0') {
        strncpy(s_display_name, display_name, sizeof(s_display_name) - 1);
        s_display_name[sizeof(s_display_name) - 1] = '\0';
    } else {
        const char *slash = strrchr(real_path, '/');
        const char *colon = strrchr(real_path, ':');
        const char *base = slash ? (slash + 1) : (colon ? (colon + 1) : real_path);
        strncpy(s_display_name, base, sizeof(s_display_name) - 1);
        s_display_name[sizeof(s_display_name) - 1] = '\0';
    }

    FILE *f = fopen(real_path, "rb");
    int fd = -1;
    if (!f) {
        fd = open(real_path, O_RDONLY);
    }

    if (!f && fd < 0) {
        log_warn("TextEditor: arquivo novo ou inacessivel '%s'", real_path);
        s_lines[0][0] = '\0';
        s_line_count = 1;
        s_file_size = 0;
        s_is_open = 1;
        sync_buf_from_line();
        return 0;
    }

    s_line_count = 0;
    char line_buf[MAX_LINE_LEN];
    int line_pos = 0;
    int cr_found = 0;
    s_file_size = 0;

    char chunk[2048];
    int bytes_read = 0;

    while (1) {
        if (f) {
            bytes_read = fread(chunk, 1, sizeof(chunk), f);
        } else {
            bytes_read = read(fd, chunk, sizeof(chunk));
        }

        if (bytes_read <= 0)
            break;

        s_file_size += bytes_read;

        for (int i = 0; i < bytes_read; i++) {
            char c = chunk[i];
            if (c == '\r') {
                cr_found = 1;
                s_is_crlf = 1;
                continue;
            }
            if (c == '\n') {
                line_buf[line_pos] = '\0';
                if (s_line_count < MAX_EDITOR_LINES) {
                    snprintf(s_lines[s_line_count], sizeof(s_lines[s_line_count]), "%s", line_buf);
                    s_line_count++;
                }
                line_pos = 0;
                continue;
            }

            if (line_pos < MAX_LINE_LEN - 1) {
                line_buf[line_pos++] = c;
            }
        }
    }

    if (line_pos > 0 || s_line_count == 0) {
        line_buf[line_pos] = '\0';
        if (s_line_count < MAX_EDITOR_LINES) {
            snprintf(s_lines[s_line_count], sizeof(s_lines[s_line_count]), "%s", line_buf);
            s_line_count++;
        }
    }

    if (f) fclose(f);
    if (fd >= 0) close(fd);

    if (!cr_found)
        s_is_crlf = 0;

    s_cur_row = 0;
    s_scroll_row = 0;
    s_scroll_col = 0;
    s_modified = 0;
    s_is_open = 1;
    s_focus = FOCUS_KEYBOARD;
    sync_buf_from_line();

    log_info("TextEditor: '%s' aberto com sucesso (%d linhas, %llu bytes)",
             s_display_name, s_line_count, (unsigned long long)s_file_size);
    return 0;
}

void text_editor_new(const char *path, const char *display_name)
{
    text_editor_init();
    if (path) {
        strncpy(s_file_path, path, sizeof(s_file_path) - 1);
        s_file_path[sizeof(s_file_path) - 1] = '\0';
    }
    if (display_name) {
        strncpy(s_display_name, display_name, sizeof(s_display_name) - 1);
        s_display_name[sizeof(s_display_name) - 1] = '\0';
    } else {
        snprintf(s_display_name, sizeof(s_display_name), "novo_arquivo.txt");
    }
    s_lines[0][0] = '\0';
    s_line_count = 1;
    s_file_size = 0;
    s_modified = 1;
    s_is_open = 1;
    s_focus = FOCUS_KEYBOARD;
    sync_buf_from_line();
}

int text_editor_is_open(void)
{
    return s_is_open;
}

static int save_file(void)
{
    sync_line_from_buf();

    if (s_file_path[0] == '\0') {
        snprintf(s_toast, sizeof(s_toast), "Erro: caminho do arquivo invalido!");
        s_toast_timer = 120;
        return -1;
    }

    FILE *f = fopen(s_file_path, "wb");
    int fd = -1;
    if (!f) {
        fd = open(s_file_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    }

    if (!f && fd < 0) {
        log_error("TextEditor: erro ao salvar arquivo '%s'", s_file_path);
        snprintf(s_toast, sizeof(s_toast), "Falha ao gravar no disco!");
        s_toast_timer = 120;
        return -1;
    }

    const char *eol = s_is_crlf ? "\r\n" : "\n";
    int eol_len = strlen(eol);
    u64 total_written = 0;

    for (int i = 0; i < s_line_count; i++) {
        int len = strlen(s_lines[i]);
        if (f) {
            if (len > 0) fwrite(s_lines[i], 1, len, f);
            if (i < s_line_count - 1 || len > 0) {
                fwrite(eol, 1, eol_len, f);
                total_written += eol_len;
            }
            total_written += len;
        } else {
            if (len > 0) {
                write(fd, s_lines[i], len);
                total_written += len;
            }
            if (i < s_line_count - 1 || len > 0) {
                write(fd, (void *)eol, eol_len);
                total_written += eol_len;
            }
        }
    }

    if (f) fclose(f);
    if (fd >= 0) close(fd);

    s_file_size = total_written;
    s_modified = 0;
    snprintf(s_toast, sizeof(s_toast), "Arquivo salvo com sucesso!");
    s_toast_timer = 120;
    sound_play(SFX_CONFIRM, 85);
    log_info("TextEditor: salvo com sucesso (%llu bytes)", (unsigned long long)s_file_size);
    return 0;
}

/* ─── Inicialização e Atualização ──────────────────────────────────────────── */

void text_editor_init(void)
{
    s_line_count = 0;
    s_cur_row = 0;
    s_scroll_row = 0;
    s_scroll_col = 0;
    s_modified = 0;
    s_is_crlf = 1;
    s_file_path[0] = '\0';
    s_display_name[0] = '\0';
    s_file_size = 0;
    s_focus = FOCUS_KEYBOARD;
    s_modal = EMODAL_NONE;
    s_kb_row = 0;
    s_kb_col = 0;
    s_kb_caps = 0;
    s_exit_choice = 0;
    s_toast_timer = 0;
    s_toast[0] = '\0';
    s_is_open = 0;
    s_edit_buf[0] = '\0';
    s_edit_len = 0;
    s_edit_cur = 0;
}

static void execute_action_btn(int act_id)
{
    switch (act_id) {
    case ACT_SPACE:
        edit_insert_char(' ');
        break;
    case ACT_BACKSPACE:
        edit_backspace();
        break;
    case ACT_CAPS:
        s_kb_caps = !s_kb_caps;
        sound_play(SFX_MOVE, 70);
        break;
    case ACT_CLEAR_LINE:
        edit_clear_line();
        break;
    case ACT_INS_ABOVE:
        insert_line_above();
        break;
    case ACT_INS_BELOW:
        insert_line_below();
        break;
    case ACT_DEL_LINE:
        delete_current_line();
        break;
    case ACT_SAVE:
        save_file();
        break;
    case ACT_EXIT:
        if (!s_modified) {
            sound_play(SFX_PANEL, 70);
            app_goto(SCREEN_FILEMANAGER);
        } else {
            sound_play(SFX_PANEL, 70);
            s_modal = EMODAL_EXIT_CONFIRM;
            s_exit_choice = 0;
        }
        break;
    case ACT_RELOAD:
        text_editor_open(s_file_path, s_display_name);
        snprintf(s_toast, sizeof(s_toast), "Arquivo recarregado!");
        s_toast_timer = 90;
        break;
    case ACT_HOME:
        sync_line_from_buf();
        s_cur_row = 0;
        s_scroll_row = 0;
        sync_buf_from_line();
        sound_play(SFX_MOVE, 70);
        break;
    case ACT_END:
        sync_line_from_buf();
        s_cur_row = s_line_count - 1;
        if (s_cur_row >= visible_rows())
            s_scroll_row = s_cur_row - visible_rows() + 1;
        sync_buf_from_line();
        sound_play(SFX_MOVE, 70);
        break;
    }
}

void text_editor_update(float dt)
{
    s_anim_time += dt;
    s_blink_timer++;

    if (s_toast_timer > 0)
        s_toast_timer--;

    /* Modal de Confirmação de Saída com Alterações */
    if (s_modal == EMODAL_EXIT_CONFIRM) {
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_RIGHT)) {
            s_exit_choice = (s_exit_choice + 1) % 3;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_CROSS)) {
            if (s_exit_choice == 0) {
                save_file();
                s_modal = EMODAL_NONE;
                app_goto(SCREEN_FILEMANAGER);
            } else if (s_exit_choice == 1) {
                s_modal = EMODAL_NONE;
                app_goto(SCREEN_FILEMANAGER);
            } else {
                s_modal = EMODAL_NONE;
            }
            return;
        }
        if (pad_pressed(PAD_SQUARE)) {
            s_modal = EMODAL_NONE;
            app_goto(SCREEN_FILEMANAGER);
            return;
        }
        if (pad_pressed(PAD_CIRCLE)) {
            s_modal = EMODAL_NONE;
            return;
        }
        return;
    }

    /* ─── Atalhos Globais Permanentes ─── */

    /* START: Salvar arquivo imediatamente */
    if (pad_pressed(PAD_START)) {
        save_file();
        return;
    }

    /* SELECT: Alternar Foco entre Texto e Teclado */
    if (pad_pressed(PAD_SELECT)) {
        s_focus = (s_focus == FOCUS_KEYBOARD) ? FOCUS_TEXT : FOCUS_KEYBOARD;
        sound_play(SFX_PANEL, 70);
        return;
    }

    /* SQUARE: Atalho para Espaço */
    if (pad_pressed(PAD_SQUARE)) {
        edit_insert_char(' ');
        return;
    }

    /* TRIANGLE: Atalho para Apagar caractere */
    if (pad_pressed(PAD_TRIANGLE)) {
        edit_backspace();
        return;
    }

    /* CIRCLE: Sair do Editor */
    if (pad_pressed(PAD_CIRCLE)) {
        if (!s_modified) {
            sound_play(SFX_PANEL, 70);
            app_goto(SCREEN_FILEMANAGER);
        } else {
            sound_play(SFX_PANEL, 70);
            s_modal = EMODAL_EXIT_CONFIRM;
            s_exit_choice = 0;
        }
        return;
    }

    /* L1 / R1: Trocar de Linha (Anterior / Próxima) */
    if (pad_pressed(PAD_L1)) {
        if (s_cur_row > 0) {
            sync_line_from_buf();
            s_cur_row--;
            if (s_cur_row < s_scroll_row)
                s_scroll_row = s_cur_row;
            sync_buf_from_line();
            sound_play(SFX_MOVE, 65);
        }
        return;
    }
    if (pad_pressed(PAD_R1)) {
        if (s_cur_row < s_line_count - 1) {
            sync_line_from_buf();
            s_cur_row++;
            if (s_cur_row >= s_scroll_row + visible_rows())
                s_scroll_row = s_cur_row - visible_rows() + 1;
            sync_buf_from_line();
            sound_play(SFX_MOVE, 65);
        }
        return;
    }

    /* L2 / R2: Mover Cursor dentro da Linha Editada */
    if (pad_pressed(PAD_L2)) {
        if (s_edit_cur > 0) {
            s_edit_cur--;
            sound_play(SFX_MOVE, 55);
        }
        return;
    }
    if (pad_pressed(PAD_R2)) {
        if (s_edit_cur < s_edit_len) {
            s_edit_cur++;
            sound_play(SFX_MOVE, 55);
        }
        return;
    }

    /* ─── Navegação no Modo Teclado Virtual ─── */
    if (s_focus == FOCUS_KEYBOARD) {
        if (pad_pressed(PAD_UP)) {
            if (s_kb_row > 0) {
                s_kb_row--;
                sound_play(SFX_MOVE, 65);
            } else {
                /* Sobe para navegar no texto */
                s_focus = FOCUS_TEXT;
                sound_play(SFX_PANEL, 70);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_kb_row < 3) {
                s_kb_row++;
                sound_play(SFX_MOVE, 65);
            }
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_kb_col > 0) {
                s_kb_col--;
                sound_play(SFX_MOVE, 65);
            }
        }
        if (pad_pressed(PAD_RIGHT)) {
            if (s_kb_col < 15) { // 0..12 são letras, 13..15 são botões de ação
                s_kb_col++;
                sound_play(SFX_MOVE, 65);
            }
        }

        if (pad_pressed(PAD_CROSS)) {
            if (s_kb_col < 13) {
                char ch = s_kb_caps ? s_kb_upper[s_kb_row][s_kb_col]
                                    : s_kb_lower[s_kb_row][s_kb_col];
                edit_insert_char(ch);
            } else {
                int act_col = s_kb_col - 13;
                execute_action_btn(s_action_grid[s_kb_row][act_col].id);
            }
        }
        return;
    }

    /* ─── Navegação no Modo Visualização de Texto ─── */
    if (s_focus == FOCUS_TEXT) {
        if (pad_pressed(PAD_UP)) {
            if (s_cur_row > 0) {
                sync_line_from_buf();
                s_cur_row--;
                if (s_cur_row < s_scroll_row)
                    s_scroll_row = s_cur_row;
                sync_buf_from_line();
                sound_play(SFX_MOVE, 65);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_cur_row < s_line_count - 1) {
                sync_line_from_buf();
                s_cur_row++;
                if (s_cur_row >= s_scroll_row + visible_rows())
                    s_scroll_row = s_cur_row - visible_rows() + 1;
                sync_buf_from_line();
                sound_play(SFX_MOVE, 65);
            } else {
                /* Desce para o teclado virtual */
                s_focus = FOCUS_KEYBOARD;
                s_kb_row = 0;
                sound_play(SFX_PANEL, 70);
            }
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_scroll_col > 0) {
                s_scroll_col -= 4;
                if (s_scroll_col < 0) s_scroll_col = 0;
                sound_play(SFX_MOVE, 60);
            }
        }
        if (pad_pressed(PAD_RIGHT)) {
            if (s_scroll_col < 120) {
                s_scroll_col += 4;
                sound_play(SFX_MOVE, 60);
            }
        }
        if (pad_pressed(PAD_CROSS)) {
            /* Foca no teclado virtual para editar a linha destacada */
            s_focus = FOCUS_KEYBOARD;
            sound_play(SFX_CONFIRM, 80);
        }
    }
}

/* ─── Renderização Gráfica NULD em 720p HD ─────────────────────────────────── */

static void draw_header(void)
{
    int gw = gfx_w();
    int compact = ui_compact();
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int st_w = 136;
    int st_x = gw - margin - st_w;

    /* Emblema Circular NULD com corte característico */
    if (compact) splash_mark((float)(margin + 14), 32.0f, 14.0f);
    else         splash_mark(92.0f, 44.0f, 22.0f);

    /* Título Oficial: na tela estreita usa a letra menor, para sobrar lugar ao nome do arquivo */
    int title_x = compact ? margin + 38 : 130;
    int title_w = ui_head(title_x, compact ? ui_title_y() : 20, compact ? (st_x - title_x) / 2 : 600, "EDITOR DE TEXTO", TEXT);

    /* Badge com a Extensão do Arquivo */
    const char *dot = strrchr(s_display_name, '.');
    const char *badge = "TXT";
    unsigned badge_bg = 0xF59E0B;
    if (dot) {
        if (strcasecmp(dot, ".ini") == 0) { badge = "INI"; badge_bg = 0x00E5FF; }
        else if (strcasecmp(dot, ".cfg") == 0) { badge = "CFG"; badge_bg = 0x38BDF8; }
        else if (strcasecmp(dot, ".cnf") == 0) { badge = "CNF"; badge_bg = 0x818CF8; }
        else if (strcasecmp(dot, ".log") == 0) { badge = "LOG"; badge_bg = 0xA78BFA; }
    }
    int badge_x = title_x + title_w + (compact ? 14 : 24);
    int badge_w = gfx_text_width(&gfx_font_mono, badge) + 16;
    if (badge_w < 44) badge_w = 44;
    gfx_rect(badge_x, 24, badge_w, 20, badge_bg);
    gfx_text(&gfx_font_mono, badge_x + (badge_w - gfx_text_width(&gfx_font_mono, badge)) / 2, ui_mid(&gfx_font_mono, 24, 20), badge, BG);

    /* Nome do Arquivo */
    int name_x = badge_x + badge_w + 14;
    ui_text(&gfx_font_ui, name_x, 24, st_x - 14 - name_x, s_display_name, TEXT);

    /* Indicador de Status (SALVO / MODIFICADO) centralizado na caixa */
    if (s_modified) {
        const char *st_lbl = "* MODIFICADO";
        int st_tw = gfx_text_width(&gfx_font_mono, st_lbl);
        gfx_rect(st_x, 23, st_w, 22, 0x451A03);
        frame1(st_x, 23, st_w, 22, COLOR_MODIFIED);
        gfx_text(&gfx_font_mono, st_x + (st_w - st_tw) / 2, ui_mid(&gfx_font_mono, 23, 22), st_lbl, COLOR_MODIFIED);
    } else {
        const char *st_lbl = "SALVO";
        int st_tw = gfx_text_width(&gfx_font_mono, st_lbl);
        gfx_rect(st_x, 23, st_w, 22, 0x064E3B);
        frame1(st_x, 23, st_w, 22, COLOR_SAVED);
        gfx_text(&gfx_font_mono, st_x + (st_w - st_tw) / 2, ui_mid(&gfx_font_mono, 23, 22), st_lbl, COLOR_SAVED);
    }

    /* Linha Divisora Horizontal Padrão NULD (y = 56) */
    gfx_rect(margin, 56, gw - margin * 2, 1, EDGE);
}

static void draw_text_area(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int kb_h = kb_height();
    int footer_y = compact ? (gh - 48) : 642;
    const int box_x = margin;
    const int box_y = 64;
    const int box_w = gw - margin * 2;
    const int box_h = compact ? (footer_y - kb_h - 14 - box_y) : 328;
    const int gutter_w = 56;

    /* Painel Elevado de Fundo */
    gfx_rect(box_x, box_y, box_w, box_h, 0x0A0D14);
    frame1(box_x, box_y, box_w, box_h, (s_focus == FOCUS_TEXT) ? ACID : EDGE);
    splash_hud(box_x - 4, box_y - 4, box_w + 8, box_h + 8, 14);

    /* Gutter Lateral para Numeração de Linha */
    gfx_rect(box_x, box_y, gutter_w, box_h, 0x06080C);
    gfx_rect(box_x + gutter_w, box_y, 1, box_h, EDGE);

    /* Scissor configurado uma única vez para proteger o texto. Ate a 1.0.87 ele comecava depois da coluna dos
     * numeros das linhas, e os numeros nunca apareciam. */
    const int text_x = box_x + gutter_w + 10;
    const int text_w = box_w - gutter_w - 20;
    const int vis = visible_rows();
    gfx_scissor(box_x + 1, box_y + 2, text_x + text_w, box_y + box_h - 2);

    for (int r = 0; r < vis; r++) {
        int line_idx = s_scroll_row + r;
        if (line_idx >= s_line_count)
            break;

        int row_y = box_y + 8 + r * ROW_HEIGHT;
        int is_act_line = (line_idx == s_cur_row);

        /* Destaque da Linha Ativa */
        if (is_act_line) {
            gfx_rect(box_x + gutter_w + 1, row_y - 2, box_w - gutter_w - 2, ROW_HEIGHT, 0x161C26);
            gfx_rect(box_x + gutter_w + 1, row_y - 2, 3, ROW_HEIGHT, ACID);
            char num_str[12];
            snprintf(num_str, sizeof(num_str), "%4d", line_idx + 1);
            gfx_text(&gfx_font_mono, box_x + 8, row_y + 2, num_str, ACID);
        } else {
            char num_str[12];
            snprintf(num_str, sizeof(num_str), "%4d", line_idx + 1);
            gfx_text(&gfx_font_mono, box_x + 8, row_y + 2, num_str, 0x475569);
        }

        /* Conteúdo da Linha com Truncamento Seguro e Syntax Highlighting */
        const char *src_line = (is_act_line && s_focus == FOCUS_KEYBOARD) ? s_edit_buf : s_lines[line_idx];
        if (s_scroll_col > 0) {
            int len = strlen(src_line);
            if (s_scroll_col < len)
                src_line += s_scroll_col;
            else
                src_line = "";
        }

        char vis_buf[MAX_VISIBLE_CHARS + 1];
        snprintf(vis_buf, sizeof(vis_buf), "%.*s", MAX_VISIBLE_CHARS, src_line);

        /* Detecção Semântica de Sintaxe */
        const char *p = vis_buf;
        while (*p == ' ' || *p == '\t') p++;

        if (*p == '#' || *p == ';' || (p[0] == '/' && p[1] == '/')) {
            /* Linha de Comentário */
            gfx_text(&gfx_font_mono, text_x, row_y + 2, vis_buf, COLOR_COMMENT);
        } else if (*p == '[') {
            /* Seção [Configuracao] */
            gfx_text(&gfx_font_mono, text_x, row_y + 2, vis_buf, COLOR_SECTION);
        } else {
            /* Chave = Valor */
            const char *eq = strchr(vis_buf, '=');
            if (eq && eq > p) {
                int key_len = eq - vis_buf;
                char key_part[MAX_LINE_LEN];
                if (key_len >= (int)sizeof(key_part)) key_len = sizeof(key_part) - 1;
                strncpy(key_part, vis_buf, key_len);
                key_part[key_len] = '\0';

                gfx_text(&gfx_font_mono, text_x, row_y + 2, key_part, COLOR_KEY);
                int kw = gfx_text_width(&gfx_font_mono, key_part);
                gfx_text(&gfx_font_mono, text_x + kw, row_y + 2, "=", ACID);
                int ew = gfx_text_width(&gfx_font_mono, "=");
                gfx_text(&gfx_font_mono, text_x + kw + ew, row_y + 2, eq + 1, TEXT);
            } else {
                /* Texto Normal */
                gfx_text(&gfx_font_mono, text_x, row_y + 2, vis_buf, is_act_line ? TEXT : TEXT2);
            }
        }
    }

    /* Restaura o Scissor Completo */
    gfx_scissor(0, 0, gw - 1, gh - 1);

    /* Barra de Scroll Lateral */
    if (s_line_count > vis) {
        int sb_x = box_x + box_w - 7;
        int sb_y = box_y + 4;
        int sb_h = box_h - 8;
        gfx_rect(sb_x, sb_y, 4, sb_h, 0x101520);

        int thumb_h = (vis * sb_h) / s_line_count;
        if (thumb_h < 18) thumb_h = 18;
        int thumb_y = sb_y + (s_scroll_row * (sb_h - thumb_h)) / (s_line_count - vis);
        gfx_rect(sb_x, thumb_y, 4, thumb_h, ACID);
    }
}

static void draw_keyboard_panel(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int footer_y = compact ? (gh - 48) : 642;
    const int kb_h = kb_height();
    const int kb_x = margin;
    const int kb_y = compact ? (footer_y - kb_h - 6) : 404;
    const int kb_w = gw - margin * 2;

    /* Painel do Teclado Virtual NULD */
    gfx_rect(kb_x, kb_y, kb_w, kb_h, PANEL);
    frame1(kb_x, kb_y, kb_w, kb_h, (s_focus == FOCUS_KEYBOARD) ? ACID : EDGE);
    splash_hud(kb_x - 4, kb_y - 4, kb_w + 8, kb_h + 8, 14);

    /* ─── 1. Barra de Edição da Linha Ativa ─── */
    const int in_x = kb_x + 16;
    const int in_y = kb_y + 8;
    const int in_w = kb_w - 32;
    const int in_h = 28;

    gfx_rect(in_x, in_y, in_w, in_h, 0x06080C);
    frame1(in_x, in_y, in_w, in_h, (s_focus == FOCUS_KEYBOARD) ? ACID : EDGE);

    /* Rótulo da Linha */
    char line_tag[24];
    snprintf(line_tag, sizeof(line_tag), "LINHA %d:", s_cur_row + 1);
    gfx_text(&gfx_font_mono, in_x + 10, in_y + 5, line_tag, ACID);
    int tag_w = gfx_text_width(&gfx_font_mono, line_tag) + 16;

    /* Texto Editável com Cursor: linha comprida anda para o lado, com o cursor sempre a vista */
    char prefix[MAX_LINE_LEN];
    const char *before = prefix;
    const char *shown = s_edit_buf;
    snprintf(prefix, sizeof(prefix), "%.*s", s_edit_cur, s_edit_buf);
    while (*before && gfx_text_width(&gfx_font_mono, before) > in_w - tag_w - 14) {
        before++;
        shown++;
    }
    gfx_scissor(in_x + tag_w, in_y + 2, in_x + in_w - 10, in_y + in_h - 2);
    gfx_text(&gfx_font_mono, in_x + tag_w, in_y + 5, shown, TEXT);

    /* Cursor Piscante */
    if (s_focus == FOCUS_KEYBOARD && (s_blink_timer % 60) < 36)
        gfx_rect(in_x + tag_w + gfx_text_width(&gfx_font_mono, before), in_y + 4, 2, 20, ACID);
    gfx_scissor(0, 0, gw - 1, gh - 1);

    /* ─── 2. Matriz QWERTY de Caracteres: na tela compacta, metade da largura; o resto e dos botoes ─── */
    const int key_gap = (in_w < 700) ? 3 : 5;
    const int key_w = compact ? (in_w * 52 / 100 - 12 * key_gap) / 13 : 44;
    const int key_h = !compact ? 34 : (gh >= 540) ? 27 : 22;
    const int kx_start = kb_x + 16;
    const int ky_start = in_y + in_h + 8;

    for (int r = 0; r < 4; r++) {
        int ry = ky_start + r * (key_h + key_gap);
        for (int c = 0; c < 13; c++) {
            int kx = kx_start + c * (key_w + key_gap);
            int is_sel = (s_focus == FOCUS_KEYBOARD && s_kb_row == r && s_kb_col == c);

            char ch = s_kb_caps ? s_kb_upper[r][c] : s_kb_lower[r][c];
            char str[2] = { ch, '\0' };
            int sx = compact ? (key_w - gfx_text_width(&gfx_font_mono, str)) / 2 : 17;
            int sy = compact ? (key_h - gfx_text_height(&gfx_font_mono)) / 2 : 7;

            gfx_rect(kx, ry, key_w, key_h, is_sel ? ACID : ROW);
            if (!is_sel) frame1(kx, ry, key_w, key_h, EDGE);
            gfx_text(&gfx_font_mono, kx + sx, ry + sy, str, is_sel ? BG : TEXT);
        }
    }

    /* ─── 3. Botões de Ação à Direita ─── */
    const int act_x_start = kx_start + 13 * (key_w + key_gap) + (compact ? 8 : 16);
    const int act_gap = compact ? 6 : 8;
    const int act_w = (in_x + in_w - act_x_start - 2 * act_gap) / 3;
    const int act_btn_w[3] = { compact ? act_w : 135, compact ? act_w : 155, compact ? act_w : 135 };

    for (int r = 0; r < 4; r++) {
        int ry = ky_start + r * (key_h + key_gap);
        int bx = act_x_start;

        for (int c = 0; c < 3; c++) {
            int bw = act_btn_w[c];
            int is_sel = (s_focus == FOCUS_KEYBOARD && s_kb_row == r && s_kb_col == (13 + c));
            const char *label = (bw < 130) ? s_action_grid[r][c].brief : s_action_grid[r][c].label;

            unsigned fill_col = is_sel ? ACID : ROW;
            unsigned text_col = is_sel ? BG : TEXT;
            if (s_action_grid[r][c].id == ACT_SAVE && !is_sel) text_col = COLOR_SAVED;
            if (s_action_grid[r][c].id == ACT_EXIT && !is_sel) text_col = 0xF87171;

            gfx_rect(bx, ry, bw, key_h, fill_col);
            if (!is_sel) frame1(bx, ry, bw, key_h, EDGE);
            ui_center(&gfx_font_ui, bx + 4, ry + (compact ? (key_h - gfx_text_height(&gfx_font_ui)) / 2 : 6), bw - 8, label, text_col);

            bx += bw + act_gap;
        }
    }
}

static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    int gh = gfx_h();
    const int y = (gh < 600) ? (gh - 34) : 654;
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
        frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

static void draw_footer(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int footer_y = compact ? (gh - 48) : 642;

    /* Linha divisora superior do rodapé */
    gfx_rect(margin, footer_y, gw - margin * 2, 1, EDGE);

    int rx = gw - margin;
    rx = hint(rx, UI_CIRCLE_14, NULL, "Sair");
    if (gw >= 800) {
        rx = hint(rx, -1, "L1/R1", "Linha");
        rx = hint(rx, UI_TRIANGLE_14, NULL, "Apagar");
    }
    rx = hint(rx, UI_SQUARE_14, NULL, "Espaco");
    if (gw >= 720) {
        rx = hint(rx, -1, "SELECT", "Modo");
    }
    rx = hint(rx, -1, "START", "Salvar");
    hint(rx, UI_CROSS_14, NULL, "Digitar");
}

static void draw_exit_confirm_modal(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int dw = (gw < 604) ? (gw - 24) : 580;
    int dh = 240;
    int dx = (gw - dw) / 2;
    int dy = (gh - dh) / 2;

    gfx_alpha(0x70);
    gfx_rect(0, 0, gw, gh, BG);
    gfx_alpha(0x80);

    gfx_rect(dx, dy, dw, dh, PANEL);
    frame2(dx, dy, dw, dh, COLOR_MODIFIED);

    gfx_text(&gfx_font_ui, dx + 24, dy + 20, "Alteracoes Nao Salvas", COLOR_MODIFIED);
    gfx_rect(dx + 24, dy + 52, dw - 48, 1, EDGE);

    gfx_text(&gfx_font_ui, dx + 24, dy + 70, "O arquivo foi modificado no editor.", TEXT);
    ui_text_wrap(&gfx_font_ui, dx + 24, dy + 94, dw - 48, 22, 2, "Deseja salvar antes de voltar ao Gerenciador de Arquivos?", TEXT2);

    int bw = 150;
    int bh = 36;
    int by = dy + 160;

    /* Botão 0: Salvar e Sair */
    int b1_x = dx + 30;
    if (s_exit_choice == 0) {
        gfx_rect(b1_x, by, bw, bh, COLOR_SAVED);
        int tw = gfx_text_width(&gfx_font_ui, "Salvar e Sair");
        gfx_text(&gfx_font_ui, b1_x + (bw - tw) / 2, by + 6, "Salvar e Sair", BG);
    } else {
        gfx_rect(b1_x, by, bw, bh, ROW);
        frame1(b1_x, by, bw, bh, EDGE);
        int tw = gfx_text_width(&gfx_font_ui, "Salvar e Sair");
        gfx_text(&gfx_font_ui, b1_x + (bw - tw) / 2, by + 6, "Salvar e Sair", COLOR_SAVED);
    }

    /* Botão 1: Descartar */
    int b2_x = dx + 210;
    if (s_exit_choice == 1) {
        gfx_rect(b2_x, by, bw, bh, 0xF87171);
        int tw = gfx_text_width(&gfx_font_ui, "Descartar");
        gfx_text(&gfx_font_ui, b2_x + (bw - tw) / 2, by + 6, "Descartar", BG);
    } else {
        gfx_rect(b2_x, by, bw, bh, ROW);
        frame1(b2_x, by, bw, bh, EDGE);
        int tw = gfx_text_width(&gfx_font_ui, "Descartar");
        gfx_text(&gfx_font_ui, b2_x + (bw - tw) / 2, by + 6, "Descartar", 0xF87171);
    }

    /* Botão 2: Cancelar */
    int b3_x = dx + 390;
    if (s_exit_choice == 2) {
        gfx_rect(b3_x, by, bw, bh, ACID);
        int tw = gfx_text_width(&gfx_font_ui, "Cancelar");
        gfx_text(&gfx_font_ui, b3_x + (bw - tw) / 2, by + 6, "Cancelar", BG);
    } else {
        gfx_rect(b3_x, by, bw, bh, ROW);
        frame1(b3_x, by, bw, bh, EDGE);
        int tw = gfx_text_width(&gfx_font_ui, "Cancelar");
        gfx_text(&gfx_font_ui, b3_x + (bw - tw) / 2, by + 6, "Cancelar", TEXT2);
    }
}

void text_editor_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int footer_y = (gh < 600) ? (gh - 48) : 642;

    /* Garante Alpha e Scissor corretos desde o início do frame */
    gfx_alpha(0x80);
    gfx_scissor(0, 0, gw - 1, gh - 1);

    /* Fundo OLED NULD Profundo com Perspectiva 3D */
    splash_floor(s_anim_time / 4.0f, TEXT, 0x10);

    draw_header();
    draw_text_area();
    draw_keyboard_panel();
    draw_footer();

    /* Modal de Confirmação de Saída se Ativo */
    if (s_modal == EMODAL_EXIT_CONFIRM) {
        draw_exit_confirm_modal();
    }

    /* Toast de Notificação */
    if (s_toast_timer > 0 && s_toast[0]) {
        int tw = gfx_text_width(&gfx_font_ui, s_toast) + 40;
        int tx = (gw - tw) / 2;
        int ty = footer_y - 48;
        gfx_alpha(0x95);
        gfx_rect(tx, ty, tw, 36, BG);
        frame2(tx, ty, tw, 36, ACID);
        gfx_text(&gfx_font_ui, tx + 20, ty + 7, s_toast, ACID);
        gfx_alpha(0x80);
    }
}
