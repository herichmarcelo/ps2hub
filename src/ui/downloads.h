#ifndef PS2L_DOWNLOADS_H
#define PS2L_DOWNLOADS_H

int  downloads_add(const char *title, const char *url, const char *dest, const char *size_str);
int  downloads_get_count(void);
void downloads_set_from_store(int from_store);

#endif
