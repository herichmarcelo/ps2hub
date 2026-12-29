/* Hash de referencia: o proprio rcheevos (rc_hash_generate_from_file), commit do xeRAbora 2.2.0.
   Console PlayStation 2; com "ps1" antes do arquivo, PlayStation (o .cue de um .bin MODE2/2352). */
#include <stdio.h>
#include <string.h>
#include "rc_hash.h"
#include "rc_consoles.h"

int main(int argc, char **argv)
{
    char h[33] = "";
    if (argc < 2) return 2;
    int ps1 = argc > 2 && !strcmp(argv[1], "ps1");
    rc_hash_init_default_cdreader();
    int ok = rc_hash_generate_from_file(h, ps1 ? RC_CONSOLE_PLAYSTATION : RC_CONSOLE_PLAYSTATION_2, argv[argc - 1]);
    printf("%s\n", ok ? h : "FALHOU");
    return !ok;
}
