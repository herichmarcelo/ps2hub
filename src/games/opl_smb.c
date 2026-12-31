#include "games/opl_smb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#ifndef OPL_SMB_HOST_TEST
#include <kernel.h>
#include <elf-loader.h>
#include <sifrpc.h>
#include <sbv_patches.h>
#include <sys/stat.h>

#include "util/log.h"
#include "util/watchdog.h"
#include "util/ini.h"
#include "fs/hdd_manager.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "sound/sound.h"
#include "games/gsm.h"
#include "input/pad.h"
#include "input/padfile.h"
#include "input/usb_pad_mgr.h"
#include "gfx/gfx.h"
#include "gfx/theme.h"
#include "games/neutrino.h"
#include "games/launch.h"

extern char g_boot_path[256];

static int opl_smb_file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    fclose(f);
    return 1;
}
#endif

static char s_last_error[256] = {0};
static int  s_debug_skip_net_shutdown = OPL_SMB_DEBUG_SKIP_NET_SHUTDOWN;

void opl_smb_set_debug_skip_net_shutdown(int skip)
{
    s_debug_skip_net_shutdown = skip ? 1 : 0;
}

static void set_err(char *err_msg, int err_len, const char *msg)
{
    snprintf(s_last_error, sizeof(s_last_error), "%s", msg ? msg : "");
    if (err_msg && err_len > 0) {
        snprintf(err_msg, err_len, "%s", msg ? msg : "");
    }
}

const char *opl_smb_last_error(void)
{
    return s_last_error;
}

static void normalize_slashes(char *path)
{
    for (char *p = path; *p; p++) {
        if (*p == '\\') {
            *p = '/';
        }
    }
}

int opl_smb_resolve_elf_path(const char *boot_path, char *out_path, int max_len)
{
    if (!boot_path || boot_path[0] == '\0' || !out_path || max_len <= 0) {
        return -1;
    }

    char base[256];
    snprintf(base, sizeof(base), "%s", boot_path);
    normalize_slashes(base);

    /* Remove o nome do executável mantendo o diretório base (ou prefixo "dev:") */
    char *last_slash = strrchr(base, '/');
    if (last_slash) {
        *(last_slash + 1) = '\0';
    } else {
        char *colon = strchr(base, ':');
        if (!colon) {
            return -1;
        }
        *(colon + 1) = '\0';
    }

    int written = snprintf(out_path, max_len, "%sopl/OPNPS2LD.ELF", base);
    if (written < 0 || written >= max_len) {
        return -1;
    }
    normalize_slashes(out_path);
    return 0;
}

static int is_valid_gameid(const char *gameid)
{
    if (!gameid || strlen(gameid) != 11) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        if (gameid[i] < 'A' || gameid[i] > 'Z') {
            return 0;
        }
    }
    if (gameid[4] != '_') {
        return 0;
    }
    for (int i = 5; i < 8; i++) {
        if (!isdigit((unsigned char)gameid[i])) {
            return 0;
        }
    }
    if (gameid[8] != '.') {
        return 0;
    }
    for (int i = 9; i < 11; i++) {
        if (!isdigit((unsigned char)gameid[i])) {
            return 0;
        }
    }
    return 1;
}

static int has_iso_or_zso_ext(const char *name, size_t len)
{
    if (len < 5) {
        return 0;
    }
    const char *ext = name + (len - 4);
    return ((tolower((unsigned char)ext[0]) == '.' &&
             tolower((unsigned char)ext[1]) == 'i' &&
             tolower((unsigned char)ext[2]) == 's' &&
             tolower((unsigned char)ext[3]) == 'o') ||
            (tolower((unsigned char)ext[0]) == '.' &&
             tolower((unsigned char)ext[1]) == 'z' &&
             tolower((unsigned char)ext[2]) == 's' &&
             tolower((unsigned char)ext[3]) == 'o'));
}

static int is_valid_iso_name(const char *iso)
{
    if (!iso || iso[0] == '\0') {
        return 0;
    }
    size_t len = strlen(iso);
    if (len > OPL_SMB_MAX_ISO_LEN || !has_iso_or_zso_ext(iso, len)) {
        return 0;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)iso[i];
        if (c < 0x20 || c == '/' || c == '\\' || c == ':' ||
            c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            return 0;
        }
    }
    return 1;
}

int opl_smb_build_argv(const char *elf_path,
                       const char *iso,
                       const char *gameid,
                       const char *media,
                       char *argv_out[6],
                       char *err_msg,
                       int err_len)
{
    if (!elf_path || elf_path[0] == '\0' || !argv_out) {
        set_err(err_msg, err_len, "Caminho do OPNPS2LD.ELF invalido.");
        return -1;
    }
    if (!is_valid_iso_name(iso)) {
        set_err(err_msg, err_len, "Nome da ISO SMB invalido (esperado arquivo .iso/.zso sem caminhos).");
        return -2;
    }
    if (!is_valid_gameid(gameid)) {
        set_err(err_msg, err_len, "Game ID invalido (esperado formato XXXX_NNN.NN).");
        return -3;
    }
    if (!media || (strcmp(media, "CD") != 0 && strcmp(media, "DVD") != 0)) {
        set_err(err_msg, err_len, "Tipo de midia invalido (esperado apenas CD ou DVD).");
        return -4;
    }

    static const char k_mode_smb[] = "smb";
    size_t total_bytes = (strlen(elf_path) + 1) +
                         (strlen(iso) + 1) +
                         (strlen(gameid) + 1) +
                         (strlen(media) + 1) +
                         (sizeof(k_mode_smb));

    if (total_bytes > OPL_SMB_MAX_ARGV_BYTES) {
        set_err(err_msg, err_len, "Tamanho total dos argumentos excede o limite do loader.");
        return -5;
    }

    argv_out[0] = (char *)elf_path;
    argv_out[1] = (char *)iso;
    argv_out[2] = (char *)gameid;
    argv_out[3] = (char *)media;
    argv_out[4] = (char *)k_mode_smb;
    argv_out[5] = NULL;

    set_err(err_msg, err_len, "");
    return 0;
}

#ifndef OPL_SMB_HOST_TEST
static int find_opl_elf_path(char *elf_path, int max_len)
{
    if (!elf_path || max_len <= 0) {
        return -1;
    }
    elf_path[0] = '\0';

    if (opl_smb_resolve_elf_path(g_boot_path, elf_path, max_len) == 0 &&
        opl_smb_file_exists(elf_path)) {
        return 0;
    }

    if (g_boot_path[0] != '\0') {
        char base[256];
        snprintf(base, sizeof(base), "%s", g_boot_path);
        normalize_slashes(base);
        char *last_slash = strrchr(base, '/');
        if (last_slash) {
            *(last_slash + 1) = '\0';
        } else {
            char *colon = strchr(base, ':');
            if (colon) *(colon + 1) = '\0';
            else base[0] = '\0';
        }
        if (base[0] != '\0') {
            snprintf(elf_path, max_len, "%sSYS-LOAD/opl/OPNPS2LD.ELF", base);
            normalize_slashes(elf_path);
            if (opl_smb_file_exists(elf_path)) {
                return 0;
            }
        }
    }

    if (opl_find_elf(elf_path, max_len) == 0) {
        return 0;
    }

    return -1;
}

static int is_ipv4_str(const char *s)
{
    int a, b, c, d;
    char extra;
    if (!s || sscanf(s, "%d.%d.%d.%d%c", &a, &b, &c, &d, &extra) != 4) {
        return 0;
    }
    return (a >= 0 && a <= 255 && b >= 0 && b <= 255 &&
            c >= 0 && c <= 255 && d >= 0 && d <= 255);
}

static int is_opl_managed_net_key(const char *line)
{
    static const char *const k_keys[] = {
        "eth_linkmode=",
        "ps2_ip_use_dhcp=",
        "ps2_ip_addr=",
        "ps2_netmask=",
        "ps2_gateway=",
        "ps2_dns=",
        "smb_share_use_nbns=",
        "smb_share_nb_addr=",
        "smb_ip=",
        "smb_port=",
        "smb_share=",
        "smb_user=",
        "smb_pass=",
        "hub_pad0=",
        "hub_pad1=",
        "hub_pad2=",
        NULL
    };
    for (int i = 0; k_keys[i]; i++) {
        if (strncmp(line, k_keys[i], strlen(k_keys[i])) == 0) {
            return 1;
        }
    }
    return 0;
}

/* Espaco das chaves do HUB no conf_network.cfg (rede e SMB passam pouco de 400 bytes; o controle USB sao 390) */
#define OPL_NET_CFG_KEYS_MAX 1024

/* Monta em out o conteudo do conf_network.cfg: primeiro as linhas do arquivo atual que nao sao do HUB,
 * depois as chaves de rede e SMB. Com pad_block (os perfis do controle USB, 180 bytes), mais tres linhas em
 * hexadecimal que o OPNPS2LD.ELF le (sysload-opl-launcher/src/sysload/hubpad.h). Devolve o tamanho, ou -1 se nao couber. */
static int build_opl_network_cfg(char *out, size_t cap, const char *old_data, const LauncherConfig *cfg,
                                 const unsigned char *pad_block, int *out_dhcp)
{
    size_t len = 0;

    const char *p = old_data;
    while (p && *p) {
        const char *end = p + strcspn(p, "\r\n");
        const char *line = p;
        while (line < end && (*line == ' ' || *line == '\t')) line++;
        if (line < end && !is_opl_managed_net_key(line)) {
            size_t n = (size_t)(end - line);
            if (len + n + 1 > cap) return -1;
            memcpy(out + len, line, n);
            len += n;
            out[len++] = '\n';
        }
        p = end + strspn(end, "\r\n");
    }

    int use_dhcp = (cfg->net_mode == 0) ? 1 : 0;
    const char *ps2_ip   = use_dhcp ? net_manager_get_ip()      : cfg->ip_addr;
    const char *ps2_mask = use_dhcp ? net_manager_get_netmask() : cfg->netmask;
    const char *ps2_gw   = use_dhcp ? net_manager_get_gateway() : cfg->gateway;
    const char *ps2_dns  = use_dhcp ? net_manager_get_dns()     : cfg->dns;

    int opl_use_dhcp = use_dhcp;
    if (use_dhcp && net_manager_is_connected() && is_ipv4_str(ps2_ip)) {
        /* HUB já negociou o IP via DHCP; entrega como estático ao OPL para boot instantâneo */
        opl_use_dhcp = 0;
    }

    if (!is_ipv4_str(ps2_ip))   ps2_ip   = is_ipv4_str(cfg->ip_addr) ? cfg->ip_addr : "192.168.0.10";
    if (!is_ipv4_str(ps2_mask)) ps2_mask = is_ipv4_str(cfg->netmask) ? cfg->netmask : "255.255.255.0";
    if (!is_ipv4_str(ps2_gw))   ps2_gw   = is_ipv4_str(cfg->gateway) ? cfg->gateway : "192.168.0.1";
    if (!is_ipv4_str(ps2_dns))  ps2_dns  = is_ipv4_str(cfg->dns)     ? cfg->dns     : ps2_gw;

    int use_nbns = is_ipv4_str(cfg->smb_server) ? 0 : 1;
    const char *smb_ip = use_nbns ? "0.0.0.0" : cfg->smb_server;
    const char *smb_nb = use_nbns ? cfg->smb_server : "";
    int smb_port = (cfg->smb_port > 0) ? cfg->smb_port : 445;

    int n = snprintf(out + len, cap - len,
                     "eth_linkmode=0\n"
                     "ps2_ip_use_dhcp=%d\n"
                     "ps2_ip_addr=%s\n"
                     "ps2_netmask=%s\n"
                     "ps2_gateway=%s\n"
                     "ps2_dns=%s\n"
                     "smb_share_use_nbns=%d\n"
                     "smb_share_nb_addr=%s\n"
                     "smb_ip=%s\n"
                     "smb_port=%d\n"
                     "smb_share=%s\n"
                     "smb_user=%s\n"
                     "smb_pass=%s\n",
                     opl_use_dhcp, ps2_ip, ps2_mask, ps2_gw, ps2_dns,
                     use_nbns, smb_nb, smb_ip, smb_port,
                     cfg->smb_share, cfg->smb_user, cfg->smb_password);
    if (n < 0 || (size_t)n >= cap - len) return -1;
    len += (size_t)n;

    for (int i = 0; pad_block && i < PAD_BLOCK_SIZE; i++) {
        if (cap - len < 16) return -1;
        if (i % 60 == 0) len += (size_t)sprintf(out + len, "hub_pad%d=", i / 60);
        len += (size_t)sprintf(out + len, i % 60 == 59 ? "%02x\n" : "%02x", pad_block[i]);
    }

    *out_dhcp = opl_use_dhcp;
    return (int)len;
}

/* Grava o conf_network.cfg so se o conteudo mudou. No console de teste, da gravacao em mc0: ate a tela
 * voltar passaram 3 s ou mais (vigia da 1.0.85, t=71 s). Retorna 0 se gravou ou se ja estava em dia. */
static int write_opl_network_cfg_file(const char *cfg_path, const LauncherConfig *cfg, const unsigned char *pad_block)
{
    clock_t t0 = clock();
    char *old_data = NULL;
    size_t old_len = 0;
    FILE *in_f = fopen(cfg_path, "r");
    if (in_f) {
        fseek(in_f, 0, SEEK_END);
        long sz = ftell(in_f);
        fseek(in_f, 0, SEEK_SET);
        if (sz > 0 && sz < 32 * 1024) {
            old_data = (char *)malloc((size_t)sz + 1);
            if (old_data) {
                old_len = fread(old_data, 1, (size_t)sz, in_f);
                old_data[old_len] = '\0';
            }
        }
        fclose(in_f);
    }

    size_t cap = old_len + OPL_NET_CFG_KEYS_MAX;
    char *new_data = (char *)malloc(cap);
    int opl_use_dhcp = 0;
    int new_len = new_data ? build_opl_network_cfg(new_data, cap, old_data, cfg, pad_block, &opl_use_dhcp) : -1;
    int same = (new_len >= 0 && old_data && (size_t)new_len == old_len &&
                memcmp(new_data, old_data, old_len) == 0);
    free(old_data);

    int ok = same;
    if (new_len >= 0 && !same) {
        FILE *out_f = fopen(cfg_path, "w");
        if (out_f) {
            ok = (fwrite(new_data, 1, (size_t)new_len, out_f) == (size_t)new_len);
            if (fclose(out_f) != 0) ok = 0;
        }
    }
    free(new_data);

    /* clock_t tem 32 bits: sem o long long, a conta em ms da a volta depois de 4,29 s */
    int ms = (int)((long long)(clock() - t0) * 1000 / CLOCKS_PER_SEC);
    if (!ok) {
        log_warn("OPL-SMB: falha ao gravar %s (%d ms)", cfg_path, ms);
        return -1;
    }
    log_info("OPL-SMB: %s %s em %d ms (dhcp=%d, smb=%s:%d/%s)", cfg_path, same ? "ja estava em dia" : "gravado",
             ms, opl_use_dhcp, cfg->smb_server, (cfg->smb_port > 0) ? cfg->smb_port : 445, cfg->smb_share);
    return 0;
}

/* Passa a rede e o SMB do HUB para o conf_network.cfg que o OPL le: na pasta do OPNPS2LD.ELF e em mc0:/OPL/,
 * se existir. Chamada so ao abrir o OPL. Ate a 1.0.85 as Configuracoes tambem gravavam, a cada mudanca na
 * aba Rede, e a tela parava por segundos. */
static void sync_opl_network_cfg(const char *opl_elf_path, const unsigned char *pad_block)
{
    const LauncherConfig *cfg = ini_get();
    if (!cfg || cfg->smb_server[0] == '\0' || cfg->smb_share[0] == '\0') {
        return;
    }

    char dir_path[320];
    snprintf(dir_path, sizeof(dir_path), "%s", opl_elf_path);
    normalize_slashes(dir_path);
    char *last_slash = strrchr(dir_path, '/');
    if (!last_slash) last_slash = strchr(dir_path, ':');
    if (last_slash) {
        *(last_slash + 1) = '\0';
        char cfg_path[352];
        snprintf(cfg_path, sizeof(cfg_path), "%sconf_network.cfg", dir_path);
        write_opl_network_cfg_file(cfg_path, cfg, pad_block);
    }

    /* Aberto do cartao do MMCE, o lancador nao tem driver de MMCE depois do reinicio do IOP e so acha a rede em
     * mc0:/OPL/ (sysload-opl-launcher/src/sysload/main.c, load_net_config). Sem a pasta ele parava no erro -12. */
    if (strncmp(opl_elf_path, "mmce", 4) == 0)
        mkdir("mc0:/OPL", 0777);

    struct stat st;
    if (stat("mc0:/OPL", &st) == 0 && S_ISDIR(st.st_mode)) {
        write_opl_network_cfg_file("mc0:/OPL/conf_network.cfg", cfg, pad_block);
    }
}

int launch_opl_smb(const char *iso, const char *gameid, const char *media, const char *note)
{
    char elf_path[320];
    char err_msg[256];

    if (find_opl_elf_path(elf_path, sizeof(elf_path)) != 0) {
        snprintf(s_last_error, sizeof(s_last_error), "OPL nao encontrado: %.230s",
                 elf_path[0] ? elf_path : "SYS-LOAD/opl/OPNPS2LD.ELF");
        log_error("OPL-SMB: %s", s_last_error);
        return -2;
    }

    char *argv_exec[8];
    int vret = opl_smb_build_argv(elf_path, iso, gameid, media, argv_exec, err_msg, sizeof(err_msg));
    if (vret != 0) {
        log_error("OPL-SMB: Validacao falhou (%d): %s", vret, err_msg);
        return vret;
    }

    log_info("OPL-SMB: Autolaunch preparado (argc=5):");
    log_info("  argv[0] = %s", argv_exec[0]);
    log_info("  argv[1] = %s", argv_exec[1]);
    log_info("  argv[2] = %s", argv_exec[2]);
    log_info("  argv[3] = %s", argv_exec[3]);
    log_info("  argv[4] = %s", argv_exec[4]);

    /* Saida de video (GSM): argumento gsm=<modo>[f], lido pelo OPNPS2LD.ELF do pacote. Um antigo ignora o argumento. */
    char gsm_arg[16];
    int nargs = 4;
    {
        const LauncherConfig *lcfg = ini_get();
        GsmGameSetting game_gsm;
        GsmSetting eff;
        int field = 0;
        gsm_game_load(gameid, &game_gsm);
        gsm_resolve(lcfg ? &lcfg->gsm_global : NULL, &game_gsm, &eff);
        int vmode = gsm_opl_mode(&eff, gsm_id_is_pal(gameid), &field);
        if (vmode >= 0) {
            snprintf(gsm_arg, sizeof(gsm_arg), "gsm=%d%s", vmode, field ? "f" : "");
            argv_exec[5] = gsm_arg;
            argv_exec[6] = NULL;
            nargs = 5;
            log_info("  argv[5] = %s", gsm_arg);
        }
    }

    launch_show(iso, "CONFERINDO O PC DOS JOGOS...");
    if (!smb_manager_server_answers()) {
        set_err(err_msg, sizeof(err_msg), "Sem acesso ao PC dos jogos. Confira o PC, o endereco, o usuario e a senha.");
        log_error("OPL-SMB: %s", err_msg);
        return -7;
    }

    /* Feedback visual de boot */
    launch_show_note(iso, "INICIANDO VIA OPL (SMB)...", note && note[0] ? note : NULL);

    /* Controle USB no jogo: so com um ligado agora e com perfil, como em opl_launch */
    unsigned char pad_block[PAD_BLOCK_SIZE];
    int use_pad = usb_pad_mgr_connected() && usb_pad_mgr_get_block(gameid, pad_block);
    log_info("OPL-SMB: controle USB no jogo: %s", use_pad ? "ligado" : "nenhum com perfil");

    launch_stop_tasks("OPL pela rede");

    /* Depois da mensagem na tela, porque gravar em mc0: leva segundos; antes de desligar a rede, porque usa o
     * IP que o HUB ja tem */
    sync_opl_network_cfg(elf_path, use_pad ? pad_block : NULL);

    /* Desliga rede, SMB, HDD e subsistemas antes de entregar o controle ao OPL */
    if (s_debug_skip_net_shutdown) {
        log_warn("OPL-SMB [DEBUG]: Pulando encerramento de rede/SMB antes do ELF.");
    } else {
        smb_manager_shutdown();
        net_manager_shutdown();
    }
    launch_release_hdd(iso);

    sound_shutdown();
    pad_shutdown();
    gfx_shutdown();

    sbv_patch_disable_prefix_check();

    watchdog_stop(); /* o vigia nao age durante a troca de programa */
    log_info("OPL-SMB: Executando %s '%s' %s %s %s...", elf_path, iso, gameid, media, nargs == 5 ? gsm_arg : "(video do jogo)");
    log_play_save();
    int ret = LoadELFFromFile(elf_path, nargs, argv_exec + 1);
    if (ret <= 0) {
        log_warn("OPL-SMB: LoadELFFromFile(%s) retornou %d; tentando alternativa/LoadExecPS2...", elf_path, ret);
        char alt_path[330];
        if (strncmp(elf_path, "mass:/", 6) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass0:/%s", elf_path + 6);
            argv_exec[0] = alt_path;
            ret = LoadELFFromFile(alt_path, nargs, argv_exec + 1);
        } else if (strncmp(elf_path, "mass0:/", 7) == 0) {
            snprintf(alt_path, sizeof(alt_path), "mass:/%s", elf_path + 7);
            argv_exec[0] = alt_path;
            ret = LoadELFFromFile(alt_path, nargs, argv_exec + 1);
        }
        if (ret <= 0) {
            sceSifExitRpc();
            LoadExecPS2(elf_path, nargs + 1, argv_exec);
        }
    }

    set_err(err_msg, sizeof(err_msg), "Falha ao executar OPNPS2LD.ELF via LoadELFFromFile/LoadExecPS2.");
    return -6;
}
#endif
