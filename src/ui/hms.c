#include "ui/hms.h"
#include "ui/screens.h"
#include "media/hms_engine.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/ui_data.h"
#include "input/pad.h"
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
#define HMS_VISIBLE_ROWS  12

typedef struct {
    char      name[128];
    char      full_path[512];
    int       is_dir;
    HmsFormat fmt;
    int       is_playlist;
} HmsBrowserItem;

static const char *s_devices[] = {
    "mass:/",
    "mc0:/",
    "mc1:/",
    "pfs0:/",
    "smb:/"
};
static const char *s_dev_labels[] = {
    "USB",
    "MC0",
    "MC1",
    "HDD",
    "REDE"
};
#define HMS_DEV_COUNT 5

static int  s_dev_idx = 0;
static char s_cur_dir[512] = "mass:/";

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
    int y = 658;
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;

    if (key_icon >= 0) {
        float rx[34], ry_arr[34];
        float cx = (float)(x - 13), cy = (float)(y + 13);
        for (int i = 0; i < 34; i++) {
            rx[i]     = cx + s_circ_dx[i];
            ry_arr[i] = cy + s_circ_dy[i];
        }
        unsigned icon_col = ACID;
        unsigned ring_col = LABEL;
        if (theme_is_sly_cooper()) {
            ring_col = 0x00A2FF;
            if (key_icon == UI_CROSS_14) icon_col = 0x38BDF8;
            else if (key_icon == UI_CIRCLE_14) icon_col = 0xF87171;
            else if (key_icon == UI_TRIANGLE_14) icon_col = 0x4ADE80;
            else if (key_icon == UI_SQUARE_14) icon_col = 0xC084FC;
        }
        gfx_stroke(rx, ry_arr, 34, 1.2f, ring_col);
        gfx_icon(key_icon, (int)cx - 7, (int)cy - 7, icon_col);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, theme_is_sly_cooper() ? 0x00A2FF : LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 24;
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

static void scan_dir(const char *path) {
    snprintf(s_cur_dir, sizeof(s_cur_dir), "%s", path);
    s_entry_count = 0;
    s_sel = 0;
    s_scroll = 0;
    s_smb_wait_refresh = 0;

    if (strncmp(s_cur_dir, "smb:", 4) == 0) {
        net_manager_ensure_started();
        if (smb_manager_get_state() == SMB_STATE_OFF) {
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

    DIR *d = opendir(s_cur_dir);
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && s_entry_count < HMS_MAX_ENTRIES) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        char full[512];
        join_path(full, sizeof(full), s_cur_dir, ent->d_name);

        int is_dir = 0;
        if (ent->d_type == DT_DIR) {
            is_dir = 1;
        } else if (ent->d_type == DT_UNKNOWN) {
            DIR *sub = opendir(full);
            if (sub) {
                is_dir = 1;
                closedir(sub);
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
    closedir(d);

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
    FILE *fp = fopen(m3u_path, "r");
    if (!fp) return;

    char base_dir[512];
    snprintf(base_dir, sizeof(base_dir), "%s", m3u_path);
    char *slash = strrchr(base_dir, '/');
    if (slash) *(slash + 1) = '\0';

    s_pl_count = 0;
    s_pl_idx = -1;

    char line[512];
    while (fgets(line, sizeof(line), fp) && s_pl_count < HMS_MAX_PLAYLIST) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ')) {
            line[--len] = '\0';
        }
        if (len == 0 || line[0] == '#') continue;

        if (strchr(line, ':') != NULL) {
            snprintf(s_playlist[s_pl_count], sizeof(s_playlist[s_pl_count]), "%s", line);
        } else {
            join_path(s_playlist[s_pl_count], sizeof(s_playlist[s_pl_count]), base_dir, line);
        }
        if (hms_is_media_file(s_playlist[s_pl_count])) {
            s_pl_count++;
        }
    }
    fclose(fp);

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
        scan_dir(s_devices[s_dev_idx]);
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
        s_dev_idx = (s_dev_idx - 1 + HMS_DEV_COUNT) % HMS_DEV_COUNT;
        scan_dir(s_devices[s_dev_idx]);
        sound_play(SFX_MOVE, 70);
        return;
    }
    if (pad_pressed(PAD_R1)) {
        s_dev_idx = (s_dev_idx + 1) % HMS_DEV_COUNT;
        scan_dir(s_devices[s_dev_idx]);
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
            if (s_sel >= s_scroll + HMS_VISIBLE_ROWS) s_scroll = s_sel - HMS_VISIBLE_ROWS + 1;
            sound_play(SFX_MOVE, 65);
        }
    } else if (go_dn) {
        if (s_entry_count > 0) {
            s_sel = (s_sel + 1) % s_entry_count;
            if (s_sel < s_scroll) s_scroll = s_sel;
            if (s_sel >= s_scroll + HMS_VISIBLE_ROWS) s_scroll = s_sel - HMS_VISIBLE_ROWS + 1;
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
                sound_play(SFX_CONFIRM, 85);
                build_playlist_from_dir(it->full_path);
                s_eof_handled = 0;
                hms_engine_play(it->full_path);
            }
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

    /* Modo Tela Cheia (Video ou Visualizador) */
    if (s_fullscreen && st.active) {
        gfx_rect(0, 0, GFX_W, GFX_H, 0x040508);
        if (st.is_video) {
            hms_engine_draw_video(0, 0, GFX_W, GFX_H);
        } else {
            /* Visualizador Tela Cheia para Audio */
            gfx_alpha(0x35);
            gfx_glow(GFX_W / 2 - 220, 120, 440, 280, ACID, 0x26C6DA);
            gfx_alpha(0x80);

            int tw = gfx_text_width(&gfx_font_title, st.title);
            gfx_text(&gfx_font_title, (GFX_W - tw) / 2, 110, st.title, TEXT);
            int aw = gfx_text_width(&gfx_font_ui, st.artist);
            gfx_text(&gfx_font_ui, (GFX_W - aw) / 2, 162, st.artist, ACID);

            int bar_w = 46;
            int gap = 14;
            int total_w = 16 * bar_w + 15 * gap;
            int sx = (GFX_W - total_w) / 2;
            int base_y = 540;
            for (int b = 0; b < 16; b++) {
                int bh = (int)(st.spectrum[b] * 260.0f);
                if (bh < 8) bh = 8;
                int bx = sx + b * (bar_w + gap);
                gfx_rrect(bx, base_y - bh, bar_w, bh, 6, 0x26C6DA, ACID);
            }
        }

        if (s_osd_timer > 0.0f || st.paused) {
            gfx_alpha(0x70);
            gfx_rrect(64, GFX_H - 96, GFX_W - 128, 72, 12, PANEL, BG);
            gfx_alpha(0x80);
            gfx_text(&gfx_font_ui, 88, GFX_H - 84, st.title, TEXT);

            char t_el[16], t_tot[16], tline[48];
            fmt_time(t_el, sizeof(t_el), st.elapsed_sec);
            fmt_time(t_tot, sizeof(t_tot), st.total_sec);
            snprintf(tline, sizeof(tline), "%s / %s  %s", t_el, t_tot, st.paused ? "[PAUSADO]" : "[TOCANDO]");
            gfx_text(&gfx_font_mono, 88, GFX_H - 54, tline, ACID);

            int bar_x = 340, bar_y = GFX_H - 48, bar_w = GFX_W - 430;
            gfx_rrect(bar_x, bar_y, bar_w, 8, 4, EDGE, EDGE);
            if (st.total_sec > 0) {
                int fill = (st.elapsed_sec * bar_w) / st.total_sec;
                if (fill > bar_w) fill = bar_w;
                if (fill > 0) gfx_rrect(bar_x, bar_y, fill, 8, 4, ACID, 0x26C6DA);
            }
        }
        return;
    }

    theme_draw_bg();

    /* Header */
    splash_mark(82.0f, 56.0f, 24.0f);
    gfx_text(&gfx_font_title, 118, 28, "HMS  Hub Media System", TEXT);
    gfx_text(&gfx_font_mono, 118, 70, "MP3  •  OGG  •  WAV  •  AVI  •  MPEG  •  M3U", TEXT2);

    /* Seletor de dispositivos (L1 / R1) no topo direito */
    int dx = 760;
    gfx_rrect(dx, 36, 36, 26, 6, PANEL, PANEL);
    gfx_text(&gfx_font_mono, dx + 8, 41, "L1", ACID);
    dx += 44;

    for (int i = 0; i < HMS_DEV_COUNT; i++) {
        int bw = 62;
        int act = (i == s_dev_idx);
        if (act) {
            if (is_curved) theme_halo(dx, 36, bw, 26, ACID, 13);
            gfx_rrect(dx, 36, bw, 26, 13, ACID, ACID);
            gfx_text(&gfx_font_mono, dx + (bw - gfx_text_width(&gfx_font_mono, s_dev_labels[i])) / 2,
                     41, s_dev_labels[i], theme_accent_contrast_text());
        } else {
            gfx_rrect(dx, 36, bw, 26, 13, PANEL, PANEL);
            gfx_text(&gfx_font_mono, dx + (bw - gfx_text_width(&gfx_font_mono, s_dev_labels[i])) / 2,
                     41, s_dev_labels[i], TEXT2);
        }
        dx += bw + 6;
    }
    gfx_rrect(dx, 36, 36, 26, 6, PANEL, PANEL);
    gfx_text(&gfx_font_mono, dx + 8, 41, "R1", ACID);

    gfx_rect(56, 100, GFX_W - 112, 1, EDGE);

    /* ─── Coluna Esquerda: Navegador de Midia ─── */
    int lx = 56, ly = 114, lw = 520, lh = 532;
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
    gfx_scissor(lx + 12, ly, lx + lw - 12, ly + 36);
    gfx_text(&gfx_font_mono, lx + 14, ly + 10, s_cur_dir, ACID);
    gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);

    if (s_entry_count == 0) {
        if (strncmp(s_cur_dir, "smb:", 4) == 0 && !smb_manager_is_connected()) {
            gfx_text(&gfx_font_ui, lx + 24, ly + 72, smb_manager_get_status_str(), ACID);
            gfx_text(&gfx_font_mono, lx + 24, ly + 102, "Aguardando conexao SMB2/SMB3...", LABEL);
        } else {
            gfx_text(&gfx_font_ui, lx + 24, ly + 72, "Nenhum arquivo de midia encontrado.", TEXT2);
            gfx_text(&gfx_font_mono, lx + 24, ly + 102, "Formatos: .mp3 .ogg .wav .mpg .mpeg .m3u", LABEL);
        }
    } else {
        int row_y0 = ly + 44;
        int row_h = 38;
        for (int v = 0; v < HMS_VISIBLE_ROWS && (s_scroll + v) < s_entry_count; v++) {
            int idx = s_scroll + v;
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
            gfx_text(&gfx_font_mono, lx + 27, ry + 10, tag, tcol);

            gfx_scissor(lx + 72, ry, lx + lw - 16, ry + row_h);
            gfx_text(&gfx_font_ui, lx + 72, ry + 7, it->name, sel ? TEXT : TEXT2);
            gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);
        }
    }

    /* ─── Coluna Direita: Tocando Agora + Espectro / Video ─── */
    int rx = 596, ry = 114, rw = 628, rh = 532;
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
    if (st.active) {
        if (st.is_video) panel_title = st.paused ? "Player de Video (Pausado)" : "Player de Video";
        else             panel_title = st.paused ? "Player de Audio (Pausado)" : "Player de Audio";
    }
    gfx_text(&gfx_font_ui, rx + 40, ry + 8, panel_title, TEXT);

    const char *rep_str = (s_repeat == HMS_REPEAT_ONE) ? "REP: 1" : (s_repeat == HMS_REPEAT_ALL ? "REP: ALL" : "REP: OFF");
    gfx_rrect(rx + rw - 104, ry + 6, 88, 22, 11, BG, BG);
    gfx_text(&gfx_font_mono, rx + rw - 92, ry + 10, rep_str, ACID);

    if (st.active && st.is_video) {
        /* Modo Player de Video */
        gfx_rrect(rx + 16, ry + 46, rw - 32, 316, 8, 0x040508, 0x040508);
        frame1(rx + 16, ry + 46, rw - 32, 316, EDGE);
        hms_engine_draw_video(rx + 20, ry + 50, rw - 40, 308);

        if (st.paused) {
            gfx_alpha(0x68);
            gfx_rrect(rx + rw / 2 - 70, ry + 188, 140, 34, 10, BG, BG);
            gfx_alpha(0x80);
            int pw = gfx_text_width(&gfx_font_ui, "PAUSADO");
            gfx_text(&gfx_font_ui, rx + (rw - pw) / 2, ry + 196, "PAUSADO", ACID);
        }

        gfx_scissor(rx + 20, ry + 368, rx + rw - 20, ry + 418);
        gfx_text(&gfx_font_ui, rx + 20, ry + 370, st.title, TEXT);
        char vinfo[96];
        snprintf(vinfo, sizeof(vinfo), "%s  %dx%d  |  START: Tela Cheia",
                 st.format == HMS_FMT_AVI ? "AVI (MPEG4/XviD)" : "MPEG Video", st.video_w, st.video_h);
        gfx_text(&gfx_font_mono, rx + 20, ry + 396, vinfo, ACID);
        gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);
    } else {
        /* Card de Album / Metadados */
        gfx_alpha(0x30);
        gfx_glow(rx + 24, ry + 48, 128, 128, ACID, 0x26C6DA);
        gfx_alpha(0x80);
        gfx_rrect(rx + 24, ry + 52, 116, 116, 14, ROW, BG);
        gfx_icon_scaled(UI_CAROUSEL_18, rx + 50, ry + 78, 64, 64, ACID, 0x26C6DA);

        gfx_scissor(rx + 158, ry + 50, rx + rw - 20, ry + 185);
        gfx_text(&gfx_font_ui, rx + 158, ry + 56, st.active ? st.title : "Selecione uma faixa ou video", TEXT);
        gfx_text(&gfx_font_ui, rx + 158, ry + 86, st.active ? st.artist : "Navegue pelo painel esquerdo", ACID);
        gfx_text(&gfx_font_mono, rx + 158, ry + 116, st.active ? st.album : "USB (mass:/) / MC / HDD / HOST", TEXT2);

        if (st.active && st.sample_rate > 0) {
            char tech[96];
            snprintf(tech, sizeof(tech), "%d Hz  •  %s  •  %d kbps",
                     st.sample_rate, st.channels >= 2 ? "Stereo" : "Mono", st.bitrate_kbps);
            gfx_text(&gfx_font_mono, rx + 158, ry + 144, tech, LABEL);
        }
        gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);

        /* Espectro de Audio 16 Bandas em Tempo Real */
        int sx = rx + 24, sy = ry + 190, sw = rw - 48, sh = 190;
        gfx_rrect(sx, sy, sw, sh, 10, BG, BG);
        int bar_w = 24;
        int gap = (sw - 32 - 16 * bar_w) / 15;
        if (gap < 4) gap = 4;
        int bx0 = sx + 16;
        int base_y = sy + sh - 18;
        for (int b = 0; b < 16; b++) {
            float v = st.active ? st.spectrum[b] : 0.04f;
            int bh = (int)(v * (float)(sh - 40));
            if (bh < 6) bh = 6;
            int bx = bx0 + b * (bar_w + gap);
            gfx_rrect(bx, base_y - bh, bar_w, bh, 4, 0x26C6DA, ACID);
        }
    }

    /* Barra de Progresso e Controles */
    char t_el[16], t_tot[16];
    fmt_time(t_el, sizeof(t_el), st.elapsed_sec);
    fmt_time(t_tot, sizeof(t_tot), st.total_sec);

    int py = ry + 422;
    gfx_text(&gfx_font_mono, rx + 24, py, t_el, TEXT);
    int tw = gfx_text_width(&gfx_font_mono, t_tot);
    gfx_text(&gfx_font_mono, rx + rw - 24 - tw, py, t_tot, TEXT);

    int pb_x = rx + 84, pb_w = rw - 168;
    gfx_rrect(pb_x, py + 4, pb_w, 8, 4, EDGE, EDGE);
    if (st.total_sec > 0) {
        int fill = (st.elapsed_sec * pb_w) / st.total_sec;
        if (fill > pb_w) fill = pb_w;
        if (fill > 0) gfx_rrect(pb_x, py + 4, fill, 8, 4, ACID, 0x26C6DA);
    }

    char pl_info[160];
    if (st.error_msg[0]) {
        snprintf(pl_info, sizeof(pl_info), "Erro: %.127s", st.error_msg);
        gfx_text(&gfx_font_mono, rx + 24, ry + 462, pl_info, 0xFF5252);
    } else {
        snprintf(pl_info, sizeof(pl_info), "Faixa %d / %d  •  Vol %d%%  •  START: Tela Cheia",
                 s_pl_idx >= 0 ? s_pl_idx + 1 : 0, s_pl_count, st.volume);
        gfx_text(&gfx_font_mono, rx + 24, ry + 462, pl_info, LABEL);
    }

    /* Rodape padrao NULD */
    char cnt_buf[32];
    snprintf(cnt_buf, sizeof(cnt_buf), "%02d / %02d", s_entry_count > 0 ? s_sel + 1 : 0, s_entry_count);
    gfx_text(&gfx_font_mono, 56, 663, cnt_buf, LABEL);

    int hrx = GFX_W - 56;
    hrx = hint_btn(hrx, -1, "SELECT", "Repeat");
    hrx = hint_btn(hrx, -1, "</>", "Seek");
    hrx = hint_btn(hrx, -1, "L2/R2", "Faixa");
    hrx = hint_btn(hrx, -1, "L1/R1", "Disp.");
    hrx = hint_btn(hrx, UI_CIRCLE_14, NULL, "Voltar");
    hrx = hint_btn(hrx, UI_SQUARE_14, NULL, "Pausar");
    hint_btn(hrx, UI_CROSS_14, NULL, "Tocar");
}
