#ifndef PS2L_I18N_H
#define PS2L_I18N_H

typedef enum {
    LANG_PT_BR = 0,
    LANG_EN    = 1,
    LANG_ES    = 2,
    LANG_FR    = 3,
    LANG_IT    = 4,
    LANG_DE    = 5,
    LANG_COUNT
} LangId;

/* Inicialização e varredura de arquivos .lng na pasta SYS-CONF */
void        i18n_init(void);
int         i18n_scan_languages(void);

/* Idiomas disponíveis (PT-BR sempre + os encontrados em SYS-CONF/) */
int         i18n_get_available_count(void);
const char *i18n_get_available_name(int idx);
LangId      i18n_get_available_id(int idx);
int         i18n_find_available_index(LangId lang);

/* Seleção e consulta */
void        i18n_set(LangId lang);
LangId      i18n_get(void);
const char *i18n_lang_name(LangId lang);
const char *i18n(const char *key);

#endif
