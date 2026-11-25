#ifndef PS2L_CATALOG_H
#define PS2L_CATALOG_H

#include <tamtypes.h>

#define MAX_CATALOG_ITEMS 32

typedef struct {
    char id[32];
    char name[48];
    char category[24];
    char version[16];
    char description[160];
    char url[128];
    char sha256[65];
    u32 size_bytes;
    char updated_at[24];
    int is_new;
    int is_installed;
} CatalogItem;

void catalog_init(void);
int catalog_get_count(const char *category_filter);
const CatalogItem *catalog_get_at(const char *category_filter, int index);
int catalog_get_news(CatalogItem out_news[4]);
void catalog_mark_installed(const char *id, int installed);

#endif
