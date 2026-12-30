#include "ui/hms.h"
#include "ui/screens.h"
#include "ui/ui_text.h"
#include "media/hms_engine.h"
#include "media/hms_file.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/ui_data.h"
#include "input/pad.h"
#include "irx/irx_modules.h"
#include "sound/sound.h"
#include "util/log.h"

#include <dirent.h>
#include <libpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define HMS_MAX_ENTRIES   256
#define HMS_MAX_PLAYLIST  256

typedef struct {
    char      name[128];
    char      full_path[512];
    int       is_dir;
    HmsFormat fmt;
    int       is_playlist;
} HmsBrowserItem;

typedef enum { DEV_USB, DEV_MX4, DEV_MMCE, DEV_MC0, DEV_MC1, DEV_HDD, DEV_SMB, DEV_COUNT } HmsDev;
static const char *s_dev_labels[DEV_COUNT] = { "USB", "MX4", "MMCE", "MC0", "MC1", "HDD", "REDE" };

/* O MX4SIO so aparece com o driver ja carregado (o player nao toma o slot 2); com ele o mc1: nao responde */
static int dev_visible(int dev)
{
    if (dev == DEV_MX4) return mx4sio_is_loaded();
    if (dev == DEV_MC1) return !mx4sio_is_loaded();
    return 1;
}
#define HMS_ROW_H 38

/* Linhas da lista que cabem no painel: 12 em 720p, 9 em 960x540, 6 em 480i */
static int visible_rows(void)
{
    return ui_compact() ? (gfx_h() - 192) / HMS_ROW_H : 12; /* 92 acima, 44 do caminho, 8 + 48 embaixo */
}

static int  s_dev = DEV_USB;
static char s_cur_dir[512] = "mass:/";

static void scan_dir(const char *path);

static HmsBrowserItem s_entries[HMS_MAX_ENTRIES];
static int s_entry_count = 0;
static int s_sel = 0;
static int s_scroll = 0;

static char s_playlist[HMS_MAX_PLAYLIST][512];
static int  s_pl_count = 0;
static int  s_pl_idx = -1;

static HmsRepeatMode s_repeat = HMS_REPEAT_ALL;
static int   s_fullscreen = 0;
static float s_osd_timer = 0.0f;
static float s_disc_phase = 0.0f;
static int   s_eof_handled = 0;

static void frame1(int x, int y, int w, int h, unsigned rgb) {
    gfx_rect(x, y, w, 1, rgb);
    gfx_rect(x, y + h - 1, w, 1, rgb);
    gfx_rect(x, y, 1, h, rgb);
    gfx_rect(x + w - 1, y, 1, h, rgb);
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

static int hint_btn(int x, int key_icon, const char *key_text, const char *label) {
    int gh = gfx_h();
    int y = (gh < 600) ? (gh - 34) : 658;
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
    return x - (gfx_w() < 1000 ? 12 : 24); /* em 960 pontos as 7 dicas so cabem mais juntas */
}

static const char *fmt_tag(HmsFormat fmt, int is_dir, int is_pl) {
    if (is_dir) return "DIR";
    if (is_pl)  return "M3U";
    switch (fmt) {
        case HMS_FMT_MP3:        return "MP3";
        case HMS_FMT_OGG:        return "OGG";
        case HMS_FMT_WAV:        return "WAV";
        case HMS_FMT_MPEG_VIDEO: return "MPG";
        case HMS_FMT_AVI:        return "AVI";
        default:                 return "FILE";
    }
}

static unsigned fmt_color(HmsFormat fmt, int is_dir, int is_pl) {
    if (is_dir) return 0xFFD54F;
    if (is_pl)  return 0xCE93D8;
    switch (fmt) {
        case HMS_FMT_MP3:        return ACID;
        case HMS_FMT_OGG:        return 0x4FC3F7;
        case HMS_FMT_WAV:        return 0x81C784;
        case HMS_FMT_MPEG_VIDEO:
        case HMS_FMT_AVI:        return 0xFF8A65;
        default:                 return TEXT2;
    }
}

static int cmp_entries(const void *a, const void *b) {
    const HmsBrowserItem *ea = (const HmsBrowserItem *)a;
    const HmsBrowserItem *eb = (const HmsBrowserItem *)b;
    if (ea->is_dir != eb->is_dir) return ea->is_dir ? -1 : 1;
    return strcasecmp(ea->name, eb->name);
}

static void join_path(char *dst, size_t max_len, const char *dir, const char *name) {
    size_t dlen = strlen(dir);
    if (dlen > 0 && (dir[dlen - 1] == '/' || dir[dlen - 1] == ':')) {
        snprintf(dst, max_len, "%s%s", dir, name);
    } else {
        snprintf(dst, max_len, "%s/%s", dir, name);
    }
}

static int s_smb_wait_refresh = 0;
static int s_no_access = 0; /* a pasta ou o dispositivo nao abriu */

static void hms_smb_list_cb(const char *name, uint64_t size_bytes, int is_dir, void *user_data) {
    (void)size_bytes;
    (void)user_data;
    if (!name || s_entry_count >= HMS_MAX_ENTRIES) return;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return;

    HmsFormat fmt = is_dir ? HMS_FMT_NONE : hms_detect_format(name);
    int is_pl = is_dir ? 0 : hms_is_playlist_file(name);
    if (!is_dir && fmt == HMS_FMT_NONE && !is_pl) return;

    HmsBrowserItem *it = &s_entries[s_entry_count++];
    snprintf(it->name, sizeof(it->name), "%.127s", name);
    join_path(it->full_path, sizeof(it->full_path), s_cur_dir, name);
    it->is_dir = is_dir;
    it->fmt = fmt;
    it->is_playlist = is_pl;
}

/* Memory Card, MMCE e MX4SIO dividem um barramento: cada acesso segura a trava dele */
static DIR *bus_opendir(const char *path) {
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    DIR *d = opendir(path);
    if (bus) sio2_unlock();
    return d;
}

static struct dirent *bus_readdir(DIR *d, const char *path) {
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    struct dirent *ent = readdir(d);
    if (bus) sio2_unlock();
    return ent;
}

static void bus_closedir(DIR *d, const char *path) {
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    closedir(d);
    if (bus) sio2_unlock();
}

static int dir_exists(const char *path) {
    DIR *d = bus_opendir(path);
    if (d) bus_closedir(d, path);
    return d != NULL;
}

/* Raiz do dispositivo agora: a unidade do USB e do MX4SIO depende da ordem em que apareceram */
static void open_device(int dev) {
    char root[16] = "mass:/";
    s_dev = dev;
    switch (dev) {
        case DEV_USB:
            if (mx4sio_is_loaded()) {
                int u = 0;
                for (int i = 0; i < 4; i++) {
                    snprintf(root, sizeof(root), "mass%d:/", i);
                    if (!mx4sio_is_mass_unit(i) && dir_exists(root)) { u = i; break; }
                    if (mx4sio_is_mass_unit(u)) u = i + 1; /* sem pendrive: nunca mostrar o cartao SD como USB */
                }
                snprintf(root, sizeof(root), "mass%d:/", u);
            }
            break;
        case DEV_MX4: {
            mx4sio_poll();
            int u = mx4sio_get_unit();
            snprintf(root, sizeof(root), "mass%d:/", u >= 0 ? u : 9); /* 9: nao existe, lista vazia */
            break;
        }
        case DEV_MMCE:
            /* mmce0: (slot 1) ou mmce1: (slot 2), que so pode ser aberto sem o MX4SIO la */
            snprintf(root, sizeof(root), "mmce0:/");
            if (mmce_ensure_loaded() < 0 && !mmce_is_loaded()) log_info("HMS: driver do MMCE indisponivel");
            else if (!dir_exists(root) && mmce1_allowed()) snprintf(root, sizeof(root), "mmce1:/");
            break;
        case DEV_MC0: snprintf(root, sizeof(root), "mc0:/"); break;
        case DEV_MC1: snprintf(root, sizeof(root), "mc1:/"); break;
        case DEV_HDD: snprintf(root, sizeof(root), "pfs0:/"); break;
        case DEV_SMB: snprintf(root, sizeof(root), "smb:/"); break;
    }
    scan_dir(root);
}

static void step_device(int dir) {
    int dev = s_dev;
    do dev = (dev + dir + DEV_COUNT) % DEV_COUNT; while (!dev_visible(dev));
    open_device(dev);
}

static void scan_dir(const char *path) {
    snprintf(s_cur_dir, sizeof(s_cur_dir), "%s", path);
    s_entry_count = 0;
    s_sel = 0;
    s_scroll = 0;
    s_smb_wait_refresh = 0;
    s_no_access = 0;

    if (strncmp(s_cur_dir, "smb:", 4) == 0) {
        net_manager_ensure_started();
        /* Depois de uma falha tambem: antes so tentava com o SMB desligado, e um erro ficava ate reiniciar */
        SmbState sst = smb_manager_get_state();
        if (sst != SMB_STATE_CONNECTED && sst != SMB_STATE_CONNECTING && sst != SMB_STATE_WAIT_NET) {
            smb_manager_connect();
        }
        if (!smb_manager_is_connected()) {
            s_smb_wait_refresh = 1;
            return;
        }
        const char *sub = s_cur_dir + 4;
        while (*sub == '/' || *sub == '\\') sub++;
        smb_manager_list_dir(sub, hms_smb_list_cb, NULL);
        if (s_entry_count > 1) {
            qsort(s_entries, (size_t)s_entry_count, sizeof(HmsBrowserItem), cmp_entries);
        }
        return;
    }

    DIR *d = bus_opendir(s_cur_dir);
    if (!d) {
        log_info("HMS: '%s' sem acesso", s_cur_dir);
        s_no_access = 1;
        return;
    }

    struct dirent *ent;
    while (s_entry_count < HMS_MAX_ENTRIES && (ent = bus_readdir(d, s_cur_dir)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        char full[512];
        join_path(full, sizeof(full), s_cur_dir, ent->d_name);

        int is_dir = 0;
        if (ent->d_type == DT_DIR) {
            is_dir = 1;
        } else if (ent->d_type == DT_UNKNOWN) {
            DIR *sub = bus_opendir(full);
            if (sub) {
                is_dir = 1;
                bus_closedir(sub, full);
            }
        }

        HmsFormat fmt = hms_detect_format(ent->d_name);
        int is_pl = hms_is_playlist_file(ent->d_name);

        if (!is_dir && fmt == HMS_FMT_NONE && !is_pl) continue;

        HmsBrowserItem *it = &s_entries[s_entry_count++];
        snprintf(it->name, sizeof(it->name), "%.127s", ent->d_name);
        snprintf(it->full_path, sizeof(it->full_path), "%s", full);
        it->is_dir = is_dir;
        it->fmt = fmt;
        it->is_playlist = is_pl;
    }
    bus_closedir(d, s_cur_dir);
    log_info("HMS: '%s' com %d itens", s_cur_dir, s_entry_count);

    if (s_entry_count > 1) {
        qsort(s_entries, (size_t)s_entry_count, sizeof(HmsBrowserItem), cmp_entries);
    }
}

static void build_playlist_from_dir(const char *selected_path) {
    s_pl_count = 0;
    s_pl_idx = -1;
    for (int i = 0; i < s_entry_count && s_pl_count < HMS_MAX_PLAYLIST; i++) {
        if (s_entries[i].is_dir || s_entries[i].is_playlist) continue;
        snprintf(s_playlist[s_pl_count], sizeof(s_playlist[s_pl_count]), "%s", s_entries[i].full_path);
        if (selected_path && strcmp(s_entries[i].full_path, selected_path) == 0) {
            s_pl_idx = s_pl_count;
        }
        s_pl_count++;
    }
}

static void load_m3u_playlist(const char *m3u_path) {
    char *m3u_buf = NULL;
    size_t m3u_len = 0;

    HmsFile *f = hms_file_open(m3u_path);
    if (!f) return;
    long sz = hms_file_size(f);
    if (sz <= 256 * 1024) {
        m3u_buf = (char *)malloc((size_t)sz + 1);
        if (m3u_buf) {
            m3u_len = hms_file_read(f, m3u_buf, (size_t)sz);
            m3u_buf[m3u_len] = '\0';
        }
    }
    hms_file_close(f);

    if (!m3u_buf || m3u_len == 0) {
        if (m3u_buf) free(m3u_buf);
        return;
    }

    char base_dir[512];
    snprintf(base_dir, sizeof(base_dir), "%s", m3u_path);
    char *slash = strrchr(base_dir, '/');
    if (slash) *(slash + 1) = '\0';

    s_pl_count = 0;
    s_pl_idx = -1;

    char *p = m3u_buf;
    while (*p && s_pl_count < HMS_MAX_PLAYLIST) {
        char *eol = strpbrk(p, "\r\n");
        if (eol) *eol = '\0';

        char line[512];
        snprintf(line, sizeof(line), "%s", p);
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t')) {
            line[--len] = '\0';
        }
        if (len > 0 && line[0] != '#') {
            if (strchr(line, ':') != NULL) {
                snprintf(s_playlist[s_pl_count], sizeof(s_playlist[s_pl_count]), "%s", line);
            } else {
                join_path(s_playlist[s_pl_count], sizeof(s_playlist[s_pl_count]), base_dir, line);
            }
            if (hms_is_media_file(s_playlist[s_pl_count])) {
                s_pl_count++;
            } else {
                size_t plen = strlen(s_playlist[s_pl_count]);
                unsigned char b0 = plen >= 4 ? (unsigned char)s_playlist[s_pl_count][plen - 4] : 0;
                unsigned char b1 = plen >= 3 ? (unsigned char)s_playlist[s_pl_count][plen - 3] : 0;
                unsigned char b2 = plen >= 2 ? (unsigned char)s_playlist[s_pl_count][plen - 2] : 0;
                unsigned char b3 = plen >= 1 ? (unsigned char)s_playlist[s_pl_count][plen - 1] : 0;
                log_warn("HMS M3U: linha nao reconhecida '%s' (len=%u, tail=%02X%02X%02X%02X, fmt=%d)",
                         s_playlist[s_pl_count], (unsigned)plen, b0, b1, b2, b3,
                         (int)hms_detect_format(s_playlist[s_pl_count]));
            }
        }

        if (!eol) break;
        p = eol + 1;
        while (*p == '\r' || *p == '\n') p++;
    }
    free(m3u_buf);

    log_info("HMS M3U: '%s' carregada com %d faixas (len=%u)", m3u_path, s_pl_count, (unsigned)m3u_len);
    if (s_pl_count == 0) {
        log_warn("HMS M3U: 0 faixas detectadas! Verificar formato/extensoes de '%s'", m3u_path);
    }
    if (s_pl_count > 0) {
        s_pl_idx = 0;
        s_eof_handled = 0;
        hms_engine_play(s_playlist[0]);
    }
}

static void play_playlist_index(int idx) {
    if (s_pl_count <= 0) return;
    if (idx < 0) idx = s_pl_count - 1;
    if (idx >= s_pl_count) idx = 0;
    s_pl_idx = idx;
    s_eof_handled = 0;
    s_osd_timer = 3.5f;
    hms_engine_play(s_playlist[s_pl_idx]);
}

static int go_parent_dir(void) {
    /* Verifica se ja esta na raiz do dispositivo (ex: "mass:/") */
    size_t len = strlen(s_cur_dir);
    if (len >= 2 && s_cur_dir[len - 1] == '/' && s_cur_dir[len - 2] == ':') {
        return 0;
    }
    if (len > 0 && s_cur_dir[len - 1] == '/') s_cur_dir[--len] = '\0';
    char *slash = strrchr(s_cur_dir, '/');
    if (slash) {
        *(slash + 1) = '\0';
        scan_dir(s_cur_dir);
        return 1;
    }
    return 0;
}

static void fmt_time(char *buf, size_t sz, int sec) {
    if (sec < 0) sec = 0;
    int m = sec / 60;
    int s = sec % 60;
    snprintf(buf, sz, "%02d:%02d", m, s);
}

void hms_init(void) {
    hms_engine_init();
    s_fullscreen = 0;
    s_osd_timer = 3.5f;
    s_eof_handled = 0;
    if (s_entry_count == 0) {
        open_device(dev_visible(s_dev) ? s_dev : DEV_USB);
    }
}

void hms_open_file(const char *path) {
    if (!path || !path[0]) return;
    hms_engine_init();
    if (hms_is_playlist_file(path)) {
        load_m3u_playlist(path);
    } else if (hms_is_media_file(path)) {
        snprintf(s_playlist[0], sizeof(s_playlist[0]), "%s", path);
        s_pl_count = 1;
        s_pl_idx = 0;
        s_eof_handled = 0;
        hms_engine_play(path);
    }
}

void hms_update(float dt) {
    hms_engine_tick(dt);
    s_disc_phase += dt;

    if (s_smb_wait_refresh && strncmp(s_cur_dir, "smb:", 4) == 0 && smb_manager_is_connected()) {
        scan_dir(s_cur_dir);
    }
    /* A rede caiu com a pasta aberta: a lista fica e a conexao volta sozinha, para o X seguinte ja tocar */
    static float s_smb_retry = 0.0f;
    if (s_dev == DEV_SMB && s_entry_count > 0 && smb_manager_get_state() == SMB_STATE_SERVER_DOWN) {
        s_smb_retry -= dt;
        if (s_smb_retry <= 0.0f) {
            s_smb_retry = 5.0f;
            smb_manager_connect();
        }
    } else {
        s_smb_retry = 1.0f;
    }
    if (s_osd_timer > 0.0f) {
        s_osd_timer -= dt;
        if (s_osd_timer < 0.0f) s_osd_timer = 0.0f;
    }

    HmsStatus st;
    hms_engine_get_status(&st);

    /* Auto-avanco ao fim da faixa */
    if (st.active && st.eof_reached && !s_eof_handled) {
        s_eof_handled = 1;
        if (s_repeat == HMS_REPEAT_ONE && s_pl_idx >= 0) {
            play_playlist_index(s_pl_idx);
        } else if (s_repeat == HMS_REPEAT_ALL && s_pl_count > 0) {
            play_playlist_index((s_pl_idx + 1) % s_pl_count);
        } else if (s_pl_idx >= 0 && s_pl_idx + 1 < s_pl_count) {
            play_playlist_index(s_pl_idx + 1);
        } else {
            hms_engine_stop();
        }
    }

    if (pad_pressed(PAD_START)) {
        if (st.active) {
            s_fullscreen = !s_fullscreen;
            s_osd_timer = 3.5f;
            sound_play(SFX_PANEL, 70);
        }
        return;
    }

    if (s_fullscreen) {
        if (pad_pressed(PAD_UP) || pad_pressed(PAD_DOWN) || pad_pressed(PAD_LEFT) ||
            pad_pressed(PAD_RIGHT) || pad_pressed(PAD_CROSS) || pad_pressed(PAD_SQUARE)) {
            s_osd_timer = 3.5f;
        }
        if (pad_pressed(PAD_CIRCLE)) {
            s_fullscreen = 0;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS) || pad_pressed(PAD_SQUARE)) {
            hms_engine_toggle_pause();
            return;
        }
        if (pad_pressed(PAD_L2)) {
            play_playlist_index(s_pl_idx - 1);
            return;
        }
        if (pad_pressed(PAD_R2)) {
            play_playlist_index(s_pl_idx + 1);
            return;
        }
        if (pad_pressed(PAD_LEFT)) {
            hms_engine_seek_delta(-10);
            return;
        }
        if (pad_pressed(PAD_RIGHT)) {
            hms_engine_seek_delta(10);
            return;
        }
        return;
    }

    /* Navegacao de dispositivos com L1 / R1 */
    if (pad_pressed(PAD_L1)) {
        step_device(-1);
        sound_play(SFX_MOVE, 70);
        return;
    }
    if (pad_pressed(PAD_R1)) {
        step_device(1);
        sound_play(SFX_MOVE, 70);
        return;
    }

    /* Faixa anterior / proxima com L2 / R2 */
    if (pad_pressed(PAD_L2)) {
        play_playlist_index(s_pl_idx - 1);
        return;
    }
    if (pad_pressed(PAD_R2)) {
        play_playlist_index(s_pl_idx + 1);
        return;
    }

    /* Seek -10s / +10s */
    if (pad_pressed(PAD_LEFT)) {
        hms_engine_seek_delta(-10);
        return;
    }
    if (pad_pressed(PAD_RIGHT)) {
        hms_engine_seek_delta(10);
        return;
    }

    /* Play / Pause rapido */
    if (pad_pressed(PAD_SQUARE)) {
        hms_engine_toggle_pause();
        return;
    }

    /* Modo Repeat com SELECT */
    if (pad_pressed(PAD_SELECT)) {
        s_repeat = (HmsRepeatMode)((s_repeat + 1) % 3);
        sound_play(SFX_MOVE, 70);
        return;
    }

    /* Lista do navegador */
    static float s_rep_t = 0.0f;
    int go_up = pad_pressed(PAD_UP);
    int go_dn = pad_pressed(PAD_DOWN);
    if (pad_held(PAD_UP) || pad_held(PAD_DOWN)) {
        s_rep_t += dt;
        if (s_rep_t >= 0.28f) {
            s_rep_t = 0.16f;
            if (pad_held(PAD_UP)) go_up = 1;
            else go_dn = 1;
        }
    } else {
        s_rep_t = 0.0f;
    }

    if (go_up) {
        if (s_entry_count > 0) {
            s_sel = (s_sel - 1 + s_entry_count) % s_entry_count;
            if (s_sel < s_scroll) s_scroll = s_sel;
            if (s_sel >= s_scroll + visible_rows()) s_scroll = s_sel - visible_rows() + 1;
            sound_play(SFX_MOVE, 65);
        }
    } else if (go_dn) {
        if (s_entry_count > 0) {
            s_sel = (s_sel + 1) % s_entry_count;
            if (s_sel < s_scroll) s_scroll = s_sel;
            if (s_sel >= s_scroll + visible_rows()) s_scroll = s_sel - visible_rows() + 1;
            sound_play(SFX_MOVE, 65);
        }
    } else if (pad_pressed(PAD_CROSS)) {
        if (s_entry_count > 0 && s_sel >= 0 && s_sel < s_entry_count) {
            HmsBrowserItem *it = &s_entries[s_sel];
            if (it->is_dir) {
                sound_play(SFX_CONFIRM, 75);
                scan_dir(it->full_path);
            } else if (it->is_playlist) {
                sound_play(SFX_CONFIRM, 85);
                load_m3u_playlist(it->full_path);
            } else {
                build_playlist_from_dir(it->full_path);
                s_eof_handled = 0;
                hms_engine_play(it->full_path);
            }
        } else if (s_entry_count == 0) {
            sound_play(SFX_CONFIRM, 75);
            /* Cartao trocado agora, ou rede que falhou: tenta de novo. Pasta so vazia: le outra vez */
            if (s_no_access || s_smb_wait_refresh) open_device(s_dev);
            else scan_dir(s_cur_dir);
        }
    } else if (pad_pressed(PAD_TRIANGLE)) {
        if (go_parent_dir()) {
            sound_play(SFX_PANEL, 70);
        }
    } else if (pad_pressed(PAD_CIRCLE)) {
        if (!go_parent_dir()) {
            hms_engine_stop();
            sound_play(SFX_PANEL, 80);
            app_goto(SCREEN_UTILITIES);
        } else {
            sound_play(SFX_PANEL, 70);
        }
    }
}

void hms_draw(void) {
    HmsStatus st;
    hms_engine_get_status(&st);
    int is_curved = theme_is_curved();

    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 56;
    int header_h = compact ? 84 : 100;
    int footer_y = compact ? (gh - 48) : 646;

    /* Modo Tela Cheia (Video ou Visualizador) */
    if (s_fullscreen && st.active) {
        gfx_rect(0, 0, gw, gh, 0x040508);
        if (st.is_video) {
            hms_engine_draw_video(0, 0, gw, gh);
        } else {
            /* Visualizador Tela Cheia para Audio */
            gfx_alpha(0x35);
            gfx_glow(gw / 2 - 220, 120, 440, 280, ACID, 0x26C6DA);
            gfx_alpha(0x80);

            ui_head_center(gh * 110 / GFX_H, st.title, TEXT);
            ui_center(&gfx_font_ui, margin, gh * 162 / GFX_H, gw - margin * 2, st.artist, ACID);

            int bar_w = compact ? 26 : 46;
            int gap = compact ? 8 : 14;
            int total_w = 16 * bar_w + 15 * gap;
            int sx = (gw - total_w) / 2;
            int base_y = gh - (compact ? 120 : 180);
            int max_bh = compact ? 160 : 260;
            for (int b = 0; b < 16; b++) {
                int bh = (int)(st.spectrum[b] * (float)max_bh);
                if (bh < 8) bh = 8;
                int bx = sx + b * (bar_w + gap);
                gfx_rrect(bx, base_y - bh, bar_w, bh, 6, 0x26C6DA, ACID);
            }
        }

        if (st.error_msg[0]) ui_center(&gfx_font_ui, margin, gh / 2, gw - margin * 2, st.error_msg, 0xFF6B6B);

        if (s_osd_timer > 0.0f || st.paused) {
            gfx_alpha(0x70);
            gfx_rrect(margin, gh - 96, gw - margin * 2, 72, 12, PANEL, BG);
            gfx_alpha(0x80);
            ui_text(&gfx_font_ui, margin + 24, gh - 84, gw - margin * 2 - 48, st.title, TEXT);

            char t_el[16], t_tot[16], tline[48];
            fmt_time(t_el, sizeof(t_el), st.elapsed_sec);
            fmt_time(t_tot, sizeof(t_tot), st.total_sec);
            snprintf(tline, sizeof(tline), "%s / %s  %s", t_el, t_tot, st.paused ? "[PAUSADO]" : st.buffering ? "[CARREGANDO]" : "[TOCANDO]");
            gfx_text(&gfx_font_mono, margin + 24, gh - 54, tline, ACID);

            int bar_x = margin + 276, bar_y = gh - 48, bar_w = gw - margin * 2 - 300;
            if (bar_w > 60) {
                gfx_rrect(bar_x, bar_y, bar_w, 8, 4, EDGE, EDGE);
                if (st.total_sec > 0) {
                    int fill = (st.elapsed_sec * bar_w) / st.total_sec;
                    if (fill > bar_w) fill = bar_w;
                    if (fill > 0) gfx_rrect(bar_x, bar_y, fill, 8, 4, ACID, 0x26C6DA);
                }
            }
        }
        return;
    }

    theme_draw_bg();

    /* Header */
    splash_mark(compact ? (float)(margin + 16) : 82.0f,
                compact ? 42.0f : 56.0f,
                compact ? 16.0f : 24.0f);
    gfx_text(&gfx_font_title, compact ? (margin + 42) : 118, compact ? ui_title_y() : 28, compact ? "HMS Media" : "HMS  Hub Media System", TEXT);
    if (!compact) {
        gfx_text(&gfx_font_mono, 118, 70, "MP3  •  OGG  •  WAV  •  AVI  •  MPEG  •  M3U", TEXT2);
    }

    /* Seletor de dispositivos (L1 / R1) no topo direito */
    int bw_dev = compact ? 44 : 62;
    int dev_n = 0;
    for (int i = 0; i < DEV_COUNT; i++) dev_n += dev_visible(i);
    int dev_tot_w = 36 + 8 + dev_n * (bw_dev + 6) + 36;
    int dx = gw - margin - dev_tot_w;
    int dy_dev = compact ? 48 : 36;
    gfx_rrect(dx, dy_dev, 36, 26, 6, PANEL, PANEL);
    gfx_text(&gfx_font_mono, dx + 8, ui_mid(&gfx_font_mono, dy_dev, 26), "L1", ACID);
    dx += 44;

    for (int i = 0; i < DEV_COUNT; i++) {
        if (!dev_visible(i)) continue;
        int act = (i == s_dev);
        if (act) {
            if (is_curved) theme_halo(dx, dy_dev, bw_dev, 26, ACID, 13);
            gfx_rrect(dx, dy_dev, bw_dev, 26, 13, ACID, ACID);
            gfx_text(&gfx_font_mono, dx + (bw_dev - gfx_text_width(&gfx_font_mono, s_dev_labels[i])) / 2,
                     ui_mid(&gfx_font_mono, dy_dev, 26), s_dev_labels[i], theme_accent_contrast_text());
        } else {
            gfx_rrect(dx, dy_dev, bw_dev, 26, 13, PANEL, PANEL);
            gfx_text(&gfx_font_mono, dx + (bw_dev - gfx_text_width(&gfx_font_mono, s_dev_labels[i])) / 2,
                     ui_mid(&gfx_font_mono, dy_dev, 26), s_dev_labels[i], TEXT2);
        }
        dx += bw_dev + 6;
    }
    gfx_rrect(dx, dy_dev, 36, 26, 6, PANEL, PANEL);
    gfx_text(&gfx_font_mono, dx + 8, ui_mid(&gfx_font_mono, dy_dev, 26), "R1", ACID);

    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* ─── Coluna Esquerda: Navegador de Midia ─── */
    int lx = margin, ly = header_h + (compact ? 8 : 14);
    int lw = compact ? ((gw - margin * 2 - 14) * 44 / 100) : 520;
    int lh = compact ? (footer_y - ly - 8) : 532;
    if (is_curved) {
        gfx_alpha(0x65);
        gfx_rrect(lx, ly, lw, lh, 12, PANEL, BG);
        gfx_alpha(0x80);
        gfx_rrect(lx, ly, lw, lh, 12, EDGE, EDGE);
        gfx_rrect(lx + 1, ly + 1, lw - 2, lh - 2, 11, PANEL, BG);
    } else {
        gfx_rect(lx, ly, lw, lh, PANEL);
        frame1(lx, ly, lw, lh, EDGE);
    }

    gfx_rrect(lx + 1, ly + 1, lw - 2, 34, 10, ROW, PANEL);
    ui_path(&gfx_font_mono, lx + 14, ui_mid(&gfx_font_mono, ly + 1, 34), lw - 28, s_cur_dir, ACID);

    if (s_entry_count == 0) {
        int smb_off = strncmp(s_cur_dir, "smb:", 4) == 0 && !smb_manager_is_connected();
        int n = ui_text_wrap(&gfx_font_ui, lx + 24, ly + 72, lw - 48, 24, 4,
                             smb_off ? smb_manager_get_status_str()
                             : (s_dev == DEV_MX4 && mx4sio_get_unit() < 0) ? mx4sio_status_text()
                             : s_no_access ? "Dispositivo nao encontrado."
                             : "Nenhum arquivo de midia encontrado.",
                             smb_off ? ACID : TEXT2);
        ui_text_wrap(&gfx_font_mono, lx + 24, ly + 78 + 24 * n, lw - 48, 20, 3,
                     smb_off ? "X: tentar de novo" : "Formatos: .mp3 .ogg .wav .avi .mpg .m3u  |  X: procurar de novo", LABEL);
    } else {
        int row_y0 = ly + 44;
        int row_h = HMS_ROW_H;
        int vis = visible_rows();
        int first = s_scroll;
        if (s_sel >= first + vis) first = s_sel - vis + 1; /* a resolucao mudou com a lista rolada */
        ui_list_bar(lx + lw - 8, row_y0, vis * row_h - 4, s_entry_count, vis, first);
        for (int v = 0; v < vis && (first + v) < s_entry_count; v++) {
            int idx = first + v;
            HmsBrowserItem *it = &s_entries[idx];
            int ry = row_y0 + v * row_h;
            int sel = (idx == s_sel);

            if (sel) {
                if (is_curved) {
                    theme_halo(lx + 10, ry, lw - 20, row_h - 4, ACID, 8);
                    gfx_rrect(lx + 10, ry, lw - 20, row_h - 4, 8, ROW, PANEL);
                    gfx_rrect(lx + 10, ry, 4, row_h - 4, 2, ACID, ACID);
                } else {
                    gfx_rect(lx + 10, ry, lw - 20, row_h - 4, ROW);
                    gfx_rect(lx + 10, ry, 3, row_h - 4, ACID);
                }
            }

            const char *tag = fmt_tag(it->fmt, it->is_dir, it->is_playlist);
            unsigned tcol = fmt_color(it->fmt, it->is_dir, it->is_playlist);
            gfx_rrect(lx + 20, ry + 7, 42, 20, 5, BG, BG);
            gfx_text(&gfx_font_mono, lx + 27, ui_mid(&gfx_font_mono, ry + 7, 20), tag, tcol);

            ui_text(&gfx_font_ui, lx + 72, ry + 7, lw - 88, it->name, sel ? TEXT : TEXT2);
        }
    }

    /* ─── Coluna Direita: Tocando Agora + Espectro / Video ─── */
    int rx = compact ? (lx + lw + 14) : 596, ry = ly;
    int rw = compact ? (gw - margin - rx) : 628, rh = lh;
    if (is_curved) {
        gfx_alpha(0x65);
        gfx_rrect(rx, ry, rw, rh, 12, PANEL, BG);
        gfx_alpha(0x80);
        gfx_rrect(rx, ry, rw, rh, 12, EDGE, EDGE);
        gfx_rrect(rx + 1, ry + 1, rw - 2, rh - 2, 11, PANEL, BG);
    } else {
        gfx_rect(rx, ry, rw, rh, PANEL);
        frame1(rx, ry, rw, rh, EDGE);
    }

    gfx_rrect(rx + 1, ry + 1, rw - 2, 34, 10, ROW, PANEL);
    gfx_icon(UI_PLAY_18, rx + 14, ry + 9, ACID);
    const char *panel_title = "Pronto para Reproduzir";
    if (rw < 400) { /* 480i: ao lado fica o modo de repeticao */
        panel_title = !st.active ? "Pronto" : st.error_msg[0] ? "Parado" : st.paused ? "Pausado" : st.buffering ? "Carregando" : "Tocando";
    } else if (st.active) {
        if (st.is_video) panel_title = st.paused ? "Player de Video (Pausado)" : st.buffering ? "Player de Video (Carregando)" : "Player de Video";
        else             panel_title = st.paused ? "Player de Audio (Pausado)" : "Player de Audio";
    }
    ui_text(&gfx_font_ui, rx + 40, ry + 8, rw - 152, panel_title, TEXT);

    const char *rep_str = (s_repeat == HMS_REPEAT_ONE) ? "REP: 1" : (s_repeat == HMS_REPEAT_ALL ? "REP: ALL" : "REP: OFF");
    gfx_rrect(rx + rw - 104, ry + 6, 88, 22, 11, BG, BG);
    gfx_text(&gfx_font_mono, rx + rw - 92, ui_mid(&gfx_font_mono, ry + 6, 22), rep_str, ACID);

    if (st.active && st.is_video) {
        /* Modo Player de Video */
        int vh = compact ? (rh - 168) : 316; /* sobra lugar para titulo, formato e progresso embaixo */
        if (vh < 120) vh = 120;
        gfx_rrect(rx + 16, ry + 46, rw - 32, vh, 8, 0x040508, 0x040508);
        frame1(rx + 16, ry + 46, rw - 32, vh, EDGE);
        hms_engine_draw_video(rx + 20, ry + 50, rw - 40, vh - 8);

        if (st.error_msg[0]) {
            ui_center(&gfx_font_mono, rx + 24, ry + 46 + vh / 2, rw - 48, st.error_msg, 0xFF6B6B);
        } else if (st.paused) {
            gfx_alpha(0x68);
            gfx_rrect(rx + rw / 2 - 70, ry + 46 + vh / 2 - 17, 140, 34, 10, BG, BG);
            gfx_alpha(0x80);
            int pw = gfx_text_width(&gfx_font_ui, "PAUSADO");
            gfx_text(&gfx_font_ui, rx + (rw - pw) / 2, ry + 46 + vh / 2 - 9, "PAUSADO", ACID);
        }

        int vty = ry + 46 + vh + 6;
        ui_text(&gfx_font_ui, rx + 20, vty + 2, rw - 40, st.title, TEXT);
        char vinfo[96];
        snprintf(vinfo, sizeof(vinfo), "%s  %dx%d  |  START: Tela Cheia",
                 st.format == HMS_FMT_AVI ? "AVI (MPEG4/XviD)" : "MPEG Video", st.video_w, st.video_h);
        ui_text(&gfx_font_mono, rx + 20, vty + 26, rw - 40, vinfo, ACID);
    } else {
        /* Card de Album / Metadados */
        if (!compact) {
            gfx_alpha(0x30);
            gfx_glow(rx + 24, ry + 48, 128, 128, ACID, 0x26C6DA);
            gfx_alpha(0x80);
            gfx_rrect(rx + 24, ry + 52, 116, 116, 14, ROW, BG);
            gfx_icon_scaled(UI_CAROUSEL_18, rx + 50, ry + 78, 64, 64, ACID, 0x26C6DA);
        }

        int tx_meta = compact ? (rx + 18) : (rx + 158);
        int mw = rx + rw - 16 - tx_meta;
        ui_text(&gfx_font_ui, tx_meta, ry + (compact ? 48 : 56), mw, st.active ? st.title : "Selecione uma faixa ou video", TEXT);
        ui_text(&gfx_font_ui, tx_meta, ry + (compact ? 74 : 86), mw, st.active ? st.artist : "Navegue pelo painel esquerdo", ACID);
        if (!compact) {
            ui_text(&gfx_font_mono, tx_meta, ry + 116, mw, st.active ? st.album : "USB  •  MX4SIO  •  MMCE  •  MC  •  HDD  •  Rede", TEXT2);
        }

        if (st.active && st.sample_rate > 0) {
            char tech[96];
            snprintf(tech, sizeof(tech), "%d Hz  •  %s  •  %d kbps",
                     st.sample_rate, st.channels >= 2 ? "Stereo" : "Mono", st.bitrate_kbps);
            ui_text(&gfx_font_mono, tx_meta, ry + (compact ? 102 : 144), mw, tech, LABEL);
        }

        /* Espectro de Audio 16 Bandas em Tempo Real */
        int sx = rx + 18, sy = ry + (compact ? 132 : 190), sw = rw - 36, sh = compact ? (rh - 208) : 190;
        if (sh > 48) {
            gfx_rrect(sx, sy, sw, sh, 10, BG, BG);
            int bar_w = compact ? 12 : 24;
            int gap = (sw - 24 - 16 * bar_w) / 15;
            if (gap < 2) gap = 2;
            int bx0 = sx + 12;
            int base_y = sy + sh - 12;
            for (int b = 0; b < 16; b++) {
                float v = st.active ? st.spectrum[b] : 0.04f;
                int bh = (int)(v * (float)(sh - 28));
                if (bh < 6) bh = 6;
                int bx = bx0 + b * (bar_w + gap);
                gfx_rrect(bx, base_y - bh, bar_w, bh, 4, 0x26C6DA, ACID);
            }
        }
    }

    /* Barra de Progresso e Controles */
    char t_el[16], t_tot[16];
    fmt_time(t_el, sizeof(t_el), st.elapsed_sec);
    fmt_time(t_tot, sizeof(t_tot), st.total_sec);

    int py = compact ? (ry + rh - 64) : (ry + 422);
    gfx_text(&gfx_font_mono, rx + 20, py, t_el, TEXT);
    int tw = gfx_text_width(&gfx_font_mono, t_tot);
    gfx_text(&gfx_font_mono, rx + rw - 20 - tw, py, t_tot, TEXT);

    int pb_x = rx + 80, pb_w = rw - 160;
    if (pb_w > 40) {
        gfx_rrect(pb_x, py + 4, pb_w, 8, 4, EDGE, EDGE);
        if (st.total_sec > 0) {
            int fill = (st.elapsed_sec * pb_w) / st.total_sec;
            if (fill > pb_w) fill = pb_w;
            if (fill > 0) gfx_rrect(pb_x, py + 4, fill, 8, 4, ACID, 0x26C6DA);
        }
    }

    char pl_info[160];
    int info_y = compact ? (ry + rh - 30) : (ry + 462);
    if (st.error_msg[0]) {
        snprintf(pl_info, sizeof(pl_info), "Erro: %.127s", st.error_msg);
        ui_text(&gfx_font_mono, rx + 20, info_y, rw - 40, pl_info, 0xFF5252);
    } else {
        snprintf(pl_info, sizeof(pl_info), "Faixa %d / %d  •  Vol %d%%%s",
                 s_pl_idx >= 0 ? s_pl_idx + 1 : 0, s_pl_count, st.volume, rw < 400 ? "" : "  •  START: Tela Cheia");
        ui_text(&gfx_font_mono, rx + 20, info_y, rw - 40, pl_info, LABEL);
    }

    /* Rodape padrao NULD */
    char cnt_buf[32];
    snprintf(cnt_buf, sizeof(cnt_buf), "%02d / %02d", s_entry_count > 0 ? s_sel + 1 : 0, s_entry_count);
    gfx_text(&gfx_font_mono, margin, compact ? (gh - 30) : 663, cnt_buf, LABEL);

    int hrx = gw - margin;
    if (gw >= 900) {
        hrx = hint_btn(hrx, -1, "SELECT", "Repeat");
        hrx = hint_btn(hrx, -1, "</>", "Seek");
        hrx = hint_btn(hrx, -1, "L2/R2", "Faixa");
    }
    hrx = hint_btn(hrx, -1, "L1/R1", "Disp.");
    hrx = hint_btn(hrx, UI_CIRCLE_14, NULL, "Voltar");
    hrx = hint_btn(hrx, UI_SQUARE_14, NULL, "Pausar");
    hint_btn(hrx, UI_CROSS_14, NULL, "Tocar");
}
