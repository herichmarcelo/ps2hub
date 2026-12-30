#include "ui/usb_pad_wizard.h"
#include "ui/pad_art.h"
#include "ui/ui_text.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "gfx/splash.h"
#include "gfx/ui_data.h"
#include "input/pad.h"
#include "input/usb_pad_mgr.h"
#include "input/padfile.h"
#include "irx/irx_modules.h"
#include "sound/sound.h"
#include "util/log.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>

#define PAD_SETUP_GENERIC 4
#define PAD_SETUP_SWING   0x50
#define PAD_SETUP_HOLD    4

/* Calibracao em janelas: um aperto (o botao que acordou o controle) mexe em uma janela so; o ruido se repete. */
#define CALIB_WINDOW      45 /* quadros por janela */
#define CALIB_MIN         2
#define CALIB_MAX         8
#define MAP_SHOW_RAW      300 /* quadros sem achar nada ate mostrar os bytes do controle */

typedef enum {
    WIZ_STATE_IDLE = 0,
    WIZ_STATE_WAIT_DEVICE,
    WIZ_STATE_REST_CALIB,
    WIZ_STATE_MAPPING,
    WIZ_STATE_RELEASE_WAIT,
    WIZ_STATE_TEST_LIVE,
    WIZ_STATE_SAVED,
    WIZ_STATE_ERROR
} WizardState;

static const struct {
    int axis, id;
    const char *name;
} s_steps[] = {
    {0, PAD_B_CROSS,    "X (Cross)"},
    {0, PAD_B_CIRCLE,   "O (Circle)"},
    {0, PAD_B_SQUARE,   "Quadrado (Square)"},
    {0, PAD_B_TRIANGLE, "Triangulo (Triangle)"},
    {0, PAD_B_L1,       "L1"},
    {0, PAD_B_R1,       "R1"},
    {0, PAD_B_L2,       "L2 (Gatilho Esquerdo)"},
    {0, PAD_B_R2,       "R2 (Gatilho Direito)"},
    {0, PAD_B_SELECT,   "SELECT"},
    {0, PAD_B_START,    "START"},
    {0, PAD_B_L3,       "L3 (Pressionar Analogico Esquerdo)"},
    {0, PAD_B_R3,       "R3 (Pressionar Analogico Direito)"},
    {0, PAD_B_UP,       "D-Pad Cima (Up)"},
    {0, PAD_B_DOWN,     "D-Pad Baixo (Down)"},
    {0, PAD_B_LEFT,     "D-Pad Esquerda (Left)"},
    {0, PAD_B_RIGHT,    "D-Pad Direita (Right)"},
    {1, PAD_AX_LX,      "Analogico Esquerdo para Direita (LX+)"},
    {1, PAD_AX_LY,      "Analogico Esquerdo para Baixo (LY+)"},
    {1, PAD_AX_RX,      "Analogico Direito para Direita (RX+)"},
    {1, PAD_AX_RY,      "Analogico Direito para Baixo (RY+)"},
};
#define STEP_COUNT ((int)(sizeof(s_steps) / sizeof(s_steps[0])))

typedef struct {
    int active;
    WizardState state;
    int step;
    int frames;
    int release_frames;

    /* Dispositivo detectado */
    int port;
    uint16_t vid, pid;
    int raw_len;
    int xinput;
    int prefilled;
    char note[128];

    /* Calibracao de Repouso */
    uint8_t rest[64];
    uint8_t lo[64];
    uint8_t hi[64];
    uint8_t noise[64];
    uint8_t noise_bits[64]; /* bits que mudaram sozinhos em repouso */
    uint8_t moved[64];      /* em quantas janelas o byte mudou */
    uint8_t last_moved[64]; /* mudou na janela anterior */
    int calib_windows, calib_frames, calib_seen;
    int map_frames;
    pad_raw_report_t raw;   /* ultimo relatorio, para a linha de diagnostico */
    uint8_t used_bits[64];
    uint8_t used_axis[64];

    /* Dados dos passos: kind (1 bit, 2 hat, 3 axis), at, bit, low, done */
    uint8_t kind[STEP_COUNT];
    uint8_t at[STEP_COUNT];
    uint8_t bit_of[STEP_COUNT];
    uint8_t low_of[STEP_COUNT];
    uint8_t done[STEP_COUNT];
    int hat;

    /* Debounce de deteccao */
    int cand_kind;
    int cand_at, cand_bit, cand_low;
    int hold_frames;

    /* Definicao e teste */
    pad_def_t def;
    char pad_text[2048];
    int pad_text_len;
    char saved_path[256];
    char error_msg[512];

    /* Visual */
    char field_vals[PA_F_COUNT][32];
    unsigned lit;
    int cur_field;
    float sticks[4];
} WizardData;

static WizardData s_wiz;

static int wiz_field_from_step(int step)
{
    int id = s_steps[step].id;
    if (s_steps[step].axis)
        return (id == PAD_AX_LX || id == PAD_AX_LY) ? PA_F_LSTICK : PA_F_RSTICK;
    for (int f = 0; f < PA_F_COUNT; f++) {
        if (pad_art_button(f) == id)
            return f;
    }
    return -1;
}

static void wiz_update_field_values(void)
{
    char ax[2][PA_F_COUNT][16];
    memset(s_wiz.field_vals, 0, sizeof(s_wiz.field_vals));
    memset(ax, 0, sizeof(ax));

    for (int step = 0; step < STEP_COUNT; step++) {
        char t[16];
        int f = wiz_field_from_step(step);
        if (f < 0)
            continue;
        if (!s_wiz.done[step])
            strcpy(t, "?");
        else if (s_wiz.kind[step] == 1)
            snprintf(t, sizeof(t), "%sb%d.%d", s_wiz.low_of[step] ? "!" : "", s_wiz.at[step], s_wiz.bit_of[step]);
        else if (s_wiz.kind[step] == 2)
            snprintf(t, sizeof(t), "hat%d", s_wiz.at[step]);
        else if (s_wiz.kind[step] == 3)
            snprintf(t, sizeof(t), "a%d%s", s_wiz.at[step], (s_steps[step].axis && s_wiz.low_of[step]) ? "-" : "");
        else
            strcpy(t, "none");

        if (s_steps[step].axis) {
            int y_axis = (s_steps[step].id == PAD_AX_LY || s_steps[step].id == PAD_AX_RY);
            snprintf(ax[y_axis][f], sizeof(ax[y_axis][f]), "%s", t);
        } else {
            snprintf(s_wiz.field_vals[f], sizeof(s_wiz.field_vals[f]), "%s", t);
        }
    }

    for (int f = 0; f < PA_F_COUNT; f++) {
        if (ax[0][f][0] || ax[1][f][0]) {
            if (!strcmp(ax[0][f], "?") && !strcmp(ax[1][f], "?"))
                strcpy(s_wiz.field_vals[f], "?");
            else
                snprintf(s_wiz.field_vals[f], sizeof(s_wiz.field_vals[f]), "%s %s", ax[0][f], ax[1][f]);
        }
    }
}

static void wiz_from_def(const pad_def_t *d)
{
    s_wiz.hat = (d->hat != PAD_REF_NONE) ? d->hat : -1;
    for (int step = 0; step < STEP_COUNT; step++) {
        int id = s_steps[step].id;
        s_wiz.done[step] = 1;
        s_wiz.kind[step] = 0;
        if (s_steps[step].axis) {
            if (d->axis[id] != PAD_REF_NONE) {
                s_wiz.kind[step] = 3;
                s_wiz.at[step] = d->axis[id] & 0x7F;
                s_wiz.low_of[step] = (d->axis[id] & PAD_AXIS_INVERT) != 0;
            }
        } else if (d->present & (1u << id)) {
            if (d->fromAxis & (1u << id)) {
                s_wiz.kind[step] = 3;
                s_wiz.at[step] = d->button[id];
                s_wiz.low_of[step] = 0;
            } else {
                s_wiz.kind[step] = 1;
                s_wiz.at[step] = d->button[id] & 0x1F;
                s_wiz.bit_of[step] = d->button[id] >> 5;
                s_wiz.low_of[step] = (d->activeLow & (1u << id)) != 0;
            }
        } else if (id >= PAD_B_UP && id <= PAD_B_LEFT && s_wiz.hat >= 0) {
            s_wiz.kind[step] = 2;
            s_wiz.at[step] = s_wiz.hat;
        }
    }
}

static int wiz_count_bits(unsigned v)
{
    int n = 0;
    for (; v; v &= v - 1) n++;
    return n;
}

static unsigned wiz_noisy_bits(int i);

static int wiz_find_movement(const pad_raw_report_t *p, int axis, int dpad, int trigger,
                             int *out_at, int *out_bit, int *out_low)
{
    int best = -1, bestSwing = 0;

    for (int i = 0; i < p->raw_len; i++) {
        int d = (int)p->data[i] - (int)s_wiz.rest[i];
        if (d < 0) d = -d;
        if (s_wiz.noise[i] >= 0x20 || s_wiz.used_axis[i] || s_wiz.used_bits[i] ||
            d < PAD_SETUP_SWING || d <= bestSwing)
            continue;
        if (axis ? (s_wiz.rest[i] < 0x40 || s_wiz.rest[i] > 0xC0) : (s_wiz.rest[i] > 0x40))
            continue;
        best = i;
        bestSwing = d;
    }

    if (best >= 0 && (axis || trigger)) {
        *out_at = best;
        *out_low = (p->data[best] < s_wiz.rest[best]);
        return 3; /* Eixo ou gatilho analógico */
    }

    if (!axis) {
        if (dpad) {
            for (int i = 0; i < p->raw_len; i++) {
                if (!(wiz_noisy_bits(i) & 0x0F) && !s_wiz.used_axis[i] &&
                    (s_wiz.rest[i] & 0x0F) >= 8 && (p->data[i] & 0x0F) < 8 &&
                    (s_wiz.rest[i] & 0xF0) == (p->data[i] & 0xF0)) {
                    *out_at = i;
                    return 2; /* Hat switch */
                }
            }
        }
        for (int i = 0; i < p->raw_len; i++) {
            unsigned x = (s_wiz.rest[i] ^ p->data[i]) & ~wiz_noisy_bits(i);
            if (s_wiz.used_axis[i] || !x ||
                wiz_count_bits(x) != 1 || (s_wiz.used_bits[i] & x))
                continue;
            *out_at = i;
            for (*out_bit = 0; !(x & (1u << *out_bit)); (*out_bit)++) ;
            *out_low = (s_wiz.rest[i] >> *out_bit) & 1;
            return 1; /* Botão digital (bit) */
        }
    }

    if (best < 0)
        return 0;

    *out_at = best;
    *out_low = 0;
    return 3;
}

/* Bit que tremeu em repouso. Num eixo parado no meio um passo de 1 tambem muda um bit so, entao ali vale o byte. */
static unsigned wiz_noisy_bits(int i)
{
    if (!s_wiz.noise[i])
        return 0;
    if (wiz_count_bits(s_wiz.noise_bits[i]) == 1 && (s_wiz.rest[i] < 0x40 || s_wiz.rest[i] > 0xC0))
        return s_wiz.noise_bits[i];
    return 0xFF;
}

static void wiz_calib_begin(void)
{
    memset(s_wiz.moved, 0, sizeof(s_wiz.moved));
    memset(s_wiz.last_moved, 0, sizeof(s_wiz.last_moved));
    memset(s_wiz.noise, 0, sizeof(s_wiz.noise));
    memset(s_wiz.noise_bits, 0, sizeof(s_wiz.noise_bits));
    s_wiz.calib_windows = s_wiz.calib_frames = s_wiz.calib_seen = 0;
    s_wiz.state = WIZ_STATE_REST_CALIB;
}

/* Um quadro da calibracao. 1 = terminou: duas janelas seguidas com os mesmos bytes mexendo (ou nenhum). */
static int wiz_calib_step(const pad_raw_report_t *p)
{
    if (p) {
        for (int i = 0; i < p->raw_len && i < 64; i++) {
            uint8_t v = p->data[i];
            if (!s_wiz.calib_seen) {
                s_wiz.lo[i] = s_wiz.hi[i] = s_wiz.rest[i] = v;
                s_wiz.noise_bits[i] = 0;
            }
            if (v < s_wiz.lo[i]) s_wiz.lo[i] = v;
            if (v > s_wiz.hi[i]) s_wiz.hi[i] = v;
            s_wiz.noise_bits[i] |= v ^ s_wiz.rest[i];
        }
        s_wiz.calib_seen = 1;
    }
    if (!s_wiz.calib_seen || ++s_wiz.calib_frames < CALIB_WINDOW)
        return 0;

    int same = 1;
    for (int i = 0; i < 64; i++) {
        uint8_t m = s_wiz.hi[i] != s_wiz.lo[i];
        if (m != s_wiz.last_moved[i])
            same = 0;
        s_wiz.last_moved[i] = m;
        s_wiz.moved[i] += m;
        s_wiz.noise[i] = s_wiz.hi[i] - s_wiz.lo[i];
    }
    s_wiz.calib_windows++;
    if (s_wiz.calib_windows >= CALIB_MAX || (s_wiz.calib_windows >= CALIB_MIN && same)) {
        for (int i = 0; i < 64; i++) {
            if (s_wiz.moved[i] < 2) /* mexeu uma vez so: foi alguem, nao ruido */
                s_wiz.noise[i] = s_wiz.noise_bits[i] = 0;
            if (s_wiz.moved[i] && !s_wiz.noise[i] && s_wiz.last_moved[i])
                s_wiz.rest[i] = s_wiz.raw.data[i]; /* o repouso e o valor em que ele parou */
        }
        return 1;
    }
    s_wiz.calib_frames = s_wiz.calib_seen = 0; /* a proxima janela parte do valor de agora */
    return 0;
}

static int wiz_is_at_rest(const pad_raw_report_t *p)
{
    for (int i = 0; i < p->raw_len; i++) {
        int d = (int)p->data[i] - (int)s_wiz.rest[i];
        if (d < 0) d = -d;
        if (s_wiz.noise[i] ? (d > s_wiz.noise[i] + 0x30) : (s_wiz.used_axis[i] ? d > 0x30 : d != 0))
            return 0;
    }
    return 1;
}

static int wiz_poll_raw(pad_raw_report_t *out_p)
{
    for (int port = 0; port < 2; port++) {
        if (usb_pad_mgr_get_raw(port, out_p)) {
            if (out_p->type == PAD_SETUP_GENERIC && (out_p->status & 0x04 /* CONNECTED */) && out_p->raw_len > 0)
                return 1;
        }
    }
    return 0;
}

static void wiz_generate_pad_text(void)
{
    int offset = 255, max_button = 0;
    for (int s = 0; s < STEP_COUNT; s++) {
        if (s_wiz.kind[s] && s_wiz.at[s] < offset)
            offset = s_wiz.at[s];
        if (s_wiz.kind[s] == 1 && s_wiz.at[s] > max_button)
            max_button = s_wiz.at[s];
    }
    if (offset == 255) offset = 0;
    if (max_button <= PAD_BYTE_MAX) offset = 0;

    int len = snprintf(s_wiz.pad_text, sizeof(s_wiz.pad_text),
        "# Gerado no PS2 pelo PSW PS2 Hub (Utilitarios > Mapeador USB)\n"
        "[Device]\n"
        "format=%d\n"
        "name=USB pad %04X:%04X\n"
        "decoder=generic\n",
        PAD_FORMAT, s_wiz.vid, s_wiz.pid);

    if (offset)
        len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len, "offset=%d\n", offset);

    len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len, "[Buttons]\n");
    static const char *const b_names[PAD_B_COUNT] = {
        "select", "l3", "r3", "start", "up", "right", "down", "left",
        "l2", "r2", "l1", "r1", "triangle", "circle", "cross", "square"
    };

    for (int s = 0; s < STEP_COUNT; s++) {
        int id = s_steps[s].id;
        if (s_steps[s].axis || s_wiz.kind[s] == 2)
            continue;
        if (s_wiz.kind[s] == 1)
            len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len,
                            "%s=%sb%d.%d\n", b_names[id], s_wiz.low_of[s] ? "!" : "",
                            s_wiz.at[s] - offset, s_wiz.bit_of[s]);
        else if (s_wiz.kind[s] == 3)
            len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len,
                            "%s=a%d\n", b_names[id], s_wiz.at[s] - offset);
        else
            len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len,
                            "%s=none\n", b_names[id]);
    }

    len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len, "[Axes]\n");
    if (s_wiz.hat >= 0)
        len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len, "dpad=hat%d\n", s_wiz.hat - offset);
    else
        len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len, "dpad=buttons\n");

    static const char *const a_names[PAD_AX_COUNT] = {"lx", "ly", "rx", "ry"};
    for (int s = 0; s < STEP_COUNT; s++) {
        if (!s_steps[s].axis)
            continue;
        int id = s_steps[s].id;
        if (s_wiz.kind[s] == 3)
            len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len,
                            "%s=a%d%s\n", a_names[id], s_wiz.at[s] - offset, s_wiz.low_of[s] ? "-" : "");
        else
            len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len,
                            "%s=none\n", a_names[id]);
    }

    len += snprintf(s_wiz.pad_text + len, sizeof(s_wiz.pad_text) - len,
                    "deadzone=12\n[Rumble]\nrumble=off\nled=off\ninit=off\n");
    s_wiz.pad_text_len = len;

    char err[96];
    padDefParse(s_wiz.pad_text, len, s_wiz.vid, s_wiz.pid, &s_wiz.def, err, sizeof(err));
}

/* Grava o perfil em <dir>. Funcao folha: segura a trava do barramento quando a pasta fica no MMCE ou no MX4SIO. */
static int wiz_write_profile(const char *dir, char *path, size_t path_len)
{
    char bak[320];
    /* O driver do MMCE falhou ao gravar a partir de memoria sem alinhamento (boot_installer.c) */
    static char out[sizeof(s_wiz.pad_text) + 64] __attribute__((aligned(64)));

    mkdir(dir, 0777);

    snprintf(path, path_len, "%s/%04X_%04X.pad", dir, s_wiz.vid, s_wiz.pid);

    /* Rotacao de backup .bak */
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        close(fd);
        for (int k = 0; k < 100; k++) {
            if (k == 0)
                snprintf(bak, sizeof(bak), "%s/%04X_%04X.bak", dir, s_wiz.vid, s_wiz.pid);
            else
                snprintf(bak, sizeof(bak), "%s/%04X_%04X.b%02d", dir, s_wiz.vid, s_wiz.pid, k);
            int bfd = open(bak, O_RDONLY);
            if (bfd < 0)
                break;
            close(bfd);
        }
        rename(path, bak);
    }

    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        snprintf(s_wiz.error_msg, sizeof(s_wiz.error_msg), "Falha ao criar %s", path);
        return 0;
    }

    memcpy(out, s_wiz.pad_text, s_wiz.pad_text_len);
    int written = write(fd, out, s_wiz.pad_text_len);
    close(fd);

    if (written != s_wiz.pad_text_len) {
        snprintf(s_wiz.error_msg, sizeof(s_wiz.error_msg), "Erro de gravacao em %s", path);
        return 0;
    }
    return 1;
}

static int wiz_save_file(void)
{
    /* A pasta PADS em uso (a da casa do HUB quando ainda nao ha nenhuma); se a gravacao falhar, o pendrive */
    const char *dirs[2] = { usb_pad_mgr_get_pads_dir(), "mass:/PADS" };
    char path[320];
    int ok = 0;

    for (int i = 0; i < 2 && !ok; i++) {
        if (i == 1 && strcmp(dirs[0], dirs[1]) == 0)
            break;
        int bus = sio2_path_uses_bus(dirs[i]);
        if (bus)
            sio2_lock();
        ok = wiz_write_profile(dirs[i], path, sizeof(path));
        if (bus)
            sio2_unlock();
        log_info("USB PAD: perfil %s: %s", path, ok ? "gravado" : s_wiz.error_msg);
    }
    if (!ok)
        return 0;

    strncpy(s_wiz.saved_path, path, sizeof(s_wiz.saved_path) - 1);
    usb_pad_mgr_reload_profiles();
    usb_pad_mgr_set_learn(0);
    return 1;
}

void usb_pad_wizard_init(void)
{
    memset(&s_wiz, 0, sizeof(s_wiz));
    s_wiz.active = 0;
    s_wiz.state = WIZ_STATE_IDLE;
}

void usb_pad_wizard_open(void)
{
    memset(&s_wiz, 0, sizeof(s_wiz));
    s_wiz.active = 1;
    s_wiz.state = WIZ_STATE_WAIT_DEVICE;
    s_wiz.cur_field = -1;
    s_wiz.hat = -1;
    wiz_update_field_values();

    usb_pad_mgr_set_learn(1);
    sound_play(SFX_PANEL, 70);
    log_info("USB Pad Wizard: aberto e modo learn ativado");
}

void usb_pad_wizard_close(void)
{
    if (s_wiz.active) {
        usb_pad_mgr_set_learn(0);
        s_wiz.active = 0;
        s_wiz.state = WIZ_STATE_IDLE;
        sound_play(SFX_PANEL, 70);
        log_info("USB Pad Wizard: fechado e restaurado");
    }
}

int usb_pad_wizard_is_open(void)
{
    return s_wiz.active;
}

void usb_pad_wizard_update(float dt)
{
    (void)dt;
    if (!s_wiz.active)
        return;

    pad_raw_report_t p;
    memset(&p, 0, sizeof(p));

    /* Saída imediata com Círculo em qualquer etapa antes de salvar */
    if (s_wiz.state != WIZ_STATE_SAVED && s_wiz.state != WIZ_STATE_ERROR) {
        if (pad_pressed(PAD_CIRCLE)) {
            usb_pad_wizard_close();
            return;
        }
    }

    switch (s_wiz.state) {
        case WIZ_STATE_WAIT_DEVICE: {
            s_wiz.frames++;
            if (wiz_poll_raw(&p) && p.raw_len > 0) {
                s_wiz.vid = p.vid;
                s_wiz.pid = p.pid;
                s_wiz.raw_len = p.raw_len;
                sound_play(SFX_CONFIRM, 80);

                /* Tenta carregar perfil existente em PADS/ */
                char path[320];
                char text[2048];
                char err[96];
                snprintf(path, sizeof(path), "%s/%04X_%04X.pad", usb_pad_mgr_get_pads_dir(), s_wiz.vid, s_wiz.pid);
                int fd = open(path, O_RDONLY);
                if (fd >= 0) {
                    int n = read(fd, text, sizeof(text) - 1);
                    close(fd);
                    if (n > 0 && padDefParse(text, n, s_wiz.vid, s_wiz.pid, &s_wiz.def, err, sizeof(err)) == 0) {
                        wiz_from_def(&s_wiz.def);
                        wiz_update_field_values();
                        s_wiz.prefilled = 1;
                        s_wiz.state = WIZ_STATE_TEST_LIVE;
                        break;
                    }
                }

                /* Inicia calibracao de repouso */
                wiz_calib_begin();
            }
            break;
        }

        case WIZ_STATE_REST_CALIB: {
            int ok = wiz_poll_raw(&p) && p.vid == s_wiz.vid && p.pid == s_wiz.pid;
            if (ok)
                s_wiz.raw = p;
            if (wiz_calib_step(ok ? &p : NULL)) {
                memset(s_wiz.used_bits, 0, sizeof(s_wiz.used_bits));
                memset(s_wiz.used_axis, 0, sizeof(s_wiz.used_axis));
                s_wiz.step = 0;
                s_wiz.hold_frames = 0;
                s_wiz.cand_kind = 0;
                s_wiz.map_frames = 0;
                s_wiz.state = WIZ_STATE_MAPPING;
                sound_play(SFX_MOVE, 70);
            }
            break;
        }

        case WIZ_STATE_MAPPING: {
            int step = s_wiz.step;
            int axis = s_steps[step].axis;
            int id = s_steps[step].id;
            int dpad = (!axis && id >= PAD_B_UP && id <= PAD_B_LEFT);
            int trigger = (!axis && (id == PAD_B_L2 || id == PAD_B_R2));

            s_wiz.cur_field = wiz_field_from_step(step);
            s_wiz.lit = (s_wiz.cur_field >= 0) ? (1u << s_wiz.cur_field) : 0;

            /* Se for D-Pad e hat já foi detectado no UP, preenche os outros 3 */
            if (dpad && s_wiz.hat >= 0) {
                s_wiz.kind[step] = 2;
                s_wiz.at[step] = s_wiz.hat;
                s_wiz.done[step] = 1;
                wiz_update_field_values();
                s_wiz.step++;
                if (s_wiz.step >= STEP_COUNT) {
                    wiz_generate_pad_text();
                    s_wiz.state = WIZ_STATE_TEST_LIVE;
                }
                break;
            }

            /* Tecla SELECT do DualShock 2 pula o passo atual */
            if (pad_pressed(PAD_SELECT)) {
                sound_play(SFX_MOVE, 70);
                s_wiz.done[step] = 1;
                s_wiz.step++;
                wiz_update_field_values();
                if (s_wiz.step >= STEP_COUNT) {
                    wiz_generate_pad_text();
                    s_wiz.state = WIZ_STATE_TEST_LIVE;
                }
                break;
            }

            s_wiz.map_frames++;
            if (wiz_poll_raw(&p) && p.vid == s_wiz.vid && p.pid == s_wiz.pid) {
                int at = 0, bit = 0, low = 0;
                s_wiz.raw = p;
                int k = wiz_find_movement(&p, axis, dpad, trigger, &at, &bit, &low);

                if (k > 0 && k == s_wiz.cand_kind && at == s_wiz.cand_at &&
                    bit == s_wiz.cand_bit && low == s_wiz.cand_low) {
                    s_wiz.hold_frames++;
                } else {
                    s_wiz.cand_kind = k;
                    s_wiz.cand_at = at;
                    s_wiz.cand_bit = bit;
                    s_wiz.cand_low = low;
                    s_wiz.hold_frames = 1;
                }

                if (s_wiz.hold_frames >= PAD_SETUP_HOLD) {
                    s_wiz.kind[step] = k;
                    s_wiz.at[step] = at;
                    s_wiz.bit_of[step] = bit;
                    s_wiz.low_of[step] = low;
                    s_wiz.done[step] = 1;

                    if (k == 1)
                        s_wiz.used_bits[at] |= (1u << bit);
                    else {
                        s_wiz.used_axis[at] = 1;
                        if (k == 2)
                            s_wiz.hat = at;
                    }

                    sound_play(SFX_CONFIRM, 75);
                    wiz_update_field_values();
                    s_wiz.release_frames = 0;
                    s_wiz.map_frames = 0;
                    s_wiz.state = WIZ_STATE_RELEASE_WAIT;
                }
            }
            break;
        }

        case WIZ_STATE_RELEASE_WAIT: {
            s_wiz.release_frames++;
            if (wiz_poll_raw(&p) && p.vid == s_wiz.vid && p.pid == s_wiz.pid) {
                if (wiz_is_at_rest(&p) || s_wiz.release_frames >= 45) {
                    s_wiz.step++;
                    s_wiz.cand_kind = 0;
                    s_wiz.hold_frames = 0;
                    if (s_wiz.step >= STEP_COUNT) {
                        wiz_generate_pad_text();
                        s_wiz.state = WIZ_STATE_TEST_LIVE;
                    } else {
                        s_wiz.state = WIZ_STATE_MAPPING;
                    }
                }
            } else if (s_wiz.release_frames >= 45) {
                s_wiz.step++;
                s_wiz.cand_kind = 0;
                s_wiz.hold_frames = 0;
                if (s_wiz.step >= STEP_COUNT) {
                    wiz_generate_pad_text();
                    s_wiz.state = WIZ_STATE_TEST_LIVE;
                } else {
                    s_wiz.state = WIZ_STATE_MAPPING;
                }
            }
            break;
        }

        case WIZ_STATE_TEST_LIVE: {
            s_wiz.cur_field = -1;
            uint16_t buttons = 0xFFFF;
            uint8_t ax[PAD_AX_COUNT] = {128, 128, 128, 128};

            if (wiz_poll_raw(&p) && p.vid == s_wiz.vid && p.pid == s_wiz.pid) {
                padTranslate(&s_wiz.def, p.data, p.raw_len, &buttons, ax);
            }

            s_wiz.lit = 0;
            for (int f = 0; f < PA_F_COUNT; f++) {
                int bt = pad_art_button(f);
                if (bt >= 0 && !(buttons & (1u << bt)))
                    s_wiz.lit |= (1u << f);
            }

            for (int i = 0; i < PAD_AX_COUNT; i++)
                s_wiz.sticks[i] = ((int)ax[i] - 128) / 127.0f;

            if (ax[PAD_AX_LX] != 128 || ax[PAD_AX_LY] != 128)
                s_wiz.lit |= (1u << PA_F_LSTICK);
            if (ax[PAD_AX_RX] != 128 || ax[PAD_AX_RY] != 128)
                s_wiz.lit |= (1u << PA_F_RSTICK);

            /* [X] Salva o mapeamento */
            if (pad_pressed(PAD_CROSS)) {
                if (wiz_save_file()) {
                    sound_play(SFX_CONFIRM, 90);
                    s_wiz.state = WIZ_STATE_SAVED;
                } else {
                    sound_play(SFX_EDGE, 90);
                    s_wiz.state = WIZ_STATE_ERROR;
                }
                break;
            }

            /* [TRIANGLE] Recalibra tudo do zero */
            if (pad_pressed(PAD_TRIANGLE)) {
                sound_play(SFX_MOVE, 70);
                memset(s_wiz.kind, 0, sizeof(s_wiz.kind));
                memset(s_wiz.done, 0, sizeof(s_wiz.done));
                s_wiz.hat = -1;
                s_wiz.step = 0;
                wiz_update_field_values();
                wiz_calib_begin();
                break;
            }
            break;
        }

        case WIZ_STATE_SAVED:
        case WIZ_STATE_ERROR: {
            if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_CIRCLE)) {
                usb_pad_wizard_close();
            }
            break;
        }

        default:
            break;
    }
}

static void wiz_frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 1, rgb);
    gfx_rect(x,         y + h - 1, w, 1, rgb);
    gfx_rect(x,         y,         1, h, rgb);
    gfx_rect(x + w - 1, y,         1, h, rgb);
}

static const float s_wiz_circ_dx[34] = {
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f
};
static const float s_wiz_circ_dy[34] = {
    -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f
};

static int wiz_hint(int x, int key_icon, const char *key_text, const char *label)
{
    int gh = gfx_h();
    const int y = (gh < 600) ? (gh - 34) : 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float rx[34], ry[34];
        float cx = (float)(x - 13), cy = (float)(y + 13);
        for (int i = 0; i < 34; i++) {
            rx[i] = cx + s_wiz_circ_dx[i];
            ry[i] = cy + s_wiz_circ_dy[i];
        }
        unsigned icon_col = 0x38BDF8;
        if (key_icon == UI_CROSS_14)         icon_col = 0x38BDF8;
        else if (key_icon == UI_CIRCLE_14)   icon_col = 0xF87171;
        else if (key_icon == UI_TRIANGLE_14) icon_col = 0x4ADE80;
        else if (key_icon == UI_SQUARE_14)   icon_col = 0xC084FC;

        gfx_stroke(rx, ry, 34, 1.2f, LABEL);
        gfx_icon(key_icon, (int)cx - 7, (int)cy - 7, icon_col);
        x -= 26;
    } else if (key_text) {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        wiz_frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

void usb_pad_wizard_draw(void)
{
    if (!s_wiz.active)
        return;

    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 80 : 116;
    int footer_y = compact ? (gh - 48) : 636;

    /* 1. Fundo do sistema e logo NULD */
    splash_floor(0.0f, TEXT, 0x12);
    splash_mark(compact ? (float)(margin + 16) : 92.0f,
                compact ? 40.0f : 73.0f,
                compact ? 16.0f : 24.0f);

    /* 2. Cabeçalho alinhado */
    gfx_alpha(0x80);
    int tx = compact ? (margin + 42) : 140;
    ui_head(tx, compact ? ui_title_y() : 34, gw - margin - tx, "Mapeador de Controles USB", TEXT);

    const char *status_sub = "Assistente de Calibracao e Mapeamento de Controles USB HID";
    if (s_wiz.state == WIZ_STATE_WAIT_DEVICE)
        status_sub = "Aguardando conexao do controle USB...";
    else if (s_wiz.state == WIZ_STATE_REST_CALIB)
        status_sub = "Calibrando estado de repouso... Solte todos os botoes e direcionais!";
    else if (s_wiz.state == WIZ_STATE_MAPPING || s_wiz.state == WIZ_STATE_RELEASE_WAIT)
        status_sub = "Mapeamento Guiado Passo a Passo (20 Botoes / Eixos)";
    else if (s_wiz.state == WIZ_STATE_TEST_LIVE)
        status_sub = "Teste Interativo em Tempo Real: Pressione os botoes para validar!";
    else if (s_wiz.state == WIZ_STATE_SAVED)
        status_sub = "Mapeamento Gravado com Sucesso!";
    else if (s_wiz.state == WIZ_STATE_ERROR)
        status_sub = "Ocorreu um erro durante a gravacao!";

    ui_text(&gfx_font_mono, tx, compact ? 50 : 86, gw - margin - tx, status_sub, ACID);
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* 3. Layout e desenho do controle DualShock 2 */
    int ban_y = compact ? (footer_y - 68) : 538;
    int ban_h = compact ? 62 : 80;
    padart_layout_t L;
    pad_art_layout(margin + 12, header_h + 8, gw - margin - 12, ban_y - 6, gw < 880 ? 140 : 160, 23, &L);

    /* Linhas-guia (leaders) inativas */
    for (int i = 0; i < PA_F_COUNT; i++) {
        if (!((s_wiz.lit >> i) & 1)) {
            for (int j = 0; j < 2; j++) {
                gfx_line(L.f[i].lx[j], L.f[i].ly[j], L.f[i].lx[j + 1], L.f[i].ly[j + 1],
                         EDGE, 0x30, 0x30);
            }
        }
    }

    /* Desenha o DualShock 2 vetorial */
    pad_art_draw(L.cx, L.cy, L.width, s_wiz.lit, s_wiz.sticks);

    /* Linhas-guia (leaders) ativas / acesas */
    for (int i = 0; i < PA_F_COUNT; i++) {
        if ((s_wiz.lit >> i) & 1) {
            for (int j = 0; j < 2; j++) {
                gfx_line(L.f[i].lx[j], L.f[i].ly[j], L.f[i].lx[j + 1], L.f[i].ly[j + 1],
                         ACCENT, 0x80, 0x80);
            }
        }
    }

    /* Desenha as 18 caixas de campos ao redor do controle */
    for (int i = 0; i < PA_F_COUNT; i++) {
        int x = (int)L.f[i].x;
        int y = (int)L.f[i].y;
        int w = (int)L.f[i].w;
        int h = (int)L.f[i].h;
        int on = (i == s_wiz.cur_field || ((s_wiz.lit >> i) & 1));
        int known = (s_wiz.field_vals[i][0] && strcmp(s_wiz.field_vals[i], "?") != 0);

        if (on) {
            gfx_rrect(x, y, w, h, 4, ACCENT, ACCENT);
            gfx_rrect(x + 1, y + 1, w - 2, h - 2, 3, PANEL, PANEL);
        } else {
            gfx_rrect(x, y, w, h, 4, EDGE, EDGE);
            gfx_rrect(x + 1, y + 1, w - 2, h - 2, 3, PANEL, PANEL);
        }

        const char *val_str = known ? s_wiz.field_vals[i] : "?";
        int val_w = gfx_text_width(&gfx_font_mono, val_str);

        /* Nome do botão (lado esquerdo da caixa) */
        ui_text(&gfx_font_ui, x + 8, ui_mid(&gfx_font_ui, y, h), w - 24 - val_w, L.f[i].name, on ? ACCENT : TEXT);

        /* Valor mapeado (lado direito da caixa) */
        gfx_text(&gfx_font_mono, x + w - val_w - 8, ui_mid(&gfx_font_mono, y, h), val_str,
                 known ? (on ? ACCENT : TEXT2) : DIM);
    }

    /* 4. Painel de Instruções / Banner de Status */
    int ban_x = margin + 12;
    int ban_w = gw - (margin + 12) * 2;
    if (theme_is_curved()) {
        gfx_rrect(ban_x, ban_y, ban_w, ban_h, 8, EDGE, EDGE);
        gfx_rrect(ban_x + 1, ban_y + 1, ban_w - 2, ban_h - 2, 7, PANEL, PANEL);
    } else {
        gfx_rect(ban_x, ban_y, ban_w, ban_h, PANEL);
        wiz_frame1(ban_x, ban_y, ban_w, ban_h, EDGE);
    }

    char line1[1024] = {0};
    char line2[512] = {0};

    if (s_wiz.state == WIZ_STATE_WAIT_DEVICE) {
        snprintf(line1, sizeof(line1), "Conecte o controle USB em uma das portas frontais do PS2.");
        snprintf(line2, sizeof(line2), "Se ja estiver conectado, pressione qualquer botao nele uma vez.");
    } else if (s_wiz.state == WIZ_STATE_REST_CALIB) {
        int pct = ((s_wiz.calib_windows * CALIB_WINDOW + s_wiz.calib_frames) * 100) / (CALIB_MIN * CALIB_WINDOW);
        if (pct > 99) pct = 99;
        snprintf(line1, sizeof(line1), "Dispositivo identificado [%04X:%04X]. Calibrando ruido de centro...", s_wiz.vid, s_wiz.pid);
        snprintf(line2, sizeof(line2), "Progresso: %d%% - Solte tudo e nao mexa no controle.", pct);
    } else if (s_wiz.state == WIZ_STATE_MAPPING) {
        snprintf(line1, sizeof(line1), "Passo %d/%d: %s %s e segure firme...",
                 s_wiz.step + 1, STEP_COUNT,
                 s_steps[s_wiz.step].axis ? "Empurre" : "Pressione",
                 s_steps[s_wiz.step].name);
        snprintf(line2, sizeof(line2), "O controle reconhecera o comando automaticamente. Pressione SELECT no DS2 para pular.");
        if (s_wiz.map_frames > MAP_SHOW_RAW) { /* nada reconhecido: mostra o que o controle manda, para uma foto */
            pad_raw_report_t d;
            memset(&d, 0, sizeof(d));
            usb_pad_mgr_get_raw(2, &d); /* porta 2: anotacoes do driver, data[] comeca no byte 8 */
            int n = snprintf(line2, sizeof(line2), "Dados %u/%u, partes %u:%u, erro %u:", s_wiz.raw.raw_seq, s_wiz.raw.raw_len,
                             d.data[9], d.data[10], d.data[11]);
            for (int i = 0; i < s_wiz.raw.raw_len && i < 12; i++)
                n += snprintf(line2 + n, sizeof(line2) - n, " %02X", s_wiz.raw.data[i]);
        }
    } else if (s_wiz.state == WIZ_STATE_RELEASE_WAIT) {
        snprintf(line1, sizeof(line1), "Comando identificado com sucesso!");
        snprintf(line2, sizeof(line2), "Solte o botao para avancar ao proximo passo...");
    } else if (s_wiz.state == WIZ_STATE_TEST_LIVE) {
        snprintf(line1, sizeof(line1), "Modo Teste: Movimente direcionais e pressione botoes para testar o mapeamento.");
        snprintf(line2, sizeof(line2), "Pressione [X] para Salvar o Perfil ou [TRIANGULO] para Recalibrar.");
    } else if (s_wiz.state == WIZ_STATE_SAVED) {
        snprintf(line1, sizeof(line1), "Perfil gravado com sucesso em: %s", s_wiz.saved_path);
        snprintf(line2, sizeof(line2), "O controle USB agora navega pelo PS2 Hub e jogara no PADEMU! Pressione [X] para concluir.");
    } else if (s_wiz.state == WIZ_STATE_ERROR) {
        snprintf(line1, sizeof(line1), "Erro: %s", s_wiz.error_msg);
        snprintf(line2, sizeof(line2), "Pressione [X] ou [CIRCULO] para fechar.");
    }

    ui_text_block(ban_x + 16, ban_y + (compact ? 8 : 12), ban_w - 32, 22, line1, TEXT);
    ui_text_block(ban_x + 16, ban_y + (compact ? 34 : 42), ban_w - 32, 22, line2, ACCENT);

    /* 5. Barra Dock Inferior Padrão NULD */
    gfx_alpha(0x70);
    gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
    gfx_alpha(0x80);
    gfx_rect(0, footer_y, gw, 1, EDGE);

    /* 6. Rodapé com Botões e Badges Padrão PS2 HUB */
    if (gw >= 720) {
        int dpad_w = gfx_text_width(&gfx_font_mono, "D-Pad") + 16 + 10 + gfx_text_width(&gfx_font_ui, "Navegar");
        wiz_hint(margin + dpad_w, -1, "D-Pad", "Navegar");
    }

    int rx = gw - margin;
    if (s_wiz.state == WIZ_STATE_TEST_LIVE) {
        rx = wiz_hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        rx = wiz_hint(rx, UI_TRIANGLE_14, NULL, "Recalibrar");
        wiz_hint(rx, UI_CROSS_14, NULL, "Salvar Perfil");
    } else if (s_wiz.state == WIZ_STATE_MAPPING || s_wiz.state == WIZ_STATE_RELEASE_WAIT) {
        rx = wiz_hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        wiz_hint(rx, -1, "SELECT", "Pular Botao");
    } else if (s_wiz.state == WIZ_STATE_SAVED || s_wiz.state == WIZ_STATE_ERROR) {
        wiz_hint(rx, UI_CROSS_14, NULL, "Concluir");
    } else {
        wiz_hint(rx, UI_CIRCLE_14, NULL, "Voltar / Cancelar");
    }
}
