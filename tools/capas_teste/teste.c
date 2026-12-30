#include "games/boxart_index.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad, n;
static void ok(int c, const char *m) { n++; if (!c) { bad++; printf("FALHA %s\n", m); } }
static void path(const char *u, const char *w)
{
    char o[400] = "";
    int r = boxart_api_path(u, o, sizeof(o));
    ok(w ? r && !strcmp(o, w) : !r, u);
    if (w && strcmp(o, w)) printf("  veio %s\n", o);
}
static void find(BoxartIndex *ix, const char *rom, const char *w, int link)
{
    int l;
    const char *g = boxart_index_find(ix, rom, &l);
    ok(w ? g && !strcmp(g, w) && l == link : !g, rom);
    if ((g ? 1 : 0) != (w ? 1 : 0) || (w && strcmp(g, w))) printf("  veio %s\n", g ? g : "(nada)");
}
int main(int argc, char **argv)
{
    static const char js[] = "{\"sha\":\"x\",\"tree\":["
        "{\"path\":\"Sonic The Hedgehog (World).png\",\"mode\":\"100644\"},"
        "{\"path\":\"Sonic The Hedgehog (USA, Europe).png\",\"mode\":\"120000\"},"
        "{\"path\":\"Sonic The Hedgehog (Japan) (Beta).png\",\"mode\":\"100644\"},"
        "{\"path\":\"Legend of Zelda, The (USA).png\",\"mode\":\"100644\"},"
        "{\"path\":\"Sonic 3D Blast ~ Sonic 3D Flickies' Island (USA, Europe).png\",\"mode\":\"100644\"},"
        "{\"path\":\"Battletoads _ Double Dragon (USA).png\",\"mode\":\"100644\"},"
        "{\"path\":\"Pok\\u00e9mon (World).png\",\"mode\":\"100644\"},"
        "{\"path\":\"Fighting Force.png\",\"mode\":\"100644\"},"
        "{\"path\":\"Turma da Monica (Brazil).png\",\"mode\":\"100644\"},"
        "{\"path\":\"LEIA.md\",\"mode\":\"100644\"}],\"truncated\":false}";
    BoxartIndex ix;
    path("https://github.com/a/b/tree/master/Named_Boxarts", "/repos/a/b/git/trees/master:Named_Boxarts");
    path("https://github.com/a/b/tree/master/X%20-%20Y/Named Boxarts/", "/repos/a/b/git/trees/master:X%20-%20Y/Named%20Boxarts");
    path("https://github.com/a/b", "/repos/a/b/git/trees/HEAD");
    path(" https://github.com/a/b.git/\r", "/repos/a/b/git/trees/HEAD");
    path("https://github.com/a/b/tree/main", "/repos/a/b/git/trees/main");
    path("https://raw.githubusercontent.com/a/b/main/C", "/repos/a/b/git/trees/main:C");
    path("http://192.168.1.5/capas", NULL);
    path("", NULL);
    ok(boxart_index_parse(&ix, js, sizeof(js) - 1) == 9, "9 imagens");
    find(&ix, "Sonic The Hedgehog (World)", "Sonic The Hedgehog (World).png", 0);
    find(&ix, "sonic the hedgehog", "Sonic The Hedgehog (USA, Europe).png", 1);
    find(&ix, "Sonic the Hedgehog (W) (REV01) [!]", "Sonic The Hedgehog (World).png", 0);
    find(&ix, "Sonic_the_Hedgehog_(J)", "Sonic The Hedgehog (Japan) (Beta).png", 0);
    find(&ix, "The Legend of Zelda (U) [!]", "Legend of Zelda, The (USA).png", 0);
    find(&ix, "Sonic 3D Flickies' Island (E)", "Sonic 3D Blast ~ Sonic 3D Flickies' Island (USA, Europe).png", 0);
    find(&ix, "Battletoads & Double Dragon (USA)", "Battletoads _ Double Dragon (USA).png", 0);
    find(&ix, "Pokemon", "Pok\xc3\xa9mon (World).png", 0);
    find(&ix, "SLUS_004.33.Fighting Force", "Fighting Force.png", 0);
    find(&ix, " Turma da Monica ", "Turma da Monica (Brazil).png", 0);
    find(&ix, "Sonic", NULL, 0);
    find(&ix, "(U)", NULL, 0);
    find(&ix, "", NULL, 0);
    boxart_index_free(&ix);
    ok(boxart_index_parse(&ix, js, sizeof(js) - 1) == 9 && !ix.partial, "lista inteira");
    boxart_index_free(&ix);
    ok(boxart_index_parse(&ix, js, sizeof(js) - 120) == 8 && ix.partial, "lista cortada: usa o que chegou");
    find(&ix, "Golden Axe", NULL, 0);
    find(&ix, "Fighting Force", "Fighting Force.png", 0);
    boxart_index_free(&ix);
    ok(boxart_index_parse(&ix, "{\"message\":\"rate limit\"}", 24) == -1, "erro do GitHub");
    for (int i = 1; i < argc; i++) { /* lista real: teste <arquivo.json> */
        FILE *f = fopen(argv[i], "rb");
        char *b = malloc(4 << 20);
        int len = fread(b, 1, 4 << 20, f), found = 0, links = 0, l;
        fclose(f);
        int c = boxart_index_parse(&ix, b, len);
        for (const char *e = ix.pool; e && e < ix.pool + ix.pool_len; e += strlen(e) + 1) {
            char s[256];
            snprintf(s, sizeof(s), "%s", e + 1);
            *strrchr(s, '.') = 0;
            const char *g = boxart_index_find(&ix, s, &l);
            found += g && !strcmp(g, e + 1);
            links += *e == 'l';
        }
        printf("%s: %d capas (%d atalhos), %d achadas pelo proprio nome, %d KB\n", argv[i], c, links, found, ix.pool_len / 1024);
        const char *r[] = {"Sonic the Hedgehog (W) (REV01) [!]", "Sonic the Hedgehog 2 (W) [!]", "Streets of Rage 2 (U) [!]", "Golden Axe",
            "Mortal Kombat II (U)", "Aladdin (U) [!]", "Super Mario World (U) [!]", "Chrono Trigger", "Donkey Kong Country 2 - Diddy's Kong Quest (U)", "Monica na Terra dos Monstros"};
        for (int k = 0; k < 10; k++) { const char *g = boxart_index_find(&ix, r[k], &l); printf("  %s -> %s%s\n", r[k], g ? g : "-", g && l ? " (atalho)" : ""); }
        boxart_index_free(&ix);
        free(b);
    }
    printf("%d testes, %d falhas\n", n, bad);
    return bad != 0;
}
