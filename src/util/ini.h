#ifndef PS2L_INI_H
#define PS2L_INI_H

#include <tamtypes.h>
#include "games/gsm.h"

typedef enum {
    HDD_MODE_OFF = 0,       /* HDD desativado — nunca carrega drivers de disco */
    HDD_MODE_MANUAL = 1,    /* Carrega somente sob demanda (ao entrar na aba hdd0:) */
    HDD_MODE_AUTO = 2       /* Carrega em segundo plano 1.5s apos o Hub iniciar */
} HddMode;

typedef struct {
    /* Aparência e Idioma */
    int wizard_completed;   /* 1=Configurado/Concluido, 0=Primeiro boot (Wizard) */
    int boot_mc_installed;  /* 1=BOOT.ELF gravado no Memory Card */
    int accent_index;       /* Legado / Fallback */
    char theme[32];         /* Tema visual (ex: "nuld", "torres", "ocaso") */
    int lang;               /* 0=pt-BR, 1=en, 2=es, 3=fr */
    int video_mode;         /* 0..6 Component/HDMI/Auto, 7..19 VGA (ver gfx.h) */
    int boot_video_pending; /* Rede de seguranca: 1 durante boot HD/VGA ate UI confirmar OK */
    /* Ajustar Tela (overscan) por modo de video 0..19: deslocamento em px e tamanho em % (0 = 100) */
    short scr_x[20], scr_y[20];
    unsigned char scr_pct[20];
    int waves_bg;           /* 1=Ativado, 0=Desativado */
    int cover_download;     /* 1=Ativado (xlenore GitHub), 0=Desativado */

    /* Configurações de Rede */
    int net_mode;           /* 0=DHCP, 1=Estatico */
    char ip_addr[16];
    char netmask[16];
    char gateway[16];
    char dns[16];

    /* Configurações de SMB (Suporte moderno a SMB2/SMB3) */
    int smb_proto;          /* 0=SMB2/SMB3 (Moderno / Win 10/11/Samba), 1=SMB1 (Legado) */
    int smb_port;           /* 445 (SMB2/3) ou 139 (SMB1) */
    char smb_server[64];    /* IP ou Hostname (ex: 192.168.1.100) */
    char smb_share[32];     /* Pasta compartilhada (ex: PS2SMB) */
    char smb_user[32];      /* Usuário (ex: guest) */
    char smb_password[32];  /* Senha de rede */

    /* Configurações da Loja (Store Config) */
    int store_dest;         /* 0=mass:/APPS/ (USB), 1=mass1:/APPS/ (MX4SIO), 2=mc0:/APPS/ (MC), 3=hdd0:+OPL/APPS/ (HDD) */
    int store_autoinstall;  /* 1=Sim, 0=Nao */
    int store_repo_type;    /* 0=Oficial GitHub CDN, 1=Servidor Local / LAN, 2=Personalizado */
    char store_server_ip[32];   /* IP do servidor local (ex: 192.168.1.100) */
    int  store_server_port;     /* Porta do servidor local (ex: 8080) */
    char store_api_path[64];    /* Rota da API / JSON no servidor (ex: /catalogo.json) */
    char catalog_url[128];  /* URL do repositório de homebrews */
    int  store_buffer_kb;   /* Buffer de rede da Loja em KB (padrao 128, min 48, max 256) */
    int  store_page_size;   /* Itens por pagina do catalogo (padrao 30, min 5, max 100) */

    /* Caminhos do Sistema */
    char games_path[64];
    char apps_path[64];
    char art_path[64];

    /* Executores e Boot */
    int runner_ps2;         /* 0=Neutrino (Moderno / TOML), 1=OPL Core */
    int runner_ps1;         /* 0=POPStarter r13, 1=DKWDRV */
    int quick_boot;         /* 1=Ativado, 0=Desativado */
    int vmc_mode;           /* 0=Por Jogo (mass:/VMC/<ID>.bin), 1=Compartilhado, 2=Desativado */
    int hdd_enabled;        /* Legado */
    int hdd_mode;           /* 0=off, 1=manual, 2=auto */

    /* Emuladores e Retro */
    char last_emu_console[32];  /* Ex: "SNES" */
    char last_emu_game[160];    /* Ex: "Super Mario World (USA).sfc" */
    char snes_boxart_url[256];      /* URL repo de capas SNES (RetroArch / HarryTheTurtle) */
    char megadrive_boxart_url[256]; /* URL repo de capas Mega Drive / Genesis */
    char ps1_boxart_url[256];       /* URL repo de capas PS1 / POPS */

    /* POPS (PlayStation 1) */
    char pops_vcd_dir[128];     /* Pasta customizada para VCDs (vazio = pasta onde a ROM está) */
    char pops_engine_dir[128];  /* Pasta do motor POPStarter (padrão: "mass:/SYS-LOAD/pops") */
    int  debug_pops;            /* 1=Exibe tela de depuração antes do boot, 0=Boot direto */

    /* GSM Global (padrao: desligado) */
    GsmSetting gsm_global;

    /* Icones de Save 3D (cache em ICONS/, download sob demanda) */
    int  save_icons_download;      /* 1=Ligado (padrao), 0=Desligado */
    char save_icons_url[192];      /* URL base raw.githubusercontent.com */
} LauncherConfig;

void ini_set_defaults(LauncherConfig *cfg);
int ini_load(LauncherConfig *cfg);
int ini_save(const LauncherConfig *cfg);
LauncherConfig *ini_get(void);

#endif
