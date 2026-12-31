#include "games/neutrino.h"
#include "games/gsm.h"
#include "games/igr.h"
#include "games/launch.h"
#include "games/save_icon.h"
#include "games/ra_client.h"
#include "loader.h"
#include "util/log.h"
#include "util/watchdog.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "input/usb_pad_mgr.h"
#include "sound/sound.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "fs/hdd_manager.h"
#include "fs/vmc.h"
#include "fs/boot_installer.h"
#include "irx/irx_modules.h"
#include "util/ini.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <kernel.h>
#include <libpad.h>
#include <sifrpc.h>
#include <sbv_patches.h>
#include <elf-loader.h>
#include <fcntl.h>
#include <time.h>
#include <ps2sdkapi.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <usbhdfsd-common.h>

#define MAX_ARGS 24
#define MAX_ARG_LEN 256
#define MAX_TOTAL_ARGS_LEN 255

static const char *s_neutrino_search_paths[] = {
    /* Prioridade 1: Estrutura oficial SYS-LOAD (pasta neutrino/ ou raiz de SYS-LOAD/) */
    "mmce0:/SYS-LOAD/neutrino/neutrino.elf",
    "mmce0:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mmce0:/SYS-LOAD/neutrino.elf",
    "mmce0:/SYS-LOAD/NEUTRINO.ELF",

    "mass:/SYS-LOAD/neutrino/neutrino.elf",
    "mass:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mass:/SYS-LOAD/neutrino.elf",
    "mass:/SYS-LOAD/NEUTRINO.ELF",

    "mass0:/SYS-LOAD/neutrino/neutrino.elf",
    "mass0:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mass0:/SYS-LOAD/neutrino.elf",
    "mass0:/SYS-LOAD/NEUTRINO.ELF",

    "mass1:/SYS-LOAD/neutrino/neutrino.elf",
    "mass1:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mass1:/SYS-LOAD/neutrino.elf",
    "mass1:/SYS-LOAD/NEUTRINO.ELF",

    "mc0:/SYS-LOAD/neutrino/neutrino.elf",
    "mc0:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mc0:/SYS-LOAD/neutrino.elf",
    "mc0:/SYS-LOAD/NEUTRINO.ELF",

    "mc1:/SYS-LOAD/neutrino/neutrino.elf",
    "mc1:/SYS-LOAD/neutrino/NEUTRINO.ELF",
    "mc1:/SYS-LOAD/neutrino.elf",
    "mc1:/SYS-LOAD/NEUTRINO.ELF",

    "hdd0:+OPL/SYS-LOAD/neutrino/neutrino.elf",
    "hdd0:+OPL/SYS-LOAD/neutrino.elf",
    "hdd0:__common/SYS-LOAD/neutrino/neutrino.elf",
    "hdd0:__common/SYS-LOAD/neutrino.elf",

    "host:SYS-LOAD/neutrino/neutrino.elf",
    "host:SYS-LOAD/neutrino/NEUTRINO.ELF",
    "host:SYS-LOAD/neutrino.elf",
    "host:SYS-LOAD/NEUTRINO.ELF",
#ifdef DEBUG_BUILD
    "host:debug/SYS-LOAD/neutrino/neutrino.elf",
    "host:debug/SYS-LOAD/neutrino.elf",
#endif

    "SYS-LOAD/neutrino/neutrino.elf",
    "SYS-LOAD/neutrino/NEUTRINO.ELF",
    "SYS-LOAD/neutrino.elf",
    "SYS-LOAD/NEUTRINO.ELF",

    "./SYS-LOAD/neutrino/neutrino.elf",
    "./SYS-LOAD/neutrino.elf",

    /* Fallbacks legados e locais */
    "mass:/neutrino/neutrino.elf",
    "mass:/neutrino/NEUTRINO.ELF",
    "mass:/NEUTRINO/neutrino.elf",
    "mass:/NEUTRINO/NEUTRINO.ELF",
    "mass:/APPS/neutrino/neutrino.elf",
    "mass:/APPS/neutrino/NEUTRINO.ELF",
    "mass:/APPS/NEUTRINO/neutrino.elf",
    "mass:/APPS/NEUTRINO/NEUTRINO.ELF",

    "mass0:/neutrino/neutrino.elf",
    "mass0:/neutrino/NEUTRINO.ELF",
    "mass0:/NEUTRINO/neutrino.elf",
    "mass0:/NEUTRINO/NEUTRINO.ELF",
    "mass0:/APPS/neutrino/neutrino.elf",
    "mass0:/APPS/neutrino/NEUTRINO.ELF",
    "mass0:/APPS/NEUTRINO/neutrino.elf",
    "mass0:/APPS/NEUTRINO/NEUTRINO.ELF",

    "mass1:/neutrino/neutrino.elf",
    "hdd0:+OPL/neutrino/neutrino.elf",
    "hdd0:OPL/neutrino/neutrino.elf",
    "hdd0:__common/neutrino/neutrino.elf",
    "mmce0:/neutrino/neutrino.elf",
    "mc0:/APPS/neutrino/neutrino.elf",
    "mc1:/APPS/neutrino/neutrino.elf",
    "mc0:/NEUTRINO/NEUTRINO.ELF",
    "mc0:/NEUTRINO/neutrino.elf",
    "mc1:/NEUTRINO/NEUTRINO.ELF",
    "mc1:/NEUTRINO/neutrino.elf",
    "host:neutrino.elf",
    "host:neutrino/neutrino.elf",
    "neutrino.elf",
    "./neutrino.elf",
    NULL
};

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    unsigned char header[52];
    int rd = fread(header, 1, sizeof(header), f);
    if (rd < 52) {
        fclose(f);
        return 0;
    }
    /* Valida assinatura ELF do PS2: 0x7F 'E' 'L' 'F' */
    if (header[0] != 0x7F || header[1] != 'E' || header[2] != 'L' || header[3] != 'F') {
        fclose(f);
        return 0;
    }

    /* Evita stubs vazios de 64 bytes (o executável real do Neutrino possui mais de 100 KB) */
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fclose(f);

    if (sz > 0 && sz <= 512) {
        log_warn("neutrino: '%s' possui apenas %ld bytes (stub de placeholder)", path, sz);
        return 0;
    }

    return 1;
}

/* O Neutrino novo (NULD 1.6, modules/neutrino_hub) fica numa pasta so dele: as pecas dos dois nao se misturam */
#define OLD_DIR "SYS-LOAD/neutrino/"
#define NEW_DIR "SYS-LOAD/neutrino16/"

static int is_new_neutrino(const char *elf_path)
{
    return strstr(elf_path, NEW_DIR) != NULL;
}

static int find_new_elf(char *out_path, int max_len)
{
    for (int i = 0; s_neutrino_search_paths[i]; i++) {
        char path[128];
        const char *old = s_neutrino_search_paths[i], *dir = strstr(old, OLD_DIR);
        if (!dir)
            continue;
        snprintf(path, sizeof(path), "%.*s" NEW_DIR "%s", (int)(dir - old), old, dir + strlen(OLD_DIR));
        if (file_exists(path)) {
            if (out_path && max_len > 0)
                snprintf(out_path, max_len, "%s", path);
            log_info("Neutrino novo localizado em: %s", path);
            return 0;
        }
    }
    return -1;
}

int neutrino_find_elf(char *out_path, int max_len)
{
    int i;
    const LauncherConfig *sys = ini_get();
    if (sys && sys->neutrino_new && find_new_elf(out_path, max_len) == 0)
        return 0;
    if (sys && sys->neutrino_new)
        log_warn("Neutrino novo: a pasta " NEW_DIR " nao foi encontrada, vale o atual");
    for (i = 0; s_neutrino_search_paths[i]; i++) {
        if (file_exists(s_neutrino_search_paths[i])) {
            if (out_path && max_len > 0) {
                snprintf(out_path, max_len, "%s", s_neutrino_search_paths[i]);
            }
            log_info("neutrino.elf localizado em: %s", s_neutrino_search_paths[i]);
            return 0;
        }
    }
    log_warn("neutrino.elf nao foi encontrado na pasta SYS-LOAD nem nos caminhos padrao");
    return -1;
}

/* 1 se o texto aparece no arquivo. O primeiro caractere de needle nao pode se repetir dentro dele. */
static int file_contains(const char *path, const char *needle)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;

    size_t nlen = strlen(needle);
    size_t match = 0;
    unsigned char buf[1024];
    size_t rd;
    int found = 0;

    while ((rd = fread(buf, 1, sizeof(buf), f)) > 0) {
        for (size_t i = 0; i < rd; i++) {
            if (buf[i] == (unsigned char)needle[match]) {
                match++;
                if (match == nlen) {
                    found = 1;
                    break;
                }
            } else {
                match = (buf[i] == (unsigned char)needle[0]) ? 1 : 0;
            }
        }
        if (found) break;
    }
    fclose(f);
    return found;
}

int neutrino_supports_gsm(void)
{
    static int s_cached = -1, s_for_new = -1;
    const LauncherConfig *sys = ini_get();
    int want_new = sys ? sys->neutrino_new : 0;
    if (s_cached >= 0 && s_for_new == want_new) return s_cached;

    char elf_path[256];
    if (neutrino_find_elf(elf_path, sizeof(elf_path)) != 0) {
        return 0;
    }

    s_for_new = want_new;
    s_cached = file_contains(elf_path, "-gsm=");
    log_info("Neutrino: suporte a -gsm= %s em '%s'", s_cached ? "CONFIRMADO" : "AUSENTE", elf_path);
    return s_cached;
}

static const char *s_opl_search_paths[] = {
    /* Prioridade 1: Estrutura oficial SYS-LOAD (pasta SYS-LOAD/opl/) */
    "mass:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mass:/SYS-LOAD/opl/opnps2ld.elf",
    "mass0:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mass0:/SYS-LOAD/opl/opnps2ld.elf",
    "mass1:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mass1:/SYS-LOAD/opl/opnps2ld.elf",
    "mc0:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mc0:/SYS-LOAD/opl/opnps2ld.elf",
    "mc1:/SYS-LOAD/opl/OPNPS2LD.ELF",
    "mc1:/SYS-LOAD/opl/opnps2ld.elf",
    "hdd0:+OPL/SYS-LOAD/opl/OPNPS2LD.ELF",
    "hdd0:+OPL/SYS-LOAD/opl/opnps2ld.elf",
    "pfs1:SYS-LOAD/opl/OPNPS2LD.ELF",
    "pfs1:SYS-LOAD/opl/opnps2ld.elf",
    "host:SYS-LOAD/opl/OPNPS2LD.ELF",
    "host:SYS-LOAD/opl/opnps2ld.elf",
    "host:debug/SYS-LOAD/opl/OPNPS2LD.ELF",
    "host:debug/SYS-LOAD/opl/opnps2ld.elf",
    "SYS-LOAD/opl/OPNPS2LD.ELF",
    "SYS-LOAD/opl/opnps2ld.elf",
    "./SYS-LOAD/opl/OPNPS2LD.ELF",
    "./SYS-LOAD/opl/opnps2ld.elf",

    /* Fallbacks legados e tradicionais */
    "mass:/APPS/OPNPS2LD.ELF",
    "mass0:/APPS/OPNPS2LD.ELF",
    "mass:/APPS/opnps2ld.elf",
    "mass0:/APPS/opnps2ld.elf",
    "mass:/OPNPS2LD.ELF",
    "mass0:/OPNPS2LD.ELF",
    "mc0:/APPS/OPNPS2LD.ELF",
    "mc0:/APPS/opnps2ld.elf",
    "mc1:/APPS/OPNPS2LD.ELF",
    "hdd0:+OPL/APPS/OPNPS2LD.ELF",
    "hdd0:+OPL/OPNPS2LD.ELF",
    "pfs1:APPS/OPNPS2LD.ELF",
    "pfs1:OPNPS2LD.ELF",
    "host:APPS/OPNPS2LD.ELF",
    "host:OPNPS2LD.ELF",
    NULL
};

int opl_find_elf(char *out_path, int max_len)
{
    int i;
    for (i = 0; s_opl_search_paths[i]; i++) {
        if (file_exists(s_opl_search_paths[i])) {
            if (out_path && max_len > 0) {
                snprintf(out_path, max_len, "%s", s_opl_search_paths[i]);
            }
            log_info("OPNPS2LD.ELF (OPL) localizado em: %s", s_opl_search_paths[i]);
            return 0;
        }
    }
    log_warn("OPNPS2LD.ELF (OPL) nao foi encontrado nos dispositivos padrao");
    return -1;
}

/* OPL de menu (RiptOPL do higorhgon), que abre um jogo por argumentos: "<arquivo> <ID> <CD|DVD> bdm" ou
 * "... mmce <slot>" (ref_OPLarg/higorhgon-OPL/src/opl.c:5602-5636). O SYS-LOAD/opl/OPNPS2LD.ELF do pacote e o
 * lancador SMB (sysload-opl-launcher): sem argumentos ele so mostra "Uso: ..." e para
 * (sysload-opl-launcher/src/sysload/main.c:439-445). Ate a 1.0.90 o HUB abria esse lancador para os jogos do
 * pendrive: era a tela preta do OPL. */
static const char *s_opl_gui_names[] = {
    "SYS-LOAD/opl/RIPTOPL.ELF",
    "SYS-LOAD/opl/OPNPS2LD.ELF",
    NULL
};

static const char *s_opl_gui_roots[] = {
    "mmce0:/", "mmce1:/", "mass:/", "mass0:/", "mass1:/", "mc0:/", "mc1:/", "host:", "host:debug/", NULL
};

static int opl_is_smb_launcher(const char *path)
{
    return file_contains(path, "OPL SMB Launcher");
}

int opl_gui_find_elf(char *out_path, int max_len)
{
    extern char g_boot_path[256];
    char cand[320];

    for (int n = 0; s_opl_gui_names[n]; n++) {
        /* Primeiro a pasta de onde o HUB abriu (no console de teste, o cartao do MMCE) */
        if (g_boot_path[0]) {
            char base[256];
            snprintf(base, sizeof(base), "%s", g_boot_path);
            char *slash = strrchr(base, '/');
            if (slash) {
                slash[1] = '\0';
            } else {
                char *colon = strchr(base, ':');
                if (colon) colon[1] = '\0'; else base[0] = '\0';
            }
            if (base[0]) {
                snprintf(cand, sizeof(cand), "%s%s", base, s_opl_gui_names[n]);
                if (file_exists(cand) && !opl_is_smb_launcher(cand)) goto achou;
            }
        }
        for (int r = 0; s_opl_gui_roots[r]; r++) {
            snprintf(cand, sizeof(cand), "%s%s", s_opl_gui_roots[r], s_opl_gui_names[n]);
            if (file_exists(cand)) {
                if (opl_is_smb_launcher(cand)) {
                    log_info("OPL: %s e o lancador SMB, nao o OPL de menu; pulando", cand);
                    continue;
                }
                goto achou;
            }
        }
    }
    /* Caminhos antigos (APPS, raiz), sem o lancador SMB */
    for (int i = 0; s_opl_search_paths[i]; i++) {
        if (file_exists(s_opl_search_paths[i]) && !opl_is_smb_launcher(s_opl_search_paths[i])) {
            snprintf(cand, sizeof(cand), "%s", s_opl_search_paths[i]);
            goto achou;
        }
    }
    log_warn("OPL: nenhum OPL de menu encontrado (SYS-LOAD/opl/RIPTOPL.ELF; HUB aberto de '%s')", g_boot_path);
    return -1;

achou:
    if (out_path && max_len > 0)
        snprintf(out_path, max_len, "%s", cand);
    log_info("OPL de menu localizado em: %s", cand);
    return 0;
}

static void convert_to_neutrino_dvd_arg(const char *full_path, GameDevice dev, char *out_arg, int max_len)
{
    /* Converte mass[N]:/DVD/Game.iso -> usb:DVD/Game.iso ou mx4sio:DVD/Game.iso */
    if (strncmp(full_path, "mass", 4) == 0) {
        const char *p = full_path + 4;
        if (*p >= '0' && *p <= '9') p++;
        if (*p == ':') {
            p++;
            if (*p == '/') p++;
            const char *drv = (dev == DEV_MX4SIO) ? "mx4sio" : "usb";
            snprintf(out_arg, max_len, "-dvd=%s:%s", drv, p);
            return;
        }
    }
    /* mmce0:/DVD/Game.iso -> mmce:DVD/Game.iso */
    if (strncmp(full_path, "mmce", 4) == 0) {
        const char *p = strchr(full_path, ':');
        if (p) {
            p++;
            if (*p == '/') p++;
            snprintf(out_arg, max_len, "-dvd=mmce:%s", p);
            return;
        }
    }
    if (strncmp(full_path, "host:", 5) == 0) {
        snprintf(out_arg, max_len, "-dvd=host:%s", full_path + 5);
    } else if (strncmp(full_path, "smb:/", 5) == 0) {
        snprintf(out_arg, max_len, "-dvd=smb:%s", full_path + 5);
    } else {
        snprintf(out_arg, max_len, "-dvd=%.*s", max_len - 6, full_path);
    }
}

static NeutrinoError s_error;

const NeutrinoError *neutrino_last_error(void)
{
    return &s_error;
}

/* Em USB e MX4SIO o Neutrino nao usa mais o sistema de arquivos depois que o jogo comeca: le os setores por
 * uma tabela de no maximo 64 pedacos, somando o ISO e os Memory Cards virtuais (README.md do Neutrino, "Block
 * device fragmentation"). Acima disso ele desiste e o console cai no menu do PS2. O MMCE nao tem esse limite. */
#define NEUTRINO_MAX_FRAGS 64

/* Em quantos pedacos o arquivo esta, ou -1 se nao deu para saber. So para massN: (bdmfs_fatfs): com buffer vazio
 * o driver conta sem escrever nada. Outros drivers respondem sucesso a pedidos que nao conhecem. */
static int count_fragments(const char *path)
{
    if (strncmp(path, "mass", 4) != 0)
        return -1;
    int bus = sio2_path_uses_bus(path);
    clock_t t0 = clock();
    int n = -1;
    if (bus) sio2_lock();
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        n = fileXioIoctl2(ps2sdk_get_iop_fd(fd), USBMASS_IOCTL_GET_FRAGLIST, NULL, 0, NULL, 0);
        close(fd);
    }
    if (bus) sio2_unlock();
    log_info("Neutrino: '%s' esta em %d pedaco(s) (%d ms)", path, n,
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC));
    return n;
}

/* ─── Jogos da rede (SMB) ──────────────────────────────────────────────────────
 * neutrino-smb.elf e o carregador do Neutrino atual com o driver SMB, na mesma pasta dele
 * (modules/neutrino_hub/montar_rede.sh). Os outros jogos continuam no neutrino.elf. */

static int find_smb_elf(char *out_path, int max_len)
{
    for (int i = 0; s_neutrino_search_paths[i]; i++) {
        char path[128];
        const char *old = s_neutrino_search_paths[i], *dir = strstr(old, OLD_DIR);
        if (!dir)
            continue;
        snprintf(path, sizeof(path), "%.*s" OLD_DIR "neutrino-smb.elf", (int)(dir - old), old);
        if (file_exists(path)) {
            snprintf(out_path, max_len, "%s", path);
            return 0;
        }
    }
    return -1;
}

#define NEUTRINO_SMB_MAX_PATH 127 /* SMB_NAME_MAX do smb_conn.h do Neutrino */

int neutrino_smb_can_run(const GameItem *game, char *why, int max_len)
{
    const LauncherConfig *cfg = ini_get();
    const char *ext = strrchr(game->path, '.'), *w = NULL;
    int a, b, c, d;
    char x, elf[256];

    if (ext && strcasecmp(ext, ".zso") == 0)
        w = "Jogo ZSO: abrindo pelo OPL";
    else if (!cfg || cfg->smb_proto != 0)
        w = "Rede em SMB1: abrindo pelo OPL";
    else if (sscanf(cfg->smb_server, "%d.%d.%d.%d%c", &a, &b, &c, &d, &x) != 4)
        w = "Servidor por nome, sem IP: abrindo pelo OPL";
    else if (strlen(game->path) > NEUTRINO_SMB_MAX_PATH + 5)
        w = "Nome do jogo longo demais para o Neutrino: abrindo pelo OPL";
    else if (find_smb_elf(elf, sizeof(elf)) != 0)
        w = "Falta SYS-LOAD/neutrino/neutrino-smb.elf: abrindo pelo OPL";
    if (w)
        log_warn("Neutrino pela rede: %s", w);
    snprintf(why, max_len, "%s", w ? w : "");
    return !w;
}

/* Texto entre aspas de um arquivo TOML */
static void toml_text(char *out, int max_len, const char *in)
{
    int n = 0;
    for (; *in && n < max_len - 2; in++) {
        if (*in == '"' || *in == '\\')
            out[n++] = '\\';
        out[n++] = *in;
    }
    out[n] = '\0';
}

/* O Neutrino le o endereco e o login de config/bsd-smb.toml. Como no conf_network.cfg do OPL, a senha fica nesse
 * arquivo, nunca no log. So grava se mudou. */
static int write_smb_config(const char *elf_path)
{
    const LauncherConfig *cfg = ini_get();
    char path[300], user[64], pass[64], share[64], login[448];
    static char text[1536], old[1536];

    snprintf(path, sizeof(path), "%s", elf_path);
    char *slash = strrchr(path, '/');
    if (!slash) return -1;
    snprintf(slash + 1, sizeof(path) - (slash + 1 - path), "config/bsd-smb.toml");

    toml_text(user, sizeof(user), cfg->smb_user[0] ? cfg->smb_user : "guest");
    toml_text(pass, sizeof(pass), cfg->smb_password);
    toml_text(share, sizeof(share), cfg->smb_share[0] ? cfg->smb_share : "ps2smb");
    const char *ip = net_manager_get_ip();
    int port = (cfg->smb_port > 0 && cfg->smb_port != 139) ? cfg->smb_port : 445; /* 139 e do SMB1 */
    snprintf(login, sizeof(login),
             "args = [\"ip=%s\", \"mask=%s\", \"gw=%s\", \"srv=%s\", \"port=%d\", \"user=%s\", \"pass=%s\", \"share=%s\"]\n",
             ip, net_manager_get_netmask(), net_manager_get_gateway(), cfg->smb_server, port, user, pass, share);
    int len = snprintf(text, sizeof(text),
             "# Gravado pelo PS2 HUB ao abrir um jogo da rede\n"
             "name = \"SMB driver\"\n"
             "depends = [\"i_dev9_hidden\"]\n"
             "[[module]]\nfile = \"iomanX.irx\"\nenv = [\"LE\"]\n"
             "[[module]]\nfile = \"fileXio.irx\"\nenv = [\"LE\"]\n"
             "[[module]]\nfile = \"smap_smb.irx\"\nenv = [\"LE\", \"EE\"]\n"
             "[[module]]\nfile = \"ministack_smb.irx\"\nargs = [\"ip=%s\"]\nenv = [\"LE\", \"EE\"]\n"
             "[[module]]\nfile = \"smb_ioman.irx\"\n%senv = [\"LE\"]\n"
             "[[module]]\nfile = \"smb_fhi.irx\"\n%senv = [\"EE\"]\n", ip, login, login);
    if (len <= 0 || len >= (int)sizeof(text)) return -1;

    int bus = sio2_path_uses_bus(path), ok, same = 0;
    if (bus) sio2_lock();
    FILE *f = fopen(path, "rb");
    if (f) {
        same = (int)fread(old, 1, sizeof(old), f) == len && memcmp(old, text, len) == 0;
        fclose(f);
    }
    ok = same;
    if (!same && (f = fopen(path, "wb"))) {
        ok = (int)fwrite(text, 1, len, f) == len;
        ok &= fclose(f) == 0;
    }
    if (bus) sio2_unlock();
    memset(text, 0, sizeof(text));
    memset(old, 0, sizeof(old));
    memset(login, 0, sizeof(login));
    memset(pass, 0, sizeof(pass));
    log_info("Neutrino pela rede: %s %s (PS2 %s, servidor %s:%d/%s)", path,
             same ? "ja estava em dia" : ok ? "gravado" : "NAO gravado", ip, cfg->smb_server, port, share);
    return ok ? 0 : -1;
}

static const char *s_title;

static void writing_ee_core(void)
{
    launch_show_note(s_title, "ATUALIZANDO O NEUTRINO...", "So na primeira vez desta versao do HUB. Nao desligue.");
}

int neutrino_launch(const GameItem *game, const GameConfig *cfg)
{
    char elf_path[256];
    char args_storage[MAX_ARGS][MAX_ARG_LEN];
    char *argv[MAX_ARGS + 1];
    int argc = 0;
    int total_len = 0;
    int i;

    if (!game)
        return -1;

    memset(&s_error, 0, sizeof(s_error));

    const int smb = (game->device == DEV_SMB || strncmp(game->path, "smb:", 4) == 0);
    if ((smb ? find_smb_elf(elf_path, sizeof(elf_path)) : neutrino_find_elf(elf_path, sizeof(elf_path))) != 0) {
        log_error("Impossivel iniciar: neutrino.elf nao encontrado!");
        return -1;
    }
    if (smb && !net_manager_is_connected()) {
        snprintf(s_error.title, sizeof(s_error.title), "Rede desligada");
        snprintf(s_error.line1, sizeof(s_error.line1), "O jogo esta na rede e o PS2 nao esta conectado.");
        snprintf(s_error.line2, sizeof(s_error.line2), "Confira o cabo e Configuracoes > Rede.");
        return -2;
    }
    if (smb) {
        launch_show(game->title, "CONFERINDO O PC DOS JOGOS...");
        if (!smb_manager_server_answers()) {
            snprintf(s_error.title, sizeof(s_error.title), "Sem acesso ao PC dos jogos");
            snprintf(s_error.line1, sizeof(s_error.line1), "Endereco: %.40s", ini_get()->smb_server);
            snprintf(s_error.line2, sizeof(s_error.line2), "Confira o PC, o endereco, o usuario e a senha.");
            return -2;
        }
    }

    /* Antes de parar qualquer tarefa: se o jogo nao tem como abrir, o HUB explica e continua */
    int iso_frags = 0;
    if (strncmp(game->path, "mass", 4) == 0) {
        launch_show(game->title, "CONFERINDO O ARQUIVO...");
        iso_frags = count_fragments(game->path);
        if (iso_frags > NEUTRINO_MAX_FRAGS) {
            log_warn("Neutrino: jogo recusado, %d pedacos (limite %d)", iso_frags, NEUTRINO_MAX_FRAGS);
            snprintf(s_error.title, sizeof(s_error.title), "Jogo em muitos pedacos");
            snprintf(s_error.line1, sizeof(s_error.line1), "O arquivo esta em %d pedacos. O Neutrino aceita %d.",
                     iso_frags, NEUTRINO_MAX_FRAGS);
            snprintf(s_error.line2, sizeof(s_error.line2), "No PC: copie o jogo, apague e copie de volta");
            snprintf(s_error.line3, sizeof(s_error.line3), "No cartao do MMCE nao existe esse limite.");
            return -2;
        }
        if (iso_frags < 0)
            iso_frags = 0; /* nao deu para contar: segue, como ate a 1.0.86 */
    }

    /* Para as tarefas de fundo antes de gravar no memory card e de preparar os argumentos */
    const int new_core = is_new_neutrino(elf_path);
    const char *starting = new_core ? "INICIANDO COM O NEUTRINO NOVO..." : "INICIANDO COM NEUTRINO...";
    const char *igr_note = "Para voltar ao HUB no jogo: L1+L2+R1+R2+START+SELECT";
    launch_show_note(game->title, starting, igr_note);
    launch_stop_tasks("Neutrino");

    if (smb && write_smb_config(elf_path) != 0) {
        snprintf(s_error.title, sizeof(s_error.title), "Nao gravou a rede do Neutrino");
        snprintf(s_error.line1, sizeof(s_error.line1), "Arquivo: SYS-LOAD/neutrino/config/bsd-smb.toml");
        snprintf(s_error.line2, sizeof(s_error.line2), "Confira se ha espaco e se o cartao aceita gravar.");
        launch_resume_tasks();
        return -2;
    }

    /* Volta ao HUB pelos botoes: programa do memory card, se houver, senao menu do PS2 */
    const char *igr_exit = "rom0:OSDSYS";
    int on_mc0 = launch_prepare_return(game->title, starting);
    s_title = game->title;
    int igr = new_core ? igr_check_new_core(elf_path) : igr_prepare_ee_core(elf_path, writing_ee_core);
    if (!igr) {
        igr_note = new_core ? "Volta ao HUB desligada: copie a pasta SYS-LOAD/neutrino16"
                            : "Volta ao HUB desligada: copie a pasta SYS-LOAD/neutrino";
        log_warn("Volta ao HUB: botoes desligados neste jogo; com outro ee_core.elf eles podem travar o console");
    } else if (on_mc0) {
        igr_exit = "mc0:/BOOT/BOOT.ELF";
    } else if (!mx4sio_is_loaded() && boot_installer_is_installed(1)) { /* com o MX4SIO, mc1: nao responde */
        igr_exit = "mc1:/BOOT/BOOT.ELF";
    } else {
        igr_note = "Sem o BOOT.ELF do HUB no memory card: os botoes levam ao menu do PS2";
    }

    /* argv[0] = caminho do executável para o SifLoadElf carregar */
    strncpy(args_storage[argc], elf_path, MAX_ARG_LEN - 1);
    args_storage[argc][MAX_ARG_LEN - 1] = '\0';
    argv[argc] = args_storage[argc];
    argc++;

    /* argv[1] = argv[0] do Neutrino ("" significa herdar o mesmo do arquivo) */
    strncpy(args_storage[argc], "", MAX_ARG_LEN - 1);
    args_storage[argc][MAX_ARG_LEN - 1] = '\0';
    argv[argc] = args_storage[argc];
    argc++;

    /* -bsd= e -bsdfs= */
    const char *bsd = "usb";
    if (strncmp(game->path, "mmce", 4) == 0 || game->device == DEV_MMCE)
        bsd = "mmce"; /* sistema de arquivos: sem -bsdfs */
    else if (strncmp(game->path, "hdd0:", 5) == 0 || game->device == DEV_HDD)
        bsd = "ata";
    else if (smb)
        bsd = "smb"; /* sistema de arquivos: sem -bsdfs */
    else if (game->device == DEV_MX4SIO) /* pela midia, nao pela letra: mass1: pode ser um segundo pendrive */
        bsd = "mx4sio";
    else if (strncmp(game->path, "mass:", 5) == 0 || strncmp(game->path, "mass0:", 6) == 0 || game->device == DEV_USB)
        bsd = "usb";
    else if (strncmp(game->path, "host:", 5) == 0 || game->device == DEV_HOST)
        bsd = "host";

    snprintf(args_storage[argc], MAX_ARG_LEN, "-bsd=%s", bsd);
    argv[argc] = args_storage[argc];
    argc++;

    if (strcmp(bsd, "mmce") != 0 && !smb) { /* -bsdfs so vale para dispositivos de bloco (README do Neutrino) */
        snprintf(args_storage[argc], MAX_ARG_LEN, "-bsdfs=exfat");
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* -dvd=<driver>:<caminho> */
    convert_to_neutrino_dvd_arg(game->path, game->device, args_storage[argc], MAX_ARG_LEN);
    argv[argc] = args_storage[argc];
    argc++;

    /* -mc0=<device>:VMC/<file> (Virtual Memory Card no Slot 1 via mc_emu) */
    LauncherConfig *sys_cfg = ini_get();
    VmcMode vmc_mode = VMC_MODE_PER_GAME;
    if (sys_cfg) {
        vmc_mode = (VmcMode)sys_cfg->vmc_mode;
    }
    if (cfg) {
        if (cfg->mc_mode == 1) vmc_mode = VMC_MODE_PER_GAME;
        else if (cfg->mc_mode == 2) vmc_mode = VMC_MODE_DISABLED;
        else if (cfg->mc_mode == 3) vmc_mode = VMC_MODE_SHARED;
    }

    if (smb && vmc_mode != VMC_MODE_DISABLED) {
        log_info("Neutrino pela rede: sem cartao virtual (VMC), vale o cartao fisico");
        vmc_mode = VMC_MODE_DISABLED;
    }

    if (vmc_mode != VMC_MODE_DISABLED &&
        (game->device == DEV_USB || game->device == DEV_MX4SIO || game->device == DEV_HOST)) {
        char vmc_arg[128];
        char root_dev_buf[16] = "mass:";
        const char *root_dev = root_dev_buf;
        if (game->device == DEV_HOST) {
            root_dev = "host:";
        } else if (strncmp(game->path, "mass", 4) == 0 &&
                   game->path[4] >= '0' && game->path[4] <= '3' && game->path[5] == ':') {
            snprintf(root_dev_buf, sizeof(root_dev_buf), "mass%c:", game->path[4]);
        } else if (game->device == DEV_MX4SIO) {
            int mx_unit = mx4sio_get_unit();
            snprintf(root_dev_buf, sizeof(root_dev_buf), "mass%d:", mx_unit >= 0 ? mx_unit : 1);
        }

        int vmc_res = vmc_prepare_for_game(root_dev, game->game_id, game->title,
                                           vmc_mode, vmc_arg, sizeof(vmc_arg));
        if (vmc_res == 1) {
            /* vmc_arg = "usb:VMC/<arquivo>"; o HUB ve o mesmo arquivo em "massN:VMC/<arquivo>" */
            const char *vmc_rel = strchr(vmc_arg, ':');
            char vmc_path[160];
            snprintf(vmc_path, sizeof(vmc_path), "%s%s", root_dev, vmc_rel ? vmc_rel + 1 : vmc_arg);
            int vmc_frags = (iso_frags > 0) ? count_fragments(vmc_path) : 0;
            if (vmc_frags > 0 && iso_frags + vmc_frags > NEUTRINO_MAX_FRAGS) {
                log_warn("Neutrino: jogo recusado, %d + %d pedacos (limite %d)", iso_frags, vmc_frags, NEUTRINO_MAX_FRAGS);
                snprintf(s_error.title, sizeof(s_error.title), "Memory Card em pedacos");
                snprintf(s_error.line1, sizeof(s_error.line1), "Jogo (%d) + Memory Card virtual (%d): o limite e %d.",
                         iso_frags, vmc_frags, NEUTRINO_MAX_FRAGS);
                snprintf(s_error.line2, sizeof(s_error.line2), "No PC: copie %.40s, apague e copie de volta",
                         vmc_rel ? vmc_rel + 1 : vmc_arg);
                snprintf(s_error.line3, sizeof(s_error.line3), "Ou em Triangulo, Memory Card: escolha Fisica.");
                launch_resume_tasks();
                return -2;
            }
            snprintf(args_storage[argc], MAX_ARG_LEN, "-mc0=%s", vmc_arg);
            argv[argc] = args_storage[argc];
            argc++;
            log_info("Neutrino VMC mapeada: -mc0=%s (Slot 1 virtual, Slot 2 fisico)", vmc_arg);
        } else if (vmc_res < 0) {
            log_warn("Neutrino: falha ao preparar VMC. Prosseguindo com Memory Card fisico.");
        }
    } else if (vmc_mode == VMC_MODE_DISABLED) {
        log_info("Neutrino: Memory Card fisico selecionado (nenhum -mc0 passado)");
    }

    /* -qb (Quick Boot): usa os drivers que o HUB ja carregou. No MX4SIO vale sempre: sem ele o jogo nao abriu
     * num SCPH-70012 (RiptOPL, src/platform/sysneutrino.cpp:1332). */
    if (!smb && (!cfg || cfg->fast_boot || game->device == DEV_MX4SIO)) { /* na rede o Neutrino precisa carregar o driver dele */
        snprintf(args_storage[argc], MAX_ARG_LEN, "-qb");
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* Deriva argumentos de GC */
    char eff_gc[16] = {0};
    if (cfg) {
        char dummy_gsm[32];
        game_config_build_args(cfg, dummy_gsm, sizeof(dummy_gsm), eff_gc, sizeof(eff_gc));
    }

    /* -gc=<modos de compatibilidade> */
    if (eff_gc[0] != '\0') {
        snprintf(args_storage[argc], MAX_ARG_LEN, "-gc=%s", eff_gc);
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* -igr: L1+L2+R1+R2+START+SELECT (0x0F09) encerra o jogo e abre -igrexit. Ate a 1.0.86 era -igrmenu, que
     * desenha um menu por cima do jogo: o NULD so o comprovou no console com o video forcado em 480p
     * (docs/sources.md, "Volta ao HUB durante o jogo"). */
    if (igr) {
        snprintf(args_storage[argc], MAX_ARG_LEN, "-igr=0x0f09");
        argv[argc] = args_storage[argc];
        argc++;

        snprintf(args_storage[argc], MAX_ARG_LEN, "-igrexit=%s", igr_exit);
        argv[argc] = args_storage[argc];
        argc++;
    }

    /* -igroff: combo de desligamento do console (L1+L2+R1+R2+L3+R3 = 0x0F06) */
    snprintf(args_storage[argc], MAX_ARG_LEN, "-igroff=0x0f06");
    argv[argc] = args_storage[argc];
    argc++;

    /* Conquistas: o agente do Neutrino do NULD (raagent.irx) manda a memoria ao cliente no celular. A rede do HUB
     * ainda esta ligada aqui; ela desliga logo antes do run_loader. */
    if (game->platform == PLATFORM_PS2 && sys_cfg && sys_cfg->ra_enabled && !new_core && !smb && argc + 2 <= MAX_ARGS) {
        if (!file_contains(elf_path, "-ra=")) {
            log_warn("Conquistas: este neutrino.elf nao aceita -ra= (precisa do Neutrino do pacote)");
        } else {
            launch_show_note(game->title, "PREPARANDO AS CONQUISTAS...", igr_note);
            char cfg_arg[16], ra_arg[MAX_ARG_LEN];
            if (ra_client_prepare_launch(game, elf_path, cfg_arg, sizeof(cfg_arg), ra_arg, sizeof(ra_arg))) {
                snprintf(args_storage[argc], MAX_ARG_LEN, "%s", cfg_arg);
                argv[argc] = args_storage[argc];
                argc++;
                snprintf(args_storage[argc], MAX_ARG_LEN, "%s", ra_arg);
                argv[argc] = args_storage[argc];
                argc++;
            }
        }
    }

    /* Calcula tamanho atual antes de decidir adicionar -gsm= */
    for (i = 1; i < argc; i++) {
        total_len += (int)strlen(argv[i]) + 1;
    }

    /* -gsm=<v>[:<c>] somente para jogos PS2, se suportado pelo neutrino.elf e dentro do limite de 255 chars */
    if (game->platform == PLATFORM_PS2 && neutrino_supports_gsm()) {
        const char *gkey = (game->game_id[0]) ? game->game_id : game->filename;
        GsmGameSetting game_gsm;
        gsm_game_load(gkey, &game_gsm);

        GsmSetting eff_gsm_set;
        gsm_resolve(sys_cfg ? &sys_cfg->gsm_global : NULL, &game_gsm, &eff_gsm_set);

        char gsm_arg[24] = {0};
        if (gsm_format_arg(&eff_gsm_set, gsm_arg, sizeof(gsm_arg))) {
            int gsm_len = (int)strlen(gsm_arg) + 1;
            if (total_len + gsm_len <= MAX_TOTAL_ARGS_LEN && argc < MAX_ARGS) {
                snprintf(args_storage[argc], MAX_ARG_LEN, "%s", gsm_arg);
                argv[argc] = args_storage[argc];
                argc++;
                total_len += gsm_len;
            } else {
                log_warn("Neutrino: linha de comando excederia %d chars (%d + %d). Lancando SEM %s!",
                         MAX_TOTAL_ARGS_LEN, total_len, gsm_len, gsm_arg);
            }
        }
    }

    argv[argc] = NULL;

    if (total_len > MAX_TOTAL_ARGS_LEN) {
        log_warn("Argumentos do Neutrino excedem %d caracteres (%d).",
                 MAX_TOTAL_ARGS_LEN, total_len);
    }

    log_info("Iniciando Neutrino com %d argumentos:", argc);
    for (i = 0; i < argc; i++) {
        log_info("  argv[%d] = %s", i, argv[i]);
    }

    if (usb_pad_mgr_get_profile_count() > 0) {
        log_info("PADEMU: Aviso - Neutrino nao suporta PADEMU diretamente. Para jogar com controle USB, selecione o runner OPL nas opcoes do jogo.");
    }

    launch_show_note(game->title, starting, igr_note);
    if (!igr)
        usleep(3000000); /* tempo para ler: so acontece ate a pasta ser copiada */

    /* As tarefas de fundo ja pararam: agora SMB, rede e HD */
    smb_manager_shutdown();
    net_manager_shutdown();

    launch_release_hdd(game->title);

    /* ATENÇÃO: NÃO reiniciar a IOP!
     * O Neutrino com -qb depende dos drivers de armazenamento USB (usbd, usbmass_bd, bdm, fatfs)
     * e do fileXio permanecerem carregados e ativos no IOP da fase de boot.
     */
    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    log_info("Neutrino: Executando run_loader com %d argumentos (IOP preservado)...", argc);
    run_loader(argc, argv);

    /* Se o run_loader retornar, tenta fallback com LoadELFFromFile */
    log_warn("Neutrino: run_loader retornou. Tentando fallback LoadELFFromFile...");
    sbv_patch_disable_prefix_check();
    int ret = LoadELFFromFile(elf_path, argc - 1, argv + 1);
    if (ret <= 0) {
        char alt_path[320];
        if (strncmp(elf_path, "mass:/", 6) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass0:/%s", elf_path + 6);
            LoadELFFromFile(alt_path, argc - 1, argv + 1);
        } else if (strncmp(elf_path, "mass0:/", 7) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass:/%s", elf_path + 7);
            LoadELFFromFile(alt_path, argc - 1, argv + 1);
        }
        LoadExecPS2(elf_path, argc - 1, argv + 1);
    }
    return 0;
}

int opl_launch(const GameItem *game, const GameConfig *cfg)
{
    char elf_path[256];

    if (!game)
        return -1;

    if (opl_gui_find_elf(elf_path, sizeof(elf_path)) != 0) {
        log_error("Impossivel iniciar: OPL de menu (SYS-LOAD/opl/RIPTOPL.ELF) nao encontrado!");
        return -1;
    }

    /* Mensagem antes de gravar os arquivos do OPL: gravar em mc0: pode levar segundos */
    launch_show(game->title, "INICIANDO COM OPL...");

    launch_stop_tasks("OPL");

    /* 1. Identifica prefixo do dispositivo (ex.: "mass:", "mass0:", "mass1:", "mass2:", "host:") */
    char dev_prefix[32] = "mass:";
    if (strncmp(game->path, "mass", 4) == 0 &&
        game->path[4] >= '0' && game->path[4] <= '3' && game->path[5] == ':') {
        snprintf(dev_prefix, sizeof(dev_prefix), "mass%c:", game->path[4]);
    }
    else if (strncmp(game->path, "mmce", 4) == 0 &&
             (game->path[4] == '0' || game->path[4] == '1') && game->path[5] == ':') {
        /* O OPL le o CFG do jogo em mmce<slot>:/CFG (higorhgon-OPL/src/opl.c, autoLaunchMMCEGame). Ate a 1.0.90 o
         * CFG de um jogo do cartao do MMCE ia para mass:/CFG. */
        snprintf(dev_prefix, sizeof(dev_prefix), "mmce%c:", game->path[4]);
    }
    else if (strncmp(game->path, "host:", 5) == 0)  strncpy(dev_prefix, "host:", sizeof(dev_prefix) - 1);
    else if (strncmp(game->path, "hdd0:", 5) == 0)  strncpy(dev_prefix, "hdd0:", sizeof(dev_prefix) - 1);

    /* 2. Grava/atualiza CFG/<ID>.cfg no mesmo dispositivo */
    char cfg_dir[64];
    snprintf(cfg_dir, sizeof(cfg_dir), "%s/CFG", dev_prefix);
    mkdir(cfg_dir, 0777);

    char cfg_path[128];
    snprintf(cfg_path, sizeof(cfg_path), "%s/CFG/%s.cfg", dev_prefix, game->game_id);

    /* Backup preventivo se o arquivo existir e não houver .bak */
    char bak_path[136];
    snprintf(bak_path, sizeof(bak_path), "%s.bak", cfg_path);
    FILE *exist_f = fopen(cfg_path, "r");
    char *old_cfg_data = NULL;
    long old_sz = 0;
    if (exist_f) {
        fseek(exist_f, 0, SEEK_END);
        old_sz = ftell(exist_f);
        fseek(exist_f, 0, SEEK_SET);
        if (old_sz > 0 && old_sz < 64 * 1024) {
            old_cfg_data = (char *)malloc(old_sz + 1);
            if (old_cfg_data) {
                fread(old_cfg_data, 1, old_sz, exist_f);
                old_cfg_data[old_sz] = '\0';
            }
        }
        fclose(exist_f);

        FILE *bf = fopen(bak_path, "r");
        if (!bf && old_cfg_data) {
            bf = fopen(bak_path, "w");
            if (bf) {
                fwrite(old_cfg_data, 1, old_sz, bf);
                fclose(bf);
                log_info("OPL: Backup de seguranca criado em %s", bak_path);
            }
        } else if (bf) {
            fclose(bf);
        }
    }

    /* VMC: prepara pasta VMC e define nome do VMC */
    char vmc_dir[64];
    snprintf(vmc_dir, sizeof(vmc_dir), "%s/VMC", dev_prefix);
    mkdir(vmc_dir, 0777);

    char vmc_name[64] = "";
    int use_vmc = 0;
    if (cfg && cfg->mc_mode == 2) {
        /* Física / Slot 1 - VMC desativada */
        use_vmc = 0;
    } else {
        use_vmc = 1;
        if (cfg && cfg->mc_mode == 3) {
            snprintf(vmc_name, sizeof(vmc_name), "shared");
        } else {
            snprintf(vmc_name, sizeof(vmc_name), "%s", game->game_id);
        }
    }

    /* Controle USB no jogo: so com um ligado agora e com perfil. O RIPTOPL.ELF do pacote le CFG/<ID>.pad (os perfis, 180
     * bytes) e a emulacao toma a porta 1. No MX4SIO nao: o cartao e a emulacao disputam o mesmo barramento, e o proprio
     * OPL avisa que o jogo pode nao abrir (higorhgon-OPL/src/bdmsupport.c, _STR_MX4SIO_PADEMU_WARN). */
    int pademu_en = 0;
    char padblk_path[128];
    snprintf(padblk_path, sizeof(padblk_path), "%s/CFG/%s.pad", dev_prefix, game->game_id);
    if (usb_pad_mgr_connected()) {
        unsigned char pad_block[PAD_BLOCK_SIZE];
        if (game->device == DEV_MX4SIO) {
            launch_show_note(game->title, "INICIANDO COM OPL...", "No MX4SIO o controle USB nao funciona no jogo. Use o original.");
            log_warn("PADEMU: jogo no MX4SIO, controle USB fica fora");
        } else if (usb_pad_mgr_get_block(game->game_id, pad_block)) {
            int fd = open(padblk_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) {
                pademu_en = write(fd, pad_block, sizeof(pad_block)) == (int)sizeof(pad_block);
                close(fd);
            }
            log_info("PADEMU: %s %s", pademu_en ? "perfis gravados em" : "ERRO ao gravar", padblk_path);
        }
    }

    /* Saida de video do HUB (geral ou do jogo). Desligada no HUB, vale a que a pessoa fez no proprio OPL. */
    GsmGameSetting game_gsm;
    GsmSetting eff_gsm;
    const LauncherConfig *lcfg = ini_get();
    gsm_game_load(game->game_id[0] ? game->game_id : game->filename, &game_gsm);
    gsm_resolve(lcfg ? &lcfg->gsm_global : NULL, &game_gsm, &eff_gsm);
    int opl_field = 0;
    int opl_vmode = gsm_opl_mode(&eff_gsm, gsm_id_is_pal(game->game_id), &opl_field);
    if (opl_vmode < 0 && game_gsm.video == GSM_OVR_OFF) opl_vmode = 100; /* desligado de proposito para este jogo */

    /* Reescreve CFG/<ID>.cfg preservando chaves não gerenciadas */
    FILE *out_cfg = fopen(cfg_path, "w");
    if (out_cfg) {
        if (old_cfg_data) {
            char *line = strtok(old_cfg_data, "\r\n");
            while (line) {
                while (*line == ' ' || *line == '\t') line++;
                if (strncasecmp(line, "$EnableCheat", 12) != 0 &&
                    strncasecmp(line, "$CheatMode", 10) != 0 &&
                    strncasecmp(line, "$VMC_0", 6) != 0 &&
                    !(opl_vmode >= 0 && (strncasecmp(line, "$GSMSource", 10) == 0 || strncasecmp(line, "$EnableGSM", 10) == 0 ||
                                         strncasecmp(line, "$GSMVMode", 9) == 0 || strncasecmp(line, "$GSMFIELDFix", 12) == 0)) &&
                    strncasecmp(line, "$EnablePadEmu", 13) != 0 &&
                    strncasecmp(line, "$PADEMUSource", 13) != 0 &&
                    strncasecmp(line, "$PadEmuSettings", 15) != 0) {
                    fputs(line, out_cfg);
                    fputc('\n', out_cfg);
                }
                line = strtok(NULL, "\r\n");
            }
            free(old_cfg_data);
        }
        /* Grava chaves confirmadas do OPL */
        int cheat_en = (cfg && cfg->cheats_enabled) ? 1 : 0;
        fprintf(out_cfg, "$EnableCheat=%d\n", cheat_en);
        fprintf(out_cfg, "$CheatMode=0\n");
        if (use_vmc && vmc_name[0]) {
            fprintf(out_cfg, "$VMC_0=%s\n", vmc_name);
        }
        if (opl_vmode == 100) {
            fprintf(out_cfg, "$GSMSource=1\n$EnableGSM=0\n");
        } else if (opl_vmode >= 0) {
            fprintf(out_cfg, "$GSMSource=1\n$EnableGSM=1\n$GSMVMode=%d\n$GSMFIELDFix=%d\n", opl_vmode, opl_field);
            log_info("OPL: saida de video forcada, modo %d (field %d)", opl_vmode, opl_field);
        }
        if (pademu_en) {
            fprintf(out_cfg, "$EnablePadEmu=1\n");
            fprintf(out_cfg, "$PADEMUSource=1\n");
            fprintf(out_cfg, "$PadEmuSettings=256\n"); /* 0x100: modo USB, porta 1 */
            log_info("OPL: PADEMU ativado na configuracao do jogo ($EnablePadEmu=1, $PADEMUSource=1)");
        }
        fclose(out_cfg);
        log_info("OPL: Config gravada em %s (Cheats=%d, VMC=%s, PADEMU=%d)", cfg_path, cheat_en, vmc_name, pademu_en);
    } else {
        if (old_cfg_data) free(old_cfg_data);
    }

    /* 3. CHT/<ID>.cht: garante que a pasta CHT exista */
    char cht_dir[64];
    snprintf(cht_dir, sizeof(cht_dir), "%s/CHT", dev_prefix);
    mkdir(cht_dir, 0777);

    char cht_path[128];
    snprintf(cht_path, sizeof(cht_path), "%s/CHT/%s.cht", dev_prefix, game->game_id);
    FILE *test_cht = fopen(cht_path, "r");
    if (test_cht) {
        fclose(test_cht);
        log_info("OPL: Arquivo CHT existente preservado: %s", cht_path);
    }

    /* 4. Argumentos do OPL. Ate a 1.0.90 o HUB gravava conf_last.cfg e conf_opl.cfg para o OPL abrir o "ultimo
     * jogo", mas com nomes que o RiptOPL nao le: ele le remember_last e autostart_last
     * (ref_OPLarg/NathanNeurotic-RiptOPL/include/config.h:190-193), do settings_riptopl.cfg (config.h:28), e o
     * last_played e o ID do jogo (bdmlaunch.cpp:500), nao o nome do arquivo. Agora o jogo vai por argumentos. */
    char opl_media[4] = "DVD";
    if (strstr(game->path, ":/CD/") || strstr(game->path, ":/cd/") || strstr(game->path, ":CD/"))
        snprintf(opl_media, sizeof(opl_media), "CD");
    char opl_mode[8] = "";
    char opl_slot[2] = "";
    if (strncmp(game->path, "mmce", 4) == 0 && (game->path[4] == '0' || game->path[4] == '1')) {
        snprintf(opl_mode, sizeof(opl_mode), "mmce");
        opl_slot[0] = game->path[4];
        opl_slot[1] = '\0';
    } else if (strncmp(game->path, "mass", 4) == 0) {
        /* USB e MX4SIO. O OPL numera as unidades por conta propria; desde a 1.0.93 o RIPTOPL.ELF do pacote procura o
         * arquivo do jogo em cada mass (higorhgon-OPL/src/opl.c, autoLaunchBDMGame). */
        snprintf(opl_mode, sizeof(opl_mode), "bdm");
    }
    /* O OPL so acha o jogo direto em <unidade>/DVD/ ou /CD/ (higorhgon-OPL/src/mmcesupport.c:413): confere que o
     * caminho e "<unidade>:/DVD/<arquivo>" ou "<unidade>:/CD/<arquivo>", sem subpasta */
    int opl_direct = 0;
    {
        const char *p = strchr(game->path, ':');
        if (p) {
            p++;
            if (*p == '/') p++;
            if ((strncasecmp(p, "DVD/", 4) == 0 && !strchr(p + 4, '/')) ||
                (strncasecmp(p, "CD/", 3) == 0 && !strchr(p + 3, '/')))
                opl_direct = 1;
        }
    }
    int opl_use_args = (opl_mode[0] && game->game_id[0] && game->filename[0] && opl_direct);
    if (!opl_use_args)
        log_warn("OPL: sem argumentos (modo='%s', ID='%s', caminho='%s'): o OPL vai abrir no menu", opl_mode,
                 game->game_id, game->path);

    /* Desliga a rede, SMB e HD antes do boot */
    smb_manager_shutdown();
    net_manager_shutdown();
    launch_release_hdd(game->title);

    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    /* OPL requer inicialização limpa de IOP (não compatível com run_loader/IOP preservado). */
    watchdog_stop(); /* o vigia nao age durante a troca de programa */
    log_info("OPL: Executando LoadELFFromFile com %s...", elf_path);
    log_play_save();
    /* LoadELFFromFile e LoadExecPS2 poem o caminho como argv[0] sozinhos: vai so argv_clean + 1 */
    /* Sem sceSifExitRpc() aqui: LoadELFFromFile ainda le o arquivo pelo IOP. Ate a 1.0.86 a chamada vinha antes
     * e o console parava em "INICIANDO COM OPL..." (docs/sources.md, "Abertura de jogos e programas"). */
    sbv_patch_disable_prefix_check();

    char *argv_clean[7];
    int opl_argc = 1;
    argv_clean[0] = elf_path;
    if (opl_use_args) {
        argv_clean[opl_argc++] = (char *)game->filename;
        argv_clean[opl_argc++] = (char *)game->game_id;
        argv_clean[opl_argc++] = opl_media;
        argv_clean[opl_argc++] = opl_mode;
        if (opl_slot[0])
            argv_clean[opl_argc++] = opl_slot;
    }
    argv_clean[opl_argc] = NULL;
    log_info("OPL: argc=%d arquivo='%s' ID='%s' midia=%s modo=%s slot=%s", opl_argc,
             opl_use_args ? game->filename : "-", opl_use_args ? game->game_id : "-", opl_media, opl_mode,
             opl_slot[0] ? opl_slot : "-");

    int ret = LoadELFFromFile(elf_path, opl_argc - 1, argv_clean + 1);
    if (ret <= 0) {
        char alt_path[320];
        if (strncmp(elf_path, "mass:/", 6) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass0:/%s", elf_path + 6);
            argv_clean[0] = alt_path;
            ret = LoadELFFromFile(alt_path, opl_argc - 1, argv_clean + 1);
        } else if (strncmp(elf_path, "mass0:/", 7) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass:/%s", elf_path + 7);
            argv_clean[0] = alt_path;
            ret = LoadELFFromFile(alt_path, opl_argc - 1, argv_clean + 1);
        }
        if (ret <= 0) {
            LoadExecPS2(elf_path, opl_argc - 1, argv_clean + 1);
        }
    }
    return 0;
}
