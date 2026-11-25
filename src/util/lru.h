#ifndef PS2L_LRU_H
#define PS2L_LRU_H

#include <tamtypes.h>
#include <gsKit.h>

#define LRU_KEY_LEN 32
#define LRU_MAX_ITEMS 16

typedef struct LRUNode {
    char key[LRU_KEY_LEN];
    GSTEXTURE texture;
    int is_loaded;
    u32 last_access;
    struct LRUNode *prev;
    struct LRUNode *next;
} LRUNode;

typedef struct {
    LRUNode nodes[LRU_MAX_ITEMS];
    LRUNode *head; /* Mais recentemente usado */
    LRUNode *tail; /* Menos recentemente usado (candidato a descarte) */
    int count;
    int max_items;
    GSGLOBAL *gs;
} LRUCache;

void lru_init(LRUCache *cache, GSGLOBAL *gs, int max_items);
LRUNode *lru_get(LRUCache *cache, const char *key);
LRUNode *lru_put(LRUCache *cache, const char *key, int is_loaded);
void lru_clear(LRUCache *cache);

#endif
