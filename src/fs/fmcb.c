#include "fs/fmcb.h"
#include <stdio.h>
#include <string.h>

static char *find_key(char *text, const char *key)
{
    size_t k = strlen(key);
    for (char *l = text; *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : l + strlen(l)) {
        char *p = l;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, key, k)) continue;
        p += k;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '=') return l;
    }
    return NULL;
}

const char *cnf_get(const char *text, const char *key, char *out, int n)
{
    char *l = find_key((char *)text, key);
    if (!l || n < 1) return NULL;
    char *p = strchr(l, '=') + 1;
    while (*p == ' ' || *p == '\t') p++;
    int i = 0;
    while (p[i] && p[i] != '\r' && p[i] != '\n' && i < n - 1) {
        out[i] = p[i];
        i++;
    }
    while (i > 0 && (out[i - 1] == ' ' || out[i - 1] == '\t')) i--;
    out[i] = 0;
    return out;
}

int cnf_set(char *text, int max, const char *key, const char *val)
{
    const char *eol = strstr(text, "\r\n") ? "\r\n" : "\n";
    char line[160];
    int ln = snprintf(line, sizeof(line), "%s = %s", key, val);
    int len = strlen(text);
    if (ln >= (int)sizeof(line)) return 0;

    char *l = find_key(text, key);
    if (l) {
        char *e = l + strcspn(l, "\r\n");
        if (len - (e - l) + ln >= max) return 0;
        memmove(l + ln, e, strlen(e) + 1);
        memcpy(l, line, ln);
        return 1;
    }

    int add = (len && text[len - 1] != '\n' ? (int)strlen(eol) : 0) + ln + (int)strlen(eol);
    if (len + add >= max) return 0;
    if (len && text[len - 1] != '\n') strcat(text, eol);
    strcat(text, line);
    strcat(text, eol);
    return 1;
}

int cnf_menu_add(char *text, int max, const char *name, const char *path)
{
    char key[32], v[128];
    int free_n = 0;
    for (int n = 1; n <= 97; n++) {
        snprintf(key, sizeof(key), "path1_OSDSYS_ITEM_%d", n);
        if (cnf_get(text, key, v, sizeof(v)) && !strcmp(v, path)) return n;
        snprintf(key, sizeof(key), "name_OSDSYS_ITEM_%d", n);
        if (!free_n && !cnf_get(text, key, v, sizeof(v))) free_n = n;
    }
    if (!free_n) return 0;
    snprintf(key, sizeof(key), "name_OSDSYS_ITEM_%d", free_n);
    if (!cnf_set(text, max, key, name)) return 0;
    snprintf(key, sizeof(key), "path1_OSDSYS_ITEM_%d", free_n);
    return cnf_set(text, max, key, path) ? free_n : 0;
}
