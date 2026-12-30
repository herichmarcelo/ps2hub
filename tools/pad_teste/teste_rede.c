/* Controle USB nos jogos da rede: o HUB grava os perfis no conf_network.cfg (src/games/opl_smb.c) e o OPNPS2LD.ELF le
 * (sysload-opl-launcher/src/sysload/main.c). Usa as funcoes dos dois, recortadas por rodar.sh. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "util/ini.h"
#include "input/padfile.h"

#define log_info(...) ((void)0)
#define log_warn(...) printf(__VA_ARGS__)
static int net_manager_is_connected(void) { return 1; }
static const char *net_manager_get_ip(void) { return "192.168.0.50"; }
static const char *net_manager_get_netmask(void) { return "255.255.255.0"; }
static const char *net_manager_get_gateway(void) { return "192.168.0.1"; }
static const char *net_manager_get_dns(void) { return "192.168.0.1"; }
#include "/tmp/hub_parte.c"

#include "/hub/sysload-opl-launcher/src/sysload/hubpad.h"
#define con_log(...) ((void)0)
#define SifLoadFileInit() ((void)0)
#define SifInitIopHeap() ((void)0)
#define sbv_patch_enable_lmb() ((void)0)
#define sbv_patch_disable_prefix_check() ((void)0)
#define DelayThread(x) ((void)0)
static unsigned char bdm_irx[1], bdmfs_fatfs_irx[1], usbd_irx[1], usbmass_bd_irx[1];
static unsigned size_bdm_irx, size_bdmfs_fatfs_irx, size_usbd_irx, size_usbmass_bd_irx;
static int load_mod_buf(void *b, unsigned s, const char *n) { return 0; }
#include "/tmp/lanc_parte.c"

static int falhas;
static void ve(int ok, const char *nome) { printf("  %-62s %s\n", nome, ok ? "ok" : "FALHOU"); falhas += !ok; }
static int rede_ok(const NetCfg *c, const LauncherConfig *h)
{
    return !strcmp(c->smb_share, h->smb_share) && !strcmp(c->smb_user, h->smb_user) && !strcmp(c->smb_pass, h->smb_password) &&
           c->smb_ip[3] == 7 && c->smb_port == 445 && c->ps2_ip[3] == 50 && !c->ps2_ip_use_dhcp && c->net_timeout_sec == 45;
}

int main(int argc, char **argv)
{
    static LauncherConfig h;
    NetCfg c;
    unsigned char b[PAD_BLOCK_SIZE];
    const char *arq = "/tmp/r/conf_network.cfg";
    memset(&h, 0, sizeof(h));
    strcpy(h.smb_server, "192.168.0.7"); strcpy(h.smb_share, "PS2SMB"); strcpy(h.smb_user, "teste"); strcpy(h.smb_password, "teste");
    h.smb_port = 445;

    /* bloco de verdade, do perfil do dongle */
    FILE *f = fopen(argv[1], "rb");
    static char txt[8192];
    int n = f ? (int)fread(txt, 1, sizeof(txt) - 1, f) : 0;
    if (f) fclose(f);
    pad_def_t d;
    char err[80];
    ve(padDefParse(txt, n, 0x20BC, 0x5500, &d, err, sizeof(err)) == 0, "perfil 20BC_5500.pad lido");
    padBlockPack(&d, 1, NULL, b);

    f = fopen(arq, "w"); fputs("net_timeout=45\n", f); fclose(f); /* linha do usuario */
    ve(write_opl_network_cfg_file(arq, &h, NULL) == 0 && load_net_config("/tmp/r/", &c) == 0 && rede_ok(&c, &h), "sem controle: rede certa");
    ve(c.pad_got == 0, "sem controle: nada ligado no jogo");
    ve(write_opl_network_cfg_file(arq, &h, b) == 0 && load_net_config("/tmp/r/", &c) == 0 && rede_ok(&c, &h), "com controle: rede certa");
    ve(c.pad_got == HUBPAD_ALL && !memcmp(c.pad_block, b, sizeof(b)), "com controle: os 180 bytes chegam iguais");
    for (int i = 0; i < 256; i++) { /* todos os valores de byte, em varias posicoes */
        for (int k = 0; k < PAD_BLOCK_SIZE; k++) b[k] = (unsigned char)(i + k * 7);
        write_opl_network_cfg_file(arq, &h, b); load_net_config("/tmp/r/", &c);
        if (c.pad_got != HUBPAD_ALL || memcmp(c.pad_block, b, sizeof(b)) || !rede_ok(&c, &h)) { ve(0, "todos os valores"); break; }
        if (i == 255) ve(1, "todos os valores de byte, 256 gravacoes seguidas");
    }
    f = fopen(arq, "r"); n = (int)fread(txt, 1, sizeof(txt) - 1, f); txt[n] = 0; fclose(f);
    char *p = strstr(txt, "hub_pad0=");
    ve(n < 700 && p && !strstr(p + 1, "hub_pad0="), "o arquivo nao cresce a cada jogo");
    p = strstr(txt, "hub_pad2="); p[60] = 0;
    f = fopen(arq, "w"); fputs(txt, f); fclose(f); load_net_config("/tmp/r/", &c);
    ve(c.pad_got != HUBPAD_ALL, "arquivo cortado: o controle USB fica fora, sem lixo");
    ve(write_opl_network_cfg_file(arq, &h, NULL) == 0 && load_net_config("/tmp/r/", &c) == 0 && !c.pad_got && rede_ok(&c, &h), "tirou o controle: o perfil antigo sai do arquivo");
    printf(falhas ? "REDE: %d FALHAS\n" : "REDE: tudo certo\n", falhas);
    return falhas != 0;
}
