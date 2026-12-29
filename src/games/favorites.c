#include "games/favorites.h"
#include "irx/irx_modules.h"
#include "util/ini.h"
#include "util/log.h"

#include "games/igr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FAV_MAX    256
#define RECENT_MAX 40   /* guarda 40 no arquivo; cada lista mostra os 10 primeiros que forem dela */

static char s_favs[FAV_MAX][FAV_KEY_LEN];
static int  s_fav_n = 0;
static char s_recent[RECENT_MAX][FAV_KEY_LEN];
static int  s_recent_n = 0;
static char s_br[FAV_MAX][FAV_KEY_LEN];   /* PT-BR marcado a mao (L3); "(BR)" no nome entra sozinho */
static int  s_br_n = 0;
static unsigned s_gen = 1;

/* Onde cada arquivo foi achado (ou gravado). Vazio = ainda nao achado. */
static char s_fav_path[300] = {0};
static char s_recent_path[300] = {0};
static char s_br_path[300] = {0};

/* Lugares, na ordem: a pasta do HUB, depois o pendrive. Igual ao juegos.ini (games/config.c). */
static int fav_places(const char *name, char out[3][300])
{
    char home[256];
    ini_boot_root(home, sizeof(home));
    snprintf(out[0], 300, "%s%s%s", home, strcmp(home, "host:") == 0 ? "" : "/", name);
    snprintf(out[1], 300, "mass:/%s", name);
    snprintf(out[2], 300, "mass0:/%s", name);
    return 3;
}

/* Abre com a trava do barramento quando o arquivo fica no MMCE, MX4SIO ou memory card (como juegos_open). */
static FILE *fav_open(const char *path, const char *mode)
{
    int bus = sio2_path_uses_bus(path);
    if (bus) sio2_lock();
    FILE *f = fopen(path, mode);
    if (!f && bus) sio2_unlock();
    return f;
}

static int fav_close(FILE *f, const char *path)
{
    int bad = ferror(f) != 0;
    bad |= fclose(f) != 0;
    if (sio2_path_uses_bus(path)) sio2_unlock();
    return bad;
}

static int read_list(const char *name, char *found_path, char (*list)[FAV_KEY_LEN], int max)
{
    char places[3][300];
    int np = fav_places(name, places);
    for (int p = 0; p < np; p++) {
        FILE *f = fav_open(places[p], "r");
        if (!f) continue;
        int n = 0;
        char line[FAV_KEY_LEN];
        while (n < max && fgets(line, sizeof(line), f)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ')) line[--len] = '\0';
            if (len == 0 || line[0] == '#') continue;
            snprintf(list[n], FAV_KEY_LEN, "%s", line);
            n++;
        }
        fav_close(f, places[p]);
        snprintf(found_path, 300, "%s", places[p]);
        log_info("Favoritos: %d linha(s) lidas de %s", n, places[p]);
        return n;
    }
    return -1;
}

static void write_list(const char *name, char *path, char (*list)[FAV_KEY_LEN], int n, const char *header)
{
    char places[3][300];
    int np = fav_places(name, places);
    FILE *f = NULL;
    char used[300] = {0};
    if (path[0]) {
        f = fav_open(path, "w");
        if (f) snprintf(used, sizeof(used), "%s", path);
    }
    for (int p = 0; p < np && !f; p++) {
        f = fav_open(places[p], "w");
        if (f) snprintf(used, sizeof(used), "%s", places[p]);
    }
    if (!f) {
        log_warn("Favoritos: nao foi possivel gravar %s (ultimo lugar tentado: %s)", name, places[np - 1]);
        return;
    }
    fprintf(f, "# %s\n", header);
    for (int i = 0; i < n; i++) fprintf(f, "%s\n", list[i]);
    if (fav_close(f, used))
        log_warn("Favoritos: erro ao gravar %s", used);
    else
        log_info("Favoritos: %d linha(s) gravadas em %s", n, used);
    snprintf(path, 300, "%s", used);
}

void favs_load(void)
{
    if (!s_fav_path[0]) {
        int n = read_list("favoritos.txt", s_fav_path, s_favs, FAV_MAX);
        if (n >= 0) { s_fav_n = n; s_gen++; }
    }
    if (!s_recent_path[0]) {
        int n = read_list("recentes.txt", s_recent_path, s_recent, RECENT_MAX);
        if (n >= 0) { s_recent_n = n; s_gen++; }
    }
    if (!s_br_path[0]) {
        int n = read_list("ptbr.txt", s_br_path, s_br, FAV_MAX);
        if (n >= 0) { s_br_n = n; s_gen++; }
    }
}

void favs_key(const char *console, const GameItem *g, char *out, size_t n)
{
    if (!out || n == 0) return;
    out[0] = '\0';
    if (!g) return;
    if (console && console[0]) {
        snprintf(out, n, "EMU|%s|%s", console, g->filename[0] ? g->filename : g->path);
        return;
    }
    if (g->platform == PLATFORM_APPS || g->runner == RUNNER_ELF) {
        snprintf(out, n, "APP|%s", g->path);
        return;
    }
    snprintf(out, n, "%s|%s", g->platform == PLATFORM_PS1 ? "PS1" : "PS2",
             g->game_id[0] ? g->game_id : g->filename);
}

static int find_in(char (*list)[FAV_KEY_LEN], int n, const char *key)
{
    for (int i = 0; i < n; i++)
        if (strcmp(list[i], key) == 0) return i;
    return -1;
}

int favs_is_fav(const char *key)
{
    if (!key || !key[0]) return 0;
    return find_in(s_favs, s_fav_n, key) >= 0;
}

int favs_toggle(const char *key)
{
    if (!key || !key[0]) return 0;
    int i = find_in(s_favs, s_fav_n, key);
    int now;
    if (i >= 0) {
        for (int j = i; j < s_fav_n - 1; j++) memcpy(s_favs[j], s_favs[j + 1], FAV_KEY_LEN);
        s_fav_n--;
        now = 0;
    } else {
        if (s_fav_n >= FAV_MAX) {
            log_warn("Favoritos: limite de %d atingido", FAV_MAX);
            return 0;
        }
        snprintf(s_favs[s_fav_n++], FAV_KEY_LEN, "%s", key);
        now = 1;
    }
    s_gen++;
    log_info("Favoritos: '%s' %s", key, now ? "marcado" : "desmarcado");
    write_list("favoritos.txt", s_fav_path, s_favs, s_fav_n, "PS2 HUB - favoritos (uma chave por linha)");
    return now;
}

void favs_recent_push(const char *key)
{
    if (!key || !key[0]) return;
    int i = find_in(s_recent, s_recent_n, key);
    if (i == 0) return; /* ja e o mais recente: nada a gravar */
    if (i < 0) {
        i = (s_recent_n < RECENT_MAX) ? s_recent_n++ : RECENT_MAX - 1;
    }
    for (int j = i; j > 0; j--) memcpy(s_recent[j], s_recent[j - 1], FAV_KEY_LEN);
    snprintf(s_recent[0], FAV_KEY_LEN, "%s", key);
    s_gen++;
    write_list("recentes.txt", s_recent_path, s_recent, s_recent_n, "PS2 HUB - ultimos jogados (o primeiro e o mais recente)");
}

int favs_recent_count(void) { return s_recent_n; }

const char *favs_recent_at(int i)
{
    return (i >= 0 && i < s_recent_n) ? s_recent[i] : "";
}

unsigned favs_generation(void) { return s_gen; }

/* "(BR)" no titulo ou no nome do arquivo, sem diferenca de maiusculas */
int favs_name_is_br(const GameItem *g)
{
    if (!g) return 0;
    const char *s[2] = { g->title, g->filename };
    for (int k = 0; k < 2; k++) {
        for (const char *p = s[k]; p && *p; p++) {
            if (p[0] == '(' && (p[1] == 'B' || p[1] == 'b') && (p[2] == 'R' || p[2] == 'r') && p[3] == ')')
                return 1;
        }
    }
    return 0;
}

int favs_br_marked(const char *key)
{
    if (!key || !key[0]) return 0;
    return find_in(s_br, s_br_n, key) >= 0;
}

int favs_br_toggle(const char *key)
{
    if (!key || !key[0]) return 0;
    int i = find_in(s_br, s_br_n, key);
    int now;
    if (i >= 0) {
        for (int j = i; j < s_br_n - 1; j++) memcpy(s_br[j], s_br[j + 1], FAV_KEY_LEN);
        s_br_n--;
        now = 0;
    } else {
        if (s_br_n >= FAV_MAX) return 0;
        snprintf(s_br[s_br_n++], FAV_KEY_LEN, "%s", key);
        now = 1;
    }
    s_gen++;
    log_info("PT-BR: '%s' %s", key, now ? "marcado" : "desmarcado");
    write_list("ptbr.txt", s_br_path, s_br, s_br_n, "PS2 HUB - jogos em portugues marcados com L3 (os com (BR) no nome entram sozinhos)");
    return now;
}

/* --- Estatisticas por jogo -------------------------------------------------------------------------------- */

#define STATS_MAX FAV_MAX

typedef struct {
    char key[FAV_KEY_LEN];
    GameStats st;
} StatsRow;

static StatsRow s_stats[STATS_MAX];
static int s_stats_n = 0;
static char s_stats_path[300] = {0};
static char s_open_key[FAV_KEY_LEN] = {0}; /* partida aberta: jogo e hora de inicio */
static long s_open_start = 0;
static int s_stats_loaded = 0;

static int stats_find(const char *key)
{
    for (int i = 0; i < s_stats_n; i++)
        if (strcmp(s_stats[i].key, key) == 0) return i;
    return -1;
}

/* A chave tem '|' dentro (PS2|SLUS_...): os quatro numeros sao lidos do fim da linha */
static int stats_parse(char *line, StatsRow *row)
{
    char *f[4];
    for (int k = 3; k >= 0; k--) {
        char *bar = strrchr(line, '|');
        if (!bar) return 0;
        *bar = '\0';
        f[k] = bar + 1;
    }
    if (!line[0]) return 0;
    snprintf(row->key, FAV_KEY_LEN, "%s", line);
    row->st.plays = (unsigned)strtoul(f[0], NULL, 10);
    row->st.seconds = (unsigned)strtoul(f[1], NULL, 10);
    row->st.stars = atoi(f[2]);
    if (row->st.stars < 0 || row->st.stars > 5) row->st.stars = 0;
    row->st.last = strtol(f[3], NULL, 10);
    return 1;
}

static void stats_read(void)
{
    char places[3][300];
    int np = fav_places("estatisticas.txt", places);
    for (int p = 0; p < np; p++) {
        FILE *f = fav_open(places[p], "r");
        if (!f) continue;
        char line[FAV_KEY_LEN + 80];
        s_stats_n = 0;
        while (fgets(line, sizeof(line), f)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ')) line[--len] = '\0';
            if (len == 0 || line[0] == '#') continue;
            if (strncmp(line, "!partida|", 9) == 0) {
                char *start = line + 9, *bar = strchr(start, '|');
                if (bar && bar[1]) {
                    *bar = '\0';
                    s_open_start = strtol(start, NULL, 10);
                    snprintf(s_open_key, sizeof(s_open_key), "%s", bar + 1);
                }
                continue;
            }
            if (s_stats_n < STATS_MAX && stats_parse(line, &s_stats[s_stats_n])) s_stats_n++;
        }
        fav_close(f, places[p]);
        snprintf(s_stats_path, sizeof(s_stats_path), "%s", places[p]);
        log_info("Estatisticas: %d jogo(s) lidos de %s", s_stats_n, places[p]);
        return;
    }
}

static void stats_write(void)
{
    char places[3][300];
    int np = fav_places("estatisticas.txt", places);
    FILE *f = NULL;
    char used[300] = {0};
    if (s_stats_path[0] && (f = fav_open(s_stats_path, "w")))
        snprintf(used, sizeof(used), "%s", s_stats_path);
    for (int p = 0; p < np && !f; p++)
        if ((f = fav_open(places[p], "w"))) snprintf(used, sizeof(used), "%s", places[p]);
    if (!f) {
        log_warn("Estatisticas: nao foi possivel gravar estatisticas.txt");
        return;
    }
    fprintf(f, "# PS2 HUB - estatisticas: chave|vezes|segundos|estrelas|ultima_vez (segundos desde 1970)\n");
    fprintf(f, "# O tempo so conta as partidas que voltaram ao HUB pelo atalho do controle.\n");
    if (s_open_key[0]) fprintf(f, "!partida|%ld|%s\n", s_open_start, s_open_key);
    for (int i = 0; i < s_stats_n; i++)
        fprintf(f, "%s|%u|%u|%d|%ld\n", s_stats[i].key, s_stats[i].st.plays, s_stats[i].st.seconds, s_stats[i].st.stars,
                s_stats[i].st.last);
    if (fav_close(f, used))
        log_warn("Estatisticas: erro ao gravar %s", used);
    snprintf(s_stats_path, sizeof(s_stats_path), "%s", used);
}

/* Linha nova para o jogo. Cheio: sai o jogo aberto ha mais tempo e sem nota (a nota e do usuario). */
static int stats_add(const char *key)
{
    int i = stats_find(key);
    if (i >= 0) return i;
    if (s_stats_n >= STATS_MAX) {
        int old = -1;
        for (int k = 0; k < s_stats_n; k++)
            if (s_stats[k].st.stars == 0 && (old < 0 || s_stats[k].st.last < s_stats[old].st.last)) old = k;
        if (old < 0) {
            log_warn("Estatisticas: limite de %d jogos com nota atingido", STATS_MAX);
            return -1;
        }
        log_info("Estatisticas: limite de %d jogos, sai '%s'", STATS_MAX, s_stats[old].key);
        s_stats[old] = s_stats[--s_stats_n];
    }
    i = s_stats_n++;
    memset(&s_stats[i], 0, sizeof(s_stats[i]));
    snprintf(s_stats[i].key, FAV_KEY_LEN, "%s", key);
    return i;
}

void stats_boot(void)
{
    if (s_stats_loaded) return;
    s_stats_loaded = 1;
    stats_read();
    if (!s_open_key[0]) return;

    time_t back = 0;
    int came_back = igr_came_back(&back);
    long d = (long)back - s_open_start;
    int i = stats_find(s_open_key);
    if (!came_back)
        log_info("Estatisticas: '%s' nao voltou pelo atalho: partida sem tempo", s_open_key);
    else if (s_open_start <= 0 || back <= 0 || d < 0 || d > STATS_MAX_SESSION_S)
        log_warn("Estatisticas: tempo da partida de '%s' descartado (inicio %ld, volta %ld)", s_open_key, s_open_start,
                 (long)back);
    else if (i >= 0) {
        s_stats[i].st.seconds += (unsigned)d;
        log_info("Estatisticas: '%s' jogado %ld s (total %u s)", s_open_key, d, s_stats[i].st.seconds);
    }
    s_open_key[0] = '\0';
    s_open_start = 0;
    stats_write();
    s_gen++;
}

void stats_game_started(const char *key)
{
    if (!key || !key[0]) return;
    stats_boot();
    int i = stats_add(key);
    long now = (long)time(NULL);
    if (i >= 0) {
        s_stats[i].st.plays++;
        s_stats[i].st.last = now;
    }
    snprintf(s_open_key, sizeof(s_open_key), "%s", key);
    s_open_start = now;
    s_gen++;
    clock_t t0 = clock();
    stats_write();
    /* Tarefa 6.7: quanto a gravacao atrasa a abertura do jogo (mesma medida de tempo do hash em ra_client.c) */
    log_info("Estatisticas: gravadas em %d ms antes de abrir %s",
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC), key);
}

int stats_get(const char *key, GameStats *out)
{
    int i = key ? stats_find(key) : -1;
    if (out) {
        if (i >= 0) *out = s_stats[i].st;
        else memset(out, 0, sizeof(*out));
    }
    return i >= 0;
}

int stats_set_stars(const char *key, int stars)
{
    if (!key || !key[0] || stars < 0 || stars > 5) return 0;
    stats_boot();
    int i = stats_add(key);
    if (i < 0) return 0;
    s_stats[i].st.stars = stars;
    s_gen++;
    log_info("Estatisticas: '%s' com %d estrela(s)", key, stars);
    stats_write();
    return 1;
}

int stats_count(void) { return s_stats_n; }

const char *stats_key_at(int i, GameStats *out)
{
    if (i < 0 || i >= s_stats_n) return NULL;
    if (out) *out = s_stats[i].st;
    return s_stats[i].key;
}
