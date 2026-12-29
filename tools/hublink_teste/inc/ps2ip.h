#pragma once
/* ps2ip -> sockets do Linux; e o ultimo include do servidor: daqui para baixo os caminhos do PS2 viram pastas */
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
const char *hmap(const char *p);
#define opendir(p) opendir(hmap(p))
#define stat(p, s) stat(hmap(p), s)
#define fopen(p, m) fopen(hmap(p), m)
#define remove(p) remove(hmap(p))
