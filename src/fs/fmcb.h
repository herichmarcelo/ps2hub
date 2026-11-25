#ifndef PS2L_FMCB_H
#define PS2L_FMCB_H

/* FreeMcBoot config manipulation (FREEMCB.CNF)
 * Provides key-value lookup, insertion/replacement, and OSDSYS menu registration. */

const char *cnf_get(const char *text, const char *key, char *out, int n);
int cnf_set(char *text, int max, const char *key, const char *val);
int cnf_menu_add(char *text, int max, const char *name, const char *path);

#endif
