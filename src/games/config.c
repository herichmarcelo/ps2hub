#include "games/config.h"
#include "util/log.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>

static const char *s_juegos_paths[] = {
    "mass:/juegos.ini",
    "mass0:/juegos.ini",
    "host:juegos.ini",
    "mc0:/SYS-CONF/juegos.ini",
    NULL
};

/* Normaliza serial removendo traços, pontos e underscores para comparação flexível */
static void normalize_serial(const char *src, char *dst, int max_len)
{
    int j = 0;
    for (int i = 0; src[i] && j < max_len - 1; i++) {
        char c = src[i];
        if (isalnum((unsigned char)c)) {
            dst[j++] = toupper((unsigned char)c);
        }
    }
    dst[j] = '\0';
}

void game_config_build_args(const GameConfig *cfg, char *out_gsm, int gsm_len, char *out_gc, int gc_len)
{
    if (out_gsm && gsm_len > 0) out_gsm[0] = '\0';
    if (out_gc && gc_len > 0)   out_gc[0]  = '\0';

    if (!cfg)
        return;

    /* 1. GSM / Vídeo (legado: só gera se explicitamente definido; 0 = usa gsm.ini / global) */
    if (out_gsm && gsm_len > 0) {
        if (cfg->video_mode == 2) { /* 480p */
            if (cfg->video_compat) snprintf(out_gsm, gsm_len, "fp2:1");
            else snprintf(out_gsm, gsm_len, "fp2");
        } else if (cfg->video_mode == 3) { /* 1080i */
            if (cfg->video_compat) snprintf(out_gsm, gsm_len, "1080ix2:1");
            else snprintf(out_gsm, gsm_len, "1080ix2");
        } else {
            out_gsm[0] = '\0';
        }
    }

    /* 2. Modos GC Neutrino */
    if (out_gc && gc_len > 0) {
        int pos = 0;
        if (cfg->gc_fast_read && pos < gc_len - 1)   out_gc[pos++] = '0';
        if (cfg->gc_sync_read && pos < gc_len - 1)   out_gc[pos++] = '2';
        if (cfg->gc_unhook && pos < gc_len - 1)      out_gc[pos++] = '3';
        if (cfg->gc_emul_dl && pos < gc_len - 1)     out_gc[pos++] = '5';
        if (cfg->gc_fix_overrun && pos < gc_len - 1) out_gc[pos++] = '7';
        out_gc[pos] = '\0';
    }
}

void game_config_load(const char *game_id, GameConfig *cfg)
{
    if (!cfg)
        return;

    memset(cfg, 0, sizeof(GameConfig));
    if (game_id) {
        strncpy(cfg->game_id, game_id, sizeof(cfg->game_id) - 1);
    }

    /* Defaults padrão NULD / HUB */
    cfg->runner         = 0; /* Neutrino por padrão */
    cfg->cheats_enabled = 0; /* Desativado */
    cfg->video_mode     = 0; /* Predet. (480p) */
    cfg->video_compat   = 0; /* Não */
    cfg->mc_mode        = 0; /* Predet. (Virtual do jogo) */
    cfg->gc_fast_read   = 0;
    cfg->gc_sync_read   = 0;
    cfg->gc_unhook      = 0;
    cfg->gc_emul_dl     = 0;
    cfg->gc_fix_overrun = 0;
    cfg->fast_boot      = 1; /* -qb ativado por padrão */

    if (!game_id || game_id[0] == '\0') {
        game_config_build_args(cfg, cfg->gsm_mode, sizeof(cfg->gsm_mode), cfg->gc_modes, sizeof(cfg->gc_modes));
        return;
    }

    char norm_id[32];
    normalize_serial(game_id, norm_id, sizeof(norm_id));

    FILE *f = NULL;
    for (int p = 0; s_juegos_paths[p]; p++) {
        f = fopen(s_juegos_paths[p], "r");
        if (f) break;
    }

    if (f) {
        char line[256];
        int in_section = 0;

        while (fgets(line, sizeof(line), f)) {
            /* Remove espaços e newlines */
            char *s = line;
            while (*s == ' ' || *s == '\t') s++;
            if (*s == ';' || *s == '#' || *s == '\0' || *s == '\r' || *s == '\n')
                continue;

            if (*s == '[') {
                char *end = strchr(s, ']');
                if (end) {
                    *end = '\0';
                    char norm_sec[32];
                    normalize_serial(s + 1, norm_sec, sizeof(norm_sec));
                    in_section = (strcasecmp(norm_id, norm_sec) == 0);
                }
                continue;
            }

            if (!in_section)
                continue;

            char *eq = strchr(s, '=');
            if (!eq)
                continue;
            *eq = '\0';

            char *key = s;
            char *val = eq + 1;

            /* Trim key */
            char *kend = key + strlen(key) - 1;
            while (kend > key && (*kend == ' ' || *kend == '\t')) *kend-- = '\0';

            /* Trim val */
            while (*val == ' ' || *val == '\t') val++;
            char *vend = val + strlen(val) - 1;
            while (vend >= val && (*vend == ' ' || *vend == '\t' || *vend == '\r' || *vend == '\n')) *vend-- = '\0';

            if (strcasecmp(key, "motor") == 0 || strcasecmp(key, "runner") == 0) {
                if (strcasecmp(val, "opl") == 0 || strcasecmp(val, "ember") == 0 || atoi(val) == 1) cfg->runner = 1;
                else cfg->runner = 0;
            } else if (strcasecmp(key, "cheats") == 0 || strcasecmp(key, "trapacas") == 0 || strcasecmp(key, "$EnableCheat") == 0) {
                cfg->cheats_enabled = (atoi(val) > 0 || strcasecmp(val, "si") == 0 || strcasecmp(val, "yes") == 0 || strcasecmp(val, "sim") == 0 || strcasecmp(val, "on") == 0);
            } else if (strcasecmp(key, "video") == 0) {
                if (strcasecmp(val, "nativo") == 0)      cfg->video_mode = 1;
                else if (strcasecmp(val, "480p") == 0)   cfg->video_mode = 2;
                else if (strcasecmp(val, "1080i") == 0)  cfg->video_mode = 3;
                else                                     cfg->video_mode = 0; /* predet */
            } else if (strcasecmp(key, "compat") == 0) {
                cfg->video_compat = (atoi(val) > 0 || strcasecmp(val, "si") == 0 || strcasecmp(val, "yes") == 0 || strcasecmp(val, "sim") == 0);
            } else if (strcasecmp(key, "mc") == 0) {
                if (strcasecmp(val, "juego") == 0 || strcasecmp(val, "jogo") == 0)             cfg->mc_mode = 1;
                else if (strcasecmp(val, "fisica") == 0 || strcasecmp(val, "slot1") == 0)      cfg->mc_mode = 2;
                else if (strcasecmp(val, "compartida") == 0 || strcasecmp(val, "shared") == 0) cfg->mc_mode = 3;
                else                                                                           cfg->mc_mode = 0; /* predet */
            } else if (strcasecmp(key, "gc") == 0) {
                cfg->gc_fast_read   = (strchr(val, '0') != NULL);
                cfg->gc_sync_read   = (strchr(val, '2') != NULL);
                cfg->gc_unhook      = (strchr(val, '3') != NULL);
                cfg->gc_emul_dl     = (strchr(val, '5') != NULL);
                cfg->gc_fix_overrun = (strchr(val, '7') != NULL);
            } else if (strcasecmp(key, "qb") == 0) {
                cfg->fast_boot = atoi(val);
            }
        }
        fclose(f);
    } else {
        /* Fallback CFG/<ID>.cfg legado se juegos.ini não existir */
        char legacy_path[256];
        snprintf(legacy_path, sizeof(legacy_path), "mass:/CFG/%s.cfg", game_id);
        FILE *lf = fopen(legacy_path, "r");
        if (!lf) {
            snprintf(legacy_path, sizeof(legacy_path), "host:CFG/%s.cfg", game_id);
            lf = fopen(legacy_path, "r");
        }
        if (lf) {
            char line[128];
            while (fgets(line, sizeof(line), lf)) {
                char *eq = strchr(line, '=');
                if (!eq) continue;
                *eq = '\0';
                char *val = eq + 1;
                char *nl = strchr(val, '\r'); if (nl) *nl = '\0';
                nl = strchr(val, '\n'); if (nl) *nl = '\0';
                if (strcasecmp(line, "motor") == 0 || strcasecmp(line, "runner") == 0) {
                    cfg->runner = (strcasecmp(val, "opl") == 0 || strcasecmp(val, "ember") == 0 || atoi(val) == 1);
                } else if (strcasecmp(line, "$EnableCheat") == 0 || strcasecmp(line, "cheats") == 0) {
                    cfg->cheats_enabled = atoi(val);
                } else if (strcmp(line, "gc") == 0) {
                    cfg->gc_fast_read   = (strchr(val, '0') != NULL);
                    cfg->gc_sync_read   = (strchr(val, '2') != NULL);
                    cfg->gc_unhook      = (strchr(val, '3') != NULL);
                    cfg->gc_emul_dl     = (strchr(val, '5') != NULL);
                    cfg->gc_fix_overrun = (strchr(val, '7') != NULL);
                } else if (strcmp(line, "gsm") == 0) {
                    if (strstr(val, "1080i")) cfg->video_mode = 3;
                    else if (strstr(val, "480p") || strstr(val, "fp2")) cfg->video_mode = 2;
                    else cfg->video_mode = 1;
                    if (strstr(val, ":1")) cfg->video_compat = 1;
                } else if (strcmp(line, "qb") == 0) {
                    cfg->fast_boot = atoi(val);
                }
            }
            fclose(lf);
        }
    }

    game_config_build_args(cfg, cfg->gsm_mode, sizeof(cfg->gsm_mode), cfg->gc_modes, sizeof(cfg->gc_modes));
    log_info("GameConfig [%s]: motor=%d cheats=%d video=%d compat=%d mc=%d gc='%s' gsm='%s'",
             cfg->game_id, cfg->runner, cfg->cheats_enabled, cfg->video_mode, cfg->video_compat, cfg->mc_mode, cfg->gc_modes, cfg->gsm_mode);
}

int game_config_save(const GameConfig *cfg)
{
    if (!cfg || cfg->game_id[0] == '\0')
        return -1;

    char target_path[256];
    snprintf(target_path, sizeof(target_path), "mass:/juegos.ini");

    /* Determina onde salvar: se mass: falhar, tenta host: */
    FILE *test = fopen(target_path, "a+");
    if (!test) {
        snprintf(target_path, sizeof(target_path), "host:juegos.ini");
        test = fopen(target_path, "a+");
    }
    if (test) {
        fclose(test);
    } else {
        log_warn("Nao foi possivel acessar juegos.ini para gravacao");
        return -1;
    }

    /* Lê conteúdo atual do arquivo */
    FILE *f = fopen(target_path, "r");
    char *buf = NULL;
    long sz = 0;
    if (f) {
        fseek(f, 0, SEEK_END);
        sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz > 0 && sz < (512 * 1024)) {
            buf = (char *)malloc(sz + 1);
            if (buf) {
                fread(buf, 1, sz, f);
                buf[sz] = '\0';
            }
        }
        fclose(f);
    }

    /* Prepara novos dados da seção */
    const char *vid_str = "predet";
    if (cfg->video_mode == 1) vid_str = "nativo";
    else if (cfg->video_mode == 2) vid_str = "480p";
    else if (cfg->video_mode == 3) vid_str = "1080i";

    const char *mc_str = "predet";
    if (cfg->mc_mode == 1) mc_str = "juego";
    else if (cfg->mc_mode == 2) mc_str = "fisica";
    else if (cfg->mc_mode == 3) mc_str = "compartida";

    char gc_str[16];
    game_config_build_args(cfg, NULL, 0, gc_str, sizeof(gc_str));

    const char *runner_str = (cfg->runner == 1) ? "opl" : "neutrino";
    /* Se for jogo de PS1 (runner 1 = ember, runner 0 = popstarter) */
    if (strncmp(cfg->game_id, "SLES", 4) == 0 || strncmp(cfg->game_id, "SLUS", 4) == 0 ||
        strncmp(cfg->game_id, "SCES", 4) == 0 || strncmp(cfg->game_id, "SCUS", 4) == 0 ||
        strncmp(cfg->game_id, "SLPS", 4) == 0 || strncmp(cfg->game_id, "SLPM", 4) == 0 ||
        strstr(cfg->game_id, "POPS") != NULL || strstr(cfg->game_id, "PS1") != NULL ||
        strstr(cfg->game_id, ".vcd") != NULL || strstr(cfg->game_id, ".VCD") != NULL ||
        strstr(cfg->game_id, ".cue") != NULL || strstr(cfg->game_id, ".CUE") != NULL ||
        strstr(cfg->game_id, ".bin") != NULL || strstr(cfg->game_id, ".BIN") != NULL) {
        runner_str = (cfg->runner == 1) ? "ember" : "popstarter";
    }

    char new_sec[512];
    snprintf(new_sec, sizeof(new_sec),
             "[%s]\n"
             "motor = %s\n"
             "cheats = %d\n"
             "video = %s\n"
             "compat = %d\n"
             "mc = %s\n"
             "gc = %s\n"
             "qb = %d\n",
             cfg->game_id, runner_str, cfg->cheats_enabled ? 1 : 0, vid_str, cfg->video_compat ? 1 : 0, mc_str, gc_str, cfg->fast_boot ? 1 : 0);

    /* Reescreve o arquivo substituindo a seção se existir ou adicionando ao final */
    FILE *out = fopen(target_path, "w");
    if (!out) {
        if (buf) free(buf);
        return -1;
    }

    char norm_id[32];
    normalize_serial(cfg->game_id, norm_id, sizeof(norm_id));

    int replaced = 0;
    if (buf && sz > 0) {
        char *line = strtok(buf, "\n");
        int in_target_sec = 0;

        while (line) {
            char *clean_line = line;
            while (*clean_line == ' ' || *clean_line == '\t') clean_line++;

            if (*clean_line == '[') {
                char *end = strchr(clean_line, ']');
                if (end) {
                    *end = '\0';
                    char norm_sec[32];
                    normalize_serial(clean_line + 1, norm_sec, sizeof(norm_sec));
                    *end = ']';
                    if (strcasecmp(norm_id, norm_sec) == 0) {
                        in_target_sec = 1;
                        if (!replaced) {
                            fputs(new_sec, out);
                            replaced = 1;
                        }
                    } else {
                        in_target_sec = 0;
                    }
                }
            }

            if (!in_target_sec) {
                fputs(line, out);
                fputc('\n', out);
            }

            line = strtok(NULL, "\n");
        }
        free(buf);
    } else {
        /* Cabeçalho padrão NULD */
        fputs("; NULD / PS2 HUB - opciones por juego (menu de triangulo)\n"
              "; video = nativo | 480p | 1080i, compat = 0-1, gc = modos de Neutrino (0 2 3 5 7),\n"
              "; mc = juego | compartida | fisica\n\n", out);
    }

    if (!replaced) {
        fputs("\n", out);
        fputs(new_sec, out);
    }

    fclose(out);
    log_info("Opcoes do jogo [%s] salvas com sucesso em '%s'", cfg->game_id, target_path);
    return 0;
}
