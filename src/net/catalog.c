#include "net/catalog.h"
#include "util/log.h"

#include <stdio.h>
#include <string.h>

static CatalogItem s_items[MAX_CATALOG_ITEMS];
static int s_total_items = 0;

static void add_item(const char *id, const char *name, const char *cat,
                     const char *ver, const char *desc, const char *url,
                     const char *sha, u32 sz, const char *updated, int is_new)
{
    if (s_total_items >= MAX_CATALOG_ITEMS)
        return;

    CatalogItem *it = &s_items[s_total_items++];
    strncpy(it->id, id, sizeof(it->id) - 1);
    strncpy(it->name, name, sizeof(it->name) - 1);
    strncpy(it->category, cat, sizeof(it->category) - 1);
    strncpy(it->version, ver, sizeof(it->version) - 1);
    strncpy(it->description, desc, sizeof(it->description) - 1);
    strncpy(it->url, url, sizeof(it->url) - 1);
    strncpy(it->sha256, sha, sizeof(it->sha256) - 1);
    it->size_bytes = sz;
    strncpy(it->updated_at, updated, sizeof(it->updated_at) - 1);
    it->is_new = is_new;
    it->is_installed = 0;
}

void catalog_init(void)
{
    s_total_items = 0;

    /* Apenas homebrew livre e legal (ferramentas, emuladores e apps abertos) */
    add_item("opl", "Open PS2 Loader", "Ferramentas", "1.2.0",
             "Carregador de jogos homebrew e utilitarios open-source com suporte a rede e USB.",
             "https://example.org/opl.elf",
             "a1b2c3d4e5f67890123456789abcdef0123456789abcdef0123456789abcdef0",
             1850000, "2026-11-10", 1);

    add_item("retroarch", "RetroArch PS2", "Emuladores", "1.17",
             "Frontend multiplataforma para emuladores e motores de jogos classicos.",
             "https://example.org/retroarch.elf",
             "b2c3d4e5f67890123456789abcdef0123456789abcdef0123456789abcdef01a",
             4300000, "2026-11-05", 0);

    add_item("sms", "Simple Media System", "Midia", "2.9",
             "Player multimidia leve de audio e video DivX/AVI e MP3 para PlayStation 2.",
             "https://example.org/sms.elf",
             "c3d4e5f67890123456789abcdef0123456789abcdef0123456789abcdef01a2b",
             820000, "2026-10-28", 1);

    add_item("ps2link", "ps2link Network Tool", "Ferramentas", "3.1.0",
             "Executavel de comunicacao de rede para desenvolvimento e testes via rede local.",
             "https://example.org/ps2link.elf",
             "d4e5f67890123456789abcdef0123456789abcdef0123456789abcdef01a2b3c",
             320000, "2026-10-15", 0);

    add_item("wlaunchelf", "wLaunchELF Modern", "Sistema", "4.43x",
             "Gerenciador avancado de arquivos dual-pane com suporte a MX4SIO e exFAT.",
             "https://example.org/wlaunchelf.elf",
             "e5f67890123456789abcdef0123456789abcdef0123456789abcdef01a2b3c4d",
             940000, "2026-11-14", 1);

    add_item("gsm", "GSM Selector", "Video", "0.38",
             "Seletor de modos graficos de alta resolucao para telas modernas.",
             "https://example.org/gsm.elf",
             "f67890123456789abcdef0123456789abcdef0123456789abcdef01a2b3c4d5e",
             210000, "2026-09-20", 0);

    log_info("Catalogo inicializado com %d pacotes homebrew legais", s_total_items);
}

int catalog_get_count(const char *category_filter)
{
    int i, count = 0;
    if (!category_filter || strcmp(category_filter, "Todos") == 0)
        return s_total_items;

    for (i = 0; i < s_total_items; i++) {
        if (strcmp(s_items[i].category, category_filter) == 0)
            count++;
    }
    return count;
}

const CatalogItem *catalog_get_at(const char *category_filter, int index)
{
    int i, curr = 0;
    if (index < 0 || index >= s_total_items)
        return NULL;

    if (!category_filter || strcmp(category_filter, "Todos") == 0)
        return &s_items[index];

    for (i = 0; i < s_total_items; i++) {
        if (strcmp(s_items[i].category, category_filter) == 0) {
            if (curr == index)
                return &s_items[i];
            curr++;
        }
    }
    return NULL;
}

int catalog_get_news(CatalogItem out_news[4])
{
    int i, n = 0;
    for (i = 0; i < s_total_items && n < 4; i++) {
        out_news[n] = s_items[i];
        n++;
    }
    return n;
}

void catalog_mark_installed(const char *id, int installed)
{
    int i;
    for (i = 0; i < s_total_items; i++) {
        if (strcmp(s_items[i].id, id) == 0) {
            s_items[i].is_installed = installed;
            break;
        }
    }
}
