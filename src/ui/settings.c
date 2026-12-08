/*
 * settings.c — Central de Configurações Avançada (PS2 NEXUS OS)
 *
 * Categorias navegáveis via L1 / R1:
 *   0: Geral & Idioma (Troca de idioma, tema, resolução e ondas)
 *   1: Rede & SMB (Suporte moderno a SMB2/SMB3, IP manual/DHCP e editor de octetos)
 *   2: Loja & Armazenamento (Local de download de jogos/apps, auto-instalação)
 *   3: Executores & Boot (Neutrino vs OPL Core, POPStarter, Quick Boot, HDD)
 *   4: Hardware do PS2 (Diagnóstico de hardware, EE, IOP, GS, MX4SIO)
 */

#include "ui/screens.h"
#include "ui/credits_icons_data.h"
#include "app.h"
#include "gfx/gfx.h"
#include "gfx/ui_data.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "input/pad.h"
#include "sound/sound.h"
#include "util/ini.h"
#include "util/i18n.h"
#include "util/log.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "games/opl_smb.h"
#include "fs/hdd_manager.h"
#include "fs/boot_installer.h"
#include "games/gsm.h"
#include "games/neutrino.h"

#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#define TAB_COUNT 5

static const char *s_tab_keys[TAB_COUNT] = {
    "tab.general",
    "tab.network",
    "tab.store",
    "tab.boot",
    "tab.hardware"
};

typedef struct {
    const char *label;
    const char *desc;
    int         val_idx;
    int         val_count;
    char        options[32][48];
} ConfigItem;

/* Estrutura e dados da Aba 4: Creditos e Reconhecimento da Comunidade */
typedef struct {
    const char *name;
    const char *role;
    const char *url;
    const char *desc;
} CreditEntry;

static const CreditEntry s_credits[6] = {
    { "ps2homebrew", "[OPL / PS2SDK / BDM]", "https://github.com/ps2homebrew",
      "Ecossistema base: Open PS2 Loader, PS2SDK, drivers BDM e wLaunchELF." },
    { "ps2max32", "[Neutrino / Modular TOML]", "https://github.com/ps2max32",
      "Desenvolvedor do Neutrino: executor veloz e modular de jogos de PS2." },
    { "danielnuld", "[UI / Conceito NULD]", "https://github.com/danielnuld",
      "Criador da identidade visual NULD e conceitos modernos de interface." },
    { "ffgriever-pl", "[OPL Core / GSM]", "https://github.com/ffgriever-pl",
      "Pioneiro no GSM (Graphics Synthesizer Mode Selector) e nucleo OPL." },
    { "HardLevel", "[Comunidade & Conteudo]", "https://hardlevel.com.br",
      "Portal HardLevel: testes, documentacao, guias tecnicos e divulgacao." },
    { "xlenore", "[Cheats DB & Widescreen]", "https://github.com/xlenore",
      "Base de dados unificada de Cheats (.cht) e patches widescreen." }
};

static gfx_tex s_credits_tex;
static int s_credits_tex_tried = 0;

static void ensure_credits_tex(void)
{
    if (!s_credits_tex_tried) {
        s_credits_tex_tried = 1;
        gfx_tex_upload(&s_credits_tex, credits_icons_atlas,
                       CREDITS_ATLAS_W, CREDITS_ATLAS_H,
                       GS_PSM_8, credits_icons_clut);
    }
}

/* Itens da Aba 0: Geral & Idioma */
static ConfigItem s_tab0_items[] = {
    {
        "Idioma da Interface",
        "Altera o idioma dos menus, botoes e notificacoes do sistema.",
        0, 1,
        { "Portugues (Brasil)" }
    },
    {
        "Tema da Interface",
        "Tema visual, paleta de cores e plano de fundo (THEMES/).",
        0, 1,
        { "NULD" }
    },
    {
        "Grupo de Video",
        "Componente/HDMI (recomendados) ou VGA/Avancado (exige cabo VGA ou Sync-on-Green).",
        0, 2,
        { "Componente/HDMI (recomendados)", "VGA/Avancado (cabo VGA / Sync-on-Green)" }
    },
    {
        "Resolucao de Video",
        "Modo de video do Graphics Synthesizer (Auto mantem proporcao 16:9).",
        6, 7,
        { "720p HD (1280x720)" }
    },
    {
        "Maior Resolucao Possivel",
        "Testa de 1080i ate SD com confirmacao em 10s; salva o primeiro modo visivel.",
        0, 1,
        { "Pressione [X] para iniciar teste" }
    },
    {
        "Teste de Video (Padrao)",
        "Exibe grade, barras de cor, textos, linhas 1px (interlace) e borda overscan.",
        0, 1,
        { "Pressione [X] para abrir padrao" }
    },
    {
        "Ondas Azuis no Fundo (Carbon)",
        "Efeito de ondas bioluminescentes animadas sobre a fibra de carbono.",
        1, 2,
        { "Desativado (Fundo Estatico)", "Ativado (Fluido a 60 FPS)" }
    },
    {
        "Download de Capas (xlenore)",
        "Baixa automaticamente as capas dos jogos do repositorio xlenore/ps2-covers via rede.",
        1, 2,
        { "Desativado", "Ativado (xlenore GitHub)" }
    },
    {
        "Ajustar Tela (Tamanho e Posicao)",
        "Corrige imagem cortada ou deslocada pela TV/conversor (overscan). Salvo para cada modo de video.",
        0, 1,
        { "Pressione [X] para ajustar" }
    }
};
#define TAB0_COUNT ((int)(sizeof(s_tab0_items) / sizeof(s_tab0_items[0])))

/* Estado do teste guiado "Maior Resolucao Possivel" (10s por modo) */
static const int s_max_res_order[] = { 1, 0, 5, 2, 3, 4 };
#define MAX_RES_STEPS 6
static int   s_res_test_active = 0;
static int   s_res_test_idx    = 0;
static int   s_res_test_prev   = 6;
static float s_res_test_timer  = 10.0f;
static int   s_vpat_active     = 0;
static int   s_vpat_mode       = 6;

static char s_save_toast[64]; /* definidos mais abaixo */
static int  s_toast_cnt;

/* Estado da tela "Ajustar Tela" (overscan): mexe ao vivo na area visivel do modo atual */
static int s_sadj_active = 0;
static int s_sadj_mode = 6;
static int s_sadj_orig_x, s_sadj_orig_y, s_sadj_orig_pct;
static int s_sadj_hold = 0;

static void sadj_open(void)
{
    s_sadj_mode = gfx_get_video_mode();
    gfx_screen_adjust_get(s_sadj_mode, &s_sadj_orig_x, &s_sadj_orig_y, &s_sadj_orig_pct);
    s_sadj_hold = 0;
    s_sadj_active = 1;
}

/* Repeticao ao segurar: 1 passo no toque, depois 1 por quadro apos ~1/3 s */
static int sadj_step(unsigned mask)
{
    if (pad_pressed(mask)) return 1;
    if (pad_held(mask) && s_sadj_hold > 20) return 1;
    return 0;
}

static void sadj_update(void)
{
    int x, y, pct;
    gfx_screen_adjust_get(s_sadj_mode, &x, &y, &pct);
    int any = pad_held(PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN | PAD_L1 | PAD_R1);
    s_sadj_hold = any ? s_sadj_hold + 1 : 0;
    int nx = x, ny = y, np = pct;
    if (sadj_step(PAD_LEFT))  nx -= 2;
    if (sadj_step(PAD_RIGHT)) nx += 2;
    if (sadj_step(PAD_UP))    ny -= 2;
    if (sadj_step(PAD_DOWN))  ny += 2;
    if (sadj_step(PAD_L1))    np -= 1;
    if (sadj_step(PAD_R1))    np += 1;
    if (pad_pressed(PAD_TRIANGLE)) { nx = 0; ny = 0; np = 100; sound_play(SFX_MOVE, 70); }
    if (nx != x || ny != y || np != pct)
        gfx_screen_adjust_set(s_sadj_mode, nx, ny, np);

    if (pad_pressed(PAD_CROSS)) {
        LauncherConfig *cfg = ini_get();
        gfx_screen_adjust_get(s_sadj_mode, &x, &y, &pct);
        if (cfg && s_sadj_mode >= 0 && s_sadj_mode < 20) {
            cfg->scr_x[s_sadj_mode] = (short)x;
            cfg->scr_y[s_sadj_mode] = (short)y;
            cfg->scr_pct[s_sadj_mode] = (unsigned char)pct;
            ini_save(cfg);
        }
        s_sadj_active = 0;
        sound_play(SFX_CONFIRM, 90);
        snprintf(s_save_toast, sizeof(s_save_toast), "Tela ajustada: %d%% (%d, %d)", pct, x, y);
        s_toast_cnt = 140;
    } else if (pad_pressed(PAD_CIRCLE)) {
        gfx_screen_adjust_set(s_sadj_mode, s_sadj_orig_x, s_sadj_orig_y, s_sadj_orig_pct);
        s_sadj_active = 0;
        sound_play(SFX_PANEL, 70);
    }
}

static void sadj_draw(void)
{
    int gw = gfx_w(), gh = gfx_h();
    int x, y, pct;
    gfx_screen_adjust_get(s_sadj_mode, &x, &y, &pct);
    gfx_rect(0, 0, gw, gh, 0x0A0C10);
    for (int gx = 0; gx < gw; gx += 64) gfx_rect(gx, 0, 1, gh, 0x1A2130);
    for (int gy = 0; gy < gh; gy += 64) gfx_rect(0, gy, gw, 1, 0x1A2130);
    /* Borda da area visivel: as 4 linhas amarelas devem aparecer inteiras na TV */
    gfx_rect(0, 0, gw, 3, 0xFFD60A);
    gfx_rect(0, gh - 3, gw, 3, 0xFFD60A);
    gfx_rect(0, 0, 3, gh, 0xFFD60A);
    gfx_rect(gw - 3, 0, 3, gh, 0xFFD60A);
    /* Cantos e cruz central */
    int c = gh / 8;
    gfx_rect(0, 0, c, 8, 0xFFFFFF);  gfx_rect(0, 0, 8, c, 0xFFFFFF);
    gfx_rect(gw - c, 0, c, 8, 0xFFFFFF);  gfx_rect(gw - 8, 0, 8, c, 0xFFFFFF);
    gfx_rect(0, gh - 8, c, 8, 0xFFFFFF);  gfx_rect(0, gh - c, 8, c, 0xFFFFFF);
    gfx_rect(gw - c, gh - 8, c, 8, 0xFFFFFF);  gfx_rect(gw - 8, gh - c, 8, c, 0xFFFFFF);
    gfx_rect(gw / 2 - 1, gh / 2 - 40, 2, 80, 0x4ADE80);
    gfx_rect(gw / 2 - 40, gh / 2 - 1, 80, 2, 0x4ADE80);

    const char *l1 = "AJUSTAR TELA";
    char l2[96], l3[64];
    /* O ajuste vale para o modo ATIVO: em 480i/576i avisa como chegar no 720p */
    if (GFX_VIDEO_IS_SD(s_sadj_mode))
        snprintf(l2, sizeof(l2), "%.24s - p/ 720p troque a Resolucao", gfx_video_mode_name(s_sadj_mode));
    else
        snprintf(l2, sizeof(l2), "%s", gfx_video_mode_name(s_sadj_mode));
    snprintf(l3, sizeof(l3), "Tamanho %d%%   Posicao X %d  Y %d", pct, x, y);
    const char *l4 = "Deixe as 4 bordas amarelas visiveis na TV";
    const char *l5 = "D-Pad: mover   L1/R1: tamanho   Triangulo: padrao";
    const char *l6 = "[X] Salvar   [O] Cancelar";
    int ty = gh / 2 - 150;
    if (ty < 16) ty = 16;
    const char *lines[6] = { l1, l2, l3, l4, l5, l6 };
    const unsigned cols[6] = { 0xFFD60A, 0xFFFFFF, 0x4ADE80, 0xFFFFFF, 0xB8C2D6, 0xFFD60A };
    for (int i = 0; i < 6; i++) {
        const gfx_font *f = (i == 0) ? &gfx_font_title : &gfx_font_ui;
        int lw = gfx_text_width(f, lines[i]);
        int yy = ty + (i == 0 ? 0 : 52 + (i - 1) * 30) + (i >= 3 ? 110 : 0);
        gfx_text(f, (gw - lw) / 2, yy, lines[i], cols[i]);
    }
}

static void sync_video_group_options(int selected_mode)
{
    int is_vga = GFX_VIDEO_IS_VGA(selected_mode);
    s_tab0_items[2].val_idx = is_vga ? 1 : 0;
    if (!is_vga) {
        s_tab0_items[3].val_count = 7;
        for (int i = 0; i < 7; i++) {
            snprintf(s_tab0_items[3].options[i], sizeof(s_tab0_items[3].options[i]),
                     "%.47s", gfx_video_mode_name(i));
        }
        s_tab0_items[3].val_idx = (selected_mode >= 0 && selected_mode < 7) ? selected_mode : 6;
    } else {
        int vga_cnt = GFX_VIDEO_MODE_COUNT - 7;
        s_tab0_items[3].val_count = vga_cnt;
        for (int i = 0; i < vga_cnt; i++) {
            snprintf(s_tab0_items[3].options[i], sizeof(s_tab0_items[3].options[i]),
                     "%.47s", gfx_video_mode_name(7 + i));
        }
        s_tab0_items[3].val_idx = (selected_mode >= 7 && selected_mode < GFX_VIDEO_MODE_COUNT) ? (selected_mode - 7) : 0;
    }
}

static int current_selected_video_mode(void)
{
    if (s_tab0_items[2].val_idx == 1) {
        return 7 + s_tab0_items[3].val_idx;
    }
    return s_tab0_items[3].val_idx;
}

/* Itens da Aba 1: Rede & SMB (SMB2/SMB3) */
static ConfigItem s_tab1_items[] = {
    /* 0 */
    {
        "Protocolo SMB",
        "Versao do protocolo de rede. SMB2/3 e obrigatorio para Windows 10/11 e Linux modernos sem SMBv1.",
        0, 2,
        { "SMB2 / SMB3 (Moderno / Win 10/11)", "SMB1 (Legado / Windows XP / NAS)" }
    },
    /* 1 */
    {
        "Porta de Conexao SMB",
        "Porta TCP padrao de comunicacao do servico de arquivos.",
        0, 2,
        { "Porta 445 (Padrao Direto SMB2/SMB3)", "Porta 139 (NetBIOS sobre TCP)" }
    },
    /* 2 */
    {
        "Modo de IP da Rede",
        "Obtencao automatica via DHCP ou configuracao manual estatica com edicao de octetos.",
        0, 2,
        { "DHCP (Automatico via Roteador)", "IP Estatico (Manual)" }
    },
    /* Opções de IP Manual (editáveis via modal de octetos [X]) */
    /* 3 */
    {
        "Endereco IP do PS2",
        "Endereco IP fixo designado para este console. Pressione [X] para editar.",
        0, 1,
        { "192.168.1.155" }
    },
    /* 4 */
    {
        "Mascara de Sub-rede",
        "Mascara de rede para identificar a faixa local de computadores. Pressione [X] para editar.",
        0, 1,
        { "255.255.255.0" }
    },
    /* 5 */
    {
        "Gateway Padrao (Roteador)",
        "Endereco IP do roteador que conecta a rede local a internet. Pressione [X] para editar.",
        0, 1,
        { "192.168.1.1" }
    },
    /* 6 */
    {
        "Servidor DNS",
        "Servidor de resolucao de nomes da internet para download de capas e apps. Pressione [X] para editar.",
        0, 1,
        { "1.1.1.1" }
    },
    /* 7: Modo de Endereço do Servidor SMB (IP direto ou Hostname) */
    {
        "Tipo de Endereco SMB",
        "Formato do endereco do computador com os jogos: Endereco IP direto ou Nome de Host.",
        0, 2,
        { "Endereco IP (IPv4)", "Nome de Host (NetBIOS / DNS)" }
    },
    /* 8: Servidor SMB (IP ou Host) */
    {
        "Servidor de Jogos (IP)",
        "Endereco IP do computador que compartilha a pasta de jogos (PS2SMB). Pressione [X] para editar.",
        0, 1,
        { "192.168.1.100" }
    },
    /* 9: Pasta Compartilhada (Share) */
    {
        "Pasta Compartilhada (Share)",
        "Nome da pasta compartilhada no computador (ex: ps2smb). Pressione [X] para digitar.",
        0, 1,
        { "ps2smb" }
    },
    /* 10: Autenticação SMB */
    {
        "Autenticacao SMB",
        "Metodo de login na pasta compartilhada da rede local.",
        0, 2,
        { "Anonimo / Convidado (Guest)", "Com Usuario e Senha" }
    },
    /* 11: Usuário SMB (visível apenas quando Autenticação == 1) */
    {
        "Usuario SMB",
        "Nome da conta de usuario para autenticacao no compartilhamento. Pressione [X] para digitar.",
        0, 1,
        { "guest" }
    },
    /* 12: Senha SMB (visível apenas quando Autenticação == 1) */
    {
        "Senha SMB",
        "Senha da conta de rede para acesso ao compartilhamento. Pressione [X] para digitar.",
        0, 1,
        { "(Sem senha)" }
    }
};
#define TAB1_TOTAL ((int)(sizeof(s_tab1_items) / sizeof(s_tab1_items[0])))

/* Itens da Aba 2: Loja & Armazenamento */
static ConfigItem s_tab2_items[] = {
    /* 0 */
    {
        "Destino de Jogos e Apps",
        "Dispositivo e diretorio padrao onde pacotes baixados da Loja serao salvos.",
        0, 4,
        { "USB (mass:/APPS/)", "MX4SIO (mass1:/APPS/)", "Memory Card (mc0:/APPS/)", "HD Interno (hdd0:+OPL/APPS/)" }
    },
    /* 1 */
    {
        "Instalacao Automatica",
        "Extrair o binario ELF e criar atalho na inicializacao logo apos o download.",
        1, 2,
        { "Desativada (Apenas salvar arquivo)", "Ativada (Instalar e registrar)" }
    },
    /* 2 */
    {
        "Repositorio do Catalogo",
        "Fonte online de homebrews, emuladores e ferramentas verificadas.",
        0, 3,
        { "Oficial PS2Homebrew (GitHub CDN)", "Servidor Local / LAN", "Personalizado (URL custom)" }
    },
    /* 3: IP do Servidor Local */
    {
        "IP do Servidor Local",
        "Endereco IP do computador na rede local rodando o servidor PS2HUB. Pressione [X] para editar.",
        0, 1,
        { "192.168.1.100" }
    },
    /* 4: Porta do Servidor */
    {
        "Porta do Servidor",
        "Porta TCP/HTTP do servidor PS2HUB (padrao: 8080). Pressione [X] para editar.",
        0, 1,
        { "8080" }
    },
    /* 5: Rota da API / Catalogo */
    {
        "API do Catalogo (Rota)",
        "Rota ou arquivo JSON do catalogo no servidor (padrao: /catalogo.json). Pressione [X] para editar.",
        0, 1,
        { "/catalogo.json" }
    },
    /* 6: URL do Catalogo Personalizado */
    {
        "URL do Catalogo",
        "Endereco HTTP completo do catalogo de homebrews. Pressione [X] para digitar.",
        0, 1,
        { "http://" }
    }
};
#define TAB2_COUNT ((int)(sizeof(s_tab2_items) / sizeof(s_tab2_items[0])))

/* Itens da Aba 3: Executores & Boot */
static ConfigItem s_tab3_items[] = {
    {
        "Motor de Boot PS2",
        "Executor primario ao iniciar jogos de PS2 (.ISO / ZSO). Neutrino utiliza TOML moderno e modulos IRX otimizados.",
        0, 2,
        { "Neutrino (Moderno / Modular TOML)", "OPL Core v1.2.0 (Legado)" }
    },
    {
        "Iniciador de PS1",
        "Emulador oficial para executar imagens .VCD de PlayStation 1.",
        0, 2,
        { "POPStarter r13 RIP 06", "DKWDRV / OpenPOPS" }
    },
    {
        "Quick Boot (Pular Logos)",
        "Ignora telas de abertura do console e inicia os jogos diretamente.",
        1, 2,
        { "Desativado (Abertura classica)", "Ativado (Inicializacao Instantanea)" }
    },
    {
        "Memory Card Virtual (VMC)",
        "Emula o cartao no Slot 1 via USB/Neutrino. O Slot 2 fisico continua 100% ativo e disponivel.",
        0, 3,
        { "Por Jogo (mass:/VMC/<ID>.bin)", "Compartilhado (mass:/VMC/PS2HUB.bin)", "Desativado (Apenas Fisico)" }
    },
    {
        "Modo do HD Interno (APA/PFS)",
        "Modo de carregamento dos drivers de disco rigido interno.",
        1, 3,
        { "Desativado (Economia)", "Manual (Sob Demanda)", "Automatico (1.5s Boot)" }
    },
    {
        "Instalar Boot no Memory Card",
        "Instala o forwarder rapido BOOT.ELF (~280KB) para IGR (L1+L2+R1+R2+START+SELECT) e FMCB.",
        0, 2,
        { "Slot 1 (mc0:/BOOT/BOOT.ELF)", "Slot 2 (mc1:/BOOT/BOOT.ELF)" }
    },
    {
        "Assistente de Configuracao (Wizard)",
        "Reexecuta o assistente inicial de configuracao de idioma, video e boot do console.",
        0, 1,
        { "Pressione X para Iniciar" }
    },
    {
        "GSM (Saida de Video)",
        "Forca o modo de saida de video nos jogos PS2 via Neutrino (-gsm). Padrao: Desligado.",
        0, 6,
        { "Desligado", "480p/576p (fp2)", "240p/288p (fp1)", "1080i x1", "1080i x2", "1080i x3" }
    },
    {
        "GSM Compatibilidade",
        "Ajuste de field flipping do GSM (1/2/3). Use apenas se a imagem tremer ou cortar.",
        0, 4,
        { "Nenhuma", "1 (GSM/OPL)", "2", "3" }
    }
};
#define TAB3_COUNT ((int)(sizeof(s_tab3_items) / sizeof(s_tab3_items[0])))

/* ─── Estado ──────────────────────────────────────────────────────────────── */
static int   s_active_tab = 0;
static int   s_sel_row    = 0;
static float s_time_sec   = 0.0f;
static char  s_save_toast[64] = {0};
static int   s_toast_cnt  = 0;

/* Editor Interativo de Octetos de IP */
#define TARGET_IP_STORE_SERVER 20
static int   s_ip_editor_open = 0;
static int   s_ip_octets[4]   = {192, 168, 1, 150};
static int   s_ip_sel_octet   = 0;  /* 0..3 */
static int   s_ip_edit_target = 3;  /* 3=IP, 4=Mask, 5=GW, 6=DNS, 8=Servidor SMB, 20=Servidor Loja */
static int   s_ip_hold_dir    = 0;  /* 0=nenhum, 1=UP, -1=DOWN, 2=L1(-10), -2=R1(+10) */
static int   s_ip_hold_frames = 0;
static int   s_ip_repeat_timer = 0;
static int   s_ip_sound_cooldown = 0;

/* Teclado Virtual (OSK) para campos de texto */
enum {
    TARGET_SMB_HOST   = 0,
    TARGET_SMB_USER   = 1,
    TARGET_SMB_PASS   = 2,
    TARGET_STORE_PORT = 3,
    TARGET_STORE_API  = 4,
    TARGET_STORE_URL  = 5,
    TARGET_SMB_SHARE  = 6
};

static int   s_osk_open   = 0;
static int   s_osk_target = TARGET_SMB_HOST;
static char  s_osk_text[64] = {0};
static int   s_osk_len    = 0;
static int   s_osk_cur    = 0;
static int   s_osk_row    = 1;
static int   s_osk_col    = 0;
static int   s_osk_shift  = 0;

static const char s_osk_matrix_lower[4][14] = {
    "1234567890-=_",
    "qwertyuiop[]/",
    "asdfghjkl;'.\\",
    "zxcvbnm,()!+#"
};

static const char s_osk_matrix_upper[4][14] = {
    "1234567890-=_",
    "QWERTYUIOP{}/",
    "ASDFGHJKL:\".\\",
    "ZXCVBNM<>?!+#"
};

static const char *s_osk_btn_labels[6] = {
    "Espaco",
    "CAPS",
    "Apagar",
    "Limpar",
    "OK",
    "Cancelar"
};
static const int s_osk_btn_w[6] = { 130, 80, 90, 80, 110, 110 };

/* Converte string IP ("192.168.1.150") em 4 inteiros */
static void parse_ip_str(const char *str, int octets[4])
{
    octets[0] = 192; octets[1] = 168; octets[2] = 1; octets[3] = 150;
    if (str && str[0]) {
        sscanf(str, "%d.%d.%d.%d", &octets[0], &octets[1], &octets[2], &octets[3]);
        for (int i = 0; i < 4; i++) {
            if (octets[i] < 0) octets[i] = 0;
            if (octets[i] > 255) octets[i] = 255;
        }
    }
}

static void ip_editor_open(int target, const char *ip_str)
{
    s_ip_edit_target = target;
    parse_ip_str(ip_str, s_ip_octets);
    s_ip_sel_octet = 0;
    s_ip_hold_dir = 0;
    s_ip_hold_frames = 0;
    s_ip_repeat_timer = 0;
    s_ip_sound_cooldown = 0;
    s_ip_editor_open = 1;
}

/* Verifica se uma string possui formato válido de endereço IPv4 (4 octetos) */
static int is_ip_address(const char *str)
{
    if (!str || !*str) return 0;
    int oct[4];
    int n = sscanf(str, "%d.%d.%d.%d", &oct[0], &oct[1], &oct[2], &oct[3]);
    if (n != 4) return 0;
    for (int i = 0; i < 4; i++) {
        if (oct[i] < 0 || oct[i] > 255) return 0;
    }
    for (const char *p = str; *p; p++) {
        if (!((*p >= '0' && *p <= '9') || *p == '.')) return 0;
    }
    return 1;
}

static void update_smb_server_item_display(LauncherConfig *cfg)
{
    if (!cfg) return;
    int is_host = (s_tab1_items[7].val_idx == 1);
    if (is_host) {
        s_tab1_items[8].label = "Servidor de Jogos (Host)";
        s_tab1_items[8].desc  = "Nome de rede do computador (ex: PC-GAMES). Pressione [X] para digitar no teclado.";
        if (!is_ip_address(cfg->smb_server) && cfg->smb_server[0]) {
            snprintf(s_tab1_items[8].options[0], sizeof(s_tab1_items[8].options[0]), "%.47s", cfg->smb_server);
        } else {
            snprintf(s_tab1_items[8].options[0], sizeof(s_tab1_items[8].options[0]), "PC-GAMES");
            snprintf(cfg->smb_server, sizeof(cfg->smb_server), "PC-GAMES");
        }
    } else {
        s_tab1_items[8].label = "Servidor de Jogos (IP)";
        s_tab1_items[8].desc  = "Endereco IP do computador que compartilha a pasta de jogos (PS2SMB). Pressione [X] para editar octetos.";
        if (is_ip_address(cfg->smb_server)) {
            snprintf(s_tab1_items[8].options[0], sizeof(s_tab1_items[8].options[0]), "%.47s", cfg->smb_server);
        } else {
            snprintf(s_tab1_items[8].options[0], sizeof(s_tab1_items[8].options[0]), "192.168.1.100");
            snprintf(cfg->smb_server, sizeof(cfg->smb_server), "192.168.1.100");
        }
    }
}

static void update_smb_share_item_display(LauncherConfig *cfg)
{
    if (!cfg) return;
    if (cfg->smb_share[0] == '\0') {
        snprintf(cfg->smb_share, sizeof(cfg->smb_share), "ps2smb");
    }
    snprintf(s_tab1_items[9].options[0], sizeof(s_tab1_items[9].options[0]), "%.47s", cfg->smb_share);
}

static void update_smb_auth_items_display(LauncherConfig *cfg)
{
    if (!cfg) return;
    snprintf(s_tab1_items[11].options[0], sizeof(s_tab1_items[11].options[0]), "%.47s",
             (cfg->smb_user[0] ? cfg->smb_user : "guest"));

    if (cfg->smb_password[0]) {
        int plen = strlen(cfg->smb_password);
        if (plen > 16) plen = 16;
        char stars[18];
        memset(stars, '*', plen);
        stars[plen] = '\0';
        snprintf(s_tab1_items[12].options[0], sizeof(s_tab1_items[12].options[0]), "%s", stars);
    } else {
        snprintf(s_tab1_items[12].options[0], sizeof(s_tab1_items[12].options[0]), "(Sem senha)");
    }
}

static void osk_open(int target, const char *initial_text)
{
    s_osk_target = target;
    memset(s_osk_text, 0, sizeof(s_osk_text));
    if (initial_text && initial_text[0]) {
        snprintf(s_osk_text, sizeof(s_osk_text), "%s", initial_text);
    }
    s_osk_len = strlen(s_osk_text);
    s_osk_cur = s_osk_len;
    s_osk_row = 1;
    s_osk_col = 0;
    s_osk_shift = 0;
    s_osk_open = 1;
}

static void osk_insert_char(char ch)
{
    int max_len = 31;
    if (s_osk_target == TARGET_SMB_HOST) max_len = 47;
    else if (s_osk_target == TARGET_SMB_SHARE) max_len = 31;
    else if (s_osk_target == TARGET_STORE_PORT) max_len = 6;
    else if (s_osk_target == TARGET_STORE_API) max_len = 60;
    else if (s_osk_target == TARGET_STORE_URL) max_len = 120;

    if (s_osk_len >= max_len)
        return;

    for (int i = s_osk_len; i >= s_osk_cur; i--) {
        s_osk_text[i + 1] = s_osk_text[i];
    }
    s_osk_text[s_osk_cur] = ch;
    s_osk_cur++;
    s_osk_len++;
}

static void osk_backspace(void)
{
    if (s_osk_cur <= 0 || s_osk_len <= 0)
        return;

    for (int i = s_osk_cur - 1; i < s_osk_len; i++) {
        s_osk_text[i] = s_osk_text[i + 1];
    }
    s_osk_cur--;
    s_osk_len--;
}

static void osk_clear(void)
{
    memset(s_osk_text, 0, sizeof(s_osk_text));
    s_osk_cur = 0;
    s_osk_len = 0;
}

static void osk_confirm(void)
{
    LauncherConfig *cfg = ini_get();
    if (!cfg) {
        s_osk_open = 0;
        return;
    }

    if (s_osk_target == TARGET_SMB_HOST) {
        snprintf(cfg->smb_server, sizeof(cfg->smb_server), "%.63s", s_osk_text);
        snprintf(s_tab1_items[8].options[0], sizeof(s_tab1_items[8].options[0]), "%.47s", s_osk_text);
        snprintf(s_save_toast, sizeof(s_save_toast), "Host do servidor SMB salvo!");
    } else if (s_osk_target == TARGET_SMB_SHARE) {
        snprintf(cfg->smb_share, sizeof(cfg->smb_share), "%.31s", (s_osk_text[0] ? s_osk_text : "ps2smb"));
        snprintf(s_tab1_items[9].options[0], sizeof(s_tab1_items[9].options[0]), "%.47s", cfg->smb_share);
        snprintf(s_save_toast, sizeof(s_save_toast), "Pasta compartilhada salva!");
    } else if (s_osk_target == TARGET_SMB_USER) {
        snprintf(cfg->smb_user, sizeof(cfg->smb_user), "%.31s", s_osk_text);
        snprintf(s_tab1_items[11].options[0], sizeof(s_tab1_items[11].options[0]), "%.47s", (s_osk_text[0] ? s_osk_text : "guest"));
        snprintf(s_save_toast, sizeof(s_save_toast), "Usuario SMB salvo!");
    } else if (s_osk_target == TARGET_SMB_PASS) {
        snprintf(cfg->smb_password, sizeof(cfg->smb_password), "%.31s", s_osk_text);
        if (s_osk_text[0]) {
            int plen = strlen(s_osk_text);
            if (plen > 16) plen = 16;
            char stars[18];
            memset(stars, '*', plen);
            stars[plen] = '\0';
            snprintf(s_tab1_items[12].options[0], sizeof(s_tab1_items[12].options[0]), "%s", stars);
        } else {
            snprintf(s_tab1_items[12].options[0], sizeof(s_tab1_items[12].options[0]), "(Sem senha)");
        }
        snprintf(s_save_toast, sizeof(s_save_toast), "Senha SMB salva!");
    } else if (s_osk_target == TARGET_STORE_PORT) {
        int port = atoi(s_osk_text);
        if (port <= 0 || port > 65535) port = 8080;
        cfg->store_server_port = port;
        snprintf(s_tab2_items[4].options[0], sizeof(s_tab2_items[4].options[0]), "%d", port);
        snprintf(s_save_toast, sizeof(s_save_toast), "Porta do servidor salva!");
    } else if (s_osk_target == TARGET_STORE_API) {
        if (s_osk_text[0] == '\0') {
            snprintf(cfg->store_api_path, sizeof(cfg->store_api_path), "/catalogo.json");
        } else if (s_osk_text[0] != '/') {
            snprintf(cfg->store_api_path, sizeof(cfg->store_api_path), "/%.62s", s_osk_text);
        } else {
            snprintf(cfg->store_api_path, sizeof(cfg->store_api_path), "%.63s", s_osk_text);
        }
        snprintf(s_tab2_items[5].options[0], sizeof(s_tab2_items[5].options[0]), "%.47s", cfg->store_api_path);
        snprintf(s_save_toast, sizeof(s_save_toast), "Rota da API salva!");
    } else if (s_osk_target == TARGET_STORE_URL) {
        snprintf(cfg->catalog_url, sizeof(cfg->catalog_url), "%.127s", s_osk_text);
        snprintf(s_tab2_items[6].options[0], sizeof(s_tab2_items[6].options[0]), "%.47s", cfg->catalog_url);
        snprintf(s_save_toast, sizeof(s_save_toast), "URL do catalogo salva!");
    }

    ini_save(cfg);
    if (s_osk_target == TARGET_SMB_HOST || s_osk_target == TARGET_SMB_USER ||
        s_osk_target == TARGET_SMB_PASS || s_osk_target == TARGET_SMB_SHARE) {
        opl_smb_sync_network_cfg(NULL);
        smb_manager_disconnect();
        smb_manager_connect();
    }
    s_osk_open = 0;
    s_toast_cnt = 90;
}

/* ─── Helpers Gráficos NULD ────────────────────────────────────────────────── */

static void frame1(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 1, rgb);
    gfx_rect(x,         y + h - 1, w, 1, rgb);
    gfx_rect(x,         y,         1, h, rgb);
    gfx_rect(x + w - 1, y,         1, h, rgb);
}

static void frame2(int x, int y, int w, int h, unsigned rgb)
{
    gfx_rect(x,         y,         w, 2, rgb);
    gfx_rect(x,         y + h - 2, w, 2, rgb);
    gfx_rect(x,         y,         2, h, rgb);
    gfx_rect(x + w - 2, y,         2, h, rgb);
}

static const float s_circ_dx[34] = {
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f
};
static const float s_circ_dy[34] = {
     0.0000f,   2.3411f,   4.5922f,   6.6664f,   8.4853f,   9.9786f,  11.0866f,  11.7694f,
    12.0000f,  11.7694f,  11.0866f,   9.9786f,   8.4853f,   6.6664f,   4.5922f,   2.3411f,
     0.0000f,  -2.3411f,  -4.5922f,  -6.6664f,  -8.4853f,  -9.9786f, -11.0866f, -11.7694f,
   -12.0000f, -11.7694f, -11.0866f,  -9.9786f,  -8.4853f,  -6.6664f,  -4.5922f,  -2.3411f,
     0.0000f,   2.3411f
};

static int hint_btn_at(int x, int y, int key_icon, const char *key_text, const char *label)
{
    int lw = gfx_text_width(&gfx_font_ui, label);
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;

    if (key_icon >= 0) {
        float cx = (float)(x - 13), cy = (float)(y + 13);
        theme_draw_ps_hint_icon(key_icon, cx, cy, LABEL, ACID);
        x -= 26;
    } else {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, theme_is_sly_cooper() ? 0x00A2FF : LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - 28;
}

static int hint_btn(int x, int key_icon, const char *key_text, const char *label)
{
    int gh = gfx_h();
    int hy = (gh < 600) ? (gh - 36) : 654;
    return hint_btn_at(x, hy, key_icon, key_text, label);
}

static int get_active_item_count(void)
{
    switch (s_active_tab) {
    case 0: return TAB0_COUNT;
    case 1: {
        int count = 3; /* 0: Protocolo, 1: Porta, 2: Modo de IP */
        if (s_tab1_items[2].val_idx == 1) {
            count += 4; /* 3: IP PS2, 4: Máscara, 5: Gateway, 6: DNS */
        }
        count += 2; /* 7: Tipo Endereço SMB, 8: Servidor SMB */
        count += 1; /* 9: Pasta Compartilhada (Share) */
        count += 1; /* 10: Autenticação SMB */
        if (s_tab1_items[10].val_idx == 1) {
            count += 2; /* 11: Usuário SMB, 12: Senha SMB */
        }
        return count;
    }
    case 2: {
        int count = 3; /* 0: Destino, 1: Autoinstall, 2: Repositorio */
        if (s_tab2_items[2].val_idx == 1) {
            count += 3; /* 3: IP Servidor, 4: Porta Servidor, 5: Rota API */
        } else if (s_tab2_items[2].val_idx == 2) {
            count += 1; /* 6: URL customizada */
        }
        return count;
    }
    case 3: return TAB3_COUNT;
    default: return 0;
    }
}

static ConfigItem *get_active_item(int row)
{
    if (row < 0) return NULL;
    switch (s_active_tab) {
    case 0: return (row < TAB0_COUNT) ? &s_tab0_items[row] : NULL;
    case 1: {
        ConfigItem *list[16];
        int n = 0;
        list[n++] = &s_tab1_items[0]; /* Protocolo */
        list[n++] = &s_tab1_items[1]; /* Porta */
        list[n++] = &s_tab1_items[2]; /* Modo IP */

        if (s_tab1_items[2].val_idx == 1) {
            list[n++] = &s_tab1_items[3]; /* IP PS2 */
            list[n++] = &s_tab1_items[4]; /* Máscara */
            list[n++] = &s_tab1_items[5]; /* Gateway */
            list[n++] = &s_tab1_items[6]; /* DNS */
        }

        list[n++] = &s_tab1_items[7]; /* Tipo Endereço SMB */
        list[n++] = &s_tab1_items[8]; /* Servidor SMB */
        list[n++] = &s_tab1_items[9]; /* Pasta Compartilhada (Share) */
        list[n++] = &s_tab1_items[10]; /* Autenticação SMB */

        if (s_tab1_items[10].val_idx == 1) {
            list[n++] = &s_tab1_items[11]; /* Usuário SMB */
            list[n++] = &s_tab1_items[12]; /* Senha SMB */
        }

        if (row < n) return list[row];
        return NULL;
    }
    case 2: {
        ConfigItem *list[8];
        int n = 0;
        list[n++] = &s_tab2_items[0];
        list[n++] = &s_tab2_items[1];
        list[n++] = &s_tab2_items[2];
        if (s_tab2_items[2].val_idx == 1) {
            list[n++] = &s_tab2_items[3];
            list[n++] = &s_tab2_items[4];
            list[n++] = &s_tab2_items[5];
        } else if (s_tab2_items[2].val_idx == 2) {
            list[n++] = &s_tab2_items[6];
        }
        if (row < n) return list[row];
        return NULL;
    }
    case 3: return (row < TAB3_COUNT) ? &s_tab3_items[row] : NULL;
    default: return NULL;
    }
}

/* ─── API pública ─────────────────────────────────────────────────────────── */

void settings_init(void)
{
    s_active_tab = 0;
    s_sel_row    = 0;
    s_time_sec   = 0.0f;
    s_toast_cnt  = 0;
    s_ip_editor_open = 0;
    s_osk_open       = 0;

    LauncherConfig *cfg = ini_get();
    if (cfg) {
        /* Atualiza dinamicamente as opções de idioma baseado nos arquivos .lng em SYS-CONF/ */
        i18n_scan_languages();
        int lang_cnt = i18n_get_available_count();
        s_tab0_items[0].val_count = lang_cnt;
        for (int k = 0; k < lang_cnt && k < 8; k++) {
            strncpy(s_tab0_items[0].options[k], i18n_get_available_name(k), sizeof(s_tab0_items[0].options[k]) - 1);
            s_tab0_items[0].options[k][sizeof(s_tab0_items[0].options[k]) - 1] = '\0';
        }
        s_tab0_items[0].val_idx = i18n_find_available_index((LangId)cfg->lang);

        /* Atualiza dinamicamente as opções de temas disponíveis */
        int theme_cnt = theme_get_count();
        s_tab0_items[1].val_count = (theme_cnt <= 32) ? theme_cnt : 32;
        for (int k = 0; k < s_tab0_items[1].val_count; k++) {
            const ThemeDef *th = theme_get(k);
            snprintf(s_tab0_items[1].options[k], sizeof(s_tab0_items[1].options[k]),
                     "%.47s", th ? th->name : "Tema");
        }
        s_tab0_items[1].val_idx = theme_get_current_index();
        sync_video_group_options(cfg->video_mode);
        s_tab0_items[6].val_idx = cfg->waves_bg ? 1 : 0;
        s_tab0_items[7].val_idx = cfg->cover_download ? 1 : 0;

        s_tab1_items[0].val_idx = cfg->smb_proto % s_tab1_items[0].val_count;
        s_tab1_items[1].val_idx = (cfg->smb_port == 139) ? 1 : 0;
        s_tab1_items[2].val_idx = (cfg->net_mode == 1) ? 1 : 0;

        /* Sincroniza campos de IP estático com o INI */
        snprintf(s_tab1_items[3].options[0], sizeof(s_tab1_items[3].options[0]), "%s", cfg->ip_addr);
        snprintf(s_tab1_items[4].options[0], sizeof(s_tab1_items[4].options[0]), "%s", cfg->netmask);
        snprintf(s_tab1_items[5].options[0], sizeof(s_tab1_items[5].options[0]), "%s", cfg->gateway);
        snprintf(s_tab1_items[6].options[0], sizeof(s_tab1_items[6].options[0]), "%s", cfg->dns);

        /* Tipo de endereço do Servidor SMB (0=IP, 1=Host) */
        s_tab1_items[7].val_idx = is_ip_address(cfg->smb_server) ? 0 : 1;
        update_smb_server_item_display(cfg);
        update_smb_share_item_display(cfg);

        /* Modo de Autenticação SMB (0=Anônimo, 1=Usuário e Senha) */
        if (cfg->smb_password[0] != '\0' || (cfg->smb_user[0] != '\0' && strcmp(cfg->smb_user, "guest") != 0)) {
            s_tab1_items[10].val_idx = 1;
        } else {
            s_tab1_items[10].val_idx = 0;
        }
        update_smb_auth_items_display(cfg);

        s_tab2_items[0].val_idx = cfg->store_dest % s_tab2_items[0].val_count;
        s_tab2_items[1].val_idx = cfg->store_autoinstall ? 1 : 0;
        s_tab2_items[2].val_idx = cfg->store_repo_type % s_tab2_items[2].val_count;

        snprintf(s_tab2_items[3].options[0], sizeof(s_tab2_items[3].options[0]), "%s",
                 (cfg->store_server_ip[0] ? cfg->store_server_ip : "192.168.1.100"));
        snprintf(s_tab2_items[4].options[0], sizeof(s_tab2_items[4].options[0]), "%d",
                 (cfg->store_server_port > 0 ? cfg->store_server_port : 8080));
        snprintf(s_tab2_items[5].options[0], sizeof(s_tab2_items[5].options[0]), "%.47s",
                 (cfg->store_api_path[0] ? cfg->store_api_path : "/catalogo.json"));
        snprintf(s_tab2_items[6].options[0], sizeof(s_tab2_items[6].options[0]), "%.47s",
                 (cfg->catalog_url[0] ? cfg->catalog_url : "http://"));

        s_tab3_items[0].val_idx = cfg->runner_ps2 % s_tab3_items[0].val_count;
        s_tab3_items[1].val_idx = cfg->runner_ps1 % s_tab3_items[1].val_count;
        s_tab3_items[2].val_idx = cfg->quick_boot ? 1 : 0;
        s_tab3_items[3].val_idx = cfg->vmc_mode % 3;
        s_tab3_items[4].val_idx = cfg->hdd_mode % 3;

        /* GSM Global */
        s_tab3_items[7].label = i18n("gsm.title");
        s_tab3_items[8].label = i18n("gsm.compat_title");
        if (!neutrino_supports_gsm()) {
            s_tab3_items[7].val_count = 1;
            s_tab3_items[7].val_idx   = 0;
            snprintf(s_tab3_items[7].options[0], 48, "%s", i18n("gsm.unavailable"));
            s_tab3_items[8].val_count = 1;
            s_tab3_items[8].val_idx   = 0;
            snprintf(s_tab3_items[8].options[0], 48, "%s", i18n("gsm.unavailable"));
        } else {
            s_tab3_items[7].val_count = 6;
            /* Mapeamento UI: 0=OFF, 1=FP2, 2=FP1, 3=1080X1, 4=1080X2, 5=1080X3 */
            int ui_vid = 0;
            if (cfg->gsm_global.video == GSM_VIDEO_FP2) ui_vid = 1;
            else if (cfg->gsm_global.video == GSM_VIDEO_FP1) ui_vid = 2;
            else if (cfg->gsm_global.video == GSM_VIDEO_1080IX1) ui_vid = 3;
            else if (cfg->gsm_global.video == GSM_VIDEO_1080IX2) ui_vid = 4;
            else if (cfg->gsm_global.video == GSM_VIDEO_1080IX3) ui_vid = 5;
            s_tab3_items[7].val_idx = ui_vid;
            snprintf(s_tab3_items[7].options[0], 48, "%s", i18n("gsm.off"));
            snprintf(s_tab3_items[7].options[1], 48, "%s", i18n("gsm.fp2"));
            snprintf(s_tab3_items[7].options[2], 48, "%s", i18n("gsm.fp1"));
            snprintf(s_tab3_items[7].options[3], 48, "%s", i18n("gsm.1080x1"));
            snprintf(s_tab3_items[7].options[4], 48, "%s", i18n("gsm.1080x2"));
            snprintf(s_tab3_items[7].options[5], 48, "%s", i18n("gsm.1080x3"));

            s_tab3_items[8].val_count = 4;
            s_tab3_items[8].val_idx = (cfg->gsm_global.compat >= 0 && cfg->gsm_global.compat <= 3) ? cfg->gsm_global.compat : 0;
            snprintf(s_tab3_items[8].options[0], 48, "%s", i18n("gsm.compat_none"));
            snprintf(s_tab3_items[8].options[1], 48, "%s", i18n("gsm.compat_1"));
            snprintf(s_tab3_items[8].options[2], 48, "%s", i18n("gsm.compat_2"));
            snprintf(s_tab3_items[8].options[3], 48, "%s", i18n("gsm.compat_3"));
        }

        i18n_set((LangId)cfg->lang);
    }
    log_info("Settings: inicializado com editor de IP manual, teclado OSK e status DHCP ao vivo");
}

void settings_update(float dt)
{
    (void)dt;
    s_time_sec += 0.025f;

    if (s_toast_cnt > 0)
        s_toast_cnt--;

    /* ── Modal Interativo do Teclado Virtual (OSK) ───────────────────────── */
    if (s_osk_open) {
        if (pad_pressed(PAD_START)) {
            sound_play(SFX_CONFIRM, 85);
            osk_confirm();
            return;
        }
        if (pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_PANEL, 70);
            s_osk_open = 0;
            return;
        }
        if (pad_pressed(PAD_SQUARE)) {
            sound_play(SFX_MOVE, 70);
            osk_insert_char(' ');
            return;
        }
        if (pad_pressed(PAD_TRIANGLE)) {
            sound_play(SFX_MOVE, 70);
            osk_backspace();
            return;
        }
        if (pad_pressed(PAD_L2) || pad_pressed(PAD_R2)) {
            sound_play(SFX_PANEL, 70);
            s_osk_shift = !s_osk_shift;
            return;
        }
        if (pad_pressed(PAD_L1)) {
            if (s_osk_cur > 0) { s_osk_cur--; sound_play(SFX_MOVE, 70); }
            return;
        }
        if (pad_pressed(PAD_R1)) {
            if (s_osk_cur < s_osk_len) { s_osk_cur++; sound_play(SFX_MOVE, 70); }
            return;
        }

        /* Navegação D-Pad */
        if (pad_pressed(PAD_UP)) {
            if (s_osk_row > 0) {
                s_osk_row--;
                sound_play(SFX_MOVE, 70);
                if (s_osk_row == 3) {
                    s_osk_col = (s_osk_col * 13) / 6;
                    if (s_osk_col > 12) s_osk_col = 12;
                }
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_osk_row < 4) {
                s_osk_row++;
                sound_play(SFX_MOVE, 70);
                if (s_osk_row == 4) {
                    s_osk_col = (s_osk_col * 6) / 13;
                    if (s_osk_col > 5) s_osk_col = 5;
                }
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_osk_col > 0) {
                s_osk_col--;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_RIGHT)) {
            int max_col = (s_osk_row == 4) ? 5 : 12;
            if (s_osk_col < max_col) {
                s_osk_col++;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }

        /* [X] Digitar caractere selecionado ou acionar botão */
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 70);
            if (s_osk_row < 4) {
                char ch = s_osk_shift ? s_osk_matrix_upper[s_osk_row][s_osk_col]
                                      : s_osk_matrix_lower[s_osk_row][s_osk_col];
                osk_insert_char(ch);
            } else {
                switch (s_osk_col) {
                case 0: osk_insert_char(' '); break;
                case 1: s_osk_shift = !s_osk_shift; break;
                case 2: osk_backspace(); break;
                case 3: osk_clear(); break;
                case 4: osk_confirm(); break;
                case 5: s_osk_open = 0; break;
                }
            }
        }
        return;
    }

    /* ── Modal Interativo de Edição de Octetos de IP ─────────────────────── */
    if (s_ip_editor_open) {
        if (pad_pressed(PAD_LEFT)) {
            if (s_ip_sel_octet > 0) { s_ip_sel_octet--; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
            s_ip_hold_dir = 0; s_ip_hold_frames = 0; s_ip_repeat_timer = 0;
        }
        if (pad_pressed(PAD_RIGHT)) {
            if (s_ip_sel_octet < 3) { s_ip_sel_octet++; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
            s_ip_hold_dir = 0; s_ip_hold_frames = 0; s_ip_repeat_timer = 0;
        }

        /* Atalhos L1 (-10) e R1 (+10) com auto-repeat */
        if (pad_pressed(PAD_L1)) {
            s_ip_octets[s_ip_sel_octet] = (s_ip_octets[s_ip_sel_octet] + 256 - 10) % 256;
            sound_play(SFX_MOVE, 70);
            s_ip_hold_dir = 2;
            s_ip_hold_frames = 0;
            s_ip_repeat_timer = 18;
        }
        if (pad_pressed(PAD_R1)) {
            s_ip_octets[s_ip_sel_octet] = (s_ip_octets[s_ip_sel_octet] + 10) % 256;
            sound_play(SFX_MOVE, 70);
            s_ip_hold_dir = -2;
            s_ip_hold_frames = 0;
            s_ip_repeat_timer = 18;
        }

        /* Pressionamento inicial D-PAD UP / DOWN */
        if (pad_pressed(PAD_UP)) {
            s_ip_octets[s_ip_sel_octet] = (s_ip_octets[s_ip_sel_octet] + 1) % 256;
            sound_play(SFX_MOVE, 70);
            s_ip_hold_dir = 1;
            s_ip_hold_frames = 0;
            s_ip_repeat_timer = 18;
        }
        if (pad_pressed(PAD_DOWN)) {
            s_ip_octets[s_ip_sel_octet] = (s_ip_octets[s_ip_sel_octet] + 255) % 256;
            sound_play(SFX_MOVE, 70);
            s_ip_hold_dir = -1;
            s_ip_hold_frames = 0;
            s_ip_repeat_timer = 18;
        }

        /* Verificação contínua de repetição com aceleração progressiva ao segurar */
        int is_held = 0;
        if (s_ip_hold_dir == 1  && pad_held(PAD_UP))   is_held = 1;
        if (s_ip_hold_dir == -1 && pad_held(PAD_DOWN)) is_held = 1;
        if (s_ip_hold_dir == 2  && pad_held(PAD_L1))   is_held = 1;
        if (s_ip_hold_dir == -2 && pad_held(PAD_R1))   is_held = 1;

        if (!is_held) {
            if (pad_held(PAD_UP))        { s_ip_hold_dir = 1;  s_ip_hold_frames = 0; s_ip_repeat_timer = 18; is_held = 1; }
            else if (pad_held(PAD_DOWN)) { s_ip_hold_dir = -1; s_ip_hold_frames = 0; s_ip_repeat_timer = 18; is_held = 1; }
            else if (pad_held(PAD_L1))   { s_ip_hold_dir = 2;  s_ip_hold_frames = 0; s_ip_repeat_timer = 18; is_held = 1; }
            else if (pad_held(PAD_R1))   { s_ip_hold_dir = -2; s_ip_hold_frames = 0; s_ip_repeat_timer = 18; is_held = 1; }
            else {
                s_ip_hold_dir = 0;
                s_ip_hold_frames = 0;
                s_ip_repeat_timer = 0;
            }
        }

        if (is_held && s_ip_hold_dir != 0) {
            s_ip_hold_frames++;
            if (s_ip_sound_cooldown > 0) s_ip_sound_cooldown--;

            if (s_ip_repeat_timer > 0) {
                s_ip_repeat_timer--;
            } else {
                int interval = 6;
                int step = 1;

                if (s_ip_hold_dir == 2 || s_ip_hold_dir == -2) {
                    interval = (s_ip_hold_frames < 60) ? 6 : 4;
                    step = 10;
                } else {
                    if (s_ip_hold_frames < 45) {
                        interval = 6;
                        step = 1;
                    } else if (s_ip_hold_frames < 90) {
                        interval = 3;
                        step = 1;
                    } else if (s_ip_hold_frames < 140) {
                        interval = 2;
                        step = 1;
                    } else if (s_ip_hold_frames < 200) {
                        interval = 1;
                        step = 1;
                    } else {
                        interval = 1;
                        step = 2;
                    }
                }

                if (s_ip_hold_dir == 1 || s_ip_hold_dir == -2) {
                    s_ip_octets[s_ip_sel_octet] = (s_ip_octets[s_ip_sel_octet] + step) % 256;
                } else {
                    s_ip_octets[s_ip_sel_octet] = (s_ip_octets[s_ip_sel_octet] + 256 - (step % 256)) % 256;
                }

                s_ip_repeat_timer = interval;

                if (s_ip_sound_cooldown <= 0) {
                    sound_play(SFX_MOVE, 60);
                    s_ip_sound_cooldown = 5;
                }
            }
        }

        /* [X] Salva o IP editado */
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            s_ip_hold_dir = 0; s_ip_hold_frames = 0; s_ip_repeat_timer = 0;
            char new_ip[20];
            snprintf(new_ip, sizeof(new_ip), "%d.%d.%d.%d",
                     s_ip_octets[0], s_ip_octets[1], s_ip_octets[2], s_ip_octets[3]);

            if (s_ip_edit_target == TARGET_IP_STORE_SERVER) {
                snprintf(s_tab2_items[3].options[0], sizeof(s_tab2_items[3].options[0]), "%s", new_ip);
            } else if (s_ip_edit_target <= 8) {
                snprintf(s_tab1_items[s_ip_edit_target].options[0],
                         sizeof(s_tab1_items[s_ip_edit_target].options[0]), "%s", new_ip);
            }

            LauncherConfig *cfg = ini_get();
            if (cfg) {
                if      (s_ip_edit_target == 3) snprintf(cfg->ip_addr, sizeof(cfg->ip_addr), "%.15s", new_ip);
                else if (s_ip_edit_target == 4) snprintf(cfg->netmask, sizeof(cfg->netmask), "%.15s", new_ip);
                else if (s_ip_edit_target == 5) snprintf(cfg->gateway, sizeof(cfg->gateway), "%.15s", new_ip);
                else if (s_ip_edit_target == 6) snprintf(cfg->dns,     sizeof(cfg->dns),     "%.15s", new_ip);
                else if (s_ip_edit_target == 8) {
                    snprintf(cfg->smb_server, sizeof(cfg->smb_server), "%.63s", new_ip);
                    smb_manager_disconnect();
                    smb_manager_connect();
                } else if (s_ip_edit_target == TARGET_IP_STORE_SERVER) {
                    snprintf(cfg->store_server_ip, sizeof(cfg->store_server_ip), "%.31s", new_ip);
                }

                ini_save(cfg);
                if (s_ip_edit_target <= 6) {
                    net_manager_reconfigure(cfg->net_mode == 0, cfg->ip_addr, cfg->netmask, cfg->gateway, cfg->dns);
                }
                if (s_ip_edit_target <= 6 || s_ip_edit_target == 8) {
                    opl_smb_sync_network_cfg(NULL);
                }
            }

            s_ip_editor_open = 0;
            if (s_ip_edit_target == TARGET_IP_STORE_SERVER) {
                snprintf(s_save_toast, sizeof(s_save_toast), "IP do Servidor Local salvo!");
            } else if (s_ip_edit_target == 8) {
                snprintf(s_save_toast, sizeof(s_save_toast), "IP do Servidor SMB salvo!");
            } else {
                snprintf(s_save_toast, sizeof(s_save_toast), "Parametro de rede salvo!");
            }
            s_toast_cnt = 90;
        }

        /* [○] Cancela e fecha o editor */
        if (pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_PANEL, 70);
            s_ip_hold_dir = 0; s_ip_hold_frames = 0; s_ip_repeat_timer = 0;
            s_ip_editor_open = 0;
        }
        return;
    }

    /* Tela "Ajustar Tela" (overscan) */
    if (s_sadj_active) {
        sadj_update();
        return;
    }

    /* Tela de padrao de "Teste de Video" */
    if (s_vpat_active) {
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_L1)) {
            s_vpat_mode = (s_vpat_mode + GFX_VIDEO_MODE_COUNT - 1) % GFX_VIDEO_MODE_COUNT;
            gfx_set_video_mode(s_vpat_mode);
            sound_play(SFX_MOVE, 70);
        } else if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_R1)) {
            s_vpat_mode = (s_vpat_mode + 1) % GFX_VIDEO_MODE_COUNT;
            gfx_set_video_mode(s_vpat_mode);
            sound_play(SFX_MOVE, 70);
        } else if (pad_pressed(PAD_CROSS)) {
            LauncherConfig *cfg = ini_get();
            if (cfg) {
                cfg->video_mode = s_vpat_mode;
                cfg->boot_video_pending = 0;
                ini_save(cfg);
            }
            sync_video_group_options(s_vpat_mode);
            s_vpat_active = 0;
            sound_play(SFX_CONFIRM, 90);
            snprintf(s_save_toast, sizeof(s_save_toast), "Salvo: %.38s", gfx_video_mode_name(s_vpat_mode));
            s_toast_cnt = 140;
        } else if (pad_pressed(PAD_CIRCLE)) {
            LauncherConfig *cfg = ini_get();
            int restore = cfg ? cfg->video_mode : 6;
            gfx_set_video_mode(restore);
            s_vpat_active = 0;
            sound_play(SFX_PANEL, 70);
        }
        return;
    }

    /* Modal de teste guiado "Maior Resolucao Possivel" (10s por modo) */
    if (s_res_test_active) {
        s_res_test_timer -= dt;
        if (pad_pressed(PAD_CROSS)) {
            int chosen = s_max_res_order[s_res_test_idx];
            LauncherConfig *cfg = ini_get();
            if (cfg) {
                cfg->video_mode = chosen;
                cfg->boot_video_pending = 0;
                ini_save(cfg);
            }
            sync_video_group_options(chosen);
            s_res_test_active = 0;
            sound_play(SFX_CONFIRM, 90);
            snprintf(s_save_toast, sizeof(s_save_toast), "Salvo: %.38s", gfx_video_mode_name(chosen));
            s_toast_cnt = 150;
            return;
        }
        if (pad_pressed(PAD_CIRCLE) || s_res_test_timer <= 0.0f) {
            s_res_test_idx++;
            if (s_res_test_idx >= MAX_RES_STEPS) {
                /* Nenhum confirmado: restaura modo anterior */
                gfx_set_video_mode(s_res_test_prev);
                sync_video_group_options(s_res_test_prev);
                s_res_test_active = 0;
                sound_play(SFX_EDGE, 80);
                snprintf(s_save_toast, sizeof(s_save_toast), "Restaurado modo anterior.");
                s_toast_cnt = 120;
                return;
            }
            s_res_test_timer = 10.0f;
            gfx_set_video_mode(s_max_res_order[s_res_test_idx]);
            sound_play(SFX_MOVE, 70);
        }
        return;
    }

    /* ○ → Volta ao Hub */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        app_goto(SCREEN_HOME);
        return;
    }

    /* L1 e R1 alternam abas de configurações */
    if (pad_pressed(PAD_L1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + TAB_COUNT - 1) % TAB_COUNT;
        s_sel_row = 0;
        log_info("Settings: aba ativa alterada para %d (L1)", s_active_tab);
        if (s_active_tab == 1) {
            net_manager_ensure_started();
            smb_manager_connect();
        }
    }
    if (pad_pressed(PAD_R1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + 1) % TAB_COUNT;
        s_sel_row = 0;
        log_info("Settings: aba ativa alterada para %d (R1)", s_active_tab);
        if (s_active_tab == 1) {
            net_manager_ensure_started();
            smb_manager_connect();
        }
    }

    /* Na aba de hardware, não há itens navegáveis */
    if (s_active_tab == 4)
        return;

    int count = get_active_item_count();
    if (s_sel_row >= count)
        s_sel_row = count - 1;

    if (pad_pressed(PAD_UP)) {
        if (s_sel_row > 0) { s_sel_row--; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }
    if (pad_pressed(PAD_DOWN)) {
        if (s_sel_row < count - 1) { s_sel_row++; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }

    ConfigItem *cur = get_active_item(s_sel_row);
    if (!cur)
        return;

    /* Abertura de testes/editores via [X] na Aba 0 (Geral) */
    if (s_active_tab == 0 && cur == &s_tab0_items[4]) {
        if (pad_pressed(PAD_CROSS)) {
            LauncherConfig *cfg = ini_get();
            s_res_test_prev = cfg ? cfg->video_mode : gfx_get_video_mode();
            s_res_test_idx = 0;
            s_res_test_timer = 10.0f;
            s_res_test_active = 1;
            gfx_set_video_mode(s_max_res_order[0]);
            sound_play(SFX_CONFIRM, 85);
            return;
        }
    } else if (s_active_tab == 0 && cur == &s_tab0_items[5]) {
        if (pad_pressed(PAD_CROSS)) {
            s_vpat_mode = gfx_get_video_mode();
            s_vpat_active = 1;
            sound_play(SFX_CONFIRM, 85);
            return;
        }
    } else if (s_active_tab == 0 && cur == &s_tab0_items[8]) {
        if (pad_pressed(PAD_CROSS)) {
            sadj_open();
            sound_play(SFX_CONFIRM, 85);
            return;
        }
    }

    /* Abertura dos editores específicos via [X] na Aba de Rede */
    if (s_active_tab == 1) {
        if (cur == &s_tab1_items[3] || cur == &s_tab1_items[4] ||
            cur == &s_tab1_items[5] || cur == &s_tab1_items[6]) {
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                int target = 3;
                if      (cur == &s_tab1_items[3]) target = 3;
                else if (cur == &s_tab1_items[4]) target = 4;
                else if (cur == &s_tab1_items[5]) target = 5;
                else if (cur == &s_tab1_items[6]) target = 6;
                ip_editor_open(target, cur->options[0]);
                return;
            }
        } else if (cur == &s_tab1_items[8]) {
            /* Servidor SMB (IP ou Host) */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                if (s_tab1_items[7].val_idx == 0) {
                    /* Modo IP: editor interativo de octetos */
                    ip_editor_open(8, cur->options[0]);
                } else {
                    /* Modo Host: teclado virtual OSK */
                    LauncherConfig *cfg = ini_get();
                    osk_open(TARGET_SMB_HOST, cfg ? cfg->smb_server : cur->options[0]);
                }
                return;
            }
        } else if (cur == &s_tab1_items[9]) {
            /* Pasta Compartilhada (Share) */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                LauncherConfig *cfg = ini_get();
                osk_open(TARGET_SMB_SHARE, cfg ? cfg->smb_share : cur->options[0]);
                return;
            }
        } else if (cur == &s_tab1_items[11]) {
            /* Usuário SMB */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                LauncherConfig *cfg = ini_get();
                osk_open(TARGET_SMB_USER, cfg ? cfg->smb_user : cur->options[0]);
                return;
            }
        } else if (cur == &s_tab1_items[12]) {
            /* Senha SMB */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                LauncherConfig *cfg = ini_get();
                osk_open(TARGET_SMB_PASS, cfg ? cfg->smb_password : "");
                return;
            }
        }
    } else if (s_active_tab == 2) {
        if (cur == &s_tab2_items[3]) {
            /* IP do Servidor Local */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                ip_editor_open(TARGET_IP_STORE_SERVER, cur->options[0]);
                return;
            }
        } else if (cur == &s_tab2_items[4]) {
            /* Porta do Servidor */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                LauncherConfig *cfg = ini_get();
                char pbuf[16];
                snprintf(pbuf, sizeof(pbuf), "%d", cfg ? cfg->store_server_port : 8080);
                osk_open(TARGET_STORE_PORT, pbuf);
                return;
            }
        } else if (cur == &s_tab2_items[5]) {
            /* Rota da API */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                LauncherConfig *cfg = ini_get();
                osk_open(TARGET_STORE_API, cfg ? cfg->store_api_path : "/catalogo.json");
                return;
            }
        } else if (cur == &s_tab2_items[6]) {
            /* URL Customizada */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 85);
                LauncherConfig *cfg = ini_get();
                osk_open(TARGET_STORE_URL, cfg ? cfg->catalog_url : cur->options[0]);
                return;
            }
        }
    } else if (s_active_tab == 3) {
        if (cur == &s_tab3_items[5]) {
            /* Instalar Boot no Memory Card */
            if (pad_pressed(PAD_CROSS)) {
                int port = s_tab3_items[5].val_idx; /* 0=Slot 1 (mc0), 1=Slot 2 (mc1) */
                char msg[64];
                int ok = boot_installer_install(port, 1, 1, msg, sizeof(msg));
                if (ok) {
                    snprintf(s_save_toast, sizeof(s_save_toast), "%s", msg);
                    LauncherConfig *cfg = ini_get();
                    if (cfg) {
                        cfg->boot_mc_installed = 1;
                        ini_save(cfg);
                    }
                    sound_play(SFX_CONFIRM, 90);
                } else {
                    snprintf(s_save_toast, sizeof(s_save_toast), "Falha ao gravar no Memory Card!");
                    sound_play(SFX_EDGE, 90);
                }
                s_toast_cnt = 240;
                return;
            }
        } else if (cur == &s_tab3_items[6]) {
            /* Assistente de Configuração (Wizard) */
            if (pad_pressed(PAD_CROSS)) {
                sound_play(SFX_CONFIRM, 90);
                app_goto(SCREEN_WIZARD);
                return;
            }
        }
    }

    int changed = 0;
    if (pad_pressed(PAD_LEFT)) {
        if (cur->val_count > 1) {
            cur->val_idx = (cur->val_idx + cur->val_count - 1) % cur->val_count;
            changed = 1;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }
    if (pad_pressed(PAD_RIGHT) || (pad_pressed(PAD_CROSS) && cur->val_count > 1)) {
        if (cur->val_count > 1) {
            cur->val_idx = (cur->val_idx + 1) % cur->val_count;
            changed = 1;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }

    if (changed) {
        LauncherConfig *cfg = ini_get();
        if (cfg) {
            /* Salva valores nos campos reais */
            if (cur == &s_tab0_items[0]) {
                LangId new_lang = i18n_get_available_id(s_tab0_items[0].val_idx);
                cfg->lang = (int)new_lang;
                i18n_set(new_lang);
            } else {
                cfg->lang = (int)i18n_get();
            }
            if (cur == &s_tab0_items[1]) {
                theme_set_current_by_index(s_tab0_items[1].val_idx);
                const ThemeDef *th = theme_get_current();
                if (th) {
                    strncpy(cfg->theme, th->key, sizeof(cfg->theme) - 1);
                    cfg->theme[sizeof(cfg->theme) - 1] = '\0';
                }
            }
            cfg->accent_index     = s_tab0_items[1].val_idx;
            if (cur == &s_tab0_items[2]) {
                int target_mode = (s_tab0_items[2].val_idx == 1) ? 7 : 6;
                sync_video_group_options(target_mode);
                cfg->video_mode = target_mode;
                gfx_set_video_mode(cfg->video_mode);
                app_video_confirm_begin(); /* HD/VGA: pede START ou volta para Auto em 15 s */
            } else if (cur == &s_tab0_items[3]) {
                cfg->video_mode = current_selected_video_mode();
                gfx_set_video_mode(cfg->video_mode);
                app_video_confirm_begin(); /* HD/VGA: pede START ou volta para Auto em 15 s */
            } else {
                cfg->video_mode = current_selected_video_mode();
            }
            cfg->waves_bg         = s_tab0_items[6].val_idx;
            cfg->cover_download   = s_tab0_items[7].val_idx;

            cfg->smb_proto        = s_tab1_items[0].val_idx;
            cfg->smb_port         = (s_tab1_items[1].val_idx == 1) ? 139 : 445;
            cfg->net_mode         = s_tab1_items[2].val_idx;

            if (cur == &s_tab1_items[7]) {
                /* Alternou entre Endereço IP e Nome de Host */
                update_smb_server_item_display(cfg);
            }

            if (cur == &s_tab1_items[10]) {
                /* Alternou entre Anônimo e Com Usuário/Senha */
                if (s_tab1_items[10].val_idx == 0) {
                    /* Anônimo: mantém salvo mas limpa autenticação se necessário */
                } else {
                    update_smb_auth_items_display(cfg);
                }
            }

            if (cur == &s_tab1_items[0] || cur == &s_tab1_items[1] || cur == &s_tab1_items[10]) {
                smb_manager_disconnect();
                smb_manager_connect();
            }

            cfg->store_dest       = s_tab2_items[0].val_idx;
            cfg->store_autoinstall= s_tab2_items[1].val_idx;
            cfg->store_repo_type  = s_tab2_items[2].val_idx;

            cfg->runner_ps2       = s_tab3_items[0].val_idx;
            cfg->runner_ps1       = s_tab3_items[1].val_idx;
            cfg->quick_boot       = s_tab3_items[2].val_idx;
            cfg->vmc_mode         = s_tab3_items[3].val_idx;
            cfg->hdd_mode         = s_tab3_items[4].val_idx;
            cfg->hdd_enabled      = (cfg->hdd_mode != HDD_MODE_OFF) ? 1 : 0;

            if (neutrino_supports_gsm()) {
                static const GsmVideoMode s_ui_to_gsm[6] = {
                    GSM_VIDEO_OFF, GSM_VIDEO_FP2, GSM_VIDEO_FP1,
                    GSM_VIDEO_1080IX1, GSM_VIDEO_1080IX2, GSM_VIDEO_1080IX3
                };
                int uv = s_tab3_items[7].val_idx;
                if (uv < 0 || uv >= 6) uv = 0;
                cfg->gsm_global.video  = s_ui_to_gsm[uv];
                cfg->gsm_global.compat = s_tab3_items[8].val_idx % 4;
            }

            const ThemeDef *cur_th = theme_get_current();
            if (cur_th) {
                strncpy(cfg->theme, cur_th->key, sizeof(cfg->theme) - 1);
                cfg->theme[sizeof(cfg->theme) - 1] = '\0';
            }
            i18n_set((LangId)cfg->lang);
            ini_save(cfg);

            /* Se alterou configurações na aba de rede, aplica imediatamente na pilha ps2ip */
            if (s_active_tab == 1) {
                net_manager_reconfigure(cfg->net_mode == 0, cfg->ip_addr, cfg->netmask, cfg->gateway, cfg->dns);
                opl_smb_sync_network_cfg(NULL);
            }

            snprintf(s_save_toast, sizeof(s_save_toast), "Configuracao salva no INI");
            s_toast_cnt = 90; /* 1.5s */
        }

        /* Se alternou modo de IP ou autenticação na aba 1, ajusta cursor caso exceda novos limites */
        int new_count = get_active_item_count();
        if (s_sel_row >= new_count)
            s_sel_row = new_count - 1;
    }
}

void settings_draw(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 40) : 64;
    int header_h = compact ? 84 : 138;
    int footer_y = compact ? (gh - 52) : 636;

    /* 1. Fundo NULD OLED profundo com perspective floor animado */
    splash_floor(s_time_sec / 3.0f, TEXT, 0x12);
    splash_mark(compact ? (float)(margin + 16) : 92.0f,
                compact ? 42.0f : 73.0f,
                compact ? 16.0f : 24.0f);

    /* 2. Header NULD */
    gfx_alpha(0x80);
#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif
    char title_buf[64];
    snprintf(title_buf, sizeof(title_buf), compact ? "Configuracoes v%s" : "Configuracoes do Sistema  v%s", APP_VERSION);
    gfx_text(&gfx_font_title, compact ? (margin + 42) : 140, compact ? 12 : 34, title_buf, TEXT);

    /* Abas de categorias navegáveis com L1 / R1 */
    int is_curved = theme_is_curved();
    int tab_x = compact ? (margin + 42) : 140;
    int tab_y = compact ? 48 : 86;
    int tab_gap = compact ? 4 : 8;
    int tab_pad = compact ? 12 : 20;
    int l1_w = gfx_text_width(&gfx_font_mono, "L1") + (compact ? 8 : 12);
    if (is_curved) {
        gfx_rrect(tab_x, tab_y, l1_w, 26, 6, (s_active_tab > 0) ? LABEL : EDGE, (s_active_tab > 0) ? LABEL : EDGE);
        gfx_rrect(tab_x + 1, tab_y + 1, l1_w - 2, 24, 5, PANEL, PANEL);
    } else {
        frame1(tab_x, tab_y, l1_w, 26, (s_active_tab > 0) ? LABEL : EDGE);
    }
    gfx_text(&gfx_font_mono, tab_x + (compact ? 4 : 6), tab_y + 5, "L1", (s_active_tab > 0) ? ACID : DIM);
    tab_x += l1_w + tab_gap;

    for (int t = 0; t < TAB_COUNT; t++) {
        const char *tname = i18n(s_tab_keys[t]);
        int tw = gfx_text_width(&gfx_font_ui, tname) + tab_pad;
        int is_act_tab = (t == s_active_tab);

        if (is_act_tab) {
            if (is_curved) {
                theme_halo(tab_x, tab_y, tw, 26, ACID, 13);
                gfx_rrect(tab_x, tab_y, tw, 26, 13, ACID, ACID);
            } else {
                gfx_rect(tab_x, tab_y, tw, 26, ACID);
            }
            gfx_text(&gfx_font_ui, tab_x + tab_pad / 2, tab_y + 4, tname, theme_accent_contrast_text());
        } else {
            if (is_curved) {
                gfx_alpha(0x50);
                gfx_rrect(tab_x, tab_y, tw, 26, 13, PANEL, PANEL);
                gfx_alpha(0x80);
                gfx_rrect(tab_x, tab_y, tw, 26, 13, EDGE, EDGE);
                gfx_rrect(tab_x + 1, tab_y + 1, tw - 2, 24, 12, PANEL, PANEL);
            } else {
                gfx_rect(tab_x, tab_y, tw, 26, PANEL);
                frame1(tab_x, tab_y, tw, 26, EDGE);
            }
            gfx_text(&gfx_font_ui, tab_x + tab_pad / 2, tab_y + 4, tname, TEXT2);
        }
        tab_x += tw + tab_gap;
    }

    int r1_w = gfx_text_width(&gfx_font_mono, "R1") + (compact ? 8 : 12);
    if (is_curved) {
        gfx_rrect(tab_x, tab_y, r1_w, 26, 6, (s_active_tab < TAB_COUNT - 1) ? LABEL : EDGE, (s_active_tab < TAB_COUNT - 1) ? LABEL : EDGE);
        gfx_rrect(tab_x + 1, tab_y + 1, r1_w - 2, 24, 5, PANEL, PANEL);
    } else {
        frame1(tab_x, tab_y, r1_w, 26, (s_active_tab < TAB_COUNT - 1) ? LABEL : EDGE);
    }
    gfx_text(&gfx_font_mono, tab_x + (compact ? 4 : 6), tab_y + 5, "R1", (s_active_tab < TAB_COUNT - 1) ? ACID : DIM);

    /* Linha divisora horizontal padrão NULD */
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    /* 3. CONTEÚDO DA ABA ATIVA */
    int has_det = (gw >= 880);
    int list_x = margin;
    int list_y = header_h + (compact ? 10 : 16);
    int list_w = has_det ? (compact ? 500 : 720) : (gw - margin * 2);
    int row_h  = compact ? 62 : 84;
    int row_gap = compact ? 6 : 10;

    if (s_active_tab == 4) {
        /* ABA 4: CREDITOS E AGRADECIMENTOS */
        ensure_credits_tex();

        int box_w = gw - margin * 2;
        int box_h = compact ? (footer_y - list_y - 8) : 480;
        int top_h = compact ? 32 : 40;

        if (is_curved) {
            gfx_alpha(0x68);
            gfx_rrect(list_x, list_y, box_w, box_h, 14, PANEL, BG);
            gfx_alpha(0x80);
            gfx_rrect(list_x, list_y, box_w, box_h, 14, EDGE, EDGE);
            gfx_rrect(list_x + 1, list_y + 1, box_w - 2, box_h - 2, 13, PANEL, BG);
            gfx_rrect(list_x + 1, list_y + 1, box_w - 2, top_h, 13, ROW, PANEL);
            gfx_rect(list_x, list_y + top_h, box_w, 1, EDGE);
        } else {
            gfx_rect(list_x, list_y, box_w, box_h, PANEL);
            frame1(list_x, list_y, box_w, box_h, EDGE);
            gfx_rect(list_x, list_y, box_w, top_h, BG);
            gfx_rect(list_x, list_y + top_h, box_w, 1, EDGE);
        }

        gfx_icon(UI_TROPHY_18, list_x + 20, list_y + 11, 0xFFD54F);
        gfx_text(&gfx_font_ui, list_x + 48, list_y + 10, "Creditos & Reconhecimento da Comunidade PS2", TEXT);

        char ver_badge[48];
        snprintf(ver_badge, sizeof(ver_badge), "PS2 HUB v%s", APP_VERSION);
        int vbw = gfx_text_width(&gfx_font_ui, ver_badge);
        int vbx = list_x + box_w - vbw - 26;
        if (is_curved) {
            gfx_rrect(vbx - 10, list_y + 7, vbw + 20, 26, 13, BG, BG);
        }
        gfx_text(&gfx_font_ui, vbx, list_y + 10, ver_badge, 0xFFD54F);

        /* Subtitulo */
        if (!compact) {
            gfx_icon(UI_SPARKLE_12, list_x + 22, list_y + 52, ACID);
            gfx_text(&gfx_font_ui, list_x + 40, list_y + 49, "O PS2 HUB e desenvolvido gracas aos projetos e pesquisas extraordinarias destes desenvolvedores:", TEXT2);
        }

        /* 6 Cards em Grade (2 Colunas x 3 Linhas) usando s_credits estatico */
        int card_gap_x = compact ? 10 : 16;
        int card_gap_y = compact ? 6 : 10;
        int card_w = (box_w - 40 - card_gap_x) / 2;
        int card_h = compact ? 68 : 78;
        int grid_start_y = list_y + (compact ? 40 : 75);

        for (int i = 0; i < 6; i++) {
            int col = i % 2;
            int row = i / 2;
            int cx = list_x + 20 + col * (card_w + card_gap_x);
            int row_y = grid_start_y + row * (card_h + card_gap_y);

            /* Fundo e moldura do card com degradê moderno */
            if (is_curved) {
                gfx_rrect(cx, row_y, card_w, card_h, 10, EDGE, EDGE);
                gfx_rrect(cx + 1, row_y + 1, card_w - 2, card_h - 2, 9, ROW, PANEL);
                gfx_rrect(cx, row_y, 4, card_h, 2, ACID, ACID);
            } else {
                gfx_rect(cx, row_y, card_w, card_h, PANEL);
                frame1(cx, row_y, card_w, card_h, EDGE);
                gfx_rect(cx, row_y, 3, card_h, ACID);
            }

            /* Emblema / Avatar 48x48 à esquerda */
            int badge_x = cx + 14;
            int badge_y = row_y + (card_h - 48) / 2;
            if (is_curved) {
                gfx_rrect(badge_x, badge_y, 48, 48, 10, BG, PANEL);
            } else {
                gfx_rect(badge_x, badge_y, 48, 48, BG);
                frame1(badge_x, badge_y, 48, 48, EDGE);
            }
            if (s_credits_tex.tex0) {
                gfx_sprite(&s_credits_tex, badge_x + 3, badge_y + 3,
                           CREDITS_ICON_SIZE, CREDITS_ICON_SIZE,
                           i * CREDITS_ICON_SIZE, 0,
                           CREDITS_ICON_SIZE, CREDITS_ICON_SIZE, 0xFFFFFF);
            } else {
                gfx_icon(UI_CHIP_18, badge_x + 15, badge_y + 15, ACID);
            }

            int tx = cx + 74;
            gfx_scissor(tx, row_y, cx + card_w - 10, row_y + card_h);

            /* Linha 1: Nome + Funcao/Badge */
            gfx_text(&gfx_font_ui, tx, row_y + 7, s_credits[i].name, TEXT);
            int nw = gfx_text_width(&gfx_font_ui, s_credits[i].name);
            gfx_text(&gfx_font_mono, tx + nw + 10, row_y + 9, s_credits[i].role, 0xFFD54F);

            /* Linha 2: URL com icone de rede */
            gfx_icon(UI_NET_18, tx, row_y + 30, 0x26C6DA);
            gfx_text(&gfx_font_mono, tx + 22, row_y + 31, s_credits[i].url, 0x26C6DA);

            /* Linha 3: Descricao */
            gfx_text(&gfx_font_ui, tx, row_y + 52, s_credits[i].desc, TEXT2);

            gfx_scissor(0, 0, gw - 1, gh - 1);
        }

        /* Banner de Tributo no Rodape da Caixa */
        int bot_y = grid_start_y + 3 * (card_h + card_gap_y) + (compact ? 4 : 7);
        int bot_h = (list_y + box_h - bot_y - 8);
        if (bot_h >= 60) {
        if (is_curved) {
            gfx_rrect(list_x + 20, bot_y, box_w - 40, bot_h, 10, EDGE, EDGE);
            gfx_rrect(list_x + 21, bot_y + 1, box_w - 42, bot_h - 2, 9, ROW, BG);
            gfx_alpha(0x38);
            gfx_glow(list_x + 16, bot_y + 10, 96, 96, 0xFFD54F, ACID);
            gfx_alpha(0x80);
            gfx_rrect(list_x + 20, bot_y, 4, bot_h, 2, 0xFFD54F, 0xFFD54F);
        } else {
            gfx_rect(list_x + 20, bot_y, box_w - 40, bot_h, BG);
            frame1(list_x + 20, bot_y, box_w - 40, bot_h, EDGE);
            gfx_rect(list_x + 20, bot_y, 4, bot_h, 0xFFD54F);
        }

        gfx_icon_scaled(UI_SPARKLE_24, list_x + 36, bot_y + 20, 32, 32, 0xFFD54F, ACID);
        gfx_text(&gfx_font_ui, list_x + 80, bot_y + 18, "Reconhecimento a toda a comunidade homebrew e modding do PlayStation 2", 0xFFD54F);
        gfx_text(&gfx_font_ui, list_x + 80, bot_y + 46, "Obrigado a cada desenvolvedor, pesquisador e entusiasta que mantem este console lendario ativo!", TEXT);
        gfx_text(&gfx_font_mono, list_x + 80, bot_y + 76, "PS2 HUB - Open-source project - Viva a comunidade PlayStation 2!", LABEL);
        }
    } else {
        /* ABAS 0, 1, 2, 3: LISTA DE CONFIGURAÇÕES COM ROLAGEM SUAVE + CARD À DIREITA */
        int count = get_active_item_count();
        int max_visible = compact ? ((footer_y - list_y - 4) / (row_h + row_gap)) : 5;
        if (max_visible < 3) max_visible = 3;
        int top_row = 0;
        if (s_sel_row >= max_visible) {
            top_row = s_sel_row - max_visible + 1;
        }

        for (int v = 0; v < max_visible && (top_row + v) < count; v++) {
            int i = top_row + v;
            ConfigItem *r = get_active_item(i);
            if (!r) continue;

            int iy = list_y + v * (row_h + row_gap);
            int is_sel = (i == s_sel_row);

            /* Fundo do card em painel NULD */
            if (is_curved) {
                if (is_sel) {
                    theme_halo(list_x, iy, list_w, row_h, ACID, 12);
                    gfx_alpha(0x75);
                    gfx_rrect(list_x, iy, list_w, row_h, 12, ROW, ROW);
                    gfx_alpha(0x80);
                    gfx_rrect(list_x, iy, list_w, row_h, 12, ACID, ACID);
                    gfx_rrect(list_x + 1, iy + 1, list_w - 2, row_h - 2, 11, ROW, ROW);
                } else {
                    gfx_alpha(0x55);
                    gfx_rrect(list_x, iy, list_w, row_h, 12, PANEL, PANEL);
                    gfx_alpha(0x80);
                    gfx_rrect(list_x, iy, list_w, row_h, 12, EDGE, EDGE);
                    gfx_rrect(list_x + 1, iy + 1, list_w - 2, row_h - 2, 11, PANEL, PANEL);
                }
            } else {
                gfx_rect(list_x, iy, list_w, row_h, is_sel ? ROW : PANEL);

                /* Trama diagonal característica NULD */
                gfx_scissor(list_x, iy, list_x + list_w - 1, iy + row_h - 1);
                int stripe_col = is_sel ? ACID : TEXT;
                int stripe_a   = is_sel ? 0x0C : 0x05;
                for (int d = -row_h; d < list_w; d += 16) {
                    gfx_line(list_x + d, iy + row_h, list_x + d + row_h, iy, stripe_col, stripe_a, stripe_a);
                }
                gfx_scissor(0, 0, gw - 1, gh - 1);

                if (is_sel) {
                    /* Borda dupla em ACID Neon */
                    frame2(list_x, iy, list_w, row_h, ACID);
                    /* Indicador de foco à esquerda em ACID */
                    gfx_rect(list_x, iy, 4, row_h, ACID);
                } else {
                    frame1(list_x, iy, list_w, row_h, EDGE);
                }
            }

            /* Valor ativo (calculado antes para evitar sobreposição com rótulo/descrição) */
            const char *val_str = r->options[r->val_idx];
            int val_w = gfx_text_width(&gfx_font_mono, val_str);
            int val_x = list_x + list_w - val_w - (compact ? 28 : 44);
            int lbl_y = compact ? (iy + 8) : (iy + 14);
            int desc_y = compact ? (iy + 34) : (iy + 46);
            int val_y = compact ? (iy + 21) : (iy + 28);

            /* Rótulo da opção com recorte seguro */
            int max_text_x = val_x - 28;
            if (max_text_x < list_x + 120) max_text_x = list_x + 120;
            gfx_scissor(list_x + 18, iy, max_text_x, iy + row_h);
            gfx_text(&gfx_font_ui, list_x + 22, lbl_y, r->label, is_sel ? TEXT : TEXT2);

            /* Descrição resumida */
            char d_short[64];
            snprintf(d_short, sizeof(d_short), "%.54s", r->desc);
            gfx_text(&gfx_font_mono, list_x + 22, desc_y, d_short, LABEL);
            gfx_scissor(0, 0, gw - 1, gh - 1);

            if (is_sel) {
                if ((s_active_tab == 1 || s_active_tab == 2) && r->val_count == 1) {
                    /* Campo de valor configurável (IP manual ou texto OSK) */
                    gfx_text(&gfx_font_mono, val_x, val_y, val_str, ACID);
                } else if (r->val_count > 1) {
                    gfx_text(&gfx_font_mono, val_x - 18, val_y, "<", ACID);
                    gfx_text(&gfx_font_mono, val_x,      val_y, val_str, ACID);
                    gfx_text(&gfx_font_mono, val_x + val_w + 8, val_y, ">", ACID);
                } else {
                    gfx_text(&gfx_font_mono, val_x, val_y, val_str, ACID);
                }
            } else {
                gfx_text(&gfx_font_mono, val_x, val_y, val_str, TEXT);
            }
        }

        /* 4. Painel Lateral Direito (apenas quando ha largura >= 880px) */
        if (has_det) {
        int det_x = compact ? (list_x + list_w + 18) : 810;
        int det_y = list_y;
        int det_w = gw - margin - det_x;
        int det_h = compact ? (footer_y - list_y - 8) : 480;

        if (is_curved) {
            gfx_alpha(0x60);
            gfx_rrect(det_x, det_y, det_w, det_h, 14, PANEL, PANEL);
            gfx_alpha(0x80);
            gfx_rrect(det_x, det_y, det_w, det_h, 14, EDGE, EDGE);
            gfx_rrect(det_x + 1, det_y + 1, det_w - 2, det_h - 2, 13, PANEL, PANEL);

            /* Barra de topo do painel direito */
            int det_top_h = 36;
            gfx_rrect(det_x + 1, det_y + 1, det_w - 2, det_top_h, 13, 0x060B1A, 0x060B1A);
            gfx_rect(det_x, det_y + det_top_h, det_w, 1, EDGE);
        } else {
            gfx_rect(det_x, det_y, det_w, det_h, PANEL);
            frame1(det_x, det_y, det_w, det_h, EDGE);

            /* Barra de topo do painel direito */
            int det_top_h = 36;
            gfx_rect(det_x, det_y, det_w, det_top_h, BG);
            gfx_rect(det_x, det_y + det_top_h, det_w, 1, EDGE);
        }

        if (s_active_tab == 1) {
            /* ABA 1: STATUS DE REDE */
            int is_dhcp = (s_tab1_items[2].val_idx == 0);

            gfx_icon(UI_CHIP_18, det_x + 16, det_y + 9, ACID);
            gfx_text(&gfx_font_ui, det_x + 42, det_y + 8, is_dhcp ? "Rede Local (DHCP Automatico)" : "Rede Local (IP Estatico)", TEXT);

            int dy = det_y + 48;

            /* Box de resumo dos parâmetros da conexão */
            int box_h2 = 250;
            gfx_rect(det_x + 14, dy, det_w - 28, box_h2, BG);
            frame1(det_x + 14, dy, det_w - 28, box_h2, EDGE);

            NetState st = net_manager_get_state();
            unsigned int st_color = ACID; /* Verde/Acid conectado */
            if (st == NET_STATE_WAIT_DHCP || st == NET_STATE_STARTING || st == NET_STATE_WAIT_LINK) {
                st_color = 0xFACC15; /* Amarelo aguardando */
            } else if (st == NET_STATE_NO_HARDWARE || st == NET_STATE_NO_LINK || st == NET_STATE_DHCP_FAILED) {
                st_color = 0xF87171; /* Vermelho erro */
            }

            int sy2 = dy + 12;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, "STATUS:", LABEL);
            gfx_text(&gfx_font_mono, det_x + 130, sy2, net_manager_get_status_str(), st_color);

            sy2 += 24;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, is_dhcp ? "IP (DHCP):" : "IP ESTATICO:", LABEL);
            const char *live_ip = net_manager_get_ip();
            if (is_dhcp && !net_manager_is_connected()) {
                if (st == NET_STATE_WAIT_DHCP || st == NET_STATE_DHCP_FAILED) live_ip = "(Aguardando DHCP...)";
                else if (st == NET_STATE_NO_LINK) live_ip = "(Cabo Desconectado)";
                else if (st == NET_STATE_NO_HARDWARE) live_ip = "(Sem Adaptador)";
                else live_ip = "(Sem Conexao)";
            }
            gfx_text(&gfx_font_ui, det_x + 130, sy2 - 2, live_ip, net_manager_is_connected() ? ACID : TEXT);

            sy2 += 24;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, "MASCARA:", LABEL);
            gfx_text(&gfx_font_ui,   det_x + 130, sy2 - 2, net_manager_get_netmask(), TEXT);

            sy2 += 24;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, "GATEWAY:", LABEL);
            gfx_text(&gfx_font_ui,   det_x + 130, sy2 - 2, net_manager_get_gateway(), TEXT);

            sy2 += 24;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, "DNS:", LABEL);
            gfx_text(&gfx_font_ui,   det_x + 130, sy2 - 2, net_manager_get_dns(), TEXT);

            sy2 += 24;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, "PING / ICMP:", LABEL);
            if (net_manager_is_connected()) {
                gfx_text(&gfx_font_mono, det_x + 130, sy2, "[ ATIVO - PING OK ]", ACID);
            } else {
                gfx_text(&gfx_font_mono, det_x + 130, sy2, "[ INATIVO ]", LABEL);
            }

            sy2 += 24;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, "ADAPTADOR:", LABEL);
            gfx_text(&gfx_font_mono, det_x + 130, sy2, "Sony SMAP 10/100 RJ45", TEXT);

            sy2 += 24;
            gfx_text(&gfx_font_mono, det_x + 24, sy2, "STATUS SMB:", LABEL);
            SmbState smb_st = smb_manager_get_state();
            unsigned int smb_col = (smb_st == SMB_STATE_CONNECTED) ? ACID :
                                   (smb_st == SMB_STATE_CONNECTING || smb_st == SMB_STATE_WAIT_NET) ? 0xFACC15 :
                                   (smb_st == SMB_STATE_OFF) ? LABEL : 0xF87171;
            gfx_text(&gfx_font_mono, det_x + 130, sy2, smb_manager_get_status_str(), smb_col);

            dy += box_h2 + 14;
            gfx_rect(det_x + 14, dy, det_w - 28, 1, EDGE);
            dy += 12;

            /* Detalhe do item em foco dentro de Rede e SMB */
            ConfigItem *sel_item = get_active_item(s_sel_row);
            if (sel_item) {
                gfx_text(&gfx_font_mono, det_x + 16, dy, "ITEM EM FOCO:", LABEL);
                dy += 20;
                gfx_text(&gfx_font_ui,   det_x + 16, dy, sel_item->label, ACID);
                dy += 22;
                gfx_text(&gfx_font_mono, det_x + 16, dy, "VALOR ATUAL:", LABEL);
                gfx_text(&gfx_font_mono, det_x + 110, dy, sel_item->options[sel_item->val_idx], TEXT);
                dy += 22;

                char l1[45] = {0}, l2[45] = {0};
                snprintf(l1, sizeof(l1), "%.38s", sel_item->desc);
                if (strlen(sel_item->desc) > 38) snprintf(l2, sizeof(l2), "%.38s", sel_item->desc + 38);
                gfx_text(&gfx_font_ui, det_x + 16, dy, l1, TEXT2);
                if (l2[0]) gfx_text(&gfx_font_ui, det_x + 16, dy + 20, l2, TEXT2);
            }
        } else {
            /* DEMAIS ABAS (0, 2, 3): PAINEL EXPLICATIVO PADRÃO */
            ConfigItem *sel_item = get_active_item(s_sel_row);
            if (sel_item) {
                gfx_icon(UI_GEAR_18, det_x + 16, det_y + 9, ACID);
                gfx_text(&gfx_font_ui, det_x + 42, det_y + 8, sel_item->label, TEXT);

                int dy = det_y + 54;
                gfx_text(&gfx_font_mono, det_x + 16, dy, "VALOR ATUAL:", LABEL);
                dy += 24;
                gfx_text(&gfx_font_ui,   det_x + 16, dy, sel_item->options[sel_item->val_idx], ACID);

                dy += 36;
                gfx_rect(det_x + 16, dy, det_w - 32, 1, EDGE);

                dy += 18;
                gfx_text(&gfx_font_mono, det_x + 16, dy, "DESCRICAO DETALHADA:", LABEL);
                dy += 26;

                char l1[45] = {0}, l2[45] = {0}, l3[45] = {0};
                int len = strlen(sel_item->desc);
                snprintf(l1, sizeof(l1), "%.40s", sel_item->desc);
                if (len > 40) snprintf(l2, sizeof(l2), "%.40s", sel_item->desc + 40);
                if (len > 80) snprintf(l3, sizeof(l3), "%.40s", sel_item->desc + 80);

                gfx_text(&gfx_font_ui, det_x + 16, dy, l1, TEXT);
                if (l2[0]) gfx_text(&gfx_font_ui, det_x + 16, dy + 24, l2, TEXT);
                if (l3[0]) gfx_text(&gfx_font_ui, det_x + 16, dy + 48, l3, TEXT);

                if (s_active_tab == 3 && (s_sel_row == 7 || s_sel_row == 8)) {
                    const char *warn = i18n("gsm.warn_short");
                    int wlen = (int)strlen(warn);
                    int wy = dy + 82;
                    char w1[45] = {0}, w2[45] = {0}, w3[45] = {0}, w4[45] = {0};
                    snprintf(w1, sizeof(w1), "%.40s", warn);
                    if (wlen > 40)  snprintf(w2, sizeof(w2), "%.40s", warn + 40);
                    if (wlen > 80)  snprintf(w3, sizeof(w3), "%.40s", warn + 80);
                    if (wlen > 120) snprintf(w4, sizeof(w4), "%.40s", warn + 120);
                    gfx_text(&gfx_font_mono, det_x + 16, wy,      w1, 0xFFCA28);
                    if (w2[0]) gfx_text(&gfx_font_mono, det_x + 16, wy + 18, w2, 0xFFCA28);
                    if (w3[0]) gfx_text(&gfx_font_mono, det_x + 16, wy + 36, w3, 0xFFCA28);
                    if (w4[0]) gfx_text(&gfx_font_mono, det_x + 16, wy + 54, w4, 0xFFCA28);
                }

                if (theme_is_sly_cooper()) {
                    int mx = det_x + det_w / 2;
                    int my = det_y + 350;
                    /* Máscara Sly Cooper estilizada em alta precisão */
                    gfx_alpha(0x60);
                    gfx_rect(mx - 48, my - 24, 96, 48, 0x08152E);
                    gfx_alpha(0x90);
                    frame1(mx - 48, my - 24, 96, 48, 0x0077FF);
                    /* Orelhas / Chanfros */
                    gfx_rect(mx - 42, my - 34, 18, 12, 0x0077FF);
                    gfx_rect(mx + 24, my - 34, 18, 12, 0x0077FF);
                    /* Olhos clássicos Sly (cyan neon) */
                    gfx_rect(mx - 32, my - 4, 18, 8, 0x00E5FF);
                    gfx_rect(mx + 14, my - 4, 18, 8, 0x00E5FF);
                    gfx_alpha(0x80);
                }
            }
        }
        } /* if (has_det) */
    }

    /* 5. Modal de Edição de Octetos de IP */
    if (s_ip_editor_open) {
        const char *ed_titles[] = { "", "", "", "Configurar Endereco IP", "Configurar Mascara de Rede", "Configurar Gateway Padrao", "Configurar Servidor DNS", "", "Configurar IP do Servidor SMB" };
        const char *title = (s_ip_edit_target >= 3 && s_ip_edit_target <= 8) ? ed_titles[s_ip_edit_target] :
                            (s_ip_edit_target == TARGET_IP_STORE_SERVER) ? "Configurar IP do Servidor Local" : "Configurar IP";

        /* Ajusta a largura do modal dinamicamente com folga confortável para o título */
        int tw = gfx_text_width(&gfx_font_title, title);
        int mw = 56 + tw + 64;
        if (mw < (compact ? 560 : 720)) mw = (compact ? 560 : 720);
        if (mw > gw - 32) mw = gw - 32;
        int mh = compact ? 230 : 260;
        int mx = (gw - mw) / 2;
        int my = (gh - mh) / 2;

        /* Fundo escurecido OLED */
        gfx_alpha(0x90);
        gfx_rect(0, 0, gw, gh, BG);

        /* Caixa do modal NULD */
        gfx_rect(mx, my, mw, mh, PANEL);
        frame2(mx, my, mw, mh, ACID);
        splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

        /* Barra de topo */
        int top_mh = 42;
        gfx_rect(mx, my, mw, top_mh, BG);
        gfx_rect(mx, my + top_mh, mw, 1, ACID);

        gfx_icon(UI_CHIP_18, mx + 20, my + 12, ACID);
        gfx_text(&gfx_font_title, mx + 50, my + 8, title, TEXT);

        /* Desenho dos 4 octetos [AAA] . [BBB] . [CCC] . [DDD] */
        int box_w3 = 90, box_h3 = 54;
        int start_ox = mx + (mw - (4 * box_w3 + 3 * 24)) / 2;
        int box_oy = my + 96;

        for (int oct = 0; oct < 4; oct++) {
            int bx = start_ox + oct * (box_w3 + 24);
            int is_act = (oct == s_ip_sel_octet);

            gfx_rect(bx, box_oy, box_w3, box_h3, is_act ? ROW : BG);
            if (is_act) {
                frame2(bx, box_oy, box_w3, box_h3, ACID);
                gfx_text(&gfx_font_mono, bx + box_w3 / 2 - 4, box_oy - 20, "^", ACID);
                gfx_text(&gfx_font_mono, bx + box_w3 / 2 - 4, box_oy + box_h3 + 4, "v", ACID);
            } else {
                frame1(bx, box_oy, box_w3, box_h3, EDGE);
            }

            char num_str[8];
            snprintf(num_str, sizeof(num_str), "%d", s_ip_octets[oct]);
            int nw = gfx_text_width(&gfx_font_mono, num_str);
            gfx_text(&gfx_font_mono, bx + (box_w3 - nw) / 2, box_oy + 16, num_str, is_act ? TEXT : LABEL);

            if (oct < 3) {
                gfx_text(&gfx_font_title, bx + box_w3 + 8, box_oy + 14, ".", ACID);
            }
        }

        /* Linha divisória sutil do rodapé do modal */
        gfx_rect(mx + 24, my + mh - 50, mw - 48, 1, EDGE);

        /* Rodapé de ajuda do editor centralizado com ícones oficiais do sistema */
        const char *lbl_dpad   = "Octeto / Valor";
        const char *lbl_lr     = "-/+ 10";
        const char *lbl_save   = i18n("hint.save");
        const char *lbl_cancel = i18n("hint.cancel");

        int kw_dpad = gfx_text_width(&gfx_font_mono, "D-Pad") + 16;
        int lw_dpad = gfx_text_width(&gfx_font_ui, lbl_dpad);
        int w_dpad  = kw_dpad + 10 + lw_dpad;

        int kw_lr   = gfx_text_width(&gfx_font_mono, "L1/R1") + 16;
        int lw_lr   = gfx_text_width(&gfx_font_ui, lbl_lr);
        int w_lr    = kw_lr + 10 + lw_lr;

        int lw_save = gfx_text_width(&gfx_font_ui, lbl_save);
        int w_save  = 26 + 10 + lw_save;

        int lw_cancel = gfx_text_width(&gfx_font_ui, lbl_cancel);
        int w_cancel  = 26 + 10 + lw_cancel;

        int total_hw = w_dpad + 28 + w_lr + 28 + w_save + 28 + w_cancel;
        int cur_hx = mx + (mw + total_hw) / 2;
        int hy = my + mh - 38;

        cur_hx = hint_btn_at(cur_hx, hy, UI_CIRCLE_14, NULL, lbl_cancel);
        cur_hx = hint_btn_at(cur_hx, hy, UI_CROSS_14, NULL, lbl_save);
        cur_hx = hint_btn_at(cur_hx, hy, -1, "L1/R1", lbl_lr);
        hint_btn_at(cur_hx, hy, -1, "D-Pad", lbl_dpad);
    }

    /* 5b. Modal do Teclado Virtual (OSK) */
    if (s_sadj_active) {
        sadj_draw();
        return;
    }

    if (s_vpat_active) {
        gfx_rect(0, 0, gw, gh, 0x0A0C10);

        /* 1. Grade 64px */
        for (int gx = 0; gx < gw; gx += 64) gfx_rect(gx, 0, 1, gh, 0x222A38);
        for (int gy = 0; gy < gh; gy += 64) gfx_rect(0, gy, gw, 1, 0x222A38);

        /* 2. Borda overscan externa (0..gw-1, 0..gh-1) + margem segura 32px */
        gfx_rect(0, 0, gw, 2, 0xFFFFFF);
        gfx_rect(0, gh - 2, gw, 2, 0xFFFFFF);
        gfx_rect(0, 0, 2, gh, 0xFFFFFF);
        gfx_rect(gw - 2, 0, 2, gh, 0xFFFFFF);
        gfx_rect(32, 32, gw - 64, 1, ACID);
        gfx_rect(32, gh - 33, gw - 64, 1, ACID);
        gfx_rect(32, 32, 1, gh - 64, ACID);
        gfx_rect(gw - 33, 32, 1, gh - 64, ACID);

        /* 3. Barras de cor SMPTE + escala de cinza */
        static const unsigned k_bars[8] = {
            0xFFFFFF, 0xFFFF00, 0x00FFFF, 0x00FF00,
            0xFF00FF, 0xFF0000, 0x0000FF, 0x000000
        };
        int bw = (gw - 128) / 8;
        for (int i = 0; i < 8; i++) {
            gfx_rect(64 + i * bw, 56, bw, 96, k_bars[i]);
        }
        for (int i = 0; i < 16; i++) {
            unsigned g = (unsigned)(i * 255 / 15);
            gfx_rect(64 + i * ((gw - 128) / 16), 156, (gw - 128) / 16, 24, (g << 16) | (g << 8) | g);
        }

        /* 4. Linhas alternadas de 1px (para verificar tremor de interlace 480i/576i) */
        for (int ly = 204; ly < 292; ly += 2) {
            gfx_rect(64, ly, 420, 1, 0xFFFFFF);
        }
        gfx_text(&gfx_font_mono, 64, 298, "Linhas 1px alternadas (tremor = interlace)", TEXT2);

        /* 5. Amostras de texto em varios tamanhos */
        char info[96];
        snprintf(info, sizeof(info), "Modo [%d]: %s", s_vpat_mode, gfx_video_mode_name(s_vpat_mode));
        gfx_text(&gfx_font_title, 64, 348, "Titulo 38px (AaBbCc 0123)", TEXT);
        gfx_text(&gfx_font_ui,    64, 404, "UI 17px: Legibilidade de menu e descricoes 0123456789", TEXT);
        gfx_text(&gfx_font_mono,  64, 444, info, ACID);
        gfx_text(&gfx_font_mono,  64, 476, "Mono 14px: 192.168.1.100 | mc0:/SYS-CONF/launcher.ini", TEXT2);

        gfx_text(&gfx_font_mono, 64, gh - 72, "[Esq/Dir] Trocar Modo   [X] Salvar   [O] Voltar", ACID);
        return;
    }

    if (s_res_test_active) {
        gfx_alpha(0x6C);
        gfx_rect(0, 0, gw, gh, 0x000000);
        gfx_alpha(0x80);

        int mw = (gw < 720) ? (gw - 40) : 640, mh = 250;
        int mx = (gw - mw) / 2, my = (gh - mh) / 2;
        gfx_rrect(mx, my, mw, mh, 12, PANEL, BG);
        gfx_rect(mx + 2, my + 2, mw - 4, 2, ACID);
        gfx_text(&gfx_font_ui, mx + 28, my + 24, "TESTE DE MAIOR RESOLUCAO POSSIVEL", ACID);

        int cur_m = s_max_res_order[s_res_test_idx];
        char mline[96];
        snprintf(mline, sizeof(mline), "Modo atual (%d/%d): %s", s_res_test_idx + 1, MAX_RES_STEPS, gfx_video_mode_name(cur_m));
        gfx_text(&gfx_font_ui, mx + 28, my + 68, mline, TEXT);

        int secs = (int)ceilf(s_res_test_timer);
        if (secs < 0) secs = 0;
        char tline[96];
        snprintf(tline, sizeof(tline), "Voce ve a imagem com nitidez? Voltando ao menor em %ds...", secs);
        gfx_text(&gfx_font_ui, mx + 28, my + 108, tline, TEXT2);

        gfx_text(&gfx_font_mono, mx + 28, my + 172, "[X] Confirmar e Salvar como Padrao", ACID);
        gfx_text(&gfx_font_mono, mx + 28, my + 202, "[O] Nao vejo / Testar proximo menor", TEXT2);
        return;
    }

    if (s_osk_open) {
        int dw = compact ? (gw - 24) : 780;
        int dh = compact ? (gh - 72) : 400;
        if (dw > 780) dw = 780;
        if (dh > 400) dh = 400;
        int dx = (gw - dw) / 2;
        int dy = compact ? 16 : (gh - dh) / 2;

        /* Escurece fundo */
        gfx_alpha(0x90);
        gfx_rect(0, 0, gw, gh, BG);

        /* Caixa principal do OSK */
        gfx_rect(dx, dy, dw, dh, PANEL);
        frame2(dx, dy, dw, dh, ACID);
        splash_hud(dx - 8, dy - 8, dw + 16, dh + 16, 24);

        /* Barra de topo */
        int top_dh = 40;
        gfx_rect(dx, dy, dw, top_dh, BG);
        gfx_rect(dx, dy + top_dh, dw, 1, ACID);

        /* Cabeçalho */
        const char *osk_titles[] = {
            "Digitar Nome de Host do Servidor SMB",
            "Digitar Usuario de Rede SMB",
            "Digitar Senha de Rede SMB",
            "Digitar Porta do Servidor Local (ex: 8080)",
            "Digitar Rota da API (ex: /catalogo.json)",
            "Digitar URL do Catalogo",
            "Digitar Nome da Pasta Compartilhada (Share)"
        };
        const char *title = (s_osk_target >= 0 && s_osk_target <= 6) ? osk_titles[s_osk_target] : "Teclado Virtual";
        gfx_icon(UI_CHIP_18, dx + 20, dy + 11, ACID);
        gfx_text(&gfx_font_title, dx + 50, dy + 8, title, TEXT);

        /* Caixa de texto de entrada */
        int ib_x = dx + 24;
        int ib_y = dy + 56;
        int ib_w = dw - 48;
        int ib_h = 40;
        gfx_rect(ib_x, ib_y, ib_w, ib_h, BG);
        frame1(ib_x, ib_y, ib_w, ib_h, ACID);

        /* Texto digitado */
        gfx_text(&gfx_font_ui, ib_x + 14, ib_y + 8, s_osk_text, TEXT);

        /* Cursor de texto */
        char prefix[64];
        strncpy(prefix, s_osk_text, s_osk_cur);
        prefix[s_osk_cur] = '\0';
        int cur_x = ib_x + 14 + gfx_text_width(&gfx_font_ui, prefix);
        gfx_rect(cur_x, ib_y + 8, 2, 24, ACID);

        /* Contador de caracteres à direita */
        char cnt_str[16];
        int max_len = 31;
        if (s_osk_target == TARGET_SMB_HOST) max_len = 47;
        else if (s_osk_target == TARGET_SMB_SHARE) max_len = 31;
        else if (s_osk_target == TARGET_STORE_PORT) max_len = 6;
        else if (s_osk_target == TARGET_STORE_API) max_len = 60;
        else if (s_osk_target == TARGET_STORE_URL) max_len = 120;
        snprintf(cnt_str, sizeof(cnt_str), "[%d/%d]", s_osk_len, max_len);
        int cw = gfx_text_width(&gfx_font_mono, cnt_str);
        gfx_text(&gfx_font_mono, ib_x + ib_w - 14 - cw, ib_y + 10, cnt_str, LABEL);

        /* Matriz de teclas (Linhas 0 a 3) */
        int gap_x = (dw < 700) ? 4 : 6;
        int gap_y = (dh < 360) ? 4 : 6;
        int key_w = (dw < 700) ? ((dw - 24 - 12 * gap_x) / 13) : 48;
        int key_h = (dh < 360) ? 30 : 36;
        int start_x = dx + (dw - (13 * key_w + 12 * gap_x)) / 2;
        int start_y = dy + (dh < 360 ? 100 : 112);

        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 13; c++) {
                int kx = start_x + c * (key_w + gap_x);
                int ky = start_y + r * (key_h + gap_y);
                int is_sel = (s_osk_row == r && s_osk_col == c);

                char ch = s_osk_shift ? s_osk_matrix_upper[r][c] : s_osk_matrix_lower[r][c];
                char ch_str[2] = { ch, '\0' };

                if (is_sel) {
                    gfx_rect(kx, ky, key_w, key_h, ACID);
                    int tw2 = gfx_text_width(&gfx_font_ui, ch_str);
                    gfx_text(&gfx_font_ui, kx + (key_w - tw2) / 2, ky + 6, ch_str, BG);
                } else {
                    gfx_rect(kx, ky, key_w, key_h, ROW);
                    frame1(kx, ky, key_w, key_h, EDGE);
                    int tw2 = gfx_text_width(&gfx_font_ui, ch_str);
                    gfx_text(&gfx_font_ui, kx + (key_w - tw2) / 2, ky + 6, ch_str, TEXT);
                }
            }
        }

        /* Linha 4: Botões de Ação Especiais */
        int btn_y = start_y + 4 * (key_h + gap_y) + 6;
        int btn_gap = (dw < 700) ? 6 : 10;
        int total_btns_w = 0;
        for (int i = 0; i < 6; i++) {
            int bw = (dw < 700) ? (s_osk_btn_w[i] * (dw - 40) / 700) : s_osk_btn_w[i];
            total_btns_w += bw;
        }
        total_btns_w += 5 * btn_gap;
        int btn_cur_x = dx + (dw - total_btns_w) / 2;

        for (int i = 0; i < 6; i++) {
            int bw = (dw < 700) ? (s_osk_btn_w[i] * (dw - 40) / 700) : s_osk_btn_w[i];
            int is_sel = (s_osk_row == 4 && s_osk_col == i);

            if (is_sel) {
                gfx_rect(btn_cur_x, btn_y, bw, 34, ACID);
                int tw2 = gfx_text_width(&gfx_font_ui, s_osk_btn_labels[i]);
                gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw2) / 2, btn_y + 5, s_osk_btn_labels[i], theme_accent_contrast_text());
            } else {
                gfx_rect(btn_cur_x, btn_y, bw, 34, ROW);
                frame1(btn_cur_x, btn_y, bw, 34, (i == 1 && s_osk_shift) ? ACID : EDGE);
                int tw2 = gfx_text_width(&gfx_font_ui, s_osk_btn_labels[i]);
                unsigned txt_col = (i == 1 && s_osk_shift) ? ACID : TEXT;
                gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw2) / 2, btn_y + 5, s_osk_btn_labels[i], txt_col);
            }

            btn_cur_x += bw + btn_gap;
        }

        /* Dicas de botões no rodapé do OSK */
    }

    /* 6. Notificação de salvamento Toast */
    if (s_toast_cnt > 0) {
        int tw = gfx_text_width(&gfx_font_ui, s_save_toast) + 40;
        int tx_pos = (gw - tw) / 2;
        int toast_y = footer_y - 42;
        gfx_rect(tx_pos, toast_y, tw, 36, PANEL);
        frame1(tx_pos, toast_y, tw, 36, ACID);
        gfx_text(&gfx_font_ui, tx_pos + 20, toast_y + 8, s_save_toast, TEXT);
    }

    /* 7. Rodapé */
    if (theme_has_footer_bar() && !s_osk_open && !s_ip_editor_open) {
        if (theme_is_sly_cooper()) {
            gfx_alpha(0x75);
            gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
            gfx_alpha(0x90);
            gfx_rect(0, footer_y, gw, 1, 0x0077FF);

            /* Golden corner wing accents */
            gfx_rect(margin, footer_y, 120, 2, 0xFFCC00);
            gfx_rect(gw - margin - 120, footer_y, 120, 2, 0xFFCC00);

            if (!compact) {
                /* Central Emblem: Golden Sly Mask Badge + "SLY COOPER — MASTER THIEF EDITION" */
                int tw_sly = gfx_text_width(&gfx_font_mono, "SLY COOPER — MASTER THIEF EDITION");
                int bx = (gw - tw_sly) / 2;
                gfx_rect(bx - 18, footer_y + 24, 10, 2, 0xFFCC00);
                gfx_rect(bx + tw_sly + 8, footer_y + 24, 10, 2, 0xFFCC00);
                gfx_text(&gfx_font_mono, bx, footer_y + 20, "SLY COOPER — MASTER THIEF EDITION", 0xFFCC00);
            }
        } else {
            gfx_alpha(0x60);
            gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
            gfx_alpha(0x80);
            gfx_rect(0, footer_y, gw, 1, EDGE);
        }
    }

    if (s_sadj_active) {
        sadj_draw();
        return;
    }

    if (s_vpat_active) {
        gfx_rect(0, 0, gw, gh, 0x0A0C10);

        /* 1. Grade 64px */
        for (int gx = 0; gx < gw; gx += 64) gfx_rect(gx, 0, 1, gh, 0x222A38);
        for (int gy = 0; gy < gh; gy += 64) gfx_rect(0, gy, gw, 1, 0x222A38);

        /* 2. Borda overscan externa (0..gw-1, 0..gh-1) + margem segura 32px */
        gfx_rect(0, 0, gw, 2, 0xFFFFFF);
        gfx_rect(0, gh - 2, gw, 2, 0xFFFFFF);
        gfx_rect(0, 0, 2, gh, 0xFFFFFF);
        gfx_rect(gw - 2, 0, 2, gh, 0xFFFFFF);
        gfx_rect(32, 32, gw - 64, 1, ACID);
        gfx_rect(32, gh - 33, gw - 64, 1, ACID);
        gfx_rect(32, 32, 1, gh - 64, ACID);
        gfx_rect(gw - 33, 32, 1, gh - 64, ACID);

        /* 3. Barras de cor SMPTE + escala de cinza */
        static const unsigned k_bars[8] = {
            0xFFFFFF, 0xFFFF00, 0x00FFFF, 0x00FF00,
            0xFF00FF, 0xFF0000, 0x0000FF, 0x000000
        };
        int bw = (gw - 128) / 8;
        for (int i = 0; i < 8; i++) {
            gfx_rect(64 + i * bw, 56, bw, 96, k_bars[i]);
        }
        for (int i = 0; i < 16; i++) {
            unsigned g = (unsigned)(i * 255 / 15);
            gfx_rect(64 + i * ((gw - 128) / 16), 156, (gw - 128) / 16, 24, (g << 16) | (g << 8) | g);
        }

        /* 4. Linhas alternadas de 1px (para verificar tremor de interlace 480i/576i) */
        for (int ly = 204; ly < 292; ly += 2) {
            gfx_rect(64, ly, 420, 1, 0xFFFFFF);
        }
        gfx_text(&gfx_font_mono, 64, 298, "Linhas 1px alternadas (tremor = interlace)", TEXT2);

        /* 5. Amostras de texto em varios tamanhos */
        char info[96];
        snprintf(info, sizeof(info), "Modo [%d]: %s", s_vpat_mode, gfx_video_mode_name(s_vpat_mode));
        gfx_text(&gfx_font_title, 64, 348, "Titulo 38px (AaBbCc 0123)", TEXT);
        gfx_text(&gfx_font_ui,    64, 404, "UI 17px: Legibilidade de menu e descricoes 0123456789", TEXT);
        gfx_text(&gfx_font_mono,  64, 444, info, ACID);
        gfx_text(&gfx_font_mono,  64, 476, "Mono 14px: 192.168.1.100 | mc0:/SYS-CONF/launcher.ini", TEXT2);

        gfx_text(&gfx_font_mono, 64, gh - 72, "[Esq/Dir] Trocar Modo   [X] Salvar   [O] Voltar", ACID);
        return;
    }

    if (s_res_test_active) {
        gfx_alpha(0x6C);
        gfx_rect(0, 0, gw, gh, 0x000000);
        gfx_alpha(0x80);

        int mw = (gw < 720) ? (gw - 40) : 640, mh = 250;
        int mx = (gw - mw) / 2, my = (gh - mh) / 2;
        gfx_rrect(mx, my, mw, mh, 12, PANEL, BG);
        gfx_rect(mx + 2, my + 2, mw - 4, 2, ACID);
        gfx_text(&gfx_font_ui, mx + 28, my + 24, "TESTE DE MAIOR RESOLUCAO POSSIVEL", ACID);

        int cur_m = s_max_res_order[s_res_test_idx];
        char mline[96];
        snprintf(mline, sizeof(mline), "Modo atual (%d/%d): %s", s_res_test_idx + 1, MAX_RES_STEPS, gfx_video_mode_name(cur_m));
        gfx_text(&gfx_font_ui, mx + 28, my + 68, mline, TEXT);

        int secs = (int)ceilf(s_res_test_timer);
        if (secs < 0) secs = 0;
        char tline[96];
        snprintf(tline, sizeof(tline), "Voce ve a imagem com nitidez? Voltando ao menor em %ds...", secs);
        gfx_text(&gfx_font_ui, mx + 28, my + 108, tline, TEXT2);

        gfx_text(&gfx_font_mono, mx + 28, my + 172, "[X] Confirmar e Salvar como Padrao", ACID);
        gfx_text(&gfx_font_mono, mx + 28, my + 202, "[O] Nao vejo / Testar proximo menor", TEXT2);
        return;
    }

    if (s_sadj_active) {
        sadj_draw();
        return;
    }

    if (s_vpat_active) {
        gfx_rect(0, 0, gw, gh, 0x0A0C10);

        /* 1. Grade 64px */
        for (int gx = 0; gx < gw; gx += 64) gfx_rect(gx, 0, 1, gh, 0x222A38);
        for (int gy = 0; gy < gh; gy += 64) gfx_rect(0, gy, gw, 1, 0x222A38);

        /* 2. Borda overscan externa (0..gw-1, 0..gh-1) + margem segura 32px */
        gfx_rect(0, 0, gw, 2, 0xFFFFFF);
        gfx_rect(0, gh - 2, gw, 2, 0xFFFFFF);
        gfx_rect(0, 0, 2, gh, 0xFFFFFF);
        gfx_rect(gw - 2, 0, 2, gh, 0xFFFFFF);
        gfx_rect(32, 32, gw - 64, 1, ACID);
        gfx_rect(32, gh - 33, gw - 64, 1, ACID);
        gfx_rect(32, 32, 1, gh - 64, ACID);
        gfx_rect(gw - 33, 32, 1, gh - 64, ACID);

        /* 3. Barras de cor SMPTE + escala de cinza */
        static const unsigned k_bars[8] = {
            0xFFFFFF, 0xFFFF00, 0x00FFFF, 0x00FF00,
            0xFF00FF, 0xFF0000, 0x0000FF, 0x000000
        };
        int bw = (gw - 128) / 8;
        for (int i = 0; i < 8; i++) {
            gfx_rect(64 + i * bw, 56, bw, 96, k_bars[i]);
        }
        for (int i = 0; i < 16; i++) {
            unsigned g = (unsigned)(i * 255 / 15);
            gfx_rect(64 + i * ((gw - 128) / 16), 156, (gw - 128) / 16, 24, (g << 16) | (g << 8) | g);
        }

        /* 4. Linhas alternadas de 1px (para verificar tremor de interlace 480i/576i) */
        for (int ly = 204; ly < 292; ly += 2) {
            gfx_rect(64, ly, 420, 1, 0xFFFFFF);
        }
        gfx_text(&gfx_font_mono, 64, 298, "Linhas 1px alternadas (tremor = interlace)", TEXT2);

        /* 5. Amostras de texto em varios tamanhos */
        char info[96];
        snprintf(info, sizeof(info), "Modo [%d]: %s", s_vpat_mode, gfx_video_mode_name(s_vpat_mode));
        gfx_text(&gfx_font_title, 64, 348, "Titulo 38px (AaBbCc 0123)", TEXT);
        gfx_text(&gfx_font_ui,    64, 404, "UI 17px: Legibilidade de menu e descricoes 0123456789", TEXT);
        gfx_text(&gfx_font_mono,  64, 444, info, ACID);
        gfx_text(&gfx_font_mono,  64, 476, "Mono 14px: 192.168.1.100 | mc0:/SYS-CONF/launcher.ini", TEXT2);

        gfx_text(&gfx_font_mono, 64, gh - 72, "[Esq/Dir] Trocar Modo   [X] Salvar   [O] Voltar", ACID);
        return;
    }

    if (s_res_test_active) {
        gfx_alpha(0x6C);
        gfx_rect(0, 0, gw, gh, 0x000000);
        gfx_alpha(0x80);

        int mw = (gw < 720) ? (gw - 40) : 640, mh = 250;
        int mx = (gw - mw) / 2, my = (gh - mh) / 2;
        gfx_rrect(mx, my, mw, mh, 12, PANEL, BG);
        gfx_rect(mx + 2, my + 2, mw - 4, 2, ACID);
        gfx_text(&gfx_font_ui, mx + 28, my + 24, "TESTE DE MAIOR RESOLUCAO POSSIVEL", ACID);

        int cur_m = s_max_res_order[s_res_test_idx];
        char mline[96];
        snprintf(mline, sizeof(mline), "Modo atual (%d/%d): %s", s_res_test_idx + 1, MAX_RES_STEPS, gfx_video_mode_name(cur_m));
        gfx_text(&gfx_font_ui, mx + 28, my + 68, mline, TEXT);

        int secs = (int)ceilf(s_res_test_timer);
        if (secs < 0) secs = 0;
        char tline[96];
        snprintf(tline, sizeof(tline), "Voce ve a imagem com nitidez? Voltando ao menor em %ds...", secs);
        gfx_text(&gfx_font_ui, mx + 28, my + 108, tline, TEXT2);

        gfx_text(&gfx_font_mono, mx + 28, my + 172, "[X] Confirmar e Salvar como Padrao", ACID);
        gfx_text(&gfx_font_mono, mx + 28, my + 202, "[O] Nao vejo / Testar proximo menor", TEXT2);
        return;
    }

    if (s_osk_open) {
        int rx = gw - margin;
        rx = hint_btn(rx, UI_CIRCLE_14, NULL, i18n("hint.cancel"));
        rx = hint_btn(rx, -1, "L2/R2", "Caps");
        rx = hint_btn(rx, UI_TRIANGLE_14, NULL, "Apagar");
        rx = hint_btn(rx, UI_SQUARE_14, NULL, "Espaco");
        rx = hint_btn(rx, -1, "START", i18n("hint.save"));
        if (gw >= 800) {
            int dpad_w = gfx_text_width(&gfx_font_mono, "D-Pad") + 16 + 10 + gfx_text_width(&gfx_font_ui, i18n("hint.navigate"));
            hint_btn(margin + dpad_w, -1, "D-Pad", i18n("hint.navigate"));
        }
        return;
    }

    if (s_ip_editor_open) {
        return;
    }

    int rx = gw - margin;
    rx = hint_btn(rx, -1, "L1/R1", i18n("hint.switch_tab"));
    rx = hint_btn(rx, UI_CIRCLE_14, NULL, i18n("hint.back"));
    if (s_active_tab != 4) {
        ConfigItem *cur_item = get_active_item(s_sel_row);
        if (cur_item && cur_item->val_count == 1) {
            if (cur_item == &s_tab1_items[8] && s_tab1_items[7].val_idx == 1) {
                hint_btn(rx, UI_CROSS_14, NULL, i18n("hint.type_name"));
            } else if (cur_item == &s_tab1_items[9]  || cur_item == &s_tab1_items[11] ||
                       cur_item == &s_tab1_items[12] || cur_item == &s_tab2_items[4]  ||
                       cur_item == &s_tab2_items[5]  || cur_item == &s_tab2_items[6]) {
                hint_btn(rx, UI_CROSS_14, NULL, i18n("hint.type_text"));
            } else {
                hint_btn(rx, UI_CROSS_14, NULL, i18n("hint.edit_octets"));
            }
        } else {
            hint_btn(rx, UI_CROSS_14, NULL, i18n("hint.change"));
        }
        if (gw >= 800) {
            int dpad_w = gfx_text_width(&gfx_font_mono, "D-Pad") + 16 + 10 + gfx_text_width(&gfx_font_ui, i18n("hint.navigate"));
            hint_btn(margin + dpad_w, -1, "D-Pad", i18n("hint.navigate"));
        }
    }
}
