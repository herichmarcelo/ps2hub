/* Escolha da capa de emulador pela lista de arquivos do repositorio. Sem nada do PS2: testado no PC
 * (tools/capas_teste). */
#include "games/boxart_index.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define KEY_MAX 128

int boxart_api_path(const char *repo_url, char *out, int max)
{
    char owner[80], repo[120];
    const char *p = repo_url ? repo_url : "";
    while (isspace((unsigned char)*p)) p++;
    if (!strncasecmp(p, "https://", 8)) p += 8;
    else if (!strncasecmp(p, "http://", 7)) p += 7;
    if (!strncasecmp(p, "www.", 4)) p += 4;
    int raw = !strncasecmp(p, "raw.githubusercontent.com/", 26);
    if (raw) p += 26;
    else if (!strncasecmp(p, "github.com/", 11)) p += 11;
    else return 0;

    int n = strcspn(p, "/ \r\n\t");
    if (n == 0 || n >= (int)sizeof(owner) || p[n] != '/') return 0;
    snprintf(owner, sizeof(owner), "%.*s", n, p);
    p += n + 1;
    n = strcspn(p, "/ \r\n\t");
    if (n == 0 || n >= (int)sizeof(repo)) return 0;
    snprintf(repo, sizeof(repo), "%.*s", n, p);
    if (n > 4 && !strcasecmp(repo + n - 4, ".git")) repo[n - 4] = '\0';
    p += n;
    if (*p == '/') p++;
    if (!raw && (!strncmp(p, "tree/", 5) || !strncmp(p, "blob/", 5))) p += 5;

    int ref = strcspn(p, "/\r\n\t");
    while (ref > 0 && p[ref - 1] == ' ') ref--;
    const char *sub = p + ref;
    if (*sub == '/') sub++;
    int sl = strcspn(sub, "\r\n\t");
    while (sl > 0 && (sub[sl - 1] == '/' || sub[sl - 1] == ' ')) sl--;

    int o = snprintf(out, max, "/repos/%s/%s/git/trees/%.*s%s", owner, repo, ref ? ref : 4, ref ? p : "HEAD", sl ? ":" : "");
    for (int i = 0; i < sl; i++) { /* o link pode vir com %20 ou com espaco */
        if (o + 4 >= max) return 0;
        if (sub[i] == ' ') o += snprintf(out + o, max - o, "%%20");
        else out[o++] = sub[i];
    }
    if (o >= max) return 0;
    out[o] = '\0';
    return 1;
}

static int hex4(const char *s)
{
    int v = 0;
    for (int i = 0; i < 4; i++) {
        int c = tolower((unsigned char)s[i]);
        if (!isxdigit(c)) return -1;
        v = v * 16 + (c <= '9' ? c - '0' : c - 'a' + 10);
    }
    return v;
}

/* Texto JSON a partir de p (depois da aspa), ate a aspa do fim. NULL = cortado ou maior que max */
static const char *json_text(const char *p, const char *end, char *out, int max)
{
    int o = 0;
    while (p < end && *p != '"') {
        int c = (unsigned char)*p++;
        if (o + 4 >= max) return NULL;
        if (c == '\\') {
            if (p >= end) return NULL;
            c = (unsigned char)*p++;
            if (c == 'u') {
                if (end - p < 4 || (c = hex4(p)) < 0) return NULL;
                p += 4;
                if (c >= 0x800) {
                    out[o++] = 0xE0 | (c >> 12);
                    out[o++] = 0x80 | ((c >> 6) & 63);
                    out[o++] = 0x80 | (c & 63);
                    continue;
                }
                if (c >= 0x80) {
                    out[o++] = 0xC0 | (c >> 6);
                    out[o++] = 0x80 | (c & 63);
                    continue;
                }
            }
        }
        out[o++] = c;
    }
    out[o] = '\0';
    return p < end ? p + 1 : NULL;
}

static const char *find_text(const char *p, const char *end, const char *what)
{
    int n = strlen(what);
    for (; p + n <= end; p++) {
        p = memchr(p, what[0], end - p);
        if (!p || p + n > end) return NULL;
        if (!memcmp(p, what, n)) return p + n;
    }
    return NULL;
}

int boxart_index_parse(BoxartIndex *ix, const char *json, int len)
{
    const char *end = json + len, *p = find_text(json, end, "\"tree\"");
    char name[256];

    memset(ix, 0, sizeof(*ix));
    if (!p) return -1; /* mensagem de erro do GitHub */
    ix->partial = !find_text(end - (len < 64 ? len : 64), end, "\"truncated\":false");
    int cap = 32768, used = 0, count = 0;
    char *pool = malloc(cap);
    if (!pool) return -1;
    while ((p = find_text(p, end, "\"path\"")) != NULL) {
        while (p < end && (*p == ':' || *p == ' ')) p++;
        if (p >= end || *p != '"') continue;
        const char *q = json_text(p + 1, end, name, sizeof(name));
        if (!q) continue; /* nome grande demais para uma capa */
        p = q;
        const char *dot = strrchr(name, '.');
        if (!dot || strchr(name, '/') || (strcasecmp(dot, ".png") && strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg")))
            continue;
        const char *m = find_text(p, end - p > 40 ? p + 40 : end, "\"mode\"");
        int link = m && find_text(m, end - m > 12 ? m + 12 : end, "120000") != NULL;
        int n = strlen(name) + 2;
        if (used + n > cap) {
            char *bigger = realloc(pool, cap + 32768);
            if (!bigger) {
                free(pool);
                return -1;
            }
            pool = bigger;
            cap += 32768;
        }
        pool[used] = link ? 'l' : 'f';
        memcpy(pool + used + 1, name, n - 1);
        used += n;
        count++;
    }
    ix->pool = pool;
    ix->pool_len = used;
    ix->count = count;
    return count;
}

void boxart_index_free(BoxartIndex *ix)
{
    free(ix->pool);
    memset(ix, 0, sizeof(*ix));
}

/* "Legend of Zelda, The (USA)" e "The Legend of Zelda [!]" -> "legendofzelda": so letras e numeros, sem acento, sem o
 * que vem entre parenteses e sem o artigo. Devolve o fim do titulo (em '~' comeca o outro nome do mesmo jogo). */
static const char *title_key(const char *s, const char *end, char *out)
{
    static const char latin[] = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo*ouuuuypy"; /* U+00C0 a U+00FF */
    int o = 0, depth = 0;

    while (s < end && !isalnum((unsigned char)*s) && !(*s & 0x80) && *s != '(' && *s != '[' && *s != '~') s++;
    if (end - s > 4 && !strncasecmp(s, "the", 3) && (s[3] == ' ' || s[3] == '_')) s += 4;
    for (; s < end && !(depth == 0 && *s == '~'); s++) {
        unsigned char c = *s;
        if (c == '(' || c == '[') depth++;
        else if ((c == ')' || c == ']') && depth) depth--;
        if (depth || c == ')' || c == ']') continue;
        if (c == ',' && end - s >= 5 && !strncasecmp(s + 1, " the", 4) && !isalnum((unsigned char)(end - s > 5 ? s[5] : ' '))) {
            s += 4;
            continue;
        }
        if (c == 0xC3 && s + 1 < end) {
            c = latin[(unsigned char)*++s & 63];
            if (c == '*') continue;
        }
        if (isalnum(c) && o < KEY_MAX - 1) out[o++] = tolower(c);
    }
    out[o] = '\0';
    return s;
}

#define R_USA    1
#define R_EUROPE 2
#define R_JAPAN  4
#define R_WORLD  8
#define R_BRAZIL 16

/* Regioes entre parenteses, nos nomes No-Intro "(USA, Europe)" e GoodTools "(UE)". extra = marcas de versao diferente */
static int regions(const char *s, const char *end, int *extra)
{
    static const struct { const char *name; int bit; } full[] = {
        {"USA", R_USA}, {"Europe", R_EUROPE}, {"Japan", R_JAPAN}, {"World", R_WORLD}, {"Brazil", R_BRAZIL},
    };
    static const char *const odd[] = {"Beta", "Proto", "Demo", "Sample", "Unl", "Pirate", "Hack", "Aftermarket", "Program", "Test"};
    int r = 0;
    *extra = 0;
    while (s < end && (s = memchr(s, '(', end - s)) != NULL) {
        const char *close = memchr(s, ')', end - s);
        int n, hit = 0;
        if (!close) break;
        s++;
        n = close - s;
        for (int i = 0; i < 5; i++)
            for (int k = 0; k + (int)strlen(full[i].name) <= n; k++)
                if (!strncasecmp(s + k, full[i].name, strlen(full[i].name))) hit |= full[i].bit;
        if (!hit && n > 0 && n <= 3 && (int)strspn(s, "UEJWB") >= n)
            for (int k = 0; k < n; k++)
                hit |= s[k] == 'U' ? R_USA : s[k] == 'E' ? R_EUROPE : s[k] == 'J' ? R_JAPAN : s[k] == 'W' ? R_WORLD : R_BRAZIL;
        if (!hit) {
            *extra += 1;
            for (unsigned i = 0; i < sizeof(odd) / sizeof(odd[0]); i++)
                if (!strncasecmp(s, odd[i], strlen(odd[i]))) *extra += 6;
        }
        r |= hit;
        s = close;
    }
    return r;
}

/* Igual, trocando '&' por '_' (o RetroArch grava assim) */
static int same_name(const char *a, const char *b, int n)
{
    for (int i = 0; i < n; i++) {
        int x = a[i] == '&' ? '_' : tolower((unsigned char)a[i]), y = b[i] == '&' ? '_' : tolower((unsigned char)b[i]);
        if (!b[i] || x != y) return 0;
    }
    return b[n] == '.';
}

/* "SLUS_004.33.Fighting Force" -> "Fighting Force" */
static const char *skip_serial(const char *s)
{
    int i;
    for (i = 0; i < 4; i++)
        if (!isalpha((unsigned char)s[i])) return s;
    if (s[4] != '_' && s[4] != '-') return s;
    for (i = 5; isdigit((unsigned char)s[i]) || (s[i] == '.' && isdigit((unsigned char)s[i + 1])); i++)
        ;
    if (i < 10 || !s[i]) return s;
    while (s[i] == '.' || s[i] == ' ' || s[i] == '_' || s[i] == '-') i++;
    return s[i] ? s + i : s;
}

const char *boxart_index_find(const BoxartIndex *ix, const char *stem, int *is_link)
{
    char want[2][KEY_MAX], key[KEY_MAX];
    const char *best = NULL;
    int best_score = -1000, wants = 0, extra, len;

    *is_link = 0;
    if (!ix->pool || !stem) return NULL;
    while (*stem == ' ') stem++;
    stem = skip_serial(stem);
    len = strlen(stem);
    while (len > 0 && stem[len - 1] == ' ') len--;
    for (const char *s = stem; wants < 2 && s < stem + len; s++) {
        s = title_key(s, stem + len, want[wants]);
        if (want[wants][0]) wants++;
        if (s >= stem + len) break;
    }
    if (!wants) return NULL;
    int mine = regions(stem, stem + len, &extra);

    for (const char *e = ix->pool; e < ix->pool + ix->pool_len; e += strlen(e) + 1) {
        const char *name = e + 1, *end = strrchr(name, '.');
        int match = 0;
        if (same_name(stem, name, len)) {
            *is_link = *e == 'l';
            return name;
        }
        for (const char *s = name; s < end && !match; s++) {
            s = title_key(s, end, key);
            for (int i = 0; i < wants; i++) match |= key[0] && !strcmp(key, want[i]);
            if (s >= end) break;
        }
        if (!match) continue;
        int r = regions(name, end, &extra);
        int score = r & R_USA ? 5 : r & R_WORLD ? 4 : r & R_EUROPE ? 3 : r & R_BRAZIL ? 2 : r & R_JAPAN ? 1 : 0;
        if (r & mine) score += 20;
        score = score * 2 - extra * 3 - (*e == 'l');
        if (score > best_score) {
            best_score = score;
            best = name;
            *is_link = *e == 'l';
        }
    }
    return best;
}
