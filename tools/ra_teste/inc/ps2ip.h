/* Sockets do Linux e caminhos do PS2 viram pastas (o do hublink_teste) e tambem mkdir */
#pragma once
#include "../../hublink_teste/inc/ps2ip.h"
#include <sys/stat.h>
#define mkdir(p, m) mkdir(hmap(p), m)
