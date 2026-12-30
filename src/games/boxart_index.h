#ifndef PS2L_BOXART_INDEX_H
#define PS2L_BOXART_INDEX_H

/* Lista dos arquivos de uma pasta do GitHub (capas de emuladores), para achar a capa pelo nome sem adivinhar */
typedef struct {
    char *pool; /* 1 byte de tipo ('l' = atalho do Git, 'f' = arquivo) + nome + '\0', um depois do outro */
    int pool_len;
    int count;
    int partial; /* 1 = a lista chegou cortada: uma capa que falta aqui ainda pode existir */
} BoxartIndex;

/* URL do GitHub -> caminho em api.github.com que lista a pasta. 0 = o link nao e do GitHub */
int boxart_api_path(const char *repo_url, char *out, int max);

/* Le a resposta de git/trees. Devolve quantas imagens achou, ou -1 se nao for uma lista */
int boxart_index_parse(BoxartIndex *ix, const char *json, int len);
void boxart_index_free(BoxartIndex *ix);

/* Melhor capa para a ROM (nome do arquivo sem extensao). NULL = nenhuma. is_link: o arquivo so aponta para outro */
const char *boxart_index_find(const BoxartIndex *ix, const char *stem, int *is_link);

#endif
