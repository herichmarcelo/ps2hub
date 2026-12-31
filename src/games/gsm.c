#include "games/gsm.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char * const s_gsm_video_str[GSM_VIDEO_COUNT] = {
    NULL,
    "fp1",
    "fp2",
    "1080ix1",
    "1080ix2",
    "1080ix3"
};

static const char *s_gsm_ini_paths[] = {
    "mass:/nuld/gsm.ini",
    "mass0:/nuld/gsm.ini",
    "mass:/SYS-CONF/gsm.ini",
    "mass0:/SYS-CONF/gsm.ini",
    "mc0:/SYS-CONF/gsm.ini",
    "mc1:/SYS-CONF/gsm.ini",
    "host:nuld/gsm.ini",
    "host:SYS-CONF/gsm.ini",
#ifdef DEBUG_BUILD
    "debug/SYS-CONF/gsm.ini",
#endif
    "SYS-CONF/gsm.ini",
    "./SYS-CONF/gsm.ini",
    NULL
};

static void trim_str(char *s)
{
    if (!s) return;
    char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) {
        s[--n] = '\0';
    }
}

void gsm_parse_setting(const char *val, GsmSetting *out)
{
    if (!out) return;
    out->video = GSM_VIDEO_OFF;
    out->compat = 0;

    if (!val || !val[0]) return;

    char buf[48];
    snprintf(buf, sizeof(buf), "%s", val);

    /* Remove comentarios inline */
    char *c1 = strchr(buf, ';');
    if (c1) *c1 = '\0';
    char *c2 = strchr(buf, '#');
    if (c2) *c2 = '\0';
    trim_str(buf);

    if (buf[0] == '\0' || strcasecmp(buf, "off") == 0 || strcmp(buf, "0") == 0) {
        return;
    }

    char *colon = strchr(buf, ':');
    int compat = 0;
    if (colon) {
        *colon = '\0';
        char *cpart = colon + 1;
        trim_str(cpart);
        if (cpart[0] >= '0' && cpart[0] <= '3' && cpart[1] == '\0') {
            compat = cpart[0] - '0';
        } else if (cpart[0] != '\0') {
            /* Compat desconhecido -> 0 */
            compat = 0;
        }
        trim_str(buf);
    }

    GsmVideoMode mode = GSM_VIDEO_OFF;
    for (int i = 1; i < GSM_VIDEO_COUNT; i++) {
        if (strcasecmp(buf, s_gsm_video_str[i]) == 0) {
            mode = (GsmVideoMode)i;
            break;
        }
    }

    if (mode != GSM_VIDEO_OFF) {
        out->video = mode;
        out->compat = compat;
    }
}

int gsm_format_value(const GsmSetting *s, char *out, int max_len)
{
    if (out && max_len > 0) out[0] = '\0';
    if (!s || !out || max_len <= 0) return 0;
    if (s->video <= GSM_VIDEO_OFF || s->video >= GSM_VIDEO_COUNT) return 0;

    const char *vstr = s_gsm_video_str[s->video];
    if (!vstr) return 0;

    if (s->compat >= 1 && s->compat <= 3) {
        snprintf(out, max_len, "%s:%d", vstr, s->compat);
    } else {
        snprintf(out, max_len, "%s", vstr);
    }
    return 1;
}

int gsm_format_arg(const GsmSetting *s, char *out, int max_len)
{
    if (out && max_len > 0) out[0] = '\0';
    if (!s || !out || max_len <= 0) return 0;

    char val[24];
    if (!gsm_format_value(s, val, sizeof(val))) {
        return 0;
    }
    snprintf(out, max_len, "-gsm=%s", val);
    return 1;
}

void gsm_resolve(const GsmSetting *global_def, const GsmGameSetting *game_ovr, GsmSetting *out)
{
    if (!out) return;
    out->video = GSM_VIDEO_OFF;
    out->compat = 0;

    GsmVideoMode g_vid = (global_def && global_def->video > GSM_VIDEO_OFF && global_def->video < GSM_VIDEO_COUNT)
                         ? global_def->video : GSM_VIDEO_OFF;
    int g_cmp = (global_def && global_def->compat >= 0 && global_def->compat <= 3)
                ? global_def->compat : 0;

    if (!game_ovr || game_ovr->video == GSM_OVR_DEFAULT) {
        out->video = g_vid;
        if (out->video != GSM_VIDEO_OFF) {
            out->compat = (game_ovr && game_ovr->compat >= 0 && game_ovr->compat <= 3)
                          ? game_ovr->compat : g_cmp;
        }
        return;
    }

    if (game_ovr->video == GSM_OVR_OFF) {
        out->video = GSM_VIDEO_OFF;
        out->compat = 0;
        return;
    }

    if (game_ovr->video >= GSM_OVR_FP1 && game_ovr->video < GSM_OVR_COUNT) {
        out->video = (GsmVideoMode)(game_ovr->video - GSM_OVR_OFF);
        out->compat = (game_ovr->compat >= 0 && game_ovr->compat <= 3)
                      ? game_ovr->compat : g_cmp;
    }
}

int gsm_id_is_pal(const char *id)
{
    return id && (strncasecmp(id, "SLES", 4) == 0 || strncasecmp(id, "SCES", 4) == 0 ||
                  strncasecmp(id, "SLED", 4) == 0 || strncasecmp(id, "SCED", 4) == 0);
}

int gsm_opl_mode(const GsmSetting *s, int pal, int *field)
{
    if (field) *field = 0;
    if (!s || s->video <= GSM_VIDEO_OFF || s->video >= GSM_VIDEO_COUNT) return -1;
    if (field) *field = s->compat > 0;
    if (s->video == GSM_VIDEO_FP1) return pal ? 3 : 1; /* PAL ou NTSC Non Interlaced */
    if (s->video == GSM_VIDEO_FP2) return pal ? 9 : 8; /* HDTV 576p ou 480p */
    return 11;                                         /* HDTV 1080i: o OPL ajusta a largura sozinho */
}

void gsm_game_load(const char *game_key, GsmGameSetting *out)
{
    if (!out) return;
    out->video = GSM_OVR_DEFAULT;
    out->compat = -1;

    if (!game_key || !game_key[0]) return;

    FILE *f = NULL;
    for (int i = 0; s_gsm_ini_paths[i]; i++) {
        f = fopen(s_gsm_ini_paths[i], "r");
        if (f) break;
    }
    if (!f) return;

    char line[256];
    int in_sec = 0;
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (*s == ';' || *s == '#' || *s == '\0' || *s == '\r' || *s == '\n') continue;

        if (*s == '[') {
            char *end = strchr(s, ']');
            if (end) {
                *end = '\0';
                in_sec = (strcasecmp(s + 1, game_key) == 0);
            }
            continue;
        }
        if (!in_sec) continue;

        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = s;
        char *val = eq + 1;
        trim_str(key);
        trim_str(val);

        if (strcasecmp(key, "gsm") == 0) {
            /* Remove comentario inline para checar "off" */
            char vbuf[48];
            snprintf(vbuf, sizeof(vbuf), "%s", val);
            char *c1 = strchr(vbuf, ';'); if (c1) *c1 = '\0';
            char *c2 = strchr(vbuf, '#'); if (c2) *c2 = '\0';
            trim_str(vbuf);

            if (strcasecmp(vbuf, "off") == 0) {
                out->video = GSM_OVR_OFF;
                out->compat = -1;
            } else {
                GsmSetting parsed;
                gsm_parse_setting(vbuf, &parsed);
                if (parsed.video != GSM_VIDEO_OFF) {
                    out->video = (GsmGameOverride)(parsed.video + GSM_OVR_OFF);
                    out->compat = parsed.compat;
                } else {
                    out->video = GSM_OVR_DEFAULT;
                    out->compat = -1;
                }
            }
        }
    }
    fclose(f);
}

int gsm_game_save(const char *game_key, const GsmGameSetting *in)
{
    if (!game_key || !game_key[0] || !in) return -1;

    const char *target = NULL;
    for (int i = 0; s_gsm_ini_paths[i]; i++) {
        FILE *tf = fopen(s_gsm_ini_paths[i], "r");
        if (tf) {
            fclose(tf);
            target = s_gsm_ini_paths[i];
            break;
        }
    }
    if (!target) {
        for (int i = 0; s_gsm_ini_paths[i]; i++) {
            FILE *wf = fopen(s_gsm_ini_paths[i], "a");
            if (wf) {
                fclose(wf);
                target = s_gsm_ini_paths[i];
                break;
            }
        }
    }
    if (!target) return -1;

    char *buf = NULL;
    long fsz = 0;
    FILE *f = fopen(target, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        fsz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (fsz > 0 && fsz < 128 * 1024) {
            buf = (char *)malloc((size_t)fsz + 1);
            if (buf) {
                size_t rd = fread(buf, 1, (size_t)fsz, f);
                buf[rd] = '\0';
            }
        }
        fclose(f);
    }

    char new_sec[128] = {0};
    if (in->video == GSM_OVR_OFF) {
        snprintf(new_sec, sizeof(new_sec), "[%s]\ngsm = off\n", game_key);
    } else if (in->video >= GSM_OVR_FP1 && in->video < GSM_OVR_COUNT) {
        GsmSetting tmp;
        tmp.video = (GsmVideoMode)(in->video - GSM_OVR_OFF);
        tmp.compat = (in->compat >= 0 && in->compat <= 3) ? in->compat : 0;
        char vstr[24];
        if (gsm_format_value(&tmp, vstr, sizeof(vstr))) {
            snprintf(new_sec, sizeof(new_sec), "[%s]\ngsm = %s\n", game_key, vstr);
        }
    }

    FILE *out = fopen(target, "w");
    if (!out) {
        if (buf) free(buf);
        return -1;
    }

    int replaced = 0;
    if (buf) {
        char *line = strtok(buf, "\n");
        int in_sec = 0;
        while (line) {
            char *cl = line;
            while (*cl == ' ' || *cl == '\t') cl++;
            if (*cl == '[') {
                char *end = strchr(cl, ']');
                if (end) {
                    *end = '\0';
                    if (strcasecmp(cl + 1, game_key) == 0) {
                        in_sec = 1;
                        if (!replaced && new_sec[0]) {
                            fputs(new_sec, out);
                            replaced = 1;
                        }
                    } else {
                        in_sec = 0;
                    }
                    *end = ']';
                }
            }
            if (!in_sec) {
                fputs(line, out);
                fputc('\n', out);
            }
            line = strtok(NULL, "\n");
        }
        free(buf);
    } else {
        fputs("; PS2 HUB - overrides GSM por jogo (nuld/gsm.ini)\n\n", out);
    }

    if (!replaced && new_sec[0]) {
        fputs(new_sec, out);
    }

    fclose(out);
    return 0;
}
