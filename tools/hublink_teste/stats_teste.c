/* Teste das estatisticas (src/games/favorites.c) sem PS2. Cada execucao e um "boot" do HUB:
 *   stats_teste boot | jogar <chave> | nota <chave> <n> | encher <n>
 * A volta do jogo pelo atalho vem do arquivo /data/igr_volta (segundos depois do inicio); sem ele, desligado. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "games/favorites.h"

void log_info(const char *f, ...) { va_list a; va_start(a, f); printf("[info] "); vprintf(f, a); printf("\n"); va_end(a); }
void log_warn(const char *f, ...) { va_list a; va_start(a, f); printf("[warn] "); vprintf(f, a); printf("\n"); va_end(a); }
int sio2_path_uses_bus(const char *p) { (void)p; return 0; }
void sio2_lock(void) {}
void sio2_unlock(void) {}
void ini_boot_root(char *out, size_t n) { snprintf(out, n, "/data/st"); }
int igr_came_back(time_t *when)
{
    FILE *f = fopen("/data/igr_volta", "r");
    long s = 0;
    if (!f) { *when = 0; return 0; }
    if (fscanf(f, "%ld", &s) != 1) s = 0;
    fclose(f);
    /* a partida aberta guarda o inicio; a volta e inicio + s */
    FILE *g = fopen("/data/st/estatisticas.txt", "r");
    char line[512];
    long start = 0;
    while (g && fgets(line, sizeof(line), g))
        if (strncmp(line, "!partida|", 9) == 0) start = strtol(line + 9, NULL, 10);
    if (g) fclose(g);
    *when = (time_t)(start + s);
    return 1;
}

int main(int argc, char **argv)
{
    stats_boot();
    if (argc >= 3 && strcmp(argv[1], "jogar") == 0) stats_game_started(argv[2]);
    if (argc >= 4 && strcmp(argv[1], "nota") == 0) printf("nota=%d\n", stats_set_stars(argv[2], atoi(argv[3])));
    if (argc >= 3 && strcmp(argv[1], "encher") == 0) {
        char k[64];
        for (int i = 0; i < atoi(argv[2]); i++) { snprintf(k, sizeof(k), "PS2|X_%03d", i); stats_game_started(k); }
    }
    GameStats st;
    for (int i = 0; stats_key_at(i, &st); i++) {}
    printf("jogos=%d\n", stats_count());
    return 0;
}
