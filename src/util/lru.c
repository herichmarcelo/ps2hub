#include "util/lru.h"
#include "util/log.h"

#include <string.h>

static void detach_node(LRUCache *cache, LRUNode *node)
{
    if (node->prev)
        node->prev->next = node->next;
    else
        cache->head = node->next;

    if (node->next)
        node->next->prev = node->prev;
    else
        cache->tail = node->prev;

    node->prev = NULL;
    node->next = NULL;
}

static void attach_head(LRUCache *cache, LRUNode *node)
{
    node->prev = NULL;
    node->next = cache->head;

    if (cache->head)
        cache->head->prev = node;
    cache->head = node;

    if (!cache->tail)
        cache->tail = node;
}

void lru_init(LRUCache *cache, GSGLOBAL *gs, int max_items)
{
    int i;
    if (!cache)
        return;

    cache->gs = gs;
    cache->max_items = (max_items > LRU_MAX_ITEMS || max_items <= 0) ? LRU_MAX_ITEMS : max_items;
    cache->head = NULL;
    cache->tail = NULL;
    cache->count = 0;

    for (i = 0; i < LRU_MAX_ITEMS; i++) {
        memset(&cache->nodes[i], 0, sizeof(LRUNode));
    }
}

LRUNode *lru_get(LRUCache *cache, const char *key)
{
    LRUNode *curr;

    if (!cache || !key || key[0] == '\0')
        return NULL;

    curr = cache->head;
    while (curr) {
        if (strncmp(curr->key, key, LRU_KEY_LEN) == 0) {
            /* Move para a cabeça (mais recente) se não for o primeiro */
            if (curr != cache->head) {
                detach_node(cache, curr);
                attach_head(cache, curr);
            }
            return curr;
        }
        curr = curr->next;
    }

    return NULL;
}

LRUNode *lru_put(LRUCache *cache, const char *key, int is_loaded)
{
    LRUNode *node = NULL;

    if (!cache || !key || key[0] == '\0')
        return NULL;

    /* Verifica se já existe */
    node = lru_get(cache, key);
    if (node) {
        node->is_loaded = is_loaded;
        return node;
    }

    /* Se não atingiu a capacidade máxima, aloca um nó do pool */
    if (cache->count < cache->max_items) {
        node = &cache->nodes[cache->count++];
    } else {
        /* Descarta o nó menos recentemente usado (tail) */
        node = cache->tail;
        if (node) {
            detach_node(cache, node);
            if (node->is_loaded && cache->gs) {
                gsKit_TexManager_free(cache->gs, &node->texture);
                node->is_loaded = 0;
            }
        }
    }

    if (node) {
        strncpy(node->key, key, LRU_KEY_LEN - 1);
        node->key[LRU_KEY_LEN - 1] = '\0';
        node->is_loaded = is_loaded;
        attach_head(cache, node);
    }

    return node;
}

void lru_clear(LRUCache *cache)
{
    int i;
    if (!cache)
        return;

    for (i = 0; i < cache->count; i++) {
        if (cache->nodes[i].is_loaded && cache->gs) {
            gsKit_TexManager_free(cache->gs, &cache->nodes[i].texture);
            cache->nodes[i].is_loaded = 0;
        }
        cache->nodes[i].key[0] = '\0';
    }

    cache->head = NULL;
    cache->tail = NULL;
    cache->count = 0;
}
