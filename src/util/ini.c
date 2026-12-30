#include "util/ini.h"
#include "util/log.h"
#include "gfx/gfx.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>

static LauncherConfig s_cfg;
/* Caminho de onde o launcher.ini foi lido: ini_save grava no MESMO arquivo, senao as
 * alteracoes iriam para outro lugar e seriam ignoradas no proximo boot. */
static char s_loaded_path[300];
extern char g_boot_path[256];

/* Casa do HUB: pasta de onde o launcher.elf foi carregado (fallback: "mass:") */
void ini_boot_root(char *out, size_t max_len)
{
    if (!out || max_len == 0) return;
    if (g_boot_path[0] != '\0' &&
        (strncmp(g_boot_path, "mmce", 4) == 0 ||
         strncmp(g_boot_path, "mass", 4) == 0 ||
         strncmp(g_boot_path, "hdd", 3) == 0 ||
         strncmp(g_boot_path, "host", 4) == 0)) {
        strncpy(out, g_boot_path, max_len - 1);
        out[max_len - 1] = '\0';
        char *slash = strrchr(out, '/');
        if (!slash) slash = strrchr(out, '\\');
        if (slash) {
            *slash = '\0';
        } else {
            char *colon = strchr(out, ':');
            if (colon) *(colon + 1) = '\0';
        }
        if (out[0] != '\0') return;
    }
    snprintf(out, max_len, "mass:");
}

static const char *s_ini_paths[] = {
    "mc0:/SYS-CONF/launcher.ini",
    "mass:/SYS-CONF/launcher.ini",
    "mass:/launcher.ini",
    "mass0:/launcher.ini",
    "host:launcher.ini",
    "launcher.ini",
    "./launcher.ini",
    NULL
};

void ini_set_defaults(LauncherConfig *cfg)
{
    if (!cfg)
        return;

    memset(cfg, 0, sizeof(LauncherConfig));

    /* Aparência */
    cfg->wizard_completed = 0; /* Por padrão, 0 para exibir o assistente no primeiro boot */
    cfg->boot_mc_installed = 0;
    cfg->accent_index = 0; /* Azul */
    strncpy(cfg->theme, "nuld", sizeof(cfg->theme) - 1);
    cfg->lang = 0;         /* pt-BR */
    cfg->video_mode = 6;   /* Auto (NTSC 480i / PAL 576i mantendo proporcao 1280x720) */
    cfg->video_ok = -2;    /* -2 = chave ausente no arquivo; ini_load troca por -1 ou pelo modo gravado */
    cfg->tv_wide = 1;      /* TV 16:9 */
    cfg->neutrino_new = 0; /* Neutrino novo so para quem escolher */
    cfg->menu_480p = 1;    /* Menu inteiro em 480p */
    cfg->waves_bg = 1;     /* Ondas azuis ativadas */
    cfg->cover_download = 1; /* Download de capas ativado por padrão */

    /* Rede */
    cfg->net_mode = 0;     /* DHCP */
    strncpy(cfg->ip_addr, "192.168.1.155", sizeof(cfg->ip_addr) - 1);
    strncpy(cfg->netmask, "255.255.255.0", sizeof(cfg->netmask) - 1);
    strncpy(cfg->gateway, "192.168.1.1", sizeof(cfg->gateway) - 1);
    strncpy(cfg->dns, "1.1.1.1", sizeof(cfg->dns) - 1);

    /* SMB (SMB2/SMB3 por padrão!) */
    cfg->smb_proto = 0;    /* 0 = SMB2/SMB3 Moderno */
    cfg->smb_port = 445;   /* Porta oficial SMB2/3 */
    strncpy(cfg->smb_server, "192.168.1.100", sizeof(cfg->smb_server) - 1);
    strncpy(cfg->smb_share, "PS2SMB", sizeof(cfg->smb_share) - 1);
    strncpy(cfg->smb_user, "guest", sizeof(cfg->smb_user) - 1);
    strncpy(cfg->smb_password, "", sizeof(cfg->smb_password) - 1);

    /* Loja */
    cfg->store_dest = 0;   /* mass:/APPS/ */
    cfg->store_autoinstall = 1;
    cfg->store_repo_type = 0; /* 0=Oficial, 1=Local/LAN, 2=Personalizado */
    strncpy(cfg->store_server_ip, "192.168.1.100", sizeof(cfg->store_server_ip) - 1);
    cfg->store_server_port = 8080;
    strncpy(cfg->store_api_path, "/catalogo.json", sizeof(cfg->store_api_path) - 1);
    strncpy(cfg->catalog_url, "https://raw.githubusercontent.com/ps2homebrew/store-repo/main/catalog.json", sizeof(cfg->catalog_url) - 1);
    cfg->store_buffer_kb = 128; /* Padrão 128 KB (min 48, max 256) */
    cfg->store_page_size = 30;  /* Padrão 30 itens por página */

    char boot_root[256];
    ini_boot_root(boot_root, sizeof(boot_root));

    /* Caminhos */
    snprintf(cfg->games_path, sizeof(cfg->games_path), "%s/DVD", boot_root);
    snprintf(cfg->apps_path, sizeof(cfg->apps_path), "%s/APPS", boot_root);
    snprintf(cfg->art_path, sizeof(cfg->art_path), "%s/ART", boot_root);

    /* Executores */
    cfg->runner_ps2 = 0;   /* Neutrino */
    cfg->runner_ps1 = 0;   /* POPStarter */
    cfg->quick_boot = 1;   /* Quick boot ativado */
    cfg->vmc_mode = 0;     /* 0=Por Jogo (mass:/VMC/<ID>.bin), 1=Compartilhado, 2=Desativado */
    cfg->hdd_enabled = 1;
    cfg->hdd_mode = HDD_MODE_AUTO; /* Padrão: auto (carrega 1.5s após o Hub) */

    /* Emuladores e Retro */
    strncpy(cfg->last_emu_console, "SNES", sizeof(cfg->last_emu_console) - 1);
    cfg->last_emu_game[0] = '\0';
    strncpy(cfg->snes_boxart_url,
            "https://github.com/HarryTheTurtle/RetroArch-SNES-USA-Box-Art/tree/master/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts",
            sizeof(cfg->snes_boxart_url) - 1);
    strncpy(cfg->megadrive_boxart_url,
            "https://github.com/herichmarcelo/Sega_-_Mega_Drive_-_Genesis/tree/master/Named_Boxarts",
            sizeof(cfg->megadrive_boxart_url) - 1);
    strncpy(cfg->ps1_boxart_url,
            "https://github.com/herichmarcelo/psx-Cover",
            sizeof(cfg->ps1_boxart_url) - 1);
    strncpy(cfg->wonderswan_boxart_url,
            "https://github.com/herichmarcelo/Project_Covers/tree/main/Covers/WonderSwan",
            sizeof(cfg->wonderswan_boxart_url) - 1);
    cfg->pops_vcd_dir[0] = '\0';
    snprintf(cfg->pops_engine_dir, sizeof(cfg->pops_engine_dir), "%s/SYS-LOAD/pops", boot_root);
    cfg->debug_pops = 0;
    cfg->gsm_global.video = GSM_VIDEO_OFF;
    cfg->gsm_global.compat = 0;
    cfg->save_icons_download = 1;
    /* Sem repositorio oficial de icones: URL vazia desativa o download ate o usuario configurar
     * save_icons_url no launcher.ini (o valor antigo era um exemplo "SEU_USUARIO" que sempre falhava). */
    cfg->save_icons_url[0] = 0;
    cfg->hublink_always = 0;
    cfg->update_auto = 1;
    cfg->ftp_password[0] = '\0';
    cfg->ra_enabled = 0;
    cfg->ra_server[0] = 0;
}

const char *ini_emu_motor(const char *id)
{
    if (!id || !id[0]) return NULL;
    for (int m = 0; m < INI_EMU_MOTORS; m++) {
        if (s_cfg.emu_motor_id[m][0] && strcasecmp(s_cfg.emu_motor_id[m], id) == 0)
            return s_cfg.emu_motor_path[m][0] ? s_cfg.emu_motor_path[m] : NULL;
    }
    return NULL;
}

void ini_set_emu_motor(const char *id, const char *path)
{
    if (!id || !id[0]) return;
    int slot = -1, free_slot = -1;
    for (int m = 0; m < INI_EMU_MOTORS; m++) {
        if (s_cfg.emu_motor_id[m][0] && strcasecmp(s_cfg.emu_motor_id[m], id) == 0) { slot = m; break; }
        if (!s_cfg.emu_motor_id[m][0] && free_slot < 0) free_slot = m;
    }
    if (!path || !path[0]) {
        if (slot >= 0) { s_cfg.emu_motor_id[slot][0] = '\0'; s_cfg.emu_motor_path[slot][0] = '\0'; }
        return;
    }
    if (slot < 0) slot = free_slot;
    if (slot < 0) return;
    snprintf(s_cfg.emu_motor_id[slot], sizeof(s_cfg.emu_motor_id[slot]), "%s", id);
    snprintf(s_cfg.emu_motor_path[slot], sizeof(s_cfg.emu_motor_path[slot]), "%s", path);
}

LauncherConfig *ini_get(void)
{
    return &s_cfg;
}

int ini_load(LauncherConfig *cfg)
{
    FILE *f = NULL;
    char line[512];
    int i;

    if (!cfg)
        cfg = &s_cfg;

    ini_set_defaults(cfg);

    /* 1. Tenta primeiro no mesmo diretório/dispositivo de onde launcher.elf iniciou */
    if (g_boot_path[0] != '\0') {
        char boot_root[256];
        char boot_ini[300];
        ini_boot_root(boot_root, sizeof(boot_root));
        const char *sub_paths[] = { "SYS-CONF/launcher.ini", "launcher.ini", NULL };
        for (int b = 0; sub_paths[b] && !f; b++) {
            snprintf(boot_ini, sizeof(boot_ini), "%s/%s", boot_root, sub_paths[b]);
            f = fopen(boot_ini, "r");
            if (f) {
                log_info("launcher.ini encontrado em: %s", boot_ini);
                snprintf(s_loaded_path, sizeof(s_loaded_path), "%s", boot_ini);
                break;
            }
        }
    }

    for (i = 0; !f && s_ini_paths[i]; i++) {
        f = fopen(s_ini_paths[i], "r");
        if (f) {
            log_info("launcher.ini encontrado em: %s", s_ini_paths[i]);
            snprintf(s_loaded_path, sizeof(s_loaded_path), "%s", s_ini_paths[i]);
            break;
        }
    }

    if (!f) {
        log_info("launcher.ini nao encontrado. Usando configuracoes padrao.");
        cfg->video_ok = -1;
        return 0;
    }

    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        char *key = line;
        char *val = eq + 1;

        char *nl = strchr(val, '\r');
        if (nl) *nl = '\0';
        nl = strchr(val, '\n');
        if (nl) *nl = '\0';

        if (strcmp(key, "wizard_completed") == 0)
            cfg->wizard_completed = atoi(val);
        else if (strcmp(key, "boot_mc_installed") == 0)
            cfg->boot_mc_installed = atoi(val);
        else if (strcmp(key, "accent") == 0)
            cfg->accent_index = atoi(val) & 3;
        else if (strcmp(key, "theme") == 0 || strcmp(key, "tema") == 0)
            strncpy(cfg->theme, val, sizeof(cfg->theme) - 1);
        else if (strcmp(key, "lang") == 0)
            cfg->lang = atoi(val);
        else if (strcmp(key, "video_mode") == 0) {
            int vm = atoi(val);
            cfg->video_mode = (vm >= 0 && vm < 20) ? vm : 6;
        }
        else if (strncmp(key, "screen_adj_", 11) == 0) {
            /* screen_adj_<modo>=<x>,<y>,<pct> */
            int m = atoi(key + 11), x = 0, y = 0, pct = 100;
            if (m >= 0 && m < 20 && sscanf(val, "%d,%d,%d", &x, &y, &pct) == 3) {
                cfg->scr_x[m] = (short)x;
                cfg->scr_y[m] = (short)y;
                cfg->scr_pct[m] = (unsigned char)((pct >= 50 && pct <= 100) ? pct : 100);
            }
        }
        else if (strcmp(key, "video_ok") == 0) {
            int vm = atoi(val);
            cfg->video_ok = (vm >= 0 && vm < 20) ? vm : -1;
        }
        else if (strcmp(key, "boot_video_pending") == 0)
            cfg->boot_video_pending = atoi(val);
        else if (strcmp(key, "boot_mc_keep") == 0)
            cfg->boot_mc_keep = atoi(val) ? 1 : 0;
        else if (strcmp(key, "tv_wide") == 0)
            cfg->tv_wide = atoi(val) != 0;
        else if (strcmp(key, "neutrino_new") == 0)
            cfg->neutrino_new = atoi(val) != 0;
        else if (strcmp(key, "menu_480p") == 0)
            cfg->menu_480p = atoi(val) != 0;
        else if (strcmp(key, "waves_bg") == 0)
            cfg->waves_bg = atoi(val);
        else if (strcmp(key, "cover_download") == 0)
            cfg->cover_download = atoi(val);
        else if (strcmp(key, "games_sort") == 0)
            cfg->games_sort = (atoi(val) >= 0 && atoi(val) <= 2) ? atoi(val) : 0;
        else if (strcmp(key, "net_mode") == 0)
            cfg->net_mode = atoi(val);
        else if (strcmp(key, "ip_addr") == 0)
            strncpy(cfg->ip_addr, val, sizeof(cfg->ip_addr) - 1);
        else if (strcmp(key, "netmask") == 0)
            strncpy(cfg->netmask, val, sizeof(cfg->netmask) - 1);
        else if (strcmp(key, "gateway") == 0)
            strncpy(cfg->gateway, val, sizeof(cfg->gateway) - 1);
        else if (strcmp(key, "dns") == 0)
            strncpy(cfg->dns, val, sizeof(cfg->dns) - 1);
        else if (strcmp(key, "smb_proto") == 0)
            cfg->smb_proto = atoi(val);
        else if (strcmp(key, "smb_port") == 0)
            cfg->smb_port = atoi(val);
        else if (strcmp(key, "smb_server") == 0)
            strncpy(cfg->smb_server, val, sizeof(cfg->smb_server) - 1);
        else if (strcmp(key, "smb_share") == 0)
            strncpy(cfg->smb_share, val, sizeof(cfg->smb_share) - 1);
        else if (strcmp(key, "smb_user") == 0)
            strncpy(cfg->smb_user, val, sizeof(cfg->smb_user) - 1);
        else if (strcmp(key, "smb_password") == 0)
            strncpy(cfg->smb_password, val, sizeof(cfg->smb_password) - 1);
        else if (strcmp(key, "store_dest") == 0)
            cfg->store_dest = atoi(val);
        else if (strcmp(key, "store_autoinstall") == 0)
            cfg->store_autoinstall = atoi(val);
        else if (strcmp(key, "store_repo_type") == 0)
            cfg->store_repo_type = atoi(val);
        else if (strcmp(key, "store_server_ip") == 0)
            strncpy(cfg->store_server_ip, val, sizeof(cfg->store_server_ip) - 1);
        else if (strcmp(key, "store_server_port") == 0)
            cfg->store_server_port = atoi(val);
        else if (strcmp(key, "store_api_path") == 0)
            strncpy(cfg->store_api_path, val, sizeof(cfg->store_api_path) - 1);
        else if (strcmp(key, "catalog_url") == 0)
            strncpy(cfg->catalog_url, val, sizeof(cfg->catalog_url) - 1);
        else if (strcmp(key, "store_buffer_kb") == 0) {
            cfg->store_buffer_kb = atoi(val);
            if (cfg->store_buffer_kb < 48) cfg->store_buffer_kb = 48;
            if (cfg->store_buffer_kb > 256) cfg->store_buffer_kb = 256;
        }
        else if (strcmp(key, "store_page_size") == 0) {
            cfg->store_page_size = atoi(val);
            if (cfg->store_page_size < 5) cfg->store_page_size = 5;
            if (cfg->store_page_size > 100) cfg->store_page_size = 100;
        }
        else if (strcmp(key, "games_path") == 0)
            strncpy(cfg->games_path, val, sizeof(cfg->games_path) - 1);
        else if (strcmp(key, "apps_path") == 0)
            strncpy(cfg->apps_path, val, sizeof(cfg->apps_path) - 1);
        else if (strcmp(key, "art_path") == 0)
            strncpy(cfg->art_path, val, sizeof(cfg->art_path) - 1);
        else if (strcmp(key, "runner_ps2") == 0)
            cfg->runner_ps2 = atoi(val);
        else if (strcmp(key, "runner_ps1") == 0)
            cfg->runner_ps1 = atoi(val);
        else if (strcmp(key, "quick_boot") == 0)
            cfg->quick_boot = atoi(val);
        else if (strcmp(key, "vmc_mode") == 0)
            cfg->vmc_mode = atoi(val);
        else if (strcmp(key, "mx4sio_auto") == 0) {
            int v = atoi(val);
            cfg->mx4sio_auto = (v >= MX4SIO_AUTO_NOVO && v <= MX4SIO_AUTO_SEM) ? v : MX4SIO_AUTO_NOVO;
        }
        else if (strcmp(key, "hdd_mode") == 0) {
            if (strcasecmp(val, "off") == 0 || strcmp(val, "0") == 0)
                cfg->hdd_mode = HDD_MODE_OFF;
            else if (strcasecmp(val, "manual") == 0 || strcmp(val, "1") == 0)
                cfg->hdd_mode = HDD_MODE_MANUAL;
            else if (strcasecmp(val, "auto") == 0 || strcmp(val, "2") == 0)
                cfg->hdd_mode = HDD_MODE_AUTO;
        }
        else if (strcmp(key, "hdd_enabled") == 0) {
            cfg->hdd_enabled = atoi(val);
            if (cfg->hdd_enabled == 0)
                cfg->hdd_mode = HDD_MODE_OFF;
        }
        else if (strcmp(key, "last_console") == 0) {
            strncpy(cfg->last_emu_console, val, sizeof(cfg->last_emu_console) - 1);
            cfg->last_emu_console[sizeof(cfg->last_emu_console) - 1] = '\0';
        }
        else if (strcmp(key, "last_game") == 0) {
            strncpy(cfg->last_emu_game, val, sizeof(cfg->last_emu_game) - 1);
            cfg->last_emu_game[sizeof(cfg->last_emu_game) - 1] = '\0';
        }
        else if (strcmp(key, "snes_boxart_url") == 0) {
            strncpy(cfg->snes_boxart_url, val, sizeof(cfg->snes_boxart_url) - 1);
            cfg->snes_boxart_url[sizeof(cfg->snes_boxart_url) - 1] = '\0';
        }
        else if (strcmp(key, "megadrive_boxart_url") == 0 || strcmp(key, "genesis_boxart_url") == 0 || strcmp(key, "md_boxart_url") == 0) {
            strncpy(cfg->megadrive_boxart_url, val, sizeof(cfg->megadrive_boxart_url) - 1);
            cfg->megadrive_boxart_url[sizeof(cfg->megadrive_boxart_url) - 1] = '\0';
        }
        else if (strcmp(key, "ps1_boxart_url") == 0 || strcmp(key, "pops_boxart_url") == 0) {
            strncpy(cfg->ps1_boxart_url, val, sizeof(cfg->ps1_boxart_url) - 1);
            cfg->ps1_boxart_url[sizeof(cfg->ps1_boxart_url) - 1] = '\0';
        }
        else if (strncmp(key, "emu_motor_", 10) == 0 && key[10]) {
            ini_set_emu_motor(key + 10, val);
        }
        else if (strcmp(key, "wonderswan_boxart_url") == 0 || strcmp(key, "ws_boxart_url") == 0) {
            strncpy(cfg->wonderswan_boxart_url, val, sizeof(cfg->wonderswan_boxart_url) - 1);
            cfg->wonderswan_boxart_url[sizeof(cfg->wonderswan_boxart_url) - 1] = '\0';
        }
        else if (strcmp(key, "pops_vcd_dir") == 0) {
            strncpy(cfg->pops_vcd_dir, val, sizeof(cfg->pops_vcd_dir) - 1);
            cfg->pops_vcd_dir[sizeof(cfg->pops_vcd_dir) - 1] = '\0';
        }
        else if (strcmp(key, "pops_engine_dir") == 0) {
            strncpy(cfg->pops_engine_dir, val, sizeof(cfg->pops_engine_dir) - 1);
            cfg->pops_engine_dir[sizeof(cfg->pops_engine_dir) - 1] = '\0';
        }
        else if (strcmp(key, "debug_pops") == 0) {
            cfg->debug_pops = atoi(val);
        }
        else if (strcasecmp(key, "gsm") == 0) {
            gsm_parse_setting(val, &cfg->gsm_global);
        }
        else if (strcmp(key, "save_icons_download") == 0) {
            cfg->save_icons_download = atoi(val);
        }
        else if (strcmp(key, "update_auto") == 0) {
            cfg->update_auto = atoi(val) ? 1 : 0;
        }
        else if (strcmp(key, "update_skip") == 0) {
            snprintf(cfg->update_skip, sizeof(cfg->update_skip), "%.15s", val);
        }
        else if (strcmp(key, "update_url") == 0) {
            snprintf(cfg->update_url, sizeof(cfg->update_url), "%.159s", val);
        }
        else if (strcmp(key, "ftp_password") == 0) {
            snprintf(cfg->ftp_password, sizeof(cfg->ftp_password), "%.11s", val);
        }
        else if (strcmp(key, "hublink_always") == 0) {
            cfg->hublink_always = atoi(val) ? 1 : 0;
        }
        else if (strcmp(key, "ra_enabled") == 0) {
            cfg->ra_enabled = atoi(val) ? 1 : 0;
        }
        else if (strcmp(key, "ra_server") == 0) {
            strncpy(cfg->ra_server, val, sizeof(cfg->ra_server) - 1);
            cfg->ra_server[sizeof(cfg->ra_server) - 1] = '\0';
        }
        else if (strcmp(key, "save_icons_url") == 0) {
            strncpy(cfg->save_icons_url, val, sizeof(cfg->save_icons_url) - 1);
            cfg->save_icons_url[sizeof(cfg->save_icons_url) - 1] = '\0';
            if (strstr(cfg->save_icons_url, "SEU_USUARIO"))
                cfg->save_icons_url[0] = 0; /* URL de exemplo gravada por versoes antigas */
        }
    }

    fclose(f);
    /* Ate a 1.0.86 a chave video_ok nao existia. La, modo HD gravado sem pendencia queria dizer que o usuario
     * confirmou com START na ultima vez: vale como confirmado. */
    if (cfg->video_ok == -2)
        cfg->video_ok = (!cfg->boot_video_pending && !GFX_VIDEO_IS_SD(cfg->video_mode)) ? cfg->video_mode : -1;
    log_info("launcher.ini carregado com sucesso (hdd_mode=%d video_mode=%d video_ok=%d mx4sio_auto=%d)", cfg->hdd_mode,
             cfg->video_mode, cfg->video_ok, cfg->mx4sio_auto);
    return 0;
}

int ini_save(const LauncherConfig *cfg)
{
    FILE *f = NULL;

    if (!cfg)
        cfg = &s_cfg;

    /* Ordem: (1) o mesmo arquivo de onde foi lido; (2) junto ao launcher.elf (mmce/mass);
     * (3) Memory Card, USB e host. O caminho efetivamente gravado vira o caminho "carregado",
     * para que todas as gravacoes seguintes (e o proximo boot) usem o mesmo arquivo. */
    char boot_root[256];
    char cand[4][300];
    int nc = 0;
    if (s_loaded_path[0] != '\0')
        snprintf(cand[nc++], sizeof(cand[0]), "%s", s_loaded_path);
    if (g_boot_path[0] != '\0' &&
        (strncmp(g_boot_path, "mmce", 4) == 0 || strncmp(g_boot_path, "mass", 4) == 0)) {
        ini_boot_root(boot_root, sizeof(boot_root));
        snprintf(cand[nc++], sizeof(cand[0]), "%s/SYS-CONF/launcher.ini", boot_root);
        snprintf(cand[nc++], sizeof(cand[0]), "%s/launcher.ini", boot_root);
    }
    for (int i = 0; !f && i < nc; i++) {
        f = fopen(cand[i], "w");
        if (f && strcmp(cand[i], s_loaded_path) != 0)
            snprintf(s_loaded_path, sizeof(s_loaded_path), "%s", cand[i]);
    }
    static const char *s_save_fallback[] = {
        "mc0:/SYS-CONF/launcher.ini", "mass:/launcher.ini", "host:launcher.ini", "launcher.ini", NULL
    };
    for (int i = 0; !f && s_save_fallback[i]; i++) {
        f = fopen(s_save_fallback[i], "w");
        if (f)
            snprintf(s_loaded_path, sizeof(s_loaded_path), "%s", s_save_fallback[i]);
    }

    if (!f) {
        log_error("Erro ao gravar launcher.ini");
        return -1;
    }

    fprintf(f, "# PS2 Launcher & Nexus OS - Configuracoes\n\n");

    fprintf(f, "[System]\n");
    fprintf(f, "wizard_completed=%d\n", cfg->wizard_completed);
    fprintf(f, "boot_mc_installed=%d\n", cfg->boot_mc_installed);
    fprintf(f, "accent=%d\n", cfg->accent_index);
    fprintf(f, "theme=%s\n", cfg->theme[0] ? cfg->theme : "nuld");
    fprintf(f, "lang=%d\n", cfg->lang);
    fprintf(f, "video_mode=%d\n", cfg->video_mode);
    fprintf(f, "video_ok=%d\n", cfg->video_ok);
    fprintf(f, "boot_video_pending=%d\n", cfg->boot_video_pending);
    fprintf(f, "boot_mc_keep=%d\n", cfg->boot_mc_keep);
    fprintf(f, "tv_wide=%d\n", cfg->tv_wide);
    fprintf(f, "neutrino_new=%d\n", cfg->neutrino_new);
    fprintf(f, "menu_480p=%d\n", cfg->menu_480p);
    for (int m = 0; m < 20; m++) {
        int pct = cfg->scr_pct[m] ? cfg->scr_pct[m] : 100;
        if (cfg->scr_x[m] || cfg->scr_y[m] || pct != 100)
            fprintf(f, "screen_adj_%d=%d,%d,%d\n", m, cfg->scr_x[m], cfg->scr_y[m], pct);
    }
    fprintf(f, "waves_bg=%d\n", cfg->waves_bg);
    fprintf(f, "cover_download=%d\n", cfg->cover_download);
    fprintf(f, "games_sort=%d\n\n", cfg->games_sort);

    fprintf(f, "[Network]\n");
    fprintf(f, "net_mode=%d\n", cfg->net_mode);
    fprintf(f, "ip_addr=%s\n", cfg->ip_addr);
    fprintf(f, "netmask=%s\n", cfg->netmask);
    fprintf(f, "gateway=%s\n", cfg->gateway);
    fprintf(f, "dns=%s\n\n", cfg->dns);

    fprintf(f, "[SMB]\n");
    fprintf(f, "smb_proto=%d\n", cfg->smb_proto);
    fprintf(f, "smb_port=%d\n", cfg->smb_port);
    fprintf(f, "smb_server=%s\n", cfg->smb_server);
    fprintf(f, "smb_share=%s\n", cfg->smb_share);
    fprintf(f, "smb_user=%s\n", cfg->smb_user);
    fprintf(f, "smb_password=%s\n\n", cfg->smb_password);

    fprintf(f, "[Store]\n");
    fprintf(f, "store_dest=%d\n", cfg->store_dest);
    fprintf(f, "store_autoinstall=%d\n", cfg->store_autoinstall);
    fprintf(f, "store_repo_type=%d\n", cfg->store_repo_type);
    fprintf(f, "store_server_ip=%s\n", cfg->store_server_ip);
    fprintf(f, "store_server_port=%d\n", cfg->store_server_port);
    fprintf(f, "store_api_path=%s\n", cfg->store_api_path);
    fprintf(f, "catalog_url=%s\n", cfg->catalog_url);
    fprintf(f, "store_buffer_kb=%d\n", cfg->store_buffer_kb);
    fprintf(f, "store_page_size=%d\n\n", cfg->store_page_size);

    fprintf(f, "[Paths]\n");
    fprintf(f, "games_path=%s\n", cfg->games_path);
    fprintf(f, "apps_path=%s\n", cfg->apps_path);
    fprintf(f, "art_path=%s\n\n", cfg->art_path);

    fprintf(f, "[Boot]\n");
    fprintf(f, "runner_ps2=%d\n", cfg->runner_ps2);
    fprintf(f, "runner_ps1=%d\n", cfg->runner_ps1);
    fprintf(f, "quick_boot=%d\n", cfg->quick_boot);
    fprintf(f, "vmc_mode=%d\n", cfg->vmc_mode);

    fprintf(f, "mx4sio_auto=%d\n", cfg->mx4sio_auto);

    const char *mode_str = "auto";
    if (cfg->hdd_mode == HDD_MODE_OFF) mode_str = "off";
    else if (cfg->hdd_mode == HDD_MODE_MANUAL) mode_str = "manual";
    fprintf(f, "hdd_mode=%s\n", mode_str);
    fprintf(f, "hdd_enabled=%d\n\n", (cfg->hdd_mode != HDD_MODE_OFF) ? 1 : 0);

    fprintf(f, "[Emulators]\n");
    fprintf(f, "last_console=%s\n", cfg->last_emu_console);
    fprintf(f, "last_game=%s\n", cfg->last_emu_game);
    fprintf(f, "snes_boxart_url=%s\n", cfg->snes_boxart_url);
    fprintf(f, "megadrive_boxart_url=%s\n", cfg->megadrive_boxart_url);
    fprintf(f, "ps1_boxart_url=%s\n", cfg->ps1_boxart_url);
    fprintf(f, "wonderswan_boxart_url=%s\n", cfg->wonderswan_boxart_url);
    for (int m = 0; m < INI_EMU_MOTORS; m++) {
        if (cfg->emu_motor_id[m][0] && cfg->emu_motor_path[m][0])
            fprintf(f, "emu_motor_%s=%s\n", cfg->emu_motor_id[m], cfg->emu_motor_path[m]);
    }
    fprintf(f, "pops_vcd_dir=%s\n", cfg->pops_vcd_dir);
    fprintf(f, "pops_engine_dir=%s\n", cfg->pops_engine_dir);
    fprintf(f, "debug_pops=%d\n\n", cfg->debug_pops);

    char gsm_val[24] = {0};
    gsm_format_value(&cfg->gsm_global, gsm_val, sizeof(gsm_val));
    fprintf(f, "[video]\n");
    fprintf(f, "gsm=%s\n\n", gsm_val);
    fprintf(f, "[SaveIcons]\n");
    fprintf(f, "save_icons_download=%d\n", cfg->save_icons_download);
    fprintf(f, "save_icons_url=%s\n\n", cfg->save_icons_url);
    fprintf(f, "[HubLink]\n");
    fprintf(f, "hublink_always=%d\n", cfg->hublink_always);
    fprintf(f, "ftp_password=%s\n", cfg->ftp_password);
    fprintf(f, "ra_enabled=%d\n", cfg->ra_enabled);
    fprintf(f, "ra_server=%s\n\n", cfg->ra_server);
    fprintf(f, "[Atualizacao]\n");
    fprintf(f, "update_auto=%d\n", cfg->update_auto);
    fprintf(f, "update_skip=%s\n", cfg->update_skip);
    if (cfg->update_url[0]) fprintf(f, "update_url=%s\n", cfg->update_url);

    int bad = ferror(f) != 0;
    bad |= fclose(f) != 0;
    if (bad) { /* ate a 1.0.87 o log dizia "salvo" mesmo sem espaco ou com o cartao fora */
        log_error("launcher.ini: erro ao gravar em %s", s_loaded_path);
        return -1;
    }
    log_info("launcher.ini salvo em %s", s_loaded_path);
    return 0;
}
