#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "kernel.h"
#include "fileXio_rpc.h"
#include "games/game.h"
#include "games/config.h"
#include "net/hublink_server.h"
#include "games/ra_client.h"
#include "util/ini.h"
#include "app.h"
#include "games/emu_manager.h"
#include "gfx/theme.h"
#include "util/i18n.h"
#include "games/favorites.h"
#include <time.h>

void *_gp;
static int emu_mode = 0;
/* mass0:/x -> /data/mass0/x */
const char *hmap(const char *p) {
    static __thread char b[4][600]; static __thread int k;
    char *o = b[k++ & 3];
    const char *c = strchr(p, ':');
    if (!c) { snprintf(o, 600, "%s", p); return o; }
    snprintf(o, 600, "/data/%.*s/%s", (int)(c - p), p, c[1] == '/' ? c + 2 : c + 1);
    return o;
}
static pthread_t th[4]; static void *(*fn[4])(void *); static int nth;
int CreateThread(ee_thread_t *t) { fn[nth] = (void *(*)(void *))t->func; return nth++; }
int StartThread(int id, void *a) { return pthread_create(&th[id], 0, fn[id], a); }
void ExitThread(void) { pthread_exit(0); }
int TerminateThread(int id) { (void)id; return 0; }
int DeleteThread(int id) { (void)id; return 0; }
static sem_t sm[4]; static int nsm;
int CreateSema(ee_sema_t *s) { sem_init(&sm[nsm], 0, s->init_count); return nsm++; }
int WaitSema(int id) { return sem_wait(&sm[id]); }
int SignalSema(int id) { return sem_post(&sm[id]); }
/* O cartao MMCE nao renomeia (-134) e nao abre com O_TRUNC um arquivo que ja existe. "falha_copia" no nome: o destino
 * final nunca abre para gravar, so o .parcial. */
static int is_mmce(const char *p) { return strncmp(p, "mmce", 4) == 0; }
int fileXioOpen(const char *p, int f, int m) {
    if (is_mmce(p) && (f & O_TRUNC) && access(hmap(p), 0) == 0) return -5;
    if ((f & 3) != O_RDONLY && strstr(p, "falha_copia") && !strstr(p, ".parcial")) return -5;
    return open(hmap(p), f, m);
}
s64 fileXioLseek64(int fd, s64 o, int w) { return lseek(fd, o, w); }
int fileXioRead(int fd, void *b, int n) { return read(fd, b, n); }
int fileXioWrite(int fd, const void *b, int n) { return write(fd, b, n); }
int fileXioClose(int fd) { return close(fd); }
int fileXioRemove(const char *p) { return unlink(hmap(p)); }
int fileXioRename(const char *a, const char *b) { if (is_mmce(a)) return -134; char x[600]; snprintf(x, 600, "%s", hmap(a)); return rename(x, hmap(b)); }
int fileXioMkdir(const char *p, int m) { return mkdir(hmap(p), m); }
int filer_op_rename(const char *a, const char *b) { return fileXioRename(a, b); }
int filer_op_delete(const char *p) { return fileXioRemove(p); }
int sio2_path_uses_bus(const char *p) { return is_mmce(p) || strncmp(p, "mc", 2) == 0; }
static pthread_mutex_t bus = PTHREAD_MUTEX_INITIALIZER; /* nao recursiva, como no PS2: pegar duas vezes trava o teste */
void sio2_lock(void) { pthread_mutex_lock(&bus); } void sio2_unlock(void) { pthread_mutex_unlock(&bus); }
int net_manager_is_connected(void) { return 1; }
const char *net_manager_get_ip(void) { return "127.0.0.1"; }
const char *net_manager_get_status_str(void) { return "ok"; }
static void lg(const char *t, const char *f, va_list ap) { printf("[%s] ", t); vprintf(f, ap); printf("\n"); fflush(stdout); }
void log_info(const char *f, ...) { va_list a; va_start(a, f); lg("info", f, a); va_end(a); }
void log_warn(const char *f, ...) { va_list a; va_start(a, f); lg("warn", f, a); va_end(a); }
void log_error(const char *f, ...) { va_list a; va_start(a, f); lg("erro", f, a); va_end(a); }
static GameItem gs[3]; static int ng = 0;
static void add(const char *t, const char *id, const char *path, GamePlatform pl) {
    GameItem *g = &gs[ng++]; memset(g, 0, sizeof(*g));
    snprintf(g->title, sizeof g->title, "%s", t); snprintf(g->game_id, sizeof g->game_id, "%s", id);
    snprintf(g->path, sizeof g->path, "%s", path); snprintf(g->filename, sizeof g->filename, "%s", strrchr(path, '/') + 1);
    g->platform = pl; g->format = pl == PLATFORM_PS1 ? FORMAT_VCD : FORMAT_ISO; g->size_mb = 1;
}
int games_scan_all(void) { printf("[teste] games_scan_all chamado\n"); return ng; }
int games_get_count(GamePlatform f) { (void)f; return ng; }
const GameItem *games_get_at(GamePlatform f, int i) { (void)f; return i < ng ? &gs[i] : 0; }
void games_cover_key(const GameItem *g, char *o, size_t n) { snprintf(o, n, "%s", g->game_id); }
const char *covers_home_root(void) { return "mass0:"; }
int covers_game_file_id(const GameItem *g, char *o, size_t n) { snprintf(o, n, "%s", g->game_id); return 1; }
void covers_file_path(const char *id, int s, char *o, size_t n) { snprintf(o, n, "mass0:/COVER/%s%s.c16", id, s ? "_s" : ""); }
void covers_reload_id(const char *id) { printf("[teste] recarrega capa %s\n", id); }
int covers_has_cover(const char *key, int sq) { (void)sq; char p[300]; snprintf(p, 300, "/data/mass0/COVER/%s_s.c16", key); return access(p, 0) == 0; }
static GameConfig cfg;
void game_config_load(const char *id, GameConfig *c) { *c = cfg; snprintf(c->game_id, sizeof c->game_id, "%s", id); }
void game_config_apply_ps2_default(GameConfig *c) { (void)c; }
int game_config_save(const GameConfig *c) { cfg = *c; printf("[teste] juegos.ini <- %s motor=%d video=%d gsm=%s\n", c->game_id, c->runner, c->video_mode, c->gsm_mode); return 1; }
/* Tela, selecao e controle: o servidor chama isto na tarefa principal (hublink_server_main_tick) */
static AppState app = { SCREEN_HOME, 0 };
static int sel = -1, injected = 0;
AppState *app_state(void) { return &app; }
void app_goto(ScreenId id) { app.screen = id; printf("[teste] tela -> %d\n", id); }
int games_is_emulator_mode(void) { return 0; }
void games_enter_normal(void) { emu_mode = 0; printf("[teste] games_enter_normal\n"); }
int games_select_path(const char *p) {
    if (emu_mode && strstr(p, "/EMULADORES/SNES/ROMS/")) { printf("[teste] seleciona ROM %s\n", p); return 1; }
    for (int i = 0; i < ng; i++) if (!strcmp(gs[i].path, p)) { sel = i; printf("[teste] seleciona %s\n", p); return 1; }
    return 0;
}
const GameItem *games_selected(void) { return sel >= 0 ? &gs[sel] : 0; }
/* Fila de 4 para o teste ver o 429 (no PS2 sao 16 e o pad_poll esvazia a cada quadro) */
int pad_inject(unsigned int m) {
    if (injected >= 4) return 0;
    injected++;
    FILE *f = fopen("/data/botoes.txt", "a"); if (f) { fprintf(f, "%04x\n", m); fclose(f); }
    return 1;
}
/* Conquistas: o hash de verdade e provado no tools/ra_teste; aqui so a rota. 1a vez "calculando", depois pronto. */
static LauncherConfig lcfg;
LauncherConfig *ini_get(void) { lcfg.ra_enabled = 1; return &lcfg; }
static int hash_asked = 0;
int ra_client_hash_for(const GameItem *g, char *out, char *serial) {
    out[0] = 0; snprintf(serial, 16, "%s", g->game_id);
    if (g->platform == PLATFORM_PS1 && g->format == FORMAT_VCD) { /* PS1 em VCD: so consulta, hash ja guardado */
        snprintf(out, 33, "662181ce4944c682d1c0181cecdc5f34"); return RA_HASH_READY;
    }
    if (g->platform != PLATFORM_PS2 || g->format != FORMAT_ISO) return RA_HASH_NONE;
    if (!hash_asked++) return RA_HASH_PENDING;
    snprintf(out, 33, "2be95bb2f1b3b0a5c0d1e2f3a4b5c6d7"); return RA_HASH_READY;
}
int ra_client_hash_pending(void) { return hash_asked <= 1; }
/* Estatisticas: o favorites.c de verdade entra no teste; a volta do jogo vem do arquivo /data/igr_volta (segundos) */
void ini_boot_root(char *out, size_t n) { snprintf(out, n, "/data/mass0"); } /* fopen direto no favorites.c */
int igr_came_back(time_t *when) {
    FILE *f = fopen("/data/igr_volta", "r"); long s = 0;
    if (!f) { if (when) *when = 0; return 0; }
    if (fscanf(f, "%ld", &s) != 1) s = 0;
    fclose(f);
    if (when) *when = time(NULL) + s;
    return 1;
}
/* Biblioteca: um emulador com duas ROMs, outro sem ROMs e outro sem motor */
static EmuConsole emus[3];
int emu_get_console_count(void) { return 3; }
const EmuConsole *emu_find_console(const char *id) { for (int i = 0; i < 3; i++) if (!strcmp(emus[i].id, id)) return &emus[i]; return 0; }
void games_enter_emulator(const char *id) { emu_mode = 1; printf("[teste] games_enter_emulator %s\n", id); FILE *f = fopen("/data/emulador.txt", "w"); if (f) { fputs(id, f); fclose(f); } }
const EmuConsole *emu_get_console(int i) { return i >= 0 && i < 3 ? &emus[i] : 0; }
void emu_for_each_rom_console(const char *id, EmuRomCallback cb, void *ud) {
    if (strcmp(id, "SNES") == 0) {
        cb(&emus[0], "Aladdin (USA).sfc", "Aladdin (USA)", "Aladdin", ud);
        cb(&emus[0], "Mario \"Kart\".smc", "Mario Kart", "Mario \"Kart\"", ud);
    }
}
/* A biblioteca usa a versao com a pasta: uma ROM na pasta e outra numa subpasta */
void emu_for_each_rom_console_dir(const char *id, EmuRomDirCallback cb, void *ud) {
    if (strcmp(id, "SNES") == 0) {
        cb(&emus[0], "mass0:/EMULADORES/SNES/ROMS/", "Aladdin (USA).sfc", "Aladdin (USA)", "Aladdin", ud);
        cb(&emus[0], "mass0:/EMULADORES/SNES/ROMS/Corrida/", "Mario \"Kart\".smc", "Mario Kart", "Mario \"Kart\"", ud);
    }
}
/* Tema, idioma e video */
static ThemeDef themes[2] = { { .key = "nuld", .name = "NULD" }, { .key = "ocaso", .name = "Ocaso" } };
static int cur_theme = 0, cur_lang = 0, cur_video = 6, confirming = 0;
int theme_get_count(void) { return 2; }
const ThemeDef *theme_get(int i) { return i >= 0 && i < 2 ? &themes[i] : 0; }
const ThemeDef *theme_get_current(void) { return &themes[cur_theme]; }
int theme_get_current_index(void) { return cur_theme; }
int theme_set_current_by_index(int i) { if (i < 0 || i > 1) return -1; cur_theme = i; printf("[teste] tema -> %d\n", i); return 0; }
int i18n_get_available_count(void) { return 2; }
const char *i18n_get_available_name(int i) { return i ? "English" : "Portugues"; }
LangId i18n_get_available_id(int i) { return (LangId)i; }
int i18n_find_available_index(LangId l) { return (int)l >= 0 && (int)l < 2 ? (int)l : -1; }
void i18n_set(LangId l) { cur_lang = (int)l; printf("[teste] idioma -> %d\n", (int)l); }
LangId i18n_get(void) { return (LangId)cur_lang; }
int gfx_get_video_mode(void) { return cur_video; }
const char *gfx_video_mode_name(int m) { static char b[32]; snprintf(b, sizeof b, "Modo %d", m); return b; }
int app_video_confirm_active(void) { return confirming; }
void app_video_change(int m) { cur_video = m; confirming = 1; printf("[teste] video -> %d (confirmando)\n", m); }
void settings_remote_sync(void) { printf("[teste] settings_remote_sync\n"); }
int ini_save(const LauncherConfig *c) { printf("[teste] ini_save tema=%s lang=%d\n", c->theme, c->lang); return 1; }

int main(void) {
    mkdir("/data", 0777); mkdir("/data/mmce0", 0777); mkdir("/data/mc0", 0777); mkdir("/data/mass0", 0777); mkdir("/data/mass0/DVD", 0777); mkdir("/data/mass0/POPS", 0777); mkdir("/data/mass0/VMC", 0777);
    FILE *f = fopen("/data/mass0/DVD/Jogo Teste.iso", "wb"); fputs("iso", f); fclose(f);
    f = fopen("/data/mass0/POPS/Jogo PS1.VCD", "wb"); fputs("vcd", f); fclose(f);
    f = fopen("/data/mass0/VMC/SLUS-20946_0.bin", "wb"); fputs("vmc", f); fclose(f);
    add("Jogo Teste", "SLUS-20946", "mass0:/DVD/Jogo Teste.iso", PLATFORM_PS2);
    add("Jogo PS1 \"aspas\" ação", "SLUS-00067", "mass0:/POPS/Jogo PS1.VCD", PLATFORM_PS1);
    emus[0] = (EmuConsole){ .id = "SNES", .name = "Super Nintendo", .roms_dir = "mass0:/EMULADORES/SNES/ROMS",
                            .cover_dir = "mass0:/EMULADORES/SNES/COVER", .is_available = 1 };
    emus[1] = (EmuConsole){ .id = "MEGADRIVE", .name = "Mega Drive", .roms_dir = "mass0:/EMULADORES/MD/ROMS", .is_available = 1 };
    emus[2] = (EmuConsole){ .id = "WONDERSWAN", .name = "WonderSwan", .is_available = 0 };
    hublink_server_start();
    HubLinkStatus st; hublink_server_status(&st);
    FILE *cf = fopen("/data/codigo.txt", "w"); fputs(st.code, cf); fclose(cf);
    printf("[teste] codigo=%s\n", st.code); fflush(stdout);
    for (;;) {
        hublink_server_main_tick();
        /* O roteiro pede pelo docker exec: religar (como na volta do jogo) ou codigo novo (quadrado na tela) */
        if (access("/data/reiniciar", 0) == 0) {
            hublink_server_stop(); hublink_server_start();
            hublink_server_status(&st); cf = fopen("/data/codigo.txt", "w"); fputs(st.code, cf); fclose(cf);
            printf("[teste] religado, codigo=%s\n", st.code); fflush(stdout); unlink("/data/reiniciar");
        }
        if (access("/data/jogou", 0) == 0) { /* como o X do Meus Jogos (games.c) */
            stats_game_started("PS2|SLUS-20946"); unlink("/data/jogou");
        }
        if (access("/data/codigo_novo", 0) == 0) {
            hublink_server_new_code();
            hublink_server_status(&st); cf = fopen("/data/codigo.txt", "w"); fputs(st.code, cf); fclose(cf);
            printf("[teste] codigo novo=%s\n", st.code); fflush(stdout); unlink("/data/codigo_novo");
        }
        usleep(100000);
    }
}
