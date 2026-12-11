#include "ui_text.h"
#include "gfx/theme.h"
#include "util/i18n.h"

#include <stdio.h>
#include <string.h>

int ui_compact(void)
{
    return gfx_w() < 1000 || gfx_h() < 600;
}

int ui_title_y(void)
{
    int y = 46 - gfx_text_height(&gfx_font_title); /* a letra de 38 pontos do 1080i precisa comecar mais alto */
    return y < 12 ? y : 12;
}

int ui_tag_y(void)
{
    return ui_compact() ? 50 : 86;
}

/* volta ate o comeco da letra (UTF-8) que contem o byte i */
static int letter_start(const char *s, int i)
{
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
    return i;
}

void ui_fit(const gfx_font *f, const char *s, int max_w, char *out, int n)
{
    if (!s) s = "";
    int len = strlen(s);
    if (len < n && gfx_text_fit(f, s, max_w) >= len) {
        memcpy(out, s, len + 1);
        return;
    }
    int k = gfx_text_fit(f, s, max_w - gfx_text_width(f, "..."));
    if (k > n - 4) k = letter_start(s, n - 4);
    while (k > 0 && s[k - 1] == ' ') k--;
    memcpy(out, s, k);
    strcpy(out + k, "...");
}

int ui_text(const gfx_font *f, int x, int y, int max_w, const char *s, unsigned rgb)
{
    char buf[192];
    ui_fit(f, s, max_w, buf, sizeof(buf));
    gfx_text(f, x, y, buf, rgb);
    return gfx_text_width(f, buf);
}

void ui_center(const gfx_font *f, int x, int y, int w, const char *s, unsigned rgb)
{
    char buf[192];
    if (gfx_text_width(f, s) > w && f != &gfx_font_mono) {
        y += (gfx_text_height(f) - gfx_text_height(&gfx_font_mono)) / 2;
        f = &gfx_font_mono;
    }
    ui_fit(f, s, w, buf, sizeof(buf));
    gfx_text(f, x + (w - gfx_text_width(f, buf)) / 2, y, buf, rgb);
}

int ui_head(int x, int y, int max_w, const char *s, unsigned rgb)
{
    int w = gfx_text_width(&gfx_font_title, s);
    if (w <= max_w) {
        gfx_text(&gfx_font_title, x, y, s, rgb);
        return w;
    }
    y += (gfx_text_height(&gfx_font_title) - gfx_text_height(&gfx_font_ui)) / 2;
    return ui_text(&gfx_font_ui, x, y, max_w, s, rgb);
}

void ui_bar_head(int x, int y, int h, int max_w, const char *s, unsigned rgb)
{
    const gfx_font *f = (gfx_text_width(&gfx_font_title, s) <= max_w) ? &gfx_font_title : &gfx_font_ui;
    ui_text(f, x, ui_mid(f, y, h), max_w, s, rgb);
}

void ui_head_center(int y, const char *s, unsigned rgb)
{
    int gw = gfx_w(), w = gfx_text_width(&gfx_font_title, s);
    if (w <= gw - 40) {
        gfx_text(&gfx_font_title, (gw - w) / 2, y, s, rgb);
        return;
    }
    y += (gfx_text_height(&gfx_font_title) - gfx_text_height(&gfx_font_ui)) / 2;
    ui_center(&gfx_font_ui, 20, y, gw - 40, s, rgb);
}

void ui_sly_emblem(int x0, int x1, int y)
{
    static const char s[] = "SLY COOPER - MASTER THIEF EDITION";
    int w = gfx_text_width(&gfx_font_mono, s);
    int x = (x0 + x1 - w) / 2, ly = y + gfx_text_mid(&gfx_font_mono) - 1;
    if (x - 30 < x0)
        return;
    gfx_rect(x - 18, ly, 10, 2, 0xFFCC00);
    gfx_rect(x + w + 8, ly, 10, 2, 0xFFCC00);
    gfx_text(&gfx_font_mono, x, y, s, 0xFFCC00);
}

int ui_mid(const gfx_font *f, int y, int h)
{
    return y + h / 2 - gfx_text_mid(f);
}

static void frame(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x, y, w, 1, rgb);
    gfx_rect(x, y + h - 1, w, 1, rgb);
    gfx_rect(x, y, 1, h, rgb);
    gfx_rect(x + w - 1, y, 1, h, rgb);
}

static void tab_key(int x, int y, int w, const char *s, int on)
{
    unsigned border = on ? LABEL : EDGE;
    if (theme_is_curved()) {
        gfx_rrect(x, y, w, 26, 6, border, border);
        gfx_rrect(x + 1, y + 1, w - 2, 24, 5, PANEL, PANEL);
    } else {
        frame(x, y, w, 26, border);
    }
    gfx_text(&gfx_font_mono, x + (ui_compact() ? 4 : 6), y + 5, s, on ? ACID : DIM);
}

void ui_tabs(int x, int y, int x1, const char *const *keys, int count, int active, int glow)
{
    int compact = ui_compact(), curved = theme_is_curved();
    int gap = compact ? 4 : 8, pad = compact ? 12 : 20;
    int key_w = gfx_text_width(&gfx_font_mono, "L1") + (compact ? 8 : 12);
    int tabs_w = 0, mid = 0; /* largura da fila e meio da aba ativa */

    for (int t = 0; t < count; t++) {
        int tw = gfx_text_width(&gfx_font_ui, i18n(keys[t])) + pad;
        if (t == active) mid = tabs_w + tw / 2;
        tabs_w += tw + gap;
    }

    tab_key(x, y, key_w, "L1", active > 0);
    x += key_w + gap;

    int r1_x = x + tabs_w, cut = r1_x + key_w > x1;
    if (cut) {
        r1_x = x1 - key_w;
        int room = r1_x - gap - x, most = tabs_w - gap - room;
        int shift = mid - room / 2;
        shift = shift < 0 ? 0 : shift > most ? most : shift;
        gfx_scissor(x, y - 14, r1_x - gap - 1, y + 40);
        x -= shift;
    }

    for (int t = 0; t < count; t++) {
        const char *name = i18n(keys[t]);
        int tw = gfx_text_width(&gfx_font_ui, name) + pad;
        if (t == active) {
            if (curved) {
                if (glow) theme_halo(x, y, tw, 26, ACID, 13);
                gfx_rrect(x, y, tw, 26, 13, ACID, ACID);
            } else {
                gfx_rect(x, y, tw, 26, ACID);
            }
        } else if (curved) {
            gfx_rrect(x, y, tw, 26, 13, EDGE, EDGE);
            gfx_rrect(x + 1, y + 1, tw - 2, 24, 12, PANEL, PANEL);
        } else {
            gfx_rect(x, y, tw, 26, PANEL);
            frame(x, y, tw, 26, EDGE);
        }
        gfx_text(&gfx_font_ui, x + pad / 2, y + 4, name, t == active ? theme_accent_contrast_text() : TEXT2);
        x += tw + gap;
    }

    if (cut) gfx_scissor(0, 0, gfx_w() - 1, gfx_h() - 1);
    tab_key(r1_x, y, key_w, "R1", active < count - 1);
}

void ui_list_bar(int x, int y, int h, int total, int vis, int top)
{
    if (total <= vis) return;
    gfx_rect(x, y, 4, h, EDGE);
    gfx_rect(x + 1, y + 1, 2, h - 2, BG);
    int th = h * vis / total;
    if (th < 16) th = 16;
    gfx_rect(x, y + (h - th) * top / (total - vis), 4, th, ACID);
}

/* draw = 0 so conta as linhas */
static int wrap(const gfx_font *f, int x, int y, int max_w, int line_h, int max_lines, const char *s, unsigned rgb, int draw)
{
    char buf[192];
    int lines = 0;
    while (s && lines < max_lines) {
        while (*s == ' ') s++;
        if (!*s) break;
        int len = strlen(s), k = gfx_text_fit(f, s, max_w);
        if (k > (int)sizeof(buf) - 1) k = letter_start(s, sizeof(buf) - 1);
        if (k < len && s[k] != '\n') {
            if (lines == max_lines - 1) { /* ultima linha e ainda sobra texto */
                if (draw) ui_text(f, x, y + lines * line_h, max_w, s, rgb);
                return lines + 1;
            }
            int b = k;
            while (b > 0 && s[b] != ' ') b--;
            if (b > 0) k = b; /* palavra maior que a linha: corta nela mesma */
            if (k == 0) break;
        }
        memcpy(buf, s, k);
        buf[k] = '\0';
        if (draw) gfx_text(f, x, y + lines * line_h, buf, rgb);
        lines++;
        s += k;
        if (*s == '\n') s++;
    }
    return lines;
}

int ui_text_wrap(const gfx_font *f, int x, int y, int max_w, int line_h, int max_lines, const char *s, unsigned rgb)
{
    return wrap(f, x, y, max_w, line_h, max_lines, s, rgb, 1);
}

static int block(int x, int y, int max_w, int max_h, const char *s, unsigned rgb, int mid)
{
    const gfx_font *f = &gfx_font_ui;
    int line_h = 22;
    if (wrap(f, x, y, max_w, line_h, 64, s, rgb, 0) * line_h > max_h) {
        f = &gfx_font_mono;
        line_h = 17;
    }
    if (mid)
        y += (max_h - line_h * wrap(f, x, y, max_w, line_h, max_h / line_h, s, rgb, 0)) / 2;
    return line_h * wrap(f, x, y, max_w, line_h, max_h / line_h, s, rgb, 1);
}

int ui_text_block(int x, int y, int max_w, int max_h, const char *s, unsigned rgb)
{
    return block(x, y, max_w, max_h, s, rgb, 0);
}

int ui_text_block_mid(int x, int y, int max_w, int max_h, const char *s, unsigned rgb)
{
    return block(x, y, max_w, max_h, s, rgb, 1);
}

void ui_path(const gfx_font *f, int x, int y, int max_w, const char *s, unsigned rgb)
{
    char buf[192];
    if (gfx_text_width(f, s) > max_w) {
        do {
            s++;
            while (((unsigned char)*s & 0xC0) == 0x80) s++; /* nao corta uma letra acentuada no meio */
            snprintf(buf, sizeof(buf), "...%s", s);
        } while (*s && gfx_text_width(f, buf) > max_w);
        s = buf;
    }
    gfx_text(f, x, y, s, rgb);
}
