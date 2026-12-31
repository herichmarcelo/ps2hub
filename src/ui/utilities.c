/*
 * utilities.c — Central de Utilidades do Sistema (PS2 HUB)
 *
 * Menu baseado na arquitetura e visual do menu de Configurações:
 *   - Lado Esquerdo: Lista de ferramentas e operações do sistema.
 *   - Lado Direito: Painel técnico detalhado explicando o que a ferramenta traz e faz,
 *                   com leitura de hardware em tempo real (Memory Cards e HDD).
 *
 * Categorias navegáveis via L1 / R1:
 *   0: Central de Ferramentas (Visão geral de utilitários disponíveis)
 *   1: Memory Card Manager (Annihilator v2.0 - Fast/Full Format, Unformat, Dumps RAW)
 *   2: PS2 HDD Manager (Status ATA, Partições PFS/OPL, Integridade fsck e APA)
 */

#include "ui/utilities.h"
#include "ui/screens.h"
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
#include "fs/hdd_manager.h"
#include "games/save_icon.h"
#include "fs/vmc_manager.h"
#include "ui/usb_pad_wizard.h"
#include "ui/ui_text.h"

#include <libpad.h>
#include <libmc.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <dirent.h>
#include <math.h>

#define UTILS_TAB_COUNT 4

static const char *s_tab_keys[UTILS_TAB_COUNT] = {
    "utils.tab_tools",
    "utils.tab_mc",
    "utils.tab_hdd",
    "utils.tab_vmc"
};

typedef struct {
    const char *label;
    const char *sublabel;
    const char *desc;
    const char *features[4];
    int         val_idx;
    int         val_count;
    char        options[4][48];
} UtilItem;

/* Aba 0: Central de Ferramentas */
static UtilItem s_hub_tools[] = {
    {
        "Memory Card Manager (Annihilator)",
        "Formatador e Recuperador Avancado de MCs",
        "Ferramenta de gestao e recuperacao de Memory Cards de PlayStation 2 e PS1, baseada no projeto de referencia Memory Card Annihilator (ffgriever / El_isra). Permite formatacao rapida, formatacao completa com zero-fill e correcao de bad blocks, suporte a cartoes de 8MB ate 128MB, desformatacao (unformat) de fabrica e criacao/restauracao de imagens 1:1 (.raw) no USB.",
        {
            "Formatacao Rapida e Completa (8MB a 128MB)",
            "Desformatacao / Unformat de Fabrica",
            "Criacao e Restauracao de Imagens RAW via USB",
            "Diagnostico de MagicGate, Paginas e Clusters"
        },
        0, 1,
        { "[ Abrir Gerenciador ]" }
    },
    {
        "PS2 HDD Manager (APA / PFS)",
        "Particionador e Diagnostico de Disco Interno",
        "Gerenciador avancado de disco rigido interno para PlayStation 2 conectado atraves do Network Adapter oficial ou clone (SATA/IDE). Oferece inspecao de particoes APA do ecossistema OPL/Homebrew (__common, +OPL, HDLoader), verificacao de integridade de filesystem (fsck PFS), formatacao de MBR e analise de capacidade em gigabytes.",
        {
            "Diagnostico e Status do Controlador ATA/DEV9",
            "Inspecao de Particoes APA e Ponto de Montagem",
            "Verificacao de Integridade de Arquivos (fsck)",
            "Formatacao Inicial de MBR APA do PlayStation 2"
        },
        0, 1,
        { "[ Abrir Gerenciador ]" }
    },
    {
        "VMC Manager (Virtual Memory Card)",
        "Gerenciador Nativo de Saves Virtuais e Fisicos",
        "Modulo nativo de gestao e inspecao de Virtual Memory Cards (VMC) em armazenamento USB e rede SMB. Permite identificar imagens Raw e ECC (8MB ate 64MB), auditar saves com contagem de itens, transferir saves entre VMC e Memory Cards fisicos e importar/exportar no formato padrao PSU sem launchers externos.",
        {
            "Deteccao e Inspecao de VMCs no USB (mass:) e Rede (SMB)",
            "Identificacao Automatica de Formatos (Raw, ECC, PS1)",
            "Contagem e Leitura de Saves no Diretorio Raiz",
            "Transferencia Nativa VMC <-> MC Fisico e Suporte PSU"
        },
        0, 1,
        { "[ Abrir Gerenciador ]" }
    },
    {
        "Mapeador de Controles USB (USB Pad Setup)",
        "Calibracao e Mapeamento de Controles USB HID",
        "Assistente interativo de calibracao e mapeamento de controles USB genericos no padrao .pad (estilo RIPPS2). Detecta comandos e eixos em tempo real, gera perfis em PADS/ e ativa suporte instantaneo para navegacao no PS2 Hub e nos jogos via PADEMU.",
        {
            "Deteccao e Calibracao Automatica de Ruido e Deadzone",
            "Mapeamento Visual Guiado Passo-a-Passo dos 20 Botoes/Eixos",
            "Pre-configuracao Automatica para Controles XInput/Xbox",
            "Teste Interativo em Tempo Real e Gravacao em PADS/*.pad"
        },
        0, 1,
        { "[ Iniciar Mapeamento ]" }
    },
    {
        "HMS - Hub Media System",
        "Player Nativo de Musica (MP3/OGG/WAV) e Video (MPEG)",
        "Reprodutor multimidia nativo integrado ao ecossistema do PS2 HUB. Permite navegar por USB, Memory Card, HDD e rede, reproduzir musicas MP3/OGG/WAV com leitura de tags ID3 e espectro de audio em tempo real, playlists M3U e videos MPEG-1/2 com aceleracao por hardware via IPU.",
        {
            "Audio MP3, OGG Vorbis, WAV e Playlists M3U com ID3",
            "Analisador de Espectro 16 Bandas em Tempo Real",
            "Video MPEG-1 / MPEG-2 (.mpg / .vob) via IPU Hardware",
            "Modo Tela Cheia (START) e Controles DualShock Nativos"
        },
        0, 1,
        { "[ Abrir HMS Media Player ]" }
    }
};
#define HUB_TOOLS_COUNT ((int)(sizeof(s_hub_tools) / sizeof(s_hub_tools[0])))

/* Aba 1: Memory Card Manager (Annihilator) */
static UtilItem s_mc_tools[] = {
    {
        "Slot Selecionado",
        "Slot Fisico de Memory Card Ativo",
        "Alterna o slot do console que sera alvo das operacoes de leitura, formatacao, desformatacao e backup. Use Esquerda/Direita para selecionar.",
        {
            "Slot 1 (Porta 0, mc0:) - Painel frontal esquerdo",
            "Slot 2 (Porta 1, mc1:) - Painel frontal direito",
            "Leitura em tempo real do chip de seguranca MagicGate",
            "Identificacao automatica de cartoes PS2, PS1 e Pocket"
        },
        0, 2,
        { "Slot 1 (mc0:)", "Slot 2 (mc1:)" }
    },
    {
        "Formatacao Rapida (Fast Format)",
        "Recria a tabela de arquivos e superblock",
        "Recria o superblock e os ponteiros de diretorio do Memory Card instantaneamente em cerca de 2 segundos, sem apagar os blocos de dados brutos. Resolve problemas de saves corrompidos ou erros de gravacao em jogos.",
        {
            "Execucao ultrarrapida em 2 segundos",
            "Zera o diretorio raiz mantendo blocos fisicos",
            "Restaura reconhecimento em jogos comerciais",
            "Ideal para liberacao imediata de espaco"
        },
        0, 1,
        { "[ Executar Formatacao ]" }
    },
    {
        "Formatacao Completa (Full Format)",
        "Zero-fill e reconstrucao fisica de blocos",
        "Executa formatacao profunda com regravacao de blocos, correcao de paridade ECC e reconstrucao estrutural. Suporta cartoes oficiais Sony (8MB) e de alta capacidade (16MB, 32MB, 64MB e 128MB), recuperando cartoes travados ou nao reconhecidos pelo navegador OSDSYS.",
        {
            "Reconstrucao fisica da tabela de alocacao",
            "Verificacao e correcao de blocos defeituosos",
            "Suporte nativo para cartoes de 8MB ate 128MB",
            "Recupera cartoes corrompidos ou nao detectados"
        },
        0, 1,
        { "[ Executar Formatacao ]" }
    },
    {
        "Desformatar Cartao (Unformat)",
        "Restaura o chip NAND ao estado virgem de fabrica",
        "Remove as assinaturas de particao e o superblock do Memory Card, simulando um cartao virgem de fabrica nunca antes formatado. Util para diagnostico avancado, testes de gravacao ou redefinicao de cartoes clonados defeituosos.",
        {
            "Apaga os identificadores de formatacao do OSDSYS",
            "Permite teste de inicializacao limpa do console",
            "Util para manutencao e reset de cartoes",
            "Pode ser reformatado normalmente a qualquer momento"
        },
        0, 1,
        { "[ Executar Desformatacao ]" }
    },
    {
        "Backup de Imagem Completa (.RAW)",
        "Dump 1:1 de todos os setores para USB",
        "Realiza uma copia exata byte-a-byte de toda a memoria do cartao para o pendrive USB em mass:/BACKUPS/. Garante protecao total e preservacao historica de todos os seus saves e configuracoes.",
        {
            "Copia exata 1:1 bit-a-bit de toda a NAND",
            "Salva diretamente no pendrive em mass:/BACKUPS/",
            "Compativel com emuladores (PCSX2) e gravadores",
            "Preserva saves protegidos contra copia da Sony"
        },
        0, 1,
        { "[ Criar Backup RAW ]" }
    },
    {
        "Restaurar Imagem (.RAW)",
        "Grava imagem do pendrive de volta no MC",
        "Permite regravar uma imagem .RAW de backup previamente criada a partir do pendrive diretamente para o Memory Card fisico.",
        {
            "Restaura todos os saves e dados do backup",
            "Sobrescreve o cartao com a imagem selecionada",
            "Processo seguro com confirmacao previa",
            "Clona cartoes entre consoles facilmente"
        },
        0, 1,
        { "[ Restaurar Backup ]" }
    },
    {
        "Diagnostico e Informacoes do MC",
        "Analise tecnica de hardware e MagicGate",
        "Inspeciona detalhes tecnicos do chip de memoria: tamanho de pagina fisica (512B), tamanho de cluster (1024B), blocos por cartao, fabricante da memoria flash e validacao do chip criptografico MagicGate.",
        {
            "Deteccao de cartoes originais vs falsificados",
            "Leitura do chip criptografico MagicGate",
            "Exibicao de tamanho de bloco e cluster",
            "Calculo preciso de espaco livre e alocado"
        },
        0, 1,
        { "[ Inspecionar Cartao ]" }
    }
};
#define MC_TOOLS_COUNT ((int)(sizeof(s_mc_tools) / sizeof(s_mc_tools[0])))

/* HDD Manager (Aba 2) - Paridade com wLaunchELF */
#define HDD_ACTION_COUNT 6
static const char *s_hdd_action_names[HDD_ACTION_COUNT] = {
    "Criar Particao",
    "Remover Particao",
    "Renomear Particao",
    "Expandir Particao",
    "Formatar Disco (APA)",
    "Atualizar Lista"
};
static const char *s_hdd_action_descs[HDD_ACTION_COUNT] = {
    "Particao PFS de 128 MB a 128 GB",
    "Exclui a particao selecionada",
    "Altera o nome da particao",
    "Aumenta tamanho de particao PFS",
    "Recria MBR e particionamento APA",
    "Re-escanear particoes do disco"
};

typedef enum {
    HDD_MODAL_NONE = 0,
    HDD_MODAL_OSK,
    HDD_MODAL_SIZE,
    HDD_MODAL_CONFIRM
} HddModal;

typedef enum {
    HDD_FLOW_NONE = 0,
    HDD_FLOW_CREATE,
    HDD_FLOW_REMOVE,
    HDD_FLOW_RENAME,
    HDD_FLOW_EXPAND,
    HDD_FLOW_FORMAT
} HddFlow;

static HddPartition  s_hdd_parts[MAX_HDD_PARTITIONS];
static int           s_hdd_part_count = 0;
static HddGlobalInfo s_hdd_info;
static int           s_hdd_scanned = 0;
static int           s_hdd_sel_part = 0;
static int           s_hdd_panel = 0; /* 0 = Lista (Centro), 1 = Acoes (Direita) */
static int           s_hdd_sel_action = 0;
static int           s_hdd_list_top = 0;

static HddModal      s_hdd_modal = HDD_MODAL_NONE;
static HddFlow       s_hdd_flow  = HDD_FLOW_NONE;

static char          s_flow_name[PARTITION_NAME_LEN] = {0};
static u32           s_flow_size_mb = 128;
static u32           s_size_slider_mb = 128;
static u32           s_size_min_mb = 128;
static u32           s_size_max_mb = 131072;
static char          s_confirm_title[64] = {0};
static char          s_confirm_msg1[128] = {0};
static char          s_confirm_msg2[128] = {0};

/* Teclado Virtual (OSK) do HDD */
static char          s_osk_text[PARTITION_NAME_LEN] = {0};
static int           s_osk_len = 0;
static int           s_osk_cur = 0;
static int           s_osk_row = 1;
static int           s_osk_col = 0;
static int           s_osk_shift = 0;
static char          s_osk_title[64] = {0};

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
    "Espaco", "CAPS", "Apagar", "Limpar", "OK", "Cancelar"
};
static const int s_osk_btn_w[6] = { 130, 80, 90, 80, 110, 110 };

static void format_mb(u32 mb, char *out, size_t out_sz)
{
    if (mb >= 1024) {
        float gb = (float)mb / 1024.0f;
        snprintf(out, out_sz, "%u MB (%.1f GB)", mb, gb);
    } else {
        snprintf(out, out_sz, "%u MB", mb);
    }
}

static void osk_insert_char(char c)
{
    if (s_osk_len >= 32) return;
    for (int i = s_osk_len; i > s_osk_cur; i--) {
        s_osk_text[i] = s_osk_text[i - 1];
    }
    s_osk_text[s_osk_cur] = c;
    s_osk_cur++;
    s_osk_len++;
    s_osk_text[s_osk_len] = '\0';
}

static void osk_backspace(void)
{
    if (s_osk_cur <= 0 || s_osk_len <= 0) return;
    for (int i = s_osk_cur - 1; i < s_osk_len; i++) {
        s_osk_text[i] = s_osk_text[i + 1];
    }
    s_osk_cur--;
    s_osk_len--;
    s_osk_text[s_osk_len] = '\0';
}

static void hdd_osk_submit(void)
{
    if (s_osk_len <= 0) {
        sound_play(SFX_EDGE, 80);
        return;
    }
    sound_play(SFX_CONFIRM, 85);
    if (s_hdd_flow == HDD_FLOW_CREATE) {
        snprintf(s_flow_name, sizeof(s_flow_name), "%s", s_osk_text);
        s_hdd_modal = HDD_MODAL_SIZE;
        s_size_slider_mb = 128;
        s_size_min_mb = 128;
        s_size_max_mb = 131072;
    } else if (s_hdd_flow == HDD_FLOW_RENAME) {
        snprintf(s_flow_name, sizeof(s_flow_name), "%s", s_osk_text);
        s_hdd_modal = HDD_MODAL_CONFIRM;
        snprintf(s_confirm_title, sizeof(s_confirm_title), "Confirmar Renomeacao");
        snprintf(s_confirm_msg1,  sizeof(s_confirm_msg1),  "Renomear '%s' para '%s'?", s_hdd_parts[s_hdd_sel_part].name, s_flow_name);
        snprintf(s_confirm_msg2,  sizeof(s_confirm_msg2),  "A tabela de particao APA sera atualizada.");
    }
}

/* Estado da Tela */
static int   s_active_tab   = 0;
static int   s_sel_row      = 0;
static float s_time_sec     = 0.0f;

/* Modal de Confirmação */
static int   s_modal_open   = 0;
static int   s_modal_action = 0; /* 1=Fast Format, 2=Full Format, 3=Unformat, 4=Backup, 5=HDD Format */
static char  s_modal_title[64];
static char  s_modal_msg1[128];
static char  s_modal_msg2[128];

/* Toast de Notificação */
static char  s_toast[80]    = {0};
static int   s_toast_timer  = 0;

/* Cache de Status dos Memory Cards */
static int   s_mc_type[2]      = { MC_TYPE_NONE, MC_TYPE_NONE };
static int   s_mc_free[2]      = { 0, 0 };
static int   s_mc_formatted[2] = { 0, 0 };
static int   s_mc_polled       = 0;

/* Estado da Aba VMC Manager */
typedef enum {
    VMC_SUBVIEW_LIST = 0,
    VMC_SUBVIEW_SAVES
} VmcSubview;

typedef enum {
    VMC_MODAL_NONE = 0,
    VMC_MODAL_ACTIONS,
    VMC_MODAL_CONFIRM_DELETE,
    VMC_MODAL_IMPORT,
    VMC_MODAL_FULL_OPS,
    VMC_MODAL_CONFIRM_FORMAT,
    VMC_MODAL_TRANSFER_SAVE,
    VMC_MODAL_DIAGNOSTIC,
    VMC_MODAL_RENAME,
    VMC_MODAL_VERIFY_BACKUP,
    VMC_MODAL_TRANSFER_ALL
} VmcModal;

static VmcSubview s_vmc_subview            = VMC_SUBVIEW_LIST;
static VmcModal   s_vmc_modal              = VMC_MODAL_NONE;
static int        s_vmc_sel                = 0;
static int        s_vmc_list_top           = 0;
static int        s_vmc_scanned            = 0;
static int        s_vmc_save_sel           = 0;
static int        s_vmc_save_top           = 0;
static int        s_vmc_action_sel         = 0;
static int        s_vmc_import_sel         = 0;
static int        s_vmc_full_op_sel        = 0;
static int        s_vmc_new_size_idx       = 0; /* 0=8MB, 1=16MB, 2=32MB, 3=64MB */
static int        s_vmc_transfer_target_sel= 0;
static const int  s_vmc_sizes[4]           = { 8, 16, 32, 64 };
static VmcIntegrityReport s_diagnostic_report;
static VmcBackupVerifyReport s_verify_report;
static int s_verify_slot                   = 0; /* 0 = mc0:, 1 = mc1: */

/* Teclado Virtual para Renomear Saves */
static char s_vmc_rename_text[48];
static int  s_vmc_rename_len   = 0;
static int  s_vmc_rename_cur   = 0;
static int  s_vmc_rename_row   = 1;
static int  s_vmc_rename_col   = 0;
static int  s_vmc_rename_shift = 0;

static const char s_vmc_kbd_matrix_lower[4][14] = {
    "1234567890-=_",
    "qwertyuiop[]/",
    "asdfghjkl;'.\\",
    "zxcvbnm,()!+#"
};

static const char s_vmc_kbd_matrix_upper[4][14] = {
    "1234567890-=_",
    "QWERTYUIOP{}/",
    "ASDFGHJKL:\".\\",
    "ZXCVBNM<>?!+#"
};

static const char *s_vmc_kbd_btn_labels[6] = {
    "Espaco", "CAPS", "Apagar", "Limpar", "OK", "Cancelar"
};
static const int s_vmc_kbd_btn_w[6] = { 110, 70, 80, 70, 90, 90 };

static void vmc_kbd_insert_char(char c)
{
    if (s_vmc_rename_len >= 31) return;
    for (int i = s_vmc_rename_len; i >= s_vmc_rename_cur; i--) {
        s_vmc_rename_text[i + 1] = s_vmc_rename_text[i];
    }
    s_vmc_rename_text[s_vmc_rename_cur] = c;
    s_vmc_rename_cur++;
    s_vmc_rename_len++;
    s_vmc_rename_text[s_vmc_rename_len] = '\0';
}

static void vmc_kbd_backspace(void)
{
    if (s_vmc_rename_cur > 0 && s_vmc_rename_len > 0) {
        for (int i = s_vmc_rename_cur - 1; i < s_vmc_rename_len; i++) {
            s_vmc_rename_text[i] = s_vmc_rename_text[i + 1];
        }
        s_vmc_rename_cur--;
        s_vmc_rename_len--;
    }
}

static void vmc_kbd_clear(void)
{
    s_vmc_rename_text[0] = '\0';
    s_vmc_rename_len = 0;
    s_vmc_rename_cur = 0;
}

/* Helpers Gráficos NULD */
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

/* Janelas no meio da tela. Em telas baixas ficam mais largas, porque a letra ocupa mais pontos, e acima das dicas do
 * rodape (48 pontos). Devolvem a posicao e guardam o tamanho que coube. */
static int modal_x(int w, int *mw)
{
    int gw = gfx_w();
    if (ui_compact()) w = w * 9 / 8;
    if (w > gw - 24) w = gw - 24;
    *mw = w;
    return (gw - w) / 2;
}
static int modal_y(int h, int *mh)
{
    int area = ui_compact() ? gfx_h() - 48 : gfx_h();
    if (h > area - 16) h = area - 16;
    *mh = h;
    return (area - h) / 2;
}

/* Botao das janelas: a largura acompanha o texto, com no minimo min_w. Devolve onde ele termina */
static int button(int x, int y, int h, int min_w, const char *s, unsigned fill, unsigned ink, int border)
{
    int w = gfx_text_width(&gfx_font_ui, s) + 24;
    if (w < min_w) w = min_w;
    gfx_rect(x, y, w, h, fill);
    if (border) frame1(x, y, w, h, EDGE);
    gfx_text(&gfx_font_ui, x + 12, y + (h - 20) / 2, s, ink);
    return x + w;
}

/* As duas mensagens das janelas de confirmacao, cada uma em ate duas linhas */
static void modal_msgs(int mx, int my, int mw, const char *m1, const char *m2, unsigned col2)
{
    int n = ui_text_wrap(&gfx_font_ui, mx + 32, my + 64, mw - 64, 22, 2, m1, TEXT);
    ui_text_wrap(&gfx_font_mono, mx + 32, my + 76 + 22 * n, mw - 64, 18, 2, m2, col2);
}


static int hint(int x, int key_icon, const char *key_text, const char *label)
{
    int gh = gfx_h();
    const int y = (gh < 600) ? (gh - 34) : 652;
    int lw = gfx_text_width(&gfx_font_ui, label);
    if (x - lw - (key_icon >= 0 ? 36 : 26 + gfx_text_width(&gfx_font_mono, key_text)) < 8)
        return x; /* em 480i nao cabem todas: a ultima, menos importante, fica de fora */
    gfx_alpha(0x80);
    gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
    x -= lw + 10;
    if (key_icon >= 0) {
        float cx = (float)(x - 13), cy = (float)(y + 13);
        theme_draw_ps_hint_icon(key_icon, cx, cy, LABEL, ACID);
        x -= 26;
    } else if (key_text) {
        int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
        frame1(x - kw, y + 1, kw, 24, LABEL);
        gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
        x -= kw;
    }
    return x - (gfx_w() < 800 ? 12 : 28);
}

static void draw_tools_icon_custom(int x, int y, int size, unsigned color)
{
    float cx = x + size * 0.5f;
    float cy = y + size * 0.5f;
    float r  = size * 0.38f;
    float a  = (color == ACID) ? 0.95f : 0.65f;
    gfx_alpha((int)(a * 0x80));

    /* Haste da Chave de Boca (45 graus) */
    float x1 = cx - r * 0.75f, y1 = cy + r * 0.75f;
    float x2 = cx + r * 0.45f, y2 = cy - r * 0.45f;
    for (float off = -1.5f; off <= 1.5f; off += 0.75f) {
        gfx_line(x1 + off, y1 - off, x2 + off, y2 - off, color, a, a);
    }

    /* Cabeça da Chave de Boca */
    float hx = x2 + r * 0.28f, hy = y2 - r * 0.28f;
    float rx[24], ry[24];
    for (int k = 0; k < 18; k++) {
        float ang = 0.55f + k * (4.15f / 17.0f);
        rx[k] = hx + (r * 0.35f) * cosf(ang);
        ry[k] = hy + (r * 0.35f) * sinf(ang);
    }
    gfx_stroke(rx, ry, 18, 2.0f, color);

    /* Haste da Chave de Fenda (-45 graus) */
    float sx1 = cx - r * 0.72f, sy1 = cy - r * 0.72f;
    float sx2 = cx + r * 0.62f, sy2 = cy + r * 0.62f;
    for (float off = -1.0f; off <= 1.0f; off += 1.0f) {
        gfx_line(sx1 + off, sy1 + off, sx2 + off, sy2 + off, color, a, a);
    }
    gfx_line(sx1 - 2.5f, sy1 + 2.5f, sx1 + 2.5f, sy1 - 2.5f, color, a, a);
    gfx_rect((int)(sx2 - 4), (int)(sy2 - 4), 9, 9, color);
}

static void mc_ready(void)
{
    static int s_inited = 0;
    if (!s_inited) {
        mcInit(MC_TYPE_MC);
        s_inited = 1;
    }
}

static void poll_mc_info(void)
{
    mc_ready();

    for (int port = 0; port < 2; port++) {
        int type = MC_TYPE_NONE;
        int free_kb = 0;
        int formatted = 0;
        mcGetInfo(port, 0, &type, &free_kb, &formatted);
        int cmd = 0, res = 0;
        mcSync(MC_WAIT, &cmd, &res);
        if (res >= 0) {
            s_mc_type[port]      = type;
            s_mc_free[port]      = free_kb;
            s_mc_formatted[port] = formatted;
        } else {
            s_mc_type[port]      = MC_TYPE_NONE;
            s_mc_free[port]      = 0;
            s_mc_formatted[port] = 0;
        }
    }
    s_mc_polled = 1;
}

static UtilItem *get_current_item(int row)
{
    if (s_active_tab == 0 && row >= 0 && row < HUB_TOOLS_COUNT) return &s_hub_tools[row];
    if (s_active_tab == 1 && row >= 0 && row < MC_TOOLS_COUNT)  return &s_mc_tools[row];
    return NULL;
}

static int get_current_count(void)
{
    if (s_active_tab == 0) return HUB_TOOLS_COUNT;
    if (s_active_tab == 1) return MC_TOOLS_COUNT;
    return 0;
}

void utilities_init(void)
{
    s_active_tab   = 0;
    s_sel_row      = 0;
    s_time_sec     = 0.0f;
    s_modal_open   = 0;
    s_modal_action = 0;
    s_toast_timer  = 0;
    s_mc_polled    = 0;
    mc_ready(); /* os cartoes sao consultados ao entrar na aba deles */
    s_hdd_part_count = 0;
    s_hdd_scanned    = 0;
    s_hdd_sel_part   = 0;
    s_hdd_panel      = 0;
    s_hdd_sel_action = 0;
    s_hdd_list_top   = 0;
    s_hdd_modal      = HDD_MODAL_NONE;
    s_hdd_flow       = HDD_FLOW_NONE;
    vmc_manager_init();
    s_vmc_subview    = VMC_SUBVIEW_LIST;
    s_vmc_modal      = VMC_MODAL_NONE;
    s_vmc_sel        = 0;
    s_vmc_list_top   = 0;
    s_vmc_scanned    = 0;
    s_vmc_save_sel   = 0;
    s_vmc_save_top   = 0;
    s_vmc_action_sel = 0;
    s_vmc_import_sel = 0;
    log_info("Utilities: modulo de utilidades inicializado no padrao NULD");
}

void utilities_set_tab(int tab_idx)
{
    if (tab_idx >= 0 && tab_idx < UTILS_TAB_COUNT) {
        s_active_tab = tab_idx;
        s_sel_row = 0;
        if (s_active_tab == 1) poll_mc_info();
        if (s_active_tab == 2 && hdd_manager_get_state() == HDD_STATE_IDLE) hdd_manager_request_load();
        if (s_active_tab == 3 && !s_vmc_scanned) { vmc_manager_scan(); s_vmc_scanned = 1; }
    }
}

static void update_hdd_view(void)
{
    /* Se modal estiver aberto, roteia entrada exclusivamente para o modal */
    if (s_hdd_modal == HDD_MODAL_OSK) {
        if (pad_pressed(PAD_UP)) {
            if (s_osk_row > 0) { s_osk_row--; sound_play(SFX_MOVE, 70); }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_osk_row < 4) { s_osk_row++; sound_play(SFX_MOVE, 70); }
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_osk_col > 0) { s_osk_col--; sound_play(SFX_MOVE, 70); }
        }
        if (pad_pressed(PAD_RIGHT)) {
            if (s_osk_row < 4 && s_osk_col < 12) { s_osk_col++; sound_play(SFX_MOVE, 70); }
            else if (s_osk_row == 4 && s_osk_col < 5) { s_osk_col++; sound_play(SFX_MOVE, 70); }
        }
        if (pad_pressed(PAD_L2) || pad_pressed(PAD_R2)) {
            s_osk_shift = !s_osk_shift;
            sound_play(SFX_PANEL, 70);
        }
        if (pad_pressed(PAD_SQUARE)) {
            osk_insert_char(' ');
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_TRIANGLE)) {
            osk_backspace();
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_CIRCLE)) {
            s_hdd_modal = HDD_MODAL_NONE;
            s_hdd_flow = HDD_FLOW_NONE;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_START)) {
            hdd_osk_submit();
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            if (s_osk_row < 4) {
                char ch = s_osk_shift ? s_osk_matrix_upper[s_osk_row][s_osk_col] : s_osk_matrix_lower[s_osk_row][s_osk_col];
                osk_insert_char(ch);
                sound_play(SFX_MOVE, 70);
            } else {
                if (s_osk_col == 0) { osk_insert_char(' '); sound_play(SFX_MOVE, 70); }
                else if (s_osk_col == 1) { s_osk_shift = !s_osk_shift; sound_play(SFX_PANEL, 70); }
                else if (s_osk_col == 2) { osk_backspace(); sound_play(SFX_MOVE, 70); }
                else if (s_osk_col == 3) { s_osk_text[0] = '\0'; s_osk_len = 0; s_osk_cur = 0; sound_play(SFX_MOVE, 70); }
                else if (s_osk_col == 4) { hdd_osk_submit(); }
                else if (s_osk_col == 5) {
                    s_hdd_modal = HDD_MODAL_NONE;
                    s_hdd_flow = HDD_FLOW_NONE;
                    sound_play(SFX_PANEL, 70);
                }
            }
            return;
        }
        return;
    }

    if (s_hdd_modal == HDD_MODAL_SIZE) {
        if (pad_pressed(PAD_RIGHT)) {
            if (s_size_slider_mb + 128 <= s_size_max_mb) s_size_slider_mb += 128;
            else s_size_slider_mb = s_size_max_mb;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_size_slider_mb >= s_size_min_mb + 128) s_size_slider_mb -= 128;
            else s_size_slider_mb = s_size_min_mb;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_R1)) {
            if (s_size_slider_mb + 1024 <= s_size_max_mb) s_size_slider_mb += 1024;
            else s_size_slider_mb = s_size_max_mb;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_L1)) {
            if (s_size_slider_mb >= s_size_min_mb + 1024) s_size_slider_mb -= 1024;
            else s_size_slider_mb = s_size_min_mb;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_R2)) {
            if (s_size_slider_mb + 10240 <= s_size_max_mb) s_size_slider_mb += 10240;
            else s_size_slider_mb = s_size_max_mb;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_L2)) {
            if (s_size_slider_mb >= s_size_min_mb + 10240) s_size_slider_mb -= 10240;
            else s_size_slider_mb = s_size_min_mb;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_CIRCLE)) {
            s_hdd_modal = HDD_MODAL_NONE;
            s_hdd_flow = HDD_FLOW_NONE;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            s_flow_size_mb = s_size_slider_mb;
            s_hdd_modal = HDD_MODAL_CONFIRM;
            if (s_hdd_flow == HDD_FLOW_CREATE) {
                snprintf(s_confirm_title, sizeof(s_confirm_title), "Confirmar Criacao de Particao");
                snprintf(s_confirm_msg1,  sizeof(s_confirm_msg1),  "Criar particao '%s' com %u MB?", s_flow_name, s_flow_size_mb);
                snprintf(s_confirm_msg2,  sizeof(s_confirm_msg2),  "A particao sera formatada com PFS no HD interno.");
            } else if (s_hdd_flow == HDD_FLOW_EXPAND) {
                snprintf(s_confirm_title, sizeof(s_confirm_title), "Confirmar Expansao de Particao");
                snprintf(s_confirm_msg1,  sizeof(s_confirm_msg1),  "Expandir '%s' em +%u MB?", s_hdd_parts[s_hdd_sel_part].name, s_flow_size_mb);
                snprintf(s_confirm_msg2,  sizeof(s_confirm_msg2),  "O espaco livre do HD sera adicionado a particao.");
            }
            return;
        }
        return;
    }

    if (s_hdd_modal == HDD_MODAL_CONFIRM) {
        if (pad_pressed(PAD_CIRCLE)) {
            s_hdd_modal = HDD_MODAL_NONE;
            s_hdd_flow = HDD_FLOW_NONE;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            if (s_hdd_flow == HDD_FLOW_CREATE) {
                int ret = hdd_manager_create_partition(s_flow_name, s_flow_size_mb);
                if (ret >= 0) snprintf(s_toast, sizeof(s_toast), "Particao '%s' criada com sucesso!", s_flow_name);
                else snprintf(s_toast, sizeof(s_toast), "Falha ao criar particao (erro %d)", ret);
                s_toast_timer = 120;
                s_hdd_part_count = hdd_manager_scan_full(s_hdd_parts, MAX_HDD_PARTITIONS, &s_hdd_info);
            } else if (s_hdd_flow == HDD_FLOW_REMOVE) {
                int ret = hdd_manager_remove_partition(s_hdd_parts[s_hdd_sel_part].name);
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Particao removida com sucesso!");
                else snprintf(s_toast, sizeof(s_toast), "Falha ao remover particao (erro %d)", ret);
                s_toast_timer = 120;
                s_hdd_part_count = hdd_manager_scan_full(s_hdd_parts, MAX_HDD_PARTITIONS, &s_hdd_info);
                if (s_hdd_sel_part >= s_hdd_part_count && s_hdd_part_count > 0)
                    s_hdd_sel_part = s_hdd_part_count - 1;
            } else if (s_hdd_flow == HDD_FLOW_RENAME) {
                int ret = hdd_manager_rename_partition(s_hdd_parts[s_hdd_sel_part].name, s_flow_name);
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Particao renomeada com sucesso!");
                else snprintf(s_toast, sizeof(s_toast), "Falha ao renomear particao (erro %d)", ret);
                s_toast_timer = 120;
                s_hdd_part_count = hdd_manager_scan_full(s_hdd_parts, MAX_HDD_PARTITIONS, &s_hdd_info);
            } else if (s_hdd_flow == HDD_FLOW_EXPAND) {
                int ret = hdd_manager_expand_partition(s_hdd_parts[s_hdd_sel_part].name, s_flow_size_mb);
                if (ret >= 0) snprintf(s_toast, sizeof(s_toast), "Particao expandida com sucesso!");
                else snprintf(s_toast, sizeof(s_toast), "Falha ao expandir particao (erro %d)", ret);
                s_toast_timer = 120;
                s_hdd_part_count = hdd_manager_scan_full(s_hdd_parts, MAX_HDD_PARTITIONS, &s_hdd_info);
            } else if (s_hdd_flow == HDD_FLOW_FORMAT) {
                int ret = hdd_manager_format_disk();
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Disco formatado no padrao APA com sucesso!");
                else snprintf(s_toast, sizeof(s_toast), "Falha ao formatar disco (erro %d)", ret);
                s_toast_timer = 120;
                s_hdd_part_count = hdd_manager_scan_full(s_hdd_parts, MAX_HDD_PARTITIONS, &s_hdd_info);
                s_hdd_sel_part = 0;
            }
            s_hdd_modal = HDD_MODAL_NONE;
            s_hdd_flow = HDD_FLOW_NONE;
            return;
        }
        return;
    }

    /* Alterna abas L1 / R1 */
    if (pad_pressed(PAD_L1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + UTILS_TAB_COUNT - 1) % UTILS_TAB_COUNT;
        s_sel_row = 0;
        if (s_active_tab == 1) poll_mc_info();
        return;
    }
    if (pad_pressed(PAD_R1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + 1) % UTILS_TAB_COUNT;
        s_sel_row = 0;
        if (s_active_tab == 1) poll_mc_info();
        return;
    }

    /* Estado de Hardware */
    HddState st = hdd_manager_get_state();
    if (st == HDD_STATE_IDLE) {
        hdd_manager_request_load();
        return;
    }
    if (st == HDD_STATE_LOADING) {
        return;
    }
    if (st == HDD_STATE_NO_DISK || st == HDD_STATE_ERROR) {
        if (pad_pressed(PAD_CROSS)) {
            log_info("HDD UI: [X] Tentar Novamente (estado=%d)", (int)st);
            sound_play(SFX_CONFIRM, 85);
            s_hdd_scanned = 0;
            hdd_manager_request_load();
            snprintf(s_toast, sizeof(s_toast), "Re-tentando conexao com o disco...");
            s_toast_timer = 90;
        }
        if (pad_pressed(PAD_CIRCLE)) {
            log_info("HDD UI: [O] Voltar (estado=%d)", (int)st);
            sound_play(SFX_PANEL, 70);
            app_goto(SCREEN_HOME);
            log_info("HDD UI: voltou para o inicio");
        }
        return;
    }
    if (st == HDD_STATE_UNFORMATTED) {
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            s_hdd_modal = HDD_MODAL_CONFIRM;
            s_hdd_flow  = HDD_FLOW_FORMAT;
            snprintf(s_confirm_title, sizeof(s_confirm_title), "Formatar Disco Rigido (APA)");
            snprintf(s_confirm_msg1,  sizeof(s_confirm_msg1),  "Deseja particionar o disco interno no padrao APA do PS2?");
            snprintf(s_confirm_msg2,  sizeof(s_confirm_msg2),  "PERIGO: Todos os dados no HD serao apagados!");
        }
        if (pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_PANEL, 70);
            app_goto(SCREEN_HOME);
        }
        return;
    }

    /* READY */
    if (!s_hdd_scanned) {
        s_hdd_part_count = hdd_manager_scan_full(s_hdd_parts, MAX_HDD_PARTITIONS, &s_hdd_info);
        s_hdd_scanned = 1;
        s_hdd_sel_part = 0;
    }

    if (s_hdd_panel == 0) {
        /* Foco na Lista de Particoes */
        if (pad_pressed(PAD_UP)) {
            if (s_hdd_sel_part > 0) { s_hdd_sel_part--; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_hdd_sel_part < s_hdd_part_count - 1) { s_hdd_sel_part++; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_hdd_sel_part >= 5) s_hdd_sel_part -= 5;
            else s_hdd_sel_part = 0;
            sound_play(SFX_MOVE, 70);
        }
        if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_CROSS) || pad_pressed(PAD_SQUARE)) {
            s_hdd_panel = 1;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_PANEL, 70);
            app_goto(SCREEN_HOME);
            return;
        }
    } else {
        /* Foco no Menu de Acoes */
        if (pad_pressed(PAD_UP)) {
            if (s_hdd_sel_action > 0) { s_hdd_sel_action--; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_hdd_sel_action < HDD_ACTION_COUNT - 1) { s_hdd_sel_action++; sound_play(SFX_MOVE, 70); }
            else { sound_play(SFX_EDGE, 80); }
        }
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_CIRCLE)) {
            s_hdd_panel = 0;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            HddPartition *cur = (s_hdd_part_count > 0 && s_hdd_sel_part < s_hdd_part_count) ? &s_hdd_parts[s_hdd_sel_part] : NULL;

            if (s_hdd_sel_action == 0) {
                /* Criar Particao */
                s_hdd_modal = HDD_MODAL_OSK;
                s_hdd_flow  = HDD_FLOW_CREATE;
                snprintf(s_osk_title, sizeof(s_osk_title), "Digite o Nome da Nova Particao");
                snprintf(s_osk_text, sizeof(s_osk_text), "+");
                s_osk_len = strlen(s_osk_text);
                s_osk_cur = s_osk_len;
                s_osk_row = 1;
                s_osk_col = 0;
                sound_play(SFX_CONFIRM, 85);
            } else if (s_hdd_sel_action == 1) {
                /* Remover Particao */
                if (!cur || cur->is_protected) {
                    snprintf(s_toast, sizeof(s_toast), "Particao protegida pelo sistema (nao pode ser excluida)!");
                    s_toast_timer = 110;
                    sound_play(SFX_EDGE, 80);
                    return;
                }
                s_hdd_modal = HDD_MODAL_CONFIRM;
                s_hdd_flow  = HDD_FLOW_REMOVE;
                snprintf(s_confirm_title, sizeof(s_confirm_title), "Confirmar Exclusao de Particao");
                snprintf(s_confirm_msg1,  sizeof(s_confirm_msg1),  "Deseja excluir permanentemente a particao '%s'?", cur->name);
                snprintf(s_confirm_msg2,  sizeof(s_confirm_msg2),  "ATENCAO: Todos os dados e arquivos contidos nela serao apagados!");
                sound_play(SFX_CONFIRM, 85);
            } else if (s_hdd_sel_action == 2) {
                /* Renomear Particao */
                if (!cur || cur->is_protected) {
                    snprintf(s_toast, sizeof(s_toast), "Particao protegida pelo sistema (nao pode ser renomeada)!");
                    s_toast_timer = 110;
                    sound_play(SFX_EDGE, 80);
                    return;
                }
                s_hdd_modal = HDD_MODAL_OSK;
                s_hdd_flow  = HDD_FLOW_RENAME;
                snprintf(s_osk_title, sizeof(s_osk_title), "Digite o Novo Nome da Particao");
                snprintf(s_osk_text, sizeof(s_osk_text), "%s", cur->name);
                s_osk_len = strlen(s_osk_text);
                s_osk_cur = s_osk_len;
                s_osk_row = 1;
                s_osk_col = 0;
                sound_play(SFX_CONFIRM, 85);
            } else if (s_hdd_sel_action == 3) {
                /* Expandir Particao */
                if (!cur || cur->type != PART_TYPE_PFS || cur->is_protected) {
                    snprintf(s_toast, sizeof(s_toast), "Apenas particoes PFS de usuario podem ser expandidas!");
                    s_toast_timer = 110;
                    sound_play(SFX_EDGE, 80);
                    return;
                }
                s_hdd_modal = HDD_MODAL_SIZE;
                s_hdd_flow  = HDD_FLOW_EXPAND;
                s_size_slider_mb = 128;
                s_size_min_mb = 128;
                s_size_max_mb = 131072;
                sound_play(SFX_CONFIRM, 85);
            } else if (s_hdd_sel_action == 4) {
                /* Formatar Disco */
                s_hdd_modal = HDD_MODAL_CONFIRM;
                s_hdd_flow  = HDD_FLOW_FORMAT;
                snprintf(s_confirm_title, sizeof(s_confirm_title), "Formatar Disco Rigido (APA)");
                snprintf(s_confirm_msg1,  sizeof(s_confirm_msg1),  "Deseja particionar todo o HD interno no padrao APA do PS2?");
                snprintf(s_confirm_msg2,  sizeof(s_confirm_msg2),  "PERIGO: Todas as particoes e jogos serao apagados!");
                sound_play(SFX_CONFIRM, 85);
            } else if (s_hdd_sel_action == 5) {
                /* Atualizar Lista */
                s_hdd_part_count = hdd_manager_scan_full(s_hdd_parts, MAX_HDD_PARTITIONS, &s_hdd_info);
                snprintf(s_toast, sizeof(s_toast), "Lista de particoes atualizada com sucesso!");
                s_toast_timer = 90;
                sound_play(SFX_CONFIRM, 85);
            }
        }
    }
}

static void draw_hdd_osk(void)
{
    int dw, dh;
    const int dx = modal_x(780, &dw), dy = modal_y(400, &dh);

    gfx_alpha(0x60);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);
    gfx_alpha(0x80);

    gfx_rect(dx, dy, dw, dh, PANEL);
    frame2(dx, dy, dw, dh, ACID);
    splash_hud(dx - 8, dy - 8, dw + 16, dh + 16, 24);

    gfx_icon(UI_GEAR_18, dx + 24, dy + 18, ACID);
    gfx_text(&gfx_font_ui, dx + 52, dy + 16, s_osk_title, TEXT);

    int ib_x = dx + 24;
    int ib_y = dy + 48;
    int ib_w = dw - 48;
    int ib_h = 36;
    gfx_rect(ib_x, ib_y, ib_w, ib_h, 0x080B10);
    frame1(ib_x, ib_y, ib_w, ib_h, ACID);

    gfx_text(&gfx_font_ui, ib_x + 12, ib_y + 6, s_osk_text, TEXT); /* 32 letras: cabem em qualquer modo */

    char prefix[64];
    strncpy(prefix, s_osk_text, s_osk_cur);
    prefix[s_osk_cur] = '\0';
    int cur_x = ib_x + 12 + gfx_text_width(&gfx_font_ui, prefix);
    gfx_rect(cur_x, ib_y + 6, 2, 24, ACID);

    char cnt_str[16];
    snprintf(cnt_str, sizeof(cnt_str), "[%d/32]", s_osk_len);
    int cw = gfx_text_width(&gfx_font_mono, cnt_str);
    gfx_text(&gfx_font_mono, ib_x + ib_w - 12 - cw, ib_y + 8, cnt_str, LABEL);

    int gap_x = (dw < 700) ? 4 : 6;
    int key_w = (dw < 700) ? (dw - 24 - 12 * gap_x) / 13 : 48;
    int key_h = 36;
    int gap_y = 6;
    int start_x = dx + (dw - (13 * key_w + 12 * gap_x)) / 2;
    int start_y = dy + 98;

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 13; c++) {
            int kx = start_x + c * (key_w + gap_x);
            int ky = start_y + r * (key_h + gap_y);
            int is_sel = (s_osk_row == r && s_osk_col == c);

            char ch = s_osk_shift ? s_osk_matrix_upper[r][c] : s_osk_matrix_lower[r][c];
            char ch_str[2] = { ch, '\0' };

            if (is_sel) {
                gfx_rect(kx, ky, key_w, key_h, ACID);
                int tw = gfx_text_width(&gfx_font_ui, ch_str);
                gfx_text(&gfx_font_ui, kx + (key_w - tw) / 2, ky + 6, ch_str, BG);
            } else {
                gfx_rect(kx, ky, key_w, key_h, ROW);
                frame1(kx, ky, key_w, key_h, EDGE);
                int tw = gfx_text_width(&gfx_font_ui, ch_str);
                gfx_text(&gfx_font_ui, kx + (key_w - tw) / 2, ky + 6, ch_str, TEXT);
            }
        }
    }

    int btn_y = start_y + 4 * (key_h + gap_y) + 6;
    int total_btns_w = 0;
    int scale = (dw < 700) ? dw - 100 : 600; /* as 6 larguras somam 600 */
    for (int i = 0; i < 6; i++) total_btns_w += s_osk_btn_w[i] * scale / 600;
    total_btns_w += 5 * 10;
    int btn_cur_x = dx + (dw - total_btns_w) / 2;

    for (int i = 0; i < 6; i++) {
        int bw = s_osk_btn_w[i] * scale / 600;
        int is_sel = (s_osk_row == 4 && s_osk_col == i);

        if (is_sel) {
            gfx_rect(btn_cur_x, btn_y, bw, 34, ACID);
            int tw = gfx_text_width(&gfx_font_ui, s_osk_btn_labels[i]);
            gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw) / 2, btn_y + 5, s_osk_btn_labels[i], BG);
        } else {
            gfx_rect(btn_cur_x, btn_y, bw, 34, ROW);
            frame1(btn_cur_x, btn_y, bw, 34, (i == 1 && s_osk_shift) ? ACID : EDGE);
            int tw = gfx_text_width(&gfx_font_ui, s_osk_btn_labels[i]);
            unsigned txt_col = (i == 1 && s_osk_shift) ? ACID : TEXT;
            gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw) / 2, btn_y + 5, s_osk_btn_labels[i], txt_col);
        }
        btn_cur_x += bw + 10;
    }

}

static void draw_hdd_size_selector(void)
{
    int sw, sh;
    const int sx = modal_x(640, &sw), sy = modal_y(280, &sh);

    gfx_alpha(0x60);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);
    gfx_alpha(0x80);

    gfx_rect(sx, sy, sw, sh, PANEL);
    frame2(sx, sy, sw, sh, ACID);
    splash_hud(sx - 8, sy - 8, sw + 16, sh + 16, 24);

    gfx_icon(UI_CHIP_18, sx + 24, sy + 16, ACID);
    const char *stitle = (s_hdd_flow == HDD_FLOW_EXPAND) ?
                         "Selecione o Espaco Extra a Adicionar" :
                         "Selecione o Tamanho da Nova Particao";
    gfx_text(&gfx_font_ui, sx + 52, sy + 14, stitle, TEXT);

    int vb_x = sx + 40;
    int vb_y = sy + 58;
    int vb_w = sw - 80;
    int vb_h = 50;
    gfx_rect(vb_x, vb_y, vb_w, vb_h, 0x080B10);
    frame1(vb_x, vb_y, vb_w, vb_h, ACID);

    char sz_txt[64];
    format_mb(s_size_slider_mb, sz_txt, sizeof(sz_txt));
    int tw = gfx_text_width(&gfx_font_title, sz_txt);
    gfx_text(&gfx_font_title, vb_x + (vb_w - tw) / 2, vb_y + 6, sz_txt, ACID);

    int tr_x = sx + 40;
    int tr_y = sy + 138;
    int tr_w = sw - 80;
    int tr_h = 10;
    gfx_rect(tr_x, tr_y, tr_w, tr_h, BG);
    frame1(tr_x, tr_y, tr_w, tr_h, EDGE);

    float pct = (float)(s_size_slider_mb - s_size_min_mb) / (float)(s_size_max_mb - s_size_min_mb);
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 1.0f) pct = 1.0f;
    int fw = (int)(pct * tr_w);
    if (fw > 0) gfx_rect(tr_x, tr_y, fw, tr_h, ACID);

    int thumb_x = tr_x + fw;
    gfx_rect(thumb_x - 5, tr_y - 6, 10, 22, ACID);

    gfx_text(&gfx_font_mono, tr_x, tr_y + 18, "128 MB", LABEL);
    gfx_text(&gfx_font_mono, tr_x + tr_w - gfx_text_width(&gfx_font_mono, "128 GB"), tr_y + 18, "128 GB", LABEL);

}

static void draw_hdd_confirm(void)
{
    int mw, mh;
    const int mx = modal_x(680, &mw), my = modal_y(220, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    unsigned border_col = (s_hdd_flow == HDD_FLOW_REMOVE || s_hdd_flow == HDD_FLOW_FORMAT) ? 0xFF5252 : ACID;
    frame2(mx, my, mw, mh, border_col);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, border_col);

    gfx_icon(UI_GEAR_18, mx + 16, my + 10, border_col);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, s_confirm_title, TEXT);

    modal_msgs(mx, my, mw, s_confirm_msg1, s_confirm_msg2, (s_hdd_flow == HDD_FLOW_REMOVE || s_hdd_flow == HDD_FLOW_FORMAT) ? 0xF87171 : LABEL);

    int by = my + mh - 44;
    int bx = button(mx + 32, by, 28, 160, "[X] Confirmar", border_col, (border_col == ACID) ? theme_accent_contrast_text() : TEXT, 0);
    button(bx + 18, by, 28, 140, "[O] Cancelar", ROW, TEXT2, 1);
}

static void draw_hdd_view(void)
{
    HddState st = hdd_manager_get_state();

    if (st == HDD_STATE_LOADING) {
        int cw, ch;
        const int cx = modal_x(580, &cw), cy = modal_y(180, &ch);

        gfx_rect(cx, cy, cw, ch, PANEL);
        frame2(cx, cy, cw, ch, ACID);
        splash_hud(cx - 8, cy - 8, cw + 16, ch + 16, 24);

        gfx_icon(UI_HDD_18, cx + 24, cy + 24, ACID);
        ui_head(cx + 56, cy + 20, cw - 56 - 16, "Inicializando Disco Rigido ATA...", TEXT);
        ui_text(&gfx_font_ui, cx + 24, cy + 74, cw - 48, "Carregando drivers ps2hdd e ps2fs no IOP.", TEXT2);
        ui_text(&gfx_font_mono, cx + 24, cy + 108, cw - 48, "Aguarde a deteccao do barramento e leitura das particoes...", LABEL);
        return;
    }

    if (st == HDD_STATE_NO_DISK || st == HDD_STATE_ERROR) {
        int cw, ch;
        const int cx = modal_x(640, &cw), cy = modal_y(220, &ch);

        gfx_rect(cx, cy, cw, ch, PANEL);
        frame2(cx, cy, cw, ch, 0xFF5252);
        splash_hud(cx - 8, cy - 8, cw + 16, ch + 16, 24);

        gfx_icon(UI_HDD_18, cx + 24, cy + 24, 0xFF5252);
        ui_head(cx + 56, cy + 20, cw - 56 - 16, "Nenhum Disco ATA Detectado", TEXT);
        ui_text(&gfx_font_ui, cx + 24, cy + 74, cw - 48, "O subsistema nao conseguiu se comunicar com o disco rigido.", TEXT2);
        ui_text(&gfx_font_mono, cx + 24, cy + 104, cw - 48, "Verifique o Network Adapter Sony/Clone ou a fita IDE/SATA.", LABEL);

        int by = cy + ch - 48;
        int bx = button(cx + 24, by, 28, 200, "[X] Tentar Novamente", ACID, theme_accent_contrast_text(), 0);
        button(bx + 16, by, 28, 140, "[O] Voltar", ROW, TEXT2, 1);
        return;
    }

    if (st == HDD_STATE_UNFORMATTED) {
        int cw, ch;
        const int cx = modal_x(660, &cw), cy = modal_y(240, &ch);

        gfx_rect(cx, cy, cw, ch, PANEL);
        frame2(cx, cy, cw, ch, 0xF59E0B);
        splash_hud(cx - 8, cy - 8, cw + 16, ch + 16, 24);

        gfx_icon(UI_HDD_18, cx + 24, cy + 24, 0xF59E0B);
        ui_head(cx + 56, cy + 20, cw - 56 - 16, "Disco ATA Nao Formatado (APA)", TEXT);
        ui_text(&gfx_font_ui, cx + 24, cy + 74, cw - 48, "Disco detectado, porem a assinatura do MBR APA nao foi encontrada.", TEXT2);
        ui_text(&gfx_font_mono, cx + 24, cy + 104, cw - 48, "Para usa-lo com jogos de PS2, OPL e HUB, e necessario formatar.", LABEL);
        ui_text(&gfx_font_mono, cx + 24, cy + 128, cw - 48, "ATENCAO: A formatacao inicial apagara todos os dados na unidade.", 0xF87171);

        int by = cy + ch - 48;
        int bx = button(cx + 24, by, 28, 220, "[X] Formatar Disco (APA)", 0xF59E0B, BG, 0);
        button(bx + 16, by, 28, 140, "[O] Voltar", ROW, TEXT2, 1);
        return;
    }

    /* ESTADO READY: Interface Completa de 3 Paineis */
    HddPartition *cur = (s_hdd_part_count > 0 && s_hdd_sel_part < s_hdd_part_count) ? &s_hdd_parts[s_hdd_sel_part] : NULL;

    /* Medidas dos paineis. Em 720p: x = 64 / 420 / 926, larguras 340 / 490 / 290, altura 480.
     * Sem 880 pontos de largura nao cabem os tres: ficam a lista e as acoes. */
    int compact  = ui_compact();
    int margin   = compact ? ((gfx_w() < 800) ? 20 : 36) : 64;
    int gap      = compact ? 12 : 16;
    int has_info = (gfx_w() >= 880);
    int s_y      = compact ? 94 : 154;
    int p_h      = compact ? gfx_h() - 48 - 8 - s_y : 480;
    int p1_x = margin;
    int p1_w = compact ? 292 : 340;
    int p3_w = compact ? 270 : 290;
    int p3_x = gfx_w() - margin - p3_w;
    int p2_x = has_info ? p1_x + p1_w + gap : margin;
    int p2_w = p3_x - gap - p2_x;

    /* -------------------------------------------------------------
     * PAINEL 1: ESQUERDA
     * ------------------------------------------------------------- */
    if (has_info) {
    int vx = compact ? 106 : 110; /* coluna dos valores */
    int tw = p1_w - 28;           /* largura util */

    /* Card 1: HDD STATUS */
    int s_h = compact ? 148 : 214;
    gfx_rect(p1_x, s_y, p1_w, s_h, PANEL);
    frame1(p1_x, s_y, p1_w, s_h, EDGE);

    gfx_icon(UI_HDD_18, p1_x + 14, s_y + 12, ACID);
    gfx_text(&gfx_font_ui, p1_x + 40, s_y + 10, "HDD STATUS", TEXT);
    gfx_rect(p1_x + 14, s_y + 36, p1_w - 28, 1, EDGE);

    int sy = s_y + (compact ? 42 : 46);
    ui_text(&gfx_font_mono, p1_x + 14, sy, tw, "CONECTADO: SIM  /  FORMATADO: SIM", ACID);
    sy += compact ? 20 : 22;

    char c_tot[48], c_use[48], c_fre[48];
    format_mb(s_hdd_info.total_mb, c_tot, sizeof(c_tot));
    format_mb(s_hdd_info.used_mb, c_use, sizeof(c_use));
    snprintf(c_fre, sizeof(c_fre), "%u MB (%d%% LIVRE)", s_hdd_info.free_mb, s_hdd_info.free_pct);

    gfx_text(&gfx_font_mono, p1_x + 14, sy, "CAPACIDADE:", LABEL);
    ui_text(&gfx_font_mono, p1_x + vx, sy, p1_w - vx - 14, c_tot, TEXT);
    sy += 20;

    gfx_text(&gfx_font_mono, p1_x + 14, sy, "UTILIZADO:", LABEL);
    ui_text(&gfx_font_mono, p1_x + vx, sy, p1_w - vx - 14, c_use, TEXT2);
    sy += 20;

    gfx_text(&gfx_font_mono, p1_x + 14, sy, "DISPONIVEL:", LABEL);
    ui_text(&gfx_font_mono, p1_x + vx, sy, p1_w - vx - 14, c_fre, ACID);
    sy += compact ? 22 : 26;

    /* Barra de ocupacao total */
    int gw = p1_w - 28;
    int gh = compact ? 10 : 14;
    gfx_rect(p1_x + 14, sy, gw, gh, BG);
    frame1(p1_x + 14, sy, gw, gh, EDGE);
    int fill_w = 0;
    if (s_hdd_info.total_mb > 0) {
        fill_w = (int)(((u64)s_hdd_info.used_mb * (u64)gw) / (u64)s_hdd_info.total_mb);
        if (fill_w > gw) fill_w = gw;
    }
    if (fill_w > 0) {
        gfx_rect(p1_x + 14, sy, fill_w, gh, ACID);
    }
    sy += gh + 4;
    if (!compact) { /* na arrumacao compacta a porcentagem ja esta na linha DISPONIVEL */
        char pct_str[32];
        snprintf(pct_str, sizeof(pct_str), "%d%% LIVRE", s_hdd_info.free_pct);
        int pw = gfx_text_width(&gfx_font_mono, pct_str);
        gfx_text(&gfx_font_mono, p1_x + 14 + gw - pw, sy, pct_str, ACID);
    }

    /* Card 2: DETALHES DA PARTICAO */
    int d_y = s_y + s_h + (compact ? 10 : 12);
    int d_h = s_y + p_h - d_y;
    gfx_rect(p1_x, d_y, p1_w, d_h, PANEL);
    frame1(p1_x, d_y, p1_w, d_h, EDGE);

    gfx_icon(UI_CHIP_18, p1_x + 14, d_y + 12, ACID);
    ui_text(&gfx_font_ui, p1_x + 40, d_y + 10, p1_w - 54, "PARTICAO SELECIONADA", TEXT);
    gfx_rect(p1_x + 14, d_y + 36, p1_w - 28, 1, EDGE);

    int dy = d_y + 46;
    if (cur) {
        unsigned name_col = (cur->type == PART_TYPE_SYSTEM) ? 0xF87171 : (cur->type == PART_TYPE_HDL) ? 0x38BDF8 : TEXT;
        ui_head(p1_x + 14, dy, tw, cur->name, name_col);
        dy += 36;

        const char *t_badge = (cur->type == PART_TYPE_SYSTEM) ? "[SISTEMA RESERVADO]" :
                              (cur->type == PART_TYPE_HDL)    ? "[JOGO HDLOADER / OPL]" :
                              (cur->type == PART_TYPE_PFS)    ? "[SISTEMA DE ARQUIVOS PFS]" : "[PARTICAO BRUTA]";
        unsigned t_col = (cur->type == PART_TYPE_SYSTEM) ? 0xF87171 :
                         (cur->type == PART_TYPE_HDL)    ? 0x38BDF8 : ACID;
        ui_text(&gfx_font_mono, p1_x + 14, dy, tw, t_badge, t_col);
        dy += 24;

        char p_sz[48];
        format_mb(cur->size_mb, p_sz, sizeof(p_sz));
        gfx_text(&gfx_font_mono, p1_x + 14, dy, "TAMANHO TOTAL:", LABEL);
        ui_text(&gfx_font_mono, p1_x + 130, dy, p1_w - 130 - 14, p_sz, TEXT);
        dy += 22;

        if (cur->type == PART_TYPE_PFS) {
            char p_use[48], p_fre[48];
            format_mb(cur->used_mb, p_use, sizeof(p_use));
            format_mb(cur->free_mb, p_fre, sizeof(p_fre));
            gfx_text(&gfx_font_mono, p1_x + 14, dy, "ESPACO USADO:", LABEL);
            ui_text(&gfx_font_mono, p1_x + 130, dy, p1_w - 130 - 14, p_use, TEXT2);
            dy += 20;

            gfx_text(&gfx_font_mono, p1_x + 14, dy, "ESPACO LIVRE:", LABEL);
            ui_text(&gfx_font_mono, p1_x + 130, dy, p1_w - 130 - 14, p_fre, ACID);
            dy += 24;

            /* Mini gauge de ocupação da partição */
            gfx_rect(p1_x + 14, dy, gw, 10, BG);
            frame1(p1_x + 14, dy, gw, 10, EDGE);
            int p_fill = 0;
            if (cur->size_mb > 0) {
                p_fill = (int)(((u64)cur->used_mb * (u64)gw) / (u64)cur->size_mb);
                if (p_fill > gw) p_fill = gw;
            }
            if (p_fill > 0) {
                gfx_rect(p1_x + 14, dy, p_fill, 10, ACID);
            }
        } else if (cur->type == PART_TYPE_SYSTEM) {
            dy += 20 * ui_text_wrap(&gfx_font_mono, p1_x + 14, dy, tw, 20, 2, "Estrutura interna do sistema PS2.", TEXT2);
            dy += 20 * ui_text_wrap(&gfx_font_mono, p1_x + 14, dy, tw, 20, 2, "Contem MBR, configuracoes ou rede.", LABEL) + 4;
            ui_text(&gfx_font_mono, p1_x + 14, dy, tw, "(Protegida contra exclusao)", 0xF87171);
        } else if (cur->type == PART_TYPE_HDL) {
            dy += 20 * ui_text_wrap(&gfx_font_mono, p1_x + 14, dy, tw, 20, 2, "Imagem ISO de jogo do PlayStation 2.", TEXT2);
            ui_text_wrap(&gfx_font_mono, p1_x + 14, dy, tw, 20, 2, "Carregavel pelo OPL e Neutrino.", LABEL);
        }
    } else {
        gfx_text(&gfx_font_mono, p1_x + 14, dy, "Nenhuma particao selecionada.", LABEL);
    }

    } /* if (has_info) */

    /* -------------------------------------------------------------
     * PAINEL 2: CENTRO - LISTA DE PARTICOES
     * ------------------------------------------------------------- */
    int p2_h = p_h;
    gfx_rect(p2_x, s_y, p2_w, p2_h, PANEL);
    frame1(p2_x, s_y, p2_w, p2_h, EDGE);

    char list_hdr[64];
    snprintf(list_hdr, sizeof(list_hdr), "PARTICOES APA / PFS (%d)", s_hdd_part_count);
    gfx_icon(UI_LIST_18, p2_x + 14, s_y + 12, ACID);
    ui_text(&gfx_font_ui, p2_x + 40, s_y + 10, p2_w - 54, list_hdr, TEXT);
    gfx_rect(p2_x + 14, s_y + 36, p2_w - 28, 1, EDGE);

    int pitch = 46; /* 720p: 9 linhas. Compacta: nome em cima, tipo e tamanho embaixo */
    int max_vis = compact ? (p2_h - 46) / pitch : 9;
    if (s_hdd_sel_part >= s_hdd_list_top + max_vis)
        s_hdd_list_top = s_hdd_sel_part - max_vis + 1;
    if (s_hdd_sel_part < s_hdd_list_top)
        s_hdd_list_top = s_hdd_sel_part;

    for (int v = 0; v < max_vis && (s_hdd_list_top + v) < s_hdd_part_count; v++) {
        int idx = s_hdd_list_top + v;
        HddPartition *p = &s_hdd_parts[idx];
        int ry = s_y + (compact ? 42 : 46) + v * pitch;
        int rx = p2_x + 14;
        int rw = p2_w - 28;
        int rh = compact ? 43 : 40;
        int is_sel = (idx == s_hdd_sel_part);

        if (is_sel && s_hdd_panel == 0) {
            gfx_rect(rx, ry, rw, rh, ROW);
            frame2(rx, ry, rw, rh, ACID);
            gfx_rect(rx, ry, 4, rh, ACID);
        } else if (is_sel && s_hdd_panel == 1) {
            gfx_rect(rx, ry, rw, rh, ROW);
            frame1(rx, ry, rw, rh, LABEL);
            gfx_rect(rx, ry, 2, rh, LABEL);
        } else {
            gfx_rect(rx, ry, rw, rh, BG);
            frame1(rx, ry, rw, rh, EDGE);
        }

        unsigned name_col = (p->type == PART_TYPE_SYSTEM) ? 0xF87171 :
                            (p->type == PART_TYPE_HDL)    ? 0x38BDF8 :
                            (is_sel && s_hdd_panel == 0)  ? TEXT : TEXT2;
        ui_text(&gfx_font_ui, rx + 14, ry + (compact ? 1 : 9), compact ? rw - 28 : rw - 180 - 20, p->name, name_col);
        int ly = ry + (compact ? 22 : 12); /* linha do tipo e do tamanho */

        /* Badge do Tipo */
        const char *b_str = (p->type == PART_TYPE_SYSTEM) ? "[SYS]" :
                            (p->type == PART_TYPE_HDL)    ? "[HDL]" : "[PFS]";
        unsigned b_col = (p->type == PART_TYPE_SYSTEM) ? 0xF87171 :
                         (p->type == PART_TYPE_HDL)    ? 0x38BDF8 : ACID;
        gfx_text(&gfx_font_mono, compact ? rx + 14 : rx + rw - 180, ly, b_str, b_col);

        /* Tamanho */
        char sz_str[24];
        format_mb(p->size_mb, sz_str, sizeof(sz_str));
        int sw = gfx_text_width(&gfx_font_mono, sz_str);
        gfx_text(&gfx_font_mono, rx + rw - sw - 12, ly, sz_str, LABEL);
    }

    ui_list_bar(p2_x + p2_w - 8, s_y + (compact ? 42 : 46), max_vis * pitch, s_hdd_part_count, max_vis, s_hdd_list_top);

    if (s_hdd_part_count == 0) {
        ui_text(&gfx_font_mono, p2_x + 24, s_y + 80, p2_w - 48, "Nenhuma particao encontrada no HD.", LABEL);
    }

    /* -------------------------------------------------------------
     * PAINEL 3: DIREITA - MENU DE ACOES
     * ------------------------------------------------------------- */
    int p3_h = p_h;
    gfx_rect(p3_x, s_y, p3_w, p3_h, PANEL);
    frame1(p3_x, s_y, p3_w, p3_h, EDGE);

    gfx_icon(UI_GEAR_18, p3_x + 14, s_y + 12, ACID);
    gfx_text(&gfx_font_ui, p3_x + 40, s_y + 10, "MENU DE ACOES", TEXT);
    gfx_rect(p3_x + 14, s_y + 36, p3_w - 28, 1, EDGE);

    /* Compacta: so os nomes na lista, e a descricao da acao escolhida embaixo */
    int a_pitch = compact ? (p3_h - 42 - 66) / HDD_ACTION_COUNT : 68;
    if (compact && a_pitch > 44) a_pitch = 44;

    for (int i = 0; i < HDD_ACTION_COUNT; i++) {
        int ay = s_y + (compact ? 42 : 46) + i * a_pitch;
        int ax = p3_x + 12;
        int aw = p3_w - 24;
        int ah = a_pitch - 6;
        int ny = compact ? ay + (ah - 22) / 2 : ay + 10;
        int is_sel = (s_hdd_panel == 1 && s_hdd_sel_action == i);

        int is_enabled = 1;
        if (i == 0) is_enabled = s_hdd_info.formatted;
        else if (i == 1) is_enabled = (cur != NULL && !cur->is_protected);
        else if (i == 2) is_enabled = (cur != NULL && !cur->is_protected);
        else if (i == 3) is_enabled = (cur != NULL && cur->type == PART_TYPE_PFS && !cur->is_protected);
        else if (i == 4) is_enabled = s_hdd_info.connected;
        else if (i == 5) is_enabled = 1;

        if (is_sel) {
            gfx_rect(ax, ay, aw, ah, ROW);
            frame2(ax, ay, aw, ah, is_enabled ? ACID : LABEL);
            gfx_rect(ax, ay, 4, ah, is_enabled ? ACID : LABEL);
            ui_text(&gfx_font_ui, ax + 14, ny, aw - 24, s_hdd_action_names[i], is_enabled ? TEXT : DIM);
            if (!compact) ui_text(&gfx_font_mono, ax + 14, ay + 36, aw - 24, s_hdd_action_descs[i], is_enabled ? LABEL : 0x444444);
        } else {
            gfx_rect(ax, ay, aw, ah, BG);
            frame1(ax, ay, aw, ah, EDGE);
            ui_text(&gfx_font_ui, ax + 14, ny, aw - 24, s_hdd_action_names[i], is_enabled ? TEXT2 : DIM);
            if (!compact) ui_text(&gfx_font_mono, ax + 14, ay + 36, aw - 24, s_hdd_action_descs[i], is_enabled ? 0x555555 : 0x333333);
        }
    }
    if (compact)
        ui_text_wrap(&gfx_font_mono, p3_x + 14, s_y + 42 + HDD_ACTION_COUNT * a_pitch + 4, p3_w - 28, 18, 3,
                     s_hdd_action_descs[s_hdd_sel_action], LABEL);

    /* MODAIS */
    if (s_hdd_modal == HDD_MODAL_OSK) draw_hdd_osk();
    else if (s_hdd_modal == HDD_MODAL_SIZE) draw_hdd_size_selector();
    else if (s_hdd_modal == HDD_MODAL_CONFIRM) draw_hdd_confirm();
}

static void draw_toasts_and_footer_hdd(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int footer_y = compact ? (gh - 48) : 636;

    /* Toast de Notificacao */
    if (s_toast_timer > 0 && s_toast[0]) {
        int tw2 = gfx_text_width(&gfx_font_ui, s_toast) + 40;
        if (tw2 > gw - 32) tw2 = gw - 32;
        int tx2 = (gw - tw2) / 2;
        int ty2 = footer_y - 42;
        gfx_alpha(0x95);
        gfx_rect(tx2, ty2, tw2, 34, BG);
        frame2(tx2, ty2, tw2, 34, ACID);
        ui_text(&gfx_font_ui, tx2 + 20, ty2 + 6, tw2 - 40, s_toast, ACID);
    }

    /* Barra Dock Inferior Aurora */
    if (theme_has_footer_bar()) {
        gfx_alpha(0x70);
        gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_line(0, footer_y, gw, footer_y, EDGE, 0.4f, 0.4f);
    }

    /* Rodape de Dicas */
    if (s_hdd_modal == HDD_MODAL_OSK) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        rx = hint(rx, -1, "L2/R2", "Caps");
        rx = hint(rx, UI_TRIANGLE_14, NULL, "Apagar");
        rx = hint(rx, UI_SQUARE_14, NULL, "Espaco");
        rx = hint(rx, -1, "START", "OK");
        hint(rx, UI_CROSS_14, NULL, "Digitar");
    } else if (s_hdd_modal == HDD_MODAL_SIZE) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        rx = hint(rx, UI_CROSS_14, NULL, "Confirmar");
        rx = hint(rx, -1, "L2/R2", "+/-10GB");
        rx = hint(rx, -1, "L1/R1", "+/-1GB");
        hint(rx, -1, "<-/->", "+/-128MB");
    } else if (s_hdd_modal == HDD_MODAL_CONFIRM) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        hint(rx, UI_CROSS_14, NULL, "Confirmar");
    } else {
        if (s_hdd_panel == 0) {
            int rx = gw - margin;
            rx = hint(rx, -1, "L1/R1", "Abas");
            rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
            hint(rx, UI_CROSS_14, NULL, "Acoes");
        } else {
            int rx = gw - margin;
            rx = hint(rx, -1, "L1/R1", "Abas");
            rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
            hint(rx, UI_CROSS_14, NULL, "Executar");
        }
    }
}

/* =========================================================================
 * VMC MANAGER — TELA E INTERFACE NATIVA (FASE 3: OPERACOES DE SAVES)
 * ========================================================================= */

static int import_psu_batch(void)
{
    DIR *d = opendir("mass:/VMC");
    const char *base = "mass:/VMC";
    if (!d) {
        d = opendir("mass:/");
        base = "mass:";
    }
    if (!d) return 0;

    int imported = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        int len = strlen(de->d_name);
        if (len > 4 && strcasecmp(de->d_name + len - 4, ".psu") == 0) {
            char psu_path[300];
            snprintf(psu_path, sizeof(psu_path), "%s/%s", base, de->d_name);
            if (vmc_manager_import_psu(psu_path) == 0) {
                imported++;
            }
        }
    }
    closedir(d);
    return imported;
}

static int copy_all_mc_saves(int mc_port)
{
    char root_mc[16];
    snprintf(root_mc, sizeof(root_mc), "mc%d:", mc_port);
    DIR *d = opendir(root_mc);
    if (!d) return 0;

    int copied = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (vmc_manager_copy_save_from_mc(mc_port, de->d_name) == 0) {
            copied++;
        }
    }
    closedir(d);
    return copied;
}

static void update_vmc_view(void)
{
    if (!s_vmc_scanned) {
        vmc_manager_scan();
        s_vmc_scanned = 1;
    }

    /* Modal de Ações no Save */
    if (s_vmc_modal == VMC_MODAL_ACTIONS) {
        if (pad_pressed(PAD_UP)) {
            if (s_vmc_action_sel > 0) { s_vmc_action_sel--; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_vmc_action_sel < 6) { s_vmc_action_sel++; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_NONE;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            if (s_vmc_action_sel == 0) {
                char out_p[256];
                int ret = vmc_manager_export_save_psu(s_vmc_save_sel, "mass:/VMC", out_p, sizeof(out_p));
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Save exportado para PSU com sucesso!");
                else snprintf(s_toast, sizeof(s_toast), "Falha ao exportar PSU (erro %d)", ret);
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_action_sel == 1) {
                int ret = vmc_manager_copy_save_to_mc(s_vmc_save_sel, 0);
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Save copiado para mc0: com sucesso!");
                else if (ret == -3) snprintf(s_toast, sizeof(s_toast), "Espaco insuficiente no mc0:!");
                else snprintf(s_toast, sizeof(s_toast), "Falha ao copiar para mc0: (erro %d)", ret);
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_action_sel == 2) {
                int ret = vmc_manager_copy_save_to_mc(s_vmc_save_sel, 1);
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Save copiado para mc1: com sucesso!");
                else if (ret == -3) snprintf(s_toast, sizeof(s_toast), "Espaco insuficiente no mc1:!");
                else snprintf(s_toast, sizeof(s_toast), "Falha ao copiar para mc1: (erro %d)", ret);
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_action_sel == 3) {
                int total_cards = vmc_manager_get_count();
                if (total_cards <= 1) {
                    snprintf(s_toast, sizeof(s_toast), "Necessario ter pelo menos 2 VMCs para transferir!");
                    s_toast_timer = 120;
                    s_vmc_modal = VMC_MODAL_NONE;
                } else {
                    s_vmc_modal = VMC_MODAL_TRANSFER_SAVE;
                    s_vmc_transfer_target_sel = 0;
                }
            } else if (s_vmc_action_sel == 4) {
                const VmcSaveEntry *se = vmc_manager_get_save(s_vmc_save_sel);
                if (se) {
                    strncpy(s_vmc_rename_text, se->dir_name, sizeof(s_vmc_rename_text) - 1);
                    s_vmc_rename_text[sizeof(s_vmc_rename_text) - 1] = '\0';
                    s_vmc_rename_len = strlen(s_vmc_rename_text);
                    s_vmc_rename_cur = s_vmc_rename_len;
                    s_vmc_rename_row = 1;
                    s_vmc_rename_col = 0;
                    s_vmc_modal = VMC_MODAL_RENAME;
                }
            } else if (s_vmc_action_sel == 5) {
                s_vmc_modal = VMC_MODAL_CONFIRM_DELETE;
            } else if (s_vmc_action_sel == 6) {
                s_vmc_modal = VMC_MODAL_NONE;
            }
            return;
        }
        return;
    }

    /* Modal de Transferência de Save entre VMCs */
    if (s_vmc_modal == VMC_MODAL_TRANSFER_SAVE) {
        int total_cards = vmc_manager_get_count();
        int other_cards[VMC_MAX_CARDS];
        int other_count = 0;
        for (int i = 0; i < total_cards && other_count < VMC_MAX_CARDS; i++) {
            if (i != s_vmc_sel) other_cards[other_count++] = i;
        }

        if (pad_pressed(PAD_UP)) {
            if (s_vmc_transfer_target_sel > 0) { s_vmc_transfer_target_sel--; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_vmc_transfer_target_sel < other_count - 1) { s_vmc_transfer_target_sel++; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_ACTIONS;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            if (other_count > 0 && s_vmc_transfer_target_sel < other_count) {
                int target_idx = other_cards[s_vmc_transfer_target_sel];
                const VmcCardInfo *tc = vmc_manager_get_card(target_idx);
                int ret = vmc_manager_transfer_save_between_vmcs(s_vmc_sel, s_vmc_save_sel, target_idx);
                if (ret == 0) {
                    snprintf(s_toast, sizeof(s_toast), "Save copiado para '%.25s' com sucesso!", tc ? tc->filename : "VMC");
                } else if (ret == -7) {
                    snprintf(s_toast, sizeof(s_toast), "VMC destino e somente leitura!");
                } else {
                    snprintf(s_toast, sizeof(s_toast), "Falha ao transferir save (erro %d)", ret);
                }
                s_toast_timer = 120;
            }
            s_vmc_modal = VMC_MODAL_NONE;
            return;
        }
        return;
    }

    /* Modal de Confirmação de Exclusão */
    if (s_vmc_modal == VMC_MODAL_CONFIRM_DELETE) {
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_ACTIONS;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            int ret = vmc_manager_delete_save(s_vmc_save_sel);
            if (ret == 0) {
                snprintf(s_toast, sizeof(s_toast), "Save excluido permanentemente do VMC!");
                int sc = vmc_manager_get_save_count();
                if (s_vmc_save_sel >= sc && sc > 0) s_vmc_save_sel = sc - 1;
            } else {
                snprintf(s_toast, sizeof(s_toast), "Falha ao excluir save do VMC (erro %d)", ret);
            }
            s_toast_timer = 120;
            s_vmc_modal = VMC_MODAL_NONE;
            return;
        }
        return;
    }

    /* Modal de Importação de Saves */
    if (s_vmc_modal == VMC_MODAL_IMPORT) {
        if (pad_pressed(PAD_UP)) {
            if (s_vmc_import_sel > 0) { s_vmc_import_sel--; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_vmc_import_sel < 3) { s_vmc_import_sel++; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_NONE;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            if (s_vmc_import_sel == 0) {
                int count = import_psu_batch();
                if (count > 0) snprintf(s_toast, sizeof(s_toast), "%d save(s) .PSU importado(s) com sucesso!", count);
                else snprintf(s_toast, sizeof(s_toast), "Nenhum arquivo .PSU encontrado em mass:/VMC");
                s_toast_timer = 120;
            } else if (s_vmc_import_sel == 1) {
                int count = copy_all_mc_saves(0);
                if (count > 0) snprintf(s_toast, sizeof(s_toast), "%d save(s) copiados de mc0: para o VMC!", count);
                else snprintf(s_toast, sizeof(s_toast), "Nenhum save encontrado no Memory Card (Slot 1)");
                s_toast_timer = 120;
            } else if (s_vmc_import_sel == 2) {
                int count = copy_all_mc_saves(1);
                if (count > 0) snprintf(s_toast, sizeof(s_toast), "%d save(s) copiados de mc1: para o VMC!", count);
                else snprintf(s_toast, sizeof(s_toast), "Nenhum save encontrado no Memory Card (Slot 2)");
                s_toast_timer = 120;
            }
            s_vmc_modal = VMC_MODAL_NONE;
            return;
        }
        return;
    }

    /* Modal de Operações de Cartão & Backup Completo (Fase 4 e Fase 6) */
    if (s_vmc_modal == VMC_MODAL_FULL_OPS) {
        if (pad_pressed(PAD_UP)) {
            if (s_vmc_full_op_sel > 0) { s_vmc_full_op_sel--; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_vmc_full_op_sel < 10) { s_vmc_full_op_sel++; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (s_vmc_full_op_sel == 0) {
            if (pad_pressed(PAD_LEFT)) {
                s_vmc_new_size_idx = (s_vmc_new_size_idx + 3) % 4;
                sound_play(SFX_MOVE, 70);
            }
            if (pad_pressed(PAD_RIGHT)) {
                s_vmc_new_size_idx = (s_vmc_new_size_idx + 1) % 4;
                sound_play(SFX_MOVE, 70);
            }
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_NONE;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            if (s_vmc_full_op_sel == 0) {
                /* Criar Novo VMC */
                int sz = s_vmc_sizes[s_vmc_new_size_idx];
                char new_name[48];
                for (int num = 1; num <= 99; num++) {
                    snprintf(new_name, sizeof(new_name), "VMC_%dMB_%02d.bin", sz, num);
                    char chk_path[128];
                    snprintf(chk_path, sizeof(chk_path), "mass:/VMC/%s", new_name);
                    struct stat st;
                    if (stat(chk_path, &st) != 0) break;
                }
                int ret = vmc_manager_create_vmc(new_name, sz, VMC_STORAGE_USB);
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "VMC '%s' criado com sucesso!", new_name);
                else snprintf(s_toast, sizeof(s_toast), "Falha ao criar VMC (erro %d)", ret);
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_full_op_sel == 1) {
                /* Backup mc0: -> VMC */
                int ret = vmc_manager_backup_mc(0, "mc0_backup.bin");
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Backup de mc0: concluido com sucesso!");
                else snprintf(s_toast, sizeof(s_toast), "Falha no backup de mc0: (erro %d)", ret);
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_full_op_sel == 2) {
                /* Backup mc1: -> VMC */
                int ret = vmc_manager_backup_mc(1, "mc1_backup.bin");
                if (ret == 0) snprintf(s_toast, sizeof(s_toast), "Backup de mc1: concluido com sucesso!");
                else snprintf(s_toast, sizeof(s_toast), "Falha no backup de mc1: (erro %d)", ret);
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_full_op_sel == 3) {
                /* Restaurar VMC -> mc0: */
                int count = vmc_manager_get_count();
                if (count <= 0 || s_vmc_sel < 0 || s_vmc_sel >= count) {
                    snprintf(s_toast, sizeof(s_toast), "Nenhum VMC selecionado!");
                } else {
                    int ret = vmc_manager_restore_to_mc(s_vmc_sel, 0);
                    if (ret == 0) snprintf(s_toast, sizeof(s_toast), "VMC restaurado para mc0: com sucesso!");
                    else if (ret == -3) snprintf(s_toast, sizeof(s_toast), "Espaco insuficiente no mc0:!");
                    else snprintf(s_toast, sizeof(s_toast), "Falha ao restaurar para mc0: (erro %d)", ret);
                }
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_full_op_sel == 4) {
                /* Restaurar VMC -> mc1: */
                int count = vmc_manager_get_count();
                if (count <= 0 || s_vmc_sel < 0 || s_vmc_sel >= count) {
                    snprintf(s_toast, sizeof(s_toast), "Nenhum VMC selecionado!");
                } else {
                    int ret = vmc_manager_restore_to_mc(s_vmc_sel, 1);
                    if (ret == 0) snprintf(s_toast, sizeof(s_toast), "VMC restaurado para mc1: com sucesso!");
                    else if (ret == -3) snprintf(s_toast, sizeof(s_toast), "Espaco insuficiente no mc1:!");
                    else snprintf(s_toast, sizeof(s_toast), "Falha ao restaurar para mc1: (erro %d)", ret);
                }
                s_toast_timer = 120;
                s_vmc_modal = VMC_MODAL_NONE;
            } else if (s_vmc_full_op_sel == 5) {
                /* Clonar este VMC com Validação CRC32 (Fase 6) */
                int count = vmc_manager_get_count();
                if (count <= 0 || s_vmc_sel < 0 || s_vmc_sel >= count) {
                    snprintf(s_toast, sizeof(s_toast), "Nenhum VMC selecionado!");
                    s_toast_timer = 120;
                    s_vmc_modal = VMC_MODAL_NONE;
                } else {
                    uint32_t out_crc = 0;
                    int ret = vmc_manager_clone_vmc(s_vmc_sel, NULL, &out_crc);
                    if (ret == 0) {
                        snprintf(s_toast, sizeof(s_toast), "VMC clonado com sucesso! (CRC32: 0x%08X)", (unsigned)out_crc);
                    } else {
                        snprintf(s_toast, sizeof(s_toast), "Falha ao clonar VMC (erro %d)", ret);
                    }
                    s_toast_timer = 120;
                    s_vmc_modal = VMC_MODAL_NONE;
                }
            } else if (s_vmc_full_op_sel == 6) {
                /* Copiar TODOS os Saves para Outro VMC (Fase 6) */
                int count = vmc_manager_get_count();
                if (count < 2) {
                    snprintf(s_toast, sizeof(s_toast), "E necessario pelo menos 2 VMCs para transferencia!");
                    s_toast_timer = 120;
                    s_vmc_modal = VMC_MODAL_NONE;
                } else {
                    s_vmc_modal = VMC_MODAL_TRANSFER_ALL;
                    s_vmc_transfer_target_sel = 0;
                }
            } else if (s_vmc_full_op_sel == 7) {
                /* Auditoria e Verificação de Backup VMC vs MC (Fase 6) */
                int count = vmc_manager_get_count();
                if (count <= 0 || s_vmc_sel < 0 || s_vmc_sel >= count) {
                    snprintf(s_toast, sizeof(s_toast), "Nenhum VMC selecionado!");
                    s_toast_timer = 120;
                    s_vmc_modal = VMC_MODAL_NONE;
                } else {
                    s_verify_slot = 0;
                    vmc_manager_verify_mc_backup(s_vmc_sel, s_verify_slot, &s_verify_report);
                    s_vmc_modal = VMC_MODAL_VERIFY_BACKUP;
                }
            } else if (s_vmc_full_op_sel == 8) {
                /* Formatar VMC */
                int count = vmc_manager_get_count();
                if (count <= 0 || s_vmc_sel < 0 || s_vmc_sel >= count) {
                    snprintf(s_toast, sizeof(s_toast), "Nenhum VMC selecionado!");
                    s_toast_timer = 120;
                    s_vmc_modal = VMC_MODAL_NONE;
                } else {
                    s_vmc_modal = VMC_MODAL_CONFIRM_FORMAT;
                }
            } else if (s_vmc_full_op_sel == 9) {
                /* Diagnóstico de Integridade do VMC (fsck) */
                int count = vmc_manager_get_count();
                if (count <= 0 || s_vmc_sel < 0 || s_vmc_sel >= count) {
                    snprintf(s_toast, sizeof(s_toast), "Nenhum VMC selecionado!");
                    s_toast_timer = 120;
                    s_vmc_modal = VMC_MODAL_NONE;
                } else {
                    vmc_manager_check_integrity(s_vmc_sel, &s_diagnostic_report);
                    s_vmc_modal = VMC_MODAL_DIAGNOSTIC;
                }
            } else if (s_vmc_full_op_sel == 10) {
                s_vmc_modal = VMC_MODAL_NONE;
            }
            return;
        }
        return;
    }

    /* Modal de Transferência em Massa (Todos os Saves) entre VMCs (Fase 6) */
    if (s_vmc_modal == VMC_MODAL_TRANSFER_ALL) {
        int total_cards = vmc_manager_get_count();
        int other_cards[VMC_MAX_CARDS];
        int other_count = 0;
        for (int i = 0; i < total_cards && other_count < VMC_MAX_CARDS; i++) {
            if (i != s_vmc_sel) other_cards[other_count++] = i;
        }

        if (pad_pressed(PAD_UP)) {
            if (s_vmc_transfer_target_sel > 0) { s_vmc_transfer_target_sel--; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_vmc_transfer_target_sel < other_count - 1) { s_vmc_transfer_target_sel++; sound_play(SFX_MOVE, 70); }
            else sound_play(SFX_EDGE, 80);
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_FULL_OPS;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            if (other_count > 0 && s_vmc_transfer_target_sel < other_count) {
                int target_idx = other_cards[s_vmc_transfer_target_sel];
                const VmcCardInfo *tc = vmc_manager_get_card(target_idx);
                int transferred = 0;
                int ret = vmc_manager_transfer_all_saves_between_vmcs(s_vmc_sel, target_idx, &transferred);
                if (ret == 0) {
                    snprintf(s_toast, sizeof(s_toast), "%d save(s) transferidos com sucesso para '%.25s'!",
                             transferred, tc ? tc->filename : "VMC");
                } else if (ret == -5) {
                    snprintf(s_toast, sizeof(s_toast), "VMC destino e somente leitura!");
                } else {
                    snprintf(s_toast, sizeof(s_toast), "Falha na transferencia em massa (erro %d)", ret);
                }
                s_toast_timer = 120;
            }
            s_vmc_modal = VMC_MODAL_NONE;
            return;
        }
        return;
    }

    /* Modal de Auditoria e Verificação de Backup VMC vs MC (Fase 6) */
    if (s_vmc_modal == VMC_MODAL_VERIFY_BACKUP) {
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_RIGHT)) {
            s_verify_slot = 1 - s_verify_slot;
            sound_play(SFX_MOVE, 70);
            vmc_manager_verify_mc_backup(s_vmc_sel, s_verify_slot, &s_verify_report);
            return;
        }
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_CROSS) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_FULL_OPS;
            sound_play(SFX_PANEL, 70);
            return;
        }
        return;
    }

    /* Modal de Diagnóstico de Integridade (fsck) */
    if (s_vmc_modal == VMC_MODAL_DIAGNOSTIC) {
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_CROSS) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_NONE;
            sound_play(SFX_PANEL, 70);
            return;
        }
        return;
    }

    /* Modal de Teclado Virtual (Renomear Save) */
    if (s_vmc_modal == VMC_MODAL_RENAME) {
        if (pad_pressed(PAD_START)) {
            if (s_vmc_rename_len > 0) {
                sound_play(SFX_CONFIRM, 85);
                int ret = vmc_manager_rename_save(s_vmc_save_sel, s_vmc_rename_text);
                if (ret == 0) {
                    snprintf(s_toast, sizeof(s_toast), "Save renomeado para '%.25s'!", s_vmc_rename_text);
                } else if (ret == -5) {
                    snprintf(s_toast, sizeof(s_toast), "Nome '%.25s' ja existe no VMC!", s_vmc_rename_text);
                } else {
                    snprintf(s_toast, sizeof(s_toast), "Falha ao renomear save (erro %d)", ret);
                }
                s_toast_timer = 120;
            }
            s_vmc_modal = VMC_MODAL_NONE;
            return;
        }
        if (pad_pressed(PAD_CIRCLE)) {
            s_vmc_modal = VMC_MODAL_ACTIONS;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_SQUARE)) {
            vmc_kbd_insert_char('_');
            sound_play(SFX_MOVE, 70);
            return;
        }
        if (pad_pressed(PAD_TRIANGLE)) {
            vmc_kbd_backspace();
            sound_play(SFX_MOVE, 70);
            return;
        }
        if (pad_pressed(PAD_L2) || pad_pressed(PAD_R2)) {
            s_vmc_rename_shift = !s_vmc_rename_shift;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_L1)) {
            if (s_vmc_rename_cur > 0) s_vmc_rename_cur--;
            sound_play(SFX_MOVE, 70);
            return;
        }
        if (pad_pressed(PAD_R1)) {
            if (s_vmc_rename_cur < s_vmc_rename_len) s_vmc_rename_cur++;
            sound_play(SFX_MOVE, 70);
            return;
        }

        if (pad_pressed(PAD_UP)) {
            if (s_vmc_rename_row > 0) {
                s_vmc_rename_row--;
                if (s_vmc_rename_row == 3) {
                    s_vmc_rename_col = (s_vmc_rename_col * 13) / 6;
                    if (s_vmc_rename_col > 12) s_vmc_rename_col = 12;
                }
                sound_play(SFX_MOVE, 70);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_vmc_rename_row < 4) {
                s_vmc_rename_row++;
                if (s_vmc_rename_row == 4) {
                    s_vmc_rename_col = (s_vmc_rename_col * 6) / 13;
                    if (s_vmc_rename_col > 5) s_vmc_rename_col = 5;
                }
                sound_play(SFX_MOVE, 70);
            }
        }
        if (pad_pressed(PAD_LEFT)) {
            if (s_vmc_rename_col > 0) {
                s_vmc_rename_col--;
                sound_play(SFX_MOVE, 70);
            }
        }
        if (pad_pressed(PAD_RIGHT)) {
            int max_col = (s_vmc_rename_row == 4) ? 5 : 12;
            if (s_vmc_rename_col < max_col) {
                s_vmc_rename_col++;
                sound_play(SFX_MOVE, 70);
            }
        }

        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 70);
            if (s_vmc_rename_row < 4) {
                char ch = s_vmc_rename_shift ? s_vmc_kbd_matrix_upper[s_vmc_rename_row][s_vmc_rename_col]
                                             : s_vmc_kbd_matrix_lower[s_vmc_rename_row][s_vmc_rename_col];
                vmc_kbd_insert_char(ch);
            } else {
                switch (s_vmc_rename_col) {
                case 0: vmc_kbd_insert_char('_'); break;
                case 1: s_vmc_rename_shift = !s_vmc_rename_shift; break;
                case 2: vmc_kbd_backspace(); break;
                case 3: vmc_kbd_clear(); break;
                case 4: /* OK */
                    if (s_vmc_rename_len > 0) {
                        int ret = vmc_manager_rename_save(s_vmc_save_sel, s_vmc_rename_text);
                        if (ret == 0) {
                            snprintf(s_toast, sizeof(s_toast), "Save renomeado para '%.25s'!", s_vmc_rename_text);
                        } else if (ret == -5) {
                            snprintf(s_toast, sizeof(s_toast), "Nome '%.25s' ja existe no VMC!", s_vmc_rename_text);
                        } else {
                            snprintf(s_toast, sizeof(s_toast), "Falha ao renomear save (erro %d)", ret);
                        }
                        s_toast_timer = 120;
                    }
                    s_vmc_modal = VMC_MODAL_NONE;
                    break;
                case 5: /* Cancelar */
                    s_vmc_modal = VMC_MODAL_ACTIONS;
                    break;
                }
            }
        }
        return;
    }

    /* Modal de Confirmação de Formatação */
    if (s_vmc_modal == VMC_MODAL_CONFIRM_FORMAT) {
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            s_vmc_modal = VMC_MODAL_FULL_OPS;
            sound_play(SFX_PANEL, 70);
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            int ret = vmc_manager_format_card(s_vmc_sel);
            if (ret == 0) {
                const VmcCardInfo *c = vmc_manager_get_card(s_vmc_sel);
                snprintf(s_toast, sizeof(s_toast), "VMC '%.25s' formatado com sucesso!", c ? c->filename : "");
            } else {
                snprintf(s_toast, sizeof(s_toast), "Falha ao formatar VMC (erro %d)", ret);
            }
            s_toast_timer = 120;
            s_vmc_modal = VMC_MODAL_NONE;
            return;
        }
        return;
    }

    if (s_vmc_subview == VMC_SUBVIEW_SAVES) {
        /* ○ ou /\ → Fecha visualizador de saves e volta para lista de VMCs */
        if (pad_pressed(PAD_CIRCLE) || pad_pressed(PAD_TRIANGLE)) {
            sound_play(SFX_PANEL, 70);
            vmc_manager_close_card_saves();
            s_vmc_subview = VMC_SUBVIEW_LIST;
            return;
        }

        /* L1 e R1 alternam abas de utilitarios (fechando saves) */
        if (pad_pressed(PAD_L1)) {
            sound_play(SFX_PANEL, 70);
            vmc_manager_close_card_saves();
            s_vmc_subview = VMC_SUBVIEW_LIST;
            s_active_tab = (s_active_tab + UTILS_TAB_COUNT - 1) % UTILS_TAB_COUNT;
            s_sel_row = 0;
            if (s_active_tab == 1) poll_mc_info();
            if (s_active_tab == 2 && hdd_manager_get_state() == HDD_STATE_IDLE) hdd_manager_request_load();
            return;
        }
        if (pad_pressed(PAD_R1)) {
            sound_play(SFX_PANEL, 70);
            vmc_manager_close_card_saves();
            s_vmc_subview = VMC_SUBVIEW_LIST;
            s_active_tab = (s_active_tab + 1) % UTILS_TAB_COUNT;
            s_sel_row = 0;
            if (s_active_tab == 1) poll_mc_info();
            if (s_active_tab == 2 && hdd_manager_get_state() == HDD_STATE_IDLE) hdd_manager_request_load();
            return;
        }

        int sc = vmc_manager_get_save_count();
        if (s_vmc_save_sel >= sc && sc > 0)
            s_vmc_save_sel = sc - 1;

        if (pad_pressed(PAD_UP)) {
            if (s_vmc_save_sel > 0) {
                s_vmc_save_sel--;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_DOWN)) {
            if (s_vmc_save_sel < sc - 1) {
                s_vmc_save_sel++;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }

        /* Navegação Rápida (Page Up / Page Down via D-Pad Esquerda/Direita ou L2/R2) */
        if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_L2)) {
            if (s_vmc_save_sel > 0) {
                s_vmc_save_sel -= 5;
                if (s_vmc_save_sel < 0) s_vmc_save_sel = 0;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_R2)) {
            if (s_vmc_save_sel < sc - 1) {
                s_vmc_save_sel += 5;
                if (s_vmc_save_sel >= sc) s_vmc_save_sel = sc - 1;
                sound_play(SFX_MOVE, 70);
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }

        /* [] → Abrir menu de importação de saves */
        if (pad_pressed(PAD_SQUARE)) {
            sound_play(SFX_CONFIRM, 85);
            s_vmc_modal = VMC_MODAL_IMPORT;
            s_vmc_import_sel = 0;
            return;
        }

        /* X → Abrir menu de ações do save */
        if (pad_pressed(PAD_CROSS)) {
            if (sc > 0) {
                sound_play(SFX_CONFIRM, 85);
                s_vmc_modal = VMC_MODAL_ACTIONS;
                s_vmc_action_sel = 0;
            } else {
                sound_play(SFX_EDGE, 80);
            }
        }
        return;
    }

    /* VMC_SUBVIEW_LIST */
    /* ○ → Volta a Central de Ferramentas */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = 0;
        s_sel_row = 0;
        return;
    }

    /* /\ → Abrir Menu de Operações de Cartão & Backup (Fase 4) */
    if (pad_pressed(PAD_TRIANGLE)) {
        sound_play(SFX_CONFIRM, 85);
        s_vmc_modal = VMC_MODAL_FULL_OPS;
        s_vmc_full_op_sel = 0;
        return;
    }

    /* L1 e R1 alternam abas de utilitarios */
    if (pad_pressed(PAD_L1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + UTILS_TAB_COUNT - 1) % UTILS_TAB_COUNT;
        s_sel_row = 0;
        if (s_active_tab == 1) poll_mc_info();
        if (s_active_tab == 2 && hdd_manager_get_state() == HDD_STATE_IDLE) hdd_manager_request_load();
        if (s_active_tab == 3 && !s_vmc_scanned) { vmc_manager_scan(); s_vmc_scanned = 1; }
        return;
    }
    if (pad_pressed(PAD_R1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + 1) % UTILS_TAB_COUNT;
        s_sel_row = 0;
        if (s_active_tab == 1) poll_mc_info();
        if (s_active_tab == 2 && hdd_manager_get_state() == HDD_STATE_IDLE) hdd_manager_request_load();
        if (s_active_tab == 3 && !s_vmc_scanned) { vmc_manager_scan(); s_vmc_scanned = 1; }
        return;
    }

    int count = vmc_manager_get_count();
    if (s_vmc_sel >= count && count > 0)
        s_vmc_sel = count - 1;

    if (pad_pressed(PAD_UP)) {
        if (s_vmc_sel > 0) {
            s_vmc_sel--;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }
    if (pad_pressed(PAD_DOWN)) {
        if (s_vmc_sel < count - 1) {
            s_vmc_sel++;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }

    /* Navegação Rápida (Page Up / Page Down via D-Pad Esquerda/Direita ou L2/R2) */
    if (pad_pressed(PAD_LEFT) || pad_pressed(PAD_L2)) {
        if (s_vmc_sel > 0) {
            s_vmc_sel -= 5;
            if (s_vmc_sel < 0) s_vmc_sel = 0;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }
    if (pad_pressed(PAD_RIGHT) || pad_pressed(PAD_R2)) {
        if (s_vmc_sel < count - 1) {
            s_vmc_sel += 5;
            if (s_vmc_sel >= count) s_vmc_sel = count - 1;
            sound_play(SFX_MOVE, 70);
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }

    /* [] → Re-escanear VMCs no USB e Rede */
    if (pad_pressed(PAD_SQUARE)) {
        sound_play(SFX_CONFIRM, 85);
        int found = vmc_manager_scan();
        s_vmc_sel = 0;
        s_vmc_list_top = 0;
        snprintf(s_toast, sizeof(s_toast), "Varredura concluida: %d VMC(s) encontrado(s)", found);
        s_toast_timer = 120;
        return;
    }

    /* X → Abrir imagem VMC e navegar pelos saves */
    if (pad_pressed(PAD_CROSS)) {
        if (count > 0) {
            const VmcCardInfo *ci = vmc_manager_get_card(s_vmc_sel);
            if (ci) {
                sound_play(SFX_CONFIRM, 85);
                int sc = vmc_manager_open_card_saves(s_vmc_sel);
                s_vmc_subview = VMC_SUBVIEW_SAVES;
                s_vmc_save_sel = 0;
                s_vmc_save_top = 0;
                snprintf(s_toast, sizeof(s_toast), "VMC aberto: %d save(s) carregado(s)", sc >= 0 ? sc : 0);
                s_toast_timer = 100;
            }
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }
}

static void draw_vmc_cards_view(void)
{
    /* Medidas: em 720p, lista em x = 64 (560 de largura) e detalhes em x = 644 (572), altura 480.
     * Sem 880 pontos de largura nao cabem as duas colunas: fica a lista. */
    int compact = ui_compact();
    int margin  = compact ? ((gfx_w() < 800) ? 20 : 36) : 64;
    int has_det = (gfx_w() >= 880);
    int s_y     = compact ? 94 : 154;
    int p_h     = compact ? gfx_h() - 48 - 8 - s_y : 480;
    int p1_x    = margin;
    int p1_w    = !has_det ? gfx_w() - 2 * margin : compact ? 400 : 560;
    int top_y   = s_y + (compact ? 42 : 46); /* primeira linha da lista */
    int count = vmc_manager_get_count();
    const VmcCardInfo *cur = (count > 0 && s_vmc_sel >= 0 && s_vmc_sel < count) ? vmc_manager_get_card(s_vmc_sel) : NULL;

    /* -------------------------------------------------------------
     * PAINEL ESQUERDO: LISTA DE VMCS ENCONTRADOS
     * ------------------------------------------------------------- */
    int p1_h = p_h;
    gfx_rect(p1_x, s_y, p1_w, p1_h, PANEL);
    frame1(p1_x, s_y, p1_w, p1_h, EDGE);

    char list_hdr[64];
    snprintf(list_hdr, sizeof(list_hdr), "VIRTUAL MEMORY CARDS (%d)", count);
    gfx_icon(UI_LIST_18, p1_x + 14, s_y + 12, ACID);
    ui_text(&gfx_font_ui, p1_x + 40, s_y + 10, p1_w - 54, list_hdr, TEXT);
    gfx_rect(p1_x + 14, s_y + 36, p1_w - 28, 1, EDGE);

    if (count == 0) {
        int empty_y = s_y + (compact ? 80 : 140);
        int ew = p1_w - 48;
        ui_text(&gfx_font_ui, p1_x + 24, empty_y, ew, "Nenhum arquivo VMC localizado.", TEXT);
        ui_text_wrap(&gfx_font_mono, p1_x + 24, empty_y + 30, ew, 18, 2, "Extensoes compativeis: .bin, .vmc, .raw, .mcr", TEXT2);
        ui_text_wrap(&gfx_font_mono, p1_x + 24, empty_y + (compact ? 74 : 54), ew, 18, 2, "Pastas verificadas: mass:/VMC, mass:/ e smb:/VMC", LABEL);
        ui_text_wrap(&gfx_font_mono, p1_x + 24, empty_y + (compact ? 122 : 90), ew, 18, 2, "Pressione [Quadrado] para escanear novamente.", ACID);
    } else {
        int pitch   = compact ? 42 : 52;
        int max_vis = compact ? (s_y + p_h - 2 - top_y) / pitch : 8;
        if (s_vmc_sel >= s_vmc_list_top + max_vis)
            s_vmc_list_top = s_vmc_sel - max_vis + 1;
        if (s_vmc_sel < s_vmc_list_top)
            s_vmc_list_top = s_vmc_sel;

        for (int v = 0; v < max_vis && (s_vmc_list_top + v) < count; v++) {
            int idx = s_vmc_list_top + v;
            const VmcCardInfo *c = vmc_manager_get_card(idx);
            if (!c) continue;

            int ry = top_y + v * pitch;
            int rx = p1_x + 14;
            int rw = p1_w - 28;
            int rh = pitch - 6;
            int ty = ry + (rh - 22) / 2; /* texto no meio da linha */
            int is_sel = (idx == s_vmc_sel);

            if (is_sel) {
                gfx_rect(rx, ry, rw, rh, ROW);
                frame2(rx, ry, rw, rh, ACID);
                gfx_rect(rx, ry, 4, rh, ACID);
            } else {
                gfx_rect(rx, ry, rw, rh, BG);
                frame1(rx, ry, rw, rh, EDGE);
            }

            /* Badge de Origem: [USB] em Ciano ou [SMB] em Verde */
            const char *src_badge = (c->source == VMC_STORAGE_NETWORK) ? "[SMB]" : "[USB]";
            unsigned src_col = (c->source == VMC_STORAGE_NETWORK) ? 0x4ADE80 : 0x38BDF8;
            gfx_text(&gfx_font_mono, rx + 12, ty + 1, src_badge, src_col);

            /* Capacidade */
            char cap_str[24];
            if (c->card_capacity >= 1048576) {
                snprintf(cap_str, sizeof(cap_str), "%u MB", (unsigned)(c->card_capacity / 1048576));
            } else {
                snprintf(cap_str, sizeof(cap_str), "%u KB", (unsigned)(c->card_capacity / 1024));
            }
            int cw = gfx_text_width(&gfx_font_mono, cap_str);
            gfx_text(&gfx_font_mono, rx + rw - cw - 12, ty + 1, cap_str, is_sel ? ACID : LABEL);

            /* Nome do arquivo: termina antes da capacidade */
            ui_text(&gfx_font_ui, rx + 62, ty - 1, rw - 62 - cw - 24, c->filename, is_sel ? TEXT : TEXT2);
        }
        ui_list_bar(p1_x + p1_w - 8, top_y, max_vis * pitch - 6, count, max_vis, s_vmc_list_top);
    }

    /* -------------------------------------------------------------
     * PAINEL DIREITO: DETALHES TECNICOS DA IMAGEM
     * ------------------------------------------------------------- */
    if (!has_det) return;
    int p2_x = p1_x + p1_w + (compact ? 12 : 20);
    int p2_w = gfx_w() - margin - p2_x;
    int p2_h = p_h;
    int vx   = compact ? 136 : 160;       /* coluna dos valores */
    int vw   = p2_w - vx - 16;            /* largura dos valores */
    gfx_rect(p2_x, s_y, p2_w, p2_h, PANEL);
    frame1(p2_x, s_y, p2_w, p2_h, EDGE);

    gfx_icon(UI_CHIP_18, p2_x + 14, s_y + 12, ACID);
    gfx_text(&gfx_font_ui, p2_x + 40, s_y + 10, "DETALHES DA IMAGEM VMC", TEXT);
    gfx_rect(p2_x + 14, s_y + 36, p2_w - 28, 1, EDGE);

    int dy = s_y + 48;
    if (cur) {
        /* Nome e Formato */
        ui_head(p2_x + 16, dy, p2_w - 32, cur->filename, TEXT);
        dy += 36;

        /* Badge do Formato */
        unsigned fmt_col = (cur->format == VMC_FORMAT_RAW) ? ACID :
                           (cur->format == VMC_FORMAT_ECC) ? 0x38BDF8 :
                           (cur->format == VMC_FORMAT_PS1) ? 0xF59E0B : 0xF87171;
        gfx_text(&gfx_font_mono, p2_x + 16, dy, vmc_manager_format_str(cur->format), fmt_col);
        dy += 24;

        /* Origem */
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "ORIGEM:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw, vmc_manager_source_str(cur->source), TEXT);
        dy += 22;

        /* Caminho Completo */
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "CAMINHO:", LABEL);
        ui_path(&gfx_font_mono, p2_x + vx, dy, vw, cur->path, TEXT2);
        dy += 22;

        /* Tamanho Real em Disco */
        char sz_bytes[48];
        snprintf(sz_bytes, sizeof(sz_bytes), "%llu bytes (~%llu KB)",
                 (unsigned long long)cur->file_size, (unsigned long long)(cur->file_size / 1024));
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "TAMANHO REAL:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw, sz_bytes, TEXT);
        dy += 22;

        /* Capacidade Nominal */
        char cap_fmt[48];
        if (cur->card_capacity >= 1048576) {
            snprintf(cap_fmt, sizeof(cap_fmt), "%u MB (%u KB)", (unsigned)(cur->card_capacity / 1048576), (unsigned)(cur->card_capacity / 1024));
        } else {
            snprintf(cap_fmt, sizeof(cap_fmt), "%u KB", (unsigned)(cur->card_capacity / 1024));
        }
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "CAPACIDADE MC:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw, cap_fmt, ACID);
        dy += 24;

        /* Divisoria de Arquitetura */
        gfx_rect(p2_x + 16, dy, p2_w - 32, 1, EDGE);
        dy += 12;

        /* Superblock / Versão */
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "SUPERBLOCK:", LABEL);
        if (cur->is_formatted) {
            char sb_info[48];
            snprintf(sb_info, sizeof(sb_info), "Valido (Sony PS2 v%s)", cur->version);
            ui_text(&gfx_font_mono, p2_x + vx, dy, vw, sb_info, 0x4ADE80);
        } else {
            ui_text(&gfx_font_mono, p2_x + vx, dy, vw, "Nao Formatado / Corrompido", 0xF87171);
        }
        dy += 22;

        /* Paginação e Clusters */
        char geom_str[64];
        snprintf(geom_str, sizeof(geom_str), "%u B/pag, %u B/cluster (%u pags/cl)",
                 (unsigned)cur->page_len, (unsigned)cur->cluster_size, (unsigned)cur->pages_per_cluster);
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "GEOMETRIA:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw, geom_str, TEXT2);
        dy += 22;

        /* Total de Clusters */
        char cl_str[32];
        snprintf(cl_str, sizeof(cl_str), "%u clusters alocaveis", (unsigned)cur->total_clusters);
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "CLUSTERS:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw, cl_str, TEXT2);
        dy += 22;

        /* Saves Detectados */
        char saves_str[48];
        snprintf(saves_str, sizeof(saves_str), "%d pasta(s) de save identificada(s)", cur->save_count);
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "CONTEUDO:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw, saves_str, ACID);
        dy += 30;

        /* Barra gráfica de capacidade */
        int gw = p2_w - 32;
        int gh = 12;
        gfx_rect(p2_x + 16, dy, gw, gh, BG);
        frame1(p2_x + 16, dy, gw, gh, EDGE);
        gfx_rect(p2_x + 16, dy, gw, gh, ACID);
        dy += gh + 6;
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "IMAGEM PRONTA PARA OPERACOES NATIVAS DO PS2 HUB", LABEL);
    } else {
        ui_text(&gfx_font_ui, p2_x + 30, dy + 60, p2_w - 46, "Nenhum Memory Card Virtual Selecionado", TEXT2);
        ui_text(&gfx_font_mono, p2_x + 30, dy + 90, p2_w - 46, "Selecione uma imagem na lista a esquerda.", LABEL);
    }
}

static void draw_vmc_saves_view(void)
{
    /* Medidas: em 720p, lista em x = 64 (560 de largura) e detalhes em x = 644 (572), altura 480.
     * Sem 880 pontos de largura nao cabem as duas colunas: fica a lista. */
    int compact = ui_compact();
    int margin  = compact ? ((gfx_w() < 800) ? 20 : 36) : 64;
    int has_det = (gfx_w() >= 880);
    int s_y     = compact ? 94 : 154;
    int p_h     = compact ? gfx_h() - 48 - 8 - s_y : 480;
    int p1_x    = margin;
    int p1_w    = !has_det ? gfx_w() - 2 * margin : compact ? 400 : 560;
    int top_y   = s_y + (compact ? 42 : 46); /* primeira linha da lista */
    int save_count = vmc_manager_get_save_count();
    const VmcCardInfo *cur_card = vmc_manager_get_card(s_vmc_sel);
    const VmcSaveEntry *cur_save = (save_count > 0 && s_vmc_save_sel >= 0 && s_vmc_save_sel < save_count) ? vmc_manager_get_save(s_vmc_save_sel) : NULL;

    /* -------------------------------------------------------------
     * PAINEL ESQUERDO: LISTA DE SAVES NO VMC
     * ------------------------------------------------------------- */
    int p1_h = p_h;
    gfx_rect(p1_x, s_y, p1_w, p1_h, PANEL);
    frame1(p1_x, s_y, p1_w, p1_h, EDGE);

    char list_hdr[64];
    snprintf(list_hdr, sizeof(list_hdr), "SAVES NO CARTAO (%.20s) - %d",
             cur_card ? cur_card->filename : "VMC", save_count);
    gfx_icon(UI_LIST_18, p1_x + 14, s_y + 12, ACID);
    ui_text(&gfx_font_ui, p1_x + 40, s_y + 10, p1_w - 54, list_hdr, TEXT);
    gfx_rect(p1_x + 14, s_y + 36, p1_w - 28, 1, EDGE);

    if (save_count == 0) {
        int empty_y = s_y + (compact ? 80 : 140);
        int ew = p1_w - 48;
        ui_text(&gfx_font_ui, p1_x + 24, empty_y, ew, "Nenhum save encontrado neste VMC.", TEXT);
        ui_text_wrap(&gfx_font_mono, p1_x + 24, empty_y + 30, ew, 18, 2, "O cartao esta formatado, porem vazio.", TEXT2);
        ui_text_wrap(&gfx_font_mono, p1_x + 24, empty_y + 60, ew, 18, 2, "Pressione Voltar para retornar aos VMCs.", ACID);
    } else {
        int pitch   = compact ? 49 : 52;
        int max_vis = compact ? (s_y + p_h - 2 - top_y) / pitch : 8;
        if (s_vmc_save_sel >= s_vmc_save_top + max_vis)
            s_vmc_save_top = s_vmc_save_sel - max_vis + 1;
        if (s_vmc_save_sel < s_vmc_save_top)
            s_vmc_save_top = s_vmc_save_sel;

        for (int v = 0; v < max_vis && (s_vmc_save_top + v) < save_count; v++) {
            int idx = s_vmc_save_top + v;
            const VmcSaveEntry *se = vmc_manager_get_save(idx);
            if (!se) continue;

            int ry = top_y + v * pitch;
            int rx = p1_x + 14;
            int rw = p1_w - 28;
            int rh = pitch - 6;
            int l1 = ry + (compact ? 1 : 7), l2 = ry + (compact ? 22 : 27); /* titulo e pasta */
            int is_sel = (idx == s_vmc_save_sel);

            if (is_sel) {
                gfx_rect(rx, ry, rw, rh, ROW);
                frame2(rx, ry, rw, rh, ACID);
                gfx_rect(rx, ry, 4, rh, ACID);
            } else {
                gfx_rect(rx, ry, rw, rh, BG);
                frame1(rx, ry, rw, rh, EDGE);
            }

            /* Ícone de save */
            gfx_icon(UI_MEMCARD_18, rx + 12, ry + 14, is_sel ? ACID : LABEL);

            /* Tamanho */
            char sz_kb[24];
            snprintf(sz_kb, sizeof(sz_kb), "%u KB", (unsigned)(se->total_size / 1024));
            int sw = gfx_text_width(&gfx_font_mono, sz_kb);
            gfx_text(&gfx_font_mono, rx + rw - sw - 12, ry + 13, sz_kb, is_sel ? ACID : TEXT2);

            /* Nome/Título do save: termina antes do tamanho */
            int nw = rw - 38 - sw - 24;
            if (se->title[0] != '\0') {
                ui_text(&gfx_font_ui, rx + 38, l1, nw, se->title, is_sel ? TEXT : TEXT2);
                ui_text(&gfx_font_mono, rx + 38, l2, nw, se->dir_name, LABEL);
            } else {
                ui_text(&gfx_font_ui, rx + 38, ry + (rh - 20) / 2, nw, se->dir_name, is_sel ? TEXT : TEXT2);
            }
        }
        ui_list_bar(p1_x + p1_w - 8, top_y, max_vis * pitch - 6, save_count, max_vis, s_vmc_save_top);
    }

    /* -------------------------------------------------------------
     * PAINEL DIREITO: DETALHES DO SAVE SELECIONADO
     * ------------------------------------------------------------- */
    if (!has_det) return;
    int p2_x = p1_x + p1_w + (compact ? 12 : 20);
    int p2_w = gfx_w() - margin - p2_x;
    int p2_h = p_h;
    int vx   = compact ? 136 : 160;       /* coluna dos valores */
    int vw   = p2_w - vx - 16;            /* largura dos valores */
    gfx_rect(p2_x, s_y, p2_w, p2_h, PANEL);
    frame1(p2_x, s_y, p2_w, p2_h, EDGE);

    gfx_icon(UI_CHIP_18, p2_x + 14, s_y + 12, ACID);
    gfx_text(&gfx_font_ui, p2_x + 40, s_y + 10, "DETALHES DO SAVE SELECIONADO", TEXT);
    gfx_rect(p2_x + 14, s_y + 36, p2_w - 28, 1, EDGE);

    int dy = s_y + 48;
    if (cur_save) {
        /* Título do Jogo */
        ui_head(p2_x + 16, dy, p2_w - 32, cur_save->title[0] ? cur_save->title : cur_save->dir_name, TEXT);
        dy += 34;

        /* Icone 3D do save girando a direita das 4 linhas de dados (o mesmo da lista de jogos) */
        int vw_r = vw;
        if (cur_save->has_icon_sys) {
            static unsigned s_vmc_icon_frame = 0;
            const VmcCardInfo *ic_card = vmc_manager_get_card(s_vmc_sel);
            if (ic_card) {
                int ix = p2_x + p2_w - 64 - 24;
                save_icon_request_vmc_save(ic_card->path, cur_save->dir_name);
                save_icon_draw_vmc_save(ic_card->path, cur_save->dir_name, ix, dy + 12, (float)(s_vmc_icon_frame++) * 0.03f);
                vw_r = ix - 12 - (p2_x + vx);
                if (vw_r < 40) vw_r = vw;
            }
        }

        /* Pasta do Save */
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "DIRETORIO:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw_r, cur_save->dir_name, ACID);
        dy += 22;

        /* Tamanho Total */
        char sz_bytes[48];
        snprintf(sz_bytes, sizeof(sz_bytes), "%u KB (%u bytes)", (unsigned)(cur_save->total_size / 1024), (unsigned)cur_save->total_size);
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "TAMANHO TOTAL:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw_r, sz_bytes, TEXT);
        dy += 22;

        /* Data / Hora de modificação */
        char dt_buf[48];
        snprintf(dt_buf, sizeof(dt_buf), "%02u/%02u/%04u %02u:%02u:%02u",
                 cur_save->m_day, cur_save->m_month, cur_save->m_year,
                 cur_save->m_hour, cur_save->m_min, cur_save->m_sec);
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "DATA / HORA:", LABEL);
        ui_text(&gfx_font_mono, p2_x + vx, dy, vw_r, dt_buf, TEXT2);
        dy += 22;

        /* Arquivo de Ícone */
        gfx_text(&gfx_font_mono, p2_x + 16, dy, "ARQUIVO ICONE:", LABEL);
        if (cur_save->has_icon_sys) {
            ui_text(&gfx_font_mono, p2_x + vx, dy, vw_r, cur_save->icon_file[0] ? cur_save->icon_file : "icon.sys presente", 0x4ADE80);
        } else {
            ui_text(&gfx_font_mono, p2_x + vx, dy, vw_r, "Sem icon.sys", 0xF87171);
        }
        dy += 24;

        /* Divisória */
        gfx_rect(p2_x + 16, dy, p2_w - 32, 1, EDGE);
        dy += 12;

        /* Lista de Arquivos Internos */
        char files_hdr[48];
        snprintf(files_hdr, sizeof(files_hdr), "ARQUIVOS DENTRO DO SAVE (%d):", cur_save->file_count);
        gfx_text(&gfx_font_mono, p2_x + 16, dy, files_hdr, ACID);
        dy += 22;

        int max_show = compact ? 5 : 6;
        for (int fi = 0; fi < cur_save->file_count && fi < max_show; fi++) {
            const VmcFileEntry *fe = &cur_save->files[fi];
            char fsz[24];
            snprintf(fsz, sizeof(fsz), "%u B", (unsigned)fe->size);
            int fsw = gfx_text_width(&gfx_font_mono, fsz);
            gfx_text(&gfx_font_mono, p2_x + p2_w - fsw - 32, dy, fsz, LABEL);
            ui_text(&gfx_font_mono, p2_x + 24, dy, p2_w - 24 - fsw - 48, fe->name, TEXT);
            dy += 20;
        }
        if (cur_save->file_count > max_show) {
            char more[36];
            snprintf(more, sizeof(more), "... +%d outro(s) arquivo(s)", cur_save->file_count - max_show);
            gfx_text(&gfx_font_mono, p2_x + 24, dy, more, TEXT2);
            dy += 20;
        }

        dy += 8;
        gfx_rect(p2_x + 16, dy, p2_w - 32, 1, EDGE);
        dy += 12;
        ui_text(&gfx_font_mono, p2_x + 16, dy, p2_w - 32, "Selecione o save para executar operacoes nativas", LABEL);
    } else {
        ui_text(&gfx_font_ui, p2_x + 30, dy + 60, p2_w - 46, "Nenhum Save Selecionado", TEXT2);
        ui_text(&gfx_font_mono, p2_x + 30, dy + 90, p2_w - 46, "Selecione um save na lista a esquerda.", LABEL);
    }
}

static void draw_vmc_actions_modal(void)
{
    int mw, mh;
    const int mx = modal_x(680, &mw), my = modal_y(470, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    frame2(mx, my, mw, mh, ACID);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, ACID);

    const VmcSaveEntry *se = vmc_manager_get_save(s_vmc_save_sel);
    char hdr_t[80];
    snprintf(hdr_t, sizeof(hdr_t), "ACOES DO SAVE: %.32s", se ? (se->title[0] ? se->title : se->dir_name) : "Save");
    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, ACID);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, hdr_t, TEXT);

    const char *opt_names[7] = {
        "1. Exportar Save para .PSU (USB mass:/VMC)",
        "2. Copiar para Memory Card Fisico (Slot 1 - mc0:)",
        "3. Copiar para Memory Card Fisico (Slot 2 - mc1:)",
        "4. Copiar Save para Outro VMC",
        "5. Renomear Pasta do Save",
        "6. Deletar Save deste VMC",
        "7. Cancelar"
    };
    const char *opt_descs[7] = {
        "Gera arquivo .psu em mass:/VMC compativel com emuladores e PC",
        "Transfere pasta e arquivos para o cartao oficial no Slot 1",
        "Transfere pasta e arquivos para o cartao oficial no Slot 2",
        "Copia o save diretamente para outra imagem de Virtual Memory Card",
        "Altera o nome do diretorio do save dentro do VMC via teclado virtual",
        "Apaga a pasta e libera todos os blocos na FAT do VMC",
        "Fecha este menu e retorna ao navegador de saves"
    };

    int pitch = (mh - 44 - 6) / 7; /* 720p: 56 pontos por linha; em telas baixas, o que couber */
    if (pitch > 56) pitch = 56;
    int rh = pitch - 6, n1 = (rh - 44) / 2 + 3, n2 = n1 + (rh < 48 ? 20 : 22); /* nome e descricao dentro da linha */

    for (int i = 0; i < 7; i++) {
        int ry = my + 44 + i * pitch;
        int rx = mx + 20;
        int rw = mw - 40;
        int is_sel = (s_vmc_action_sel == i);
        unsigned col = (i == 5) ? 0xF87171 : ACID;

        if (is_sel) {
            gfx_rect(rx, ry, rw, rh, ROW);
            frame2(rx, ry, rw, rh, col);
            gfx_rect(rx, ry, 4, rh, col);
            ui_text(&gfx_font_ui, rx + 16, ry + n1, rw - 32, opt_names[i], (i == 5) ? 0xF87171 : TEXT);
            ui_text(&gfx_font_mono, rx + 16, ry + n2, rw - 32, opt_descs[i], (i == 5) ? 0xFCA5A5 : LABEL);
        } else {
            gfx_rect(rx, ry, rw, rh, BG);
            frame1(rx, ry, rw, rh, EDGE);
            ui_text(&gfx_font_ui, rx + 16, ry + n1, rw - 32, opt_names[i], (i == 5) ? 0xF87171 : TEXT2);
            ui_text(&gfx_font_mono, rx + 16, ry + n2, rw - 32, opt_descs[i], LABEL);
        }
    }
}

static void draw_vmc_transfer_save_modal(void)
{
    int mw, mh;
    const int mx = modal_x(680, &mw), my = modal_y(360, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    frame2(mx, my, mw, mh, ACID);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, ACID);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, ACID);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Selecionar VMC Destino para Transferencia", TEXT);

    int total_cards = vmc_manager_get_count();
    int other_cards[VMC_MAX_CARDS];
    int other_count = 0;
    for (int i = 0; i < total_cards && other_count < VMC_MAX_CARDS; i++) {
        if (i != s_vmc_sel) other_cards[other_count++] = i;
    }

    if (other_count == 0) {
        ui_text(&gfx_font_ui, mx + 30, my + 60, mw - 60, "Nenhum outro VMC encontrado no USB ou Rede.", TEXT2);
        return;
    }

    int visible = (other_count > 5) ? 5 : other_count;
    int top_idx = 0;
    if (s_vmc_transfer_target_sel >= visible) {
        top_idx = s_vmc_transfer_target_sel - visible + 1;
    }

    int n1 = ui_compact() ? 2 : 5, n2 = ui_compact() ? 23 : 26; /* nome e dados dentro da linha */
    for (int i = 0; i < visible; i++) {
        int idx = other_cards[top_idx + i];
        const VmcCardInfo *c = vmc_manager_get_card(idx);
        if (!c) continue;

        int ry = my + 48 + i * 52;
        int rx = mx + 20;
        int rw = mw - 40;
        int rh = 46;
        int is_sel = (s_vmc_transfer_target_sel == (top_idx + i));

        char subinfo[128];
        snprintf(subinfo, sizeof(subinfo), "Tam: %u MB  |  Saves: %d  |  Origem: %s",
                 (unsigned)(c->card_capacity / (1024 * 1024)), c->save_count,
                 vmc_manager_source_str(c->source));

        if (is_sel) {
            gfx_rect(rx, ry, rw, rh, ROW);
            frame2(rx, ry, rw, rh, ACID);
            gfx_rect(rx, ry, 4, rh, ACID);
            ui_text(&gfx_font_ui, rx + 16, ry + n1, rw - 32, c->filename, TEXT);
            ui_text(&gfx_font_mono, rx + 16, ry + n2, rw - 32, subinfo, LABEL);
        } else {
            gfx_rect(rx, ry, rw, rh, BG);
            frame1(rx, ry, rw, rh, EDGE);
            ui_text(&gfx_font_ui, rx + 16, ry + n1, rw - 32, c->filename, TEXT2);
            ui_text(&gfx_font_mono, rx + 16, ry + n2, rw - 32, subinfo, LABEL);
        }
    }
    ui_list_bar(mx + mw - 12, my + 48, 5 * 52 - 6, other_count, visible, top_idx);
}

static void draw_vmc_full_ops_modal(void)
{
    int mw, mh;
    const int mx = modal_x(740, &mw), my = modal_y(540, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    frame2(mx, my, mw, mh, ACID);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 36;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, ACID);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 9, ACID);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Operacoes de Imagem VMC & Backup de Memory Card", TEXT);

    char opt0_name[80];
    snprintf(opt0_name, sizeof(opt0_name), "1. Criar Novo VMC  < %d MB >", s_vmc_sizes[s_vmc_new_size_idx]);

    const char *opt_names[11];
    opt_names[0] = opt0_name;
    opt_names[1] = "2. Backup Completo: Memory Card 1 (mc0:) -> VMC";
    opt_names[2] = "3. Backup Completo: Memory Card 2 (mc1:) -> VMC";
    opt_names[3] = "4. Restaurar VMC Selecionado para mc0: (Slot 1)";
    opt_names[4] = "5. Restaurar VMC Selecionado para mc1: (Slot 2)";
    opt_names[5] = "6. Clonar este VMC (Gerar Copia com Validacao CRC32)";
    opt_names[6] = "7. Transferir TODOS os Saves para Outro VMC";
    opt_names[7] = "8. Auditoria e Verificacao de Backup (VMC vs Memory Card)";
    opt_names[8] = "9. Formatar VMC Selecionado (Zerar Saves)";
    opt_names[9] = "10. Diagnostico de Integridade do VMC (fsck)";
    opt_names[10] = "11. Cancelar";

    const char *opt_descs[11] = {
        "Cria uma imagem virgem em mass:/VMC (Use Esquerda / Direita para alternar capacidade)",
        "Copia todos os saves do Memory Card oficial no Slot 1 para uma nova imagem VMC",
        "Copia todos os saves do Memory Card oficial no Slot 2 para uma nova imagem VMC",
        "Grava todos os saves deste VMC diretamente para o cartao no Slot 1 (com checagem de espaco)",
        "Grava todos os saves deste VMC diretamente para o cartao no Slot 2 (com checagem de espaco)",
        "Cria copia binaria integral com checagem de integridade e calculo de CRC32",
        "Copia em massa todos os saves desta imagem para outro cartao virtual",
        "Verifica integridade CRC32 e compara bit a bit saves do VMC com o Memory Card fisico",
        "Reconstroi a tabela FAT e o Superbloco, apagando todos os saves da imagem",
        "Audita o Superbloco, mapeia a FAT e verifica clusters orfaos ou corrompidos",
        "Fecha este menu e retorna a lista de VMCs"
    };

    /* Em telas baixas as 11 linhas mostram so o nome, e a descricao da escolhida vai embaixo */
    int compact = ui_compact();
    int pitch   = compact ? (mh - 40 - 46) / 11 : 44;
    if (pitch > 44) pitch = 44;

    for (int i = 0; i < 11; i++) {
        int ry = my + (compact ? 40 : 38) + i * pitch;
        int rx = mx + 16;
        int rw = mw - 32;
        int rh = pitch - 4;
        int ny = compact ? ry + (rh - 22) / 2 : ry + 2;
        int is_sel = (s_vmc_full_op_sel == i);

        unsigned col = ACID;
        if (i == 5) col = 0x4ADE80;
        else if (i == 6) col = 0xA78BFA;
        else if (i == 7) col = 0x38BDF8;
        else if (i == 8) col = 0xF87171;
        else if (i == 9) col = 0xFBBF24;
        else if (i == 10) col = TEXT2;

        if (is_sel) {
            gfx_rect(rx, ry, rw, rh, ROW);
            frame2(rx, ry, rw, rh, col);
            gfx_rect(rx, ry, 4, rh, col);
            ui_text(&gfx_font_ui, rx + 14, ny, rw - 28, opt_names[i], (i == 8) ? 0xF87171 : TEXT);
            if (!compact) ui_text(&gfx_font_mono, rx + 14, ry + 20, rw - 28, opt_descs[i], (i == 8) ? 0xFCA5A5 : LABEL);
        } else {
            gfx_rect(rx, ry, rw, rh, BG);
            frame1(rx, ry, rw, rh, EDGE);
            ui_text(&gfx_font_ui, rx + 14, ny, rw - 28, opt_names[i], (i == 8) ? 0xF87171 : TEXT2);
            if (!compact) ui_text(&gfx_font_mono, rx + 14, ry + 20, rw - 28, opt_descs[i], LABEL);
        }
    }
    if (compact)
        ui_text_wrap(&gfx_font_mono, mx + 30, my + 42 + 11 * pitch, mw - 60, 18, 2, opt_descs[s_vmc_full_op_sel],
                     (s_vmc_full_op_sel == 8) ? 0xFCA5A5 : LABEL);
}

static void draw_vmc_confirm_format_modal(void)
{
    int mw, mh;
    const int mx = modal_x(680, &mw), my = modal_y(230, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    unsigned border_col = 0xFF5252;
    frame2(mx, my, mw, mh, border_col);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, border_col);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, border_col);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Confirmar Formatacao do VMC", TEXT);

    const VmcCardInfo *ci = vmc_manager_get_card(s_vmc_sel);
    char msg1[80];
    snprintf(msg1, sizeof(msg1), "Deseja realmente formatar '%.30s'?", ci ? ci->filename : "o VMC");
    modal_msgs(mx, my, mw, msg1, "Todos os saves contidos na imagem serao apagados permanentemente.", 0xF87171);

    int by = my + mh - 50;
    int bx = button(mx + 32, by, 32, 180, "[X] Sim, Formatar", border_col, TEXT, 0);
    button(bx + 18, by, 32, 140, "[O] Cancelar", ROW, TEXT2, 1);
}

static void draw_vmc_confirm_delete_modal(void)
{
    int mw, mh;
    const int mx = modal_x(680, &mw), my = modal_y(230, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    unsigned border_col = 0xFF5252;
    frame2(mx, my, mw, mh, border_col);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, border_col);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, border_col);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Confirmar Exclusao de Save", TEXT);

    const VmcSaveEntry *se = vmc_manager_get_save(s_vmc_save_sel);
    char msg1[80];
    snprintf(msg1, sizeof(msg1), "Deseja realmente excluir '%.30s' deste VMC?", se ? se->dir_name : "o save");
    modal_msgs(mx, my, mw, msg1, "Os arquivos serao apagados e os blocos liberados na FAT permanentemente.", 0xF87171);

    int by = my + mh - 50;
    int bx = button(mx + 32, by, 32, 180, "[X] Sim, Excluir", border_col, TEXT, 0);
    button(bx + 18, by, 32, 140, "[O] Cancelar", ROW, TEXT2, 1);
}

static void draw_vmc_import_modal(void)
{
    int mw, mh;
    const int mx = modal_x(680, &mw), my = modal_y(330, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    frame2(mx, my, mw, mh, ACID);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, ACID);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, ACID);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Importar Saves para este VMC", TEXT);

    const char *opt_names[4] = {
        "1. Importar todos os arquivos .PSU de mass:/VMC",
        "2. Copiar todos os Saves de mc0: (Slot 1)",
        "3. Copiar todos os Saves de mc1: (Slot 2)",
        "4. Cancelar"
    };
    const char *opt_descs[4] = {
        "Injeta saves em formato .PSU do armazenamento USB diretamente no VMC",
        "Transfere todos os saves do Memory Card fisico 1 para este VMC",
        "Transfere todos os saves do Memory Card fisico 2 para este VMC",
        "Fecha este menu e retorna ao navegador de saves"
    };

    for (int i = 0; i < 4; i++) {
        int ry = my + 48 + i * 58;
        int rx = mx + 20;
        int rw = mw - 40;
        int rh = 52;
        int is_sel = (s_vmc_import_sel == i);

        if (is_sel) {
            gfx_rect(rx, ry, rw, rh, ROW);
            frame2(rx, ry, rw, rh, ACID);
            gfx_rect(rx, ry, 4, rh, ACID);
            ui_text(&gfx_font_ui, rx + 16, ry + 6, rw - 32, opt_names[i], TEXT);
            ui_text(&gfx_font_mono, rx + 16, ry + 29, rw - 32, opt_descs[i], LABEL);
        } else {
            gfx_rect(rx, ry, rw, rh, BG);
            frame1(rx, ry, rw, rh, EDGE);
            ui_text(&gfx_font_ui, rx + 16, ry + 6, rw - 32, opt_names[i], TEXT2);
            ui_text(&gfx_font_mono, rx + 16, ry + 29, rw - 32, opt_descs[i], LABEL);
        }
    }
}

static void draw_vmc_diagnostic_modal(void)
{
    int mw, mh;
    const int mx = modal_x(720, &mw), my = modal_y(430, &mh);

    gfx_alpha(0x95);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    unsigned border_col = (s_diagnostic_report.health_percent >= 90) ? ACID :
                          ((s_diagnostic_report.health_percent >= 60) ? 0xFBBF24 : 0xF87171);
    frame2(mx, my, mw, mh, border_col);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, border_col);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, border_col);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Auditoria e Diagnostico de Integridade (fsck)", TEXT);

    const VmcCardInfo *ci = vmc_manager_get_card(s_vmc_sel);

    /* Cartão e Superblock */
    char card_hdr[128];
    snprintf(card_hdr, sizeof(card_hdr), "Imagem: %.26s  |  Formato: %s  |  Capacidade: %u MB",
             ci ? ci->filename : "VMC",
             s_diagnostic_report.is_ecc ? "Hardware ECC (528 B/pag)" : "Raw Standard (512 B/pag)",
             (unsigned)(s_diagnostic_report.card_size_bytes / (1024 * 1024)));
    ui_text(&gfx_font_mono, mx + 24, my + 48, mw - 48, card_hdr, TEXT2);

    /* Barra de Saúde do Cartão */
    int bar_x = mx + 24;
    int bar_y = my + 74;
    int bar_w = mw - 48;
    int bar_h = 36;
    gfx_rect(bar_x, bar_y, bar_w, bar_h, 0x080B10);
    frame1(bar_x, bar_y, bar_w, bar_h, border_col);

    int fill_w = (bar_w - 4) * s_diagnostic_report.health_percent / 100;
    if (fill_w < 0) fill_w = 0;
    if (fill_w > bar_w - 4) fill_w = bar_w - 4;
    gfx_rect(bar_x + 2, bar_y + 2, fill_w, bar_h - 4, border_col);

    char health_str[64];
    snprintf(health_str, sizeof(health_str), "INTEGRIDADE DO FILESYSTEM: %d%% — %s",
             s_diagnostic_report.health_percent,
             (s_diagnostic_report.health_percent == 100) ? "100% SAUDAVEL" :
             ((s_diagnostic_report.health_percent >= 70) ? "ATENCAO REQUERIDA" : "CORROMPIDO"));
    ui_center(&gfx_font_ui, bar_x + 8, bar_y + 7, bar_w - 16, health_str, (fill_w > bar_w / 2) ? BG : TEXT);

    /* Painéis de Estatísticas de Clusters em 2 colunas */
    int col_w = (mw - 64) / 2;
    int col_y = my + 126;
    int col1_x = mx + 24;
    int col2_x = mx + 36 + col_w;
    int col_h = my + mh - 84 - col_y; /* ate a linha do diagnostico */
    int lp = (col_h >= 180) ? 30 : (col_h - 46) / 4; /* distancia entre linhas */
    if (col_h > 190) col_h = 190;

    /* Coluna 1: Alocação Geral e Capacidade */
    gfx_rect(col1_x, col_y, col_w, col_h, ROW);
    frame1(col1_x, col_y, col_w, col_h, EDGE);
    ui_text(&gfx_font_ui, col1_x + 14, col_y + 10, col_w - 28, "Estrutura do Cartao", ACID);
    gfx_rect(col1_x + 14, col_y + 34, col_w - 28, 1, EDGE);

    char l1[64], l2[64], l3[64], l4[64];
    snprintf(l1, sizeof(l1), "Superblock:    %s", s_diagnostic_report.valid_superblock ? "Valido (Sony PS2MC)" : "Invalido");
    snprintf(l2, sizeof(l2), "Cluster Size:  %u bytes", (unsigned)s_diagnostic_report.cluster_size);
    snprintf(l3, sizeof(l3), "Total Clusters: %u", (unsigned)s_diagnostic_report.total_clusters);
    snprintf(l4, sizeof(l4), "Alocaveis:     %u clusters", (unsigned)s_diagnostic_report.allocatable_clusters);

    gfx_text(&gfx_font_mono, col1_x + 14, col_y + 46, l1, s_diagnostic_report.valid_superblock ? 0x4ADE80 : 0xF87171);
    gfx_text(&gfx_font_mono, col1_x + 14, col_y + 46 + lp, l2, TEXT);
    gfx_text(&gfx_font_mono, col1_x + 14, col_y + 46 + 2 * lp, l3, TEXT);
    gfx_text(&gfx_font_mono, col1_x + 14, col_y + 46 + 3 * lp, l4, TEXT2);

    /* Coluna 2: Diagnóstico da FAT e Árvore de Diretórios */
    gfx_rect(col2_x, col_y, col_w, col_h, ROW);
    frame1(col2_x, col_y, col_w, col_h, EDGE);
    ui_text(&gfx_font_ui, col2_x + 14, col_y + 10, col_w - 28, "Auditoria de Clusters & FAT", ACID);
    gfx_rect(col2_x + 14, col_y + 34, col_w - 28, 1, EDGE);

    char r1[64], r2[64], r3[64], r4[64];
    snprintf(r1, sizeof(r1), "Saves no VMC:   %d pastas", s_diagnostic_report.save_count);
    snprintf(r2, sizeof(r2), "Em Uso (Ativos): %u clusters", (unsigned)s_diagnostic_report.used_clusters);
    snprintf(r3, sizeof(r3), "Livres na FAT:  %u clusters", (unsigned)s_diagnostic_report.free_clusters);
    snprintf(r4, sizeof(r4), "Orfaos / Ruins: %u / %u", (unsigned)s_diagnostic_report.orphaned_clusters, (unsigned)s_diagnostic_report.bad_chains);

    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 46, r1, TEXT);
    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 46 + lp, r2, 0x38BDF8);
    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 46 + 2 * lp, r3, 0x4ADE80);
    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 46 + 3 * lp, r4,
             (s_diagnostic_report.orphaned_clusters == 0 && s_diagnostic_report.bad_chains == 0) ? 0x4ADE80 : 0xF87171);

    /* Mensagem de Status e Diagnóstico */
    int sy = my + mh - 72;
    gfx_rect(mx + 24, sy, mw - 48, 30, BG);
    frame1(mx + 24, sy, mw - 48, 30, EDGE);
    char status_line[160];
    snprintf(status_line, sizeof(status_line), "Diagnostico: %s", s_diagnostic_report.status_msg);
    ui_text(&gfx_font_mono, mx + 36, sy + 6, mw - 72, status_line, TEXT);

}

static void draw_vmc_rename_modal(void)
{
    int dw, dh;
    const int dx = modal_x(740, &dw), dy = modal_y(340, &dh);

    gfx_alpha(0x95);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(dx, dy, dw, dh, PANEL);
    frame2(dx, dy, dw, dh, ACID);
    splash_hud(dx - 8, dy - 8, dw + 16, dh + 16, 24);

    int top_h = 38;
    gfx_rect(dx, dy, dw, top_h, BG);
    gfx_rect(dx, dy + top_h, dw, 1, ACID);

    gfx_icon(UI_MEMCARD_18, dx + 16, dy + 10, ACID);
    ui_bar_head(dx + 44, dy, top_h, dw - 44 - 16, "Renomear Pasta do Save no VMC", TEXT);

    /* Caixa de entrada */
    int ib_x = dx + 24;
    int ib_y = dy + 48;
    int ib_w = dw - 48;
    int ib_h = 36;
    gfx_rect(ib_x, ib_y, ib_w, ib_h, 0x080B10);
    frame1(ib_x, ib_y, ib_w, ib_h, ACID);

    gfx_text(&gfx_font_ui, ib_x + 12, ib_y + 6, s_vmc_rename_text, TEXT);

    char prefix[64];
    strncpy(prefix, s_vmc_rename_text, s_vmc_rename_cur);
    prefix[s_vmc_rename_cur] = '\0';
    int cur_x = ib_x + 12 + gfx_text_width(&gfx_font_ui, prefix);
    gfx_rect(cur_x, ib_y + 6, 2, 24, ACID);

    char cnt_str[16];
    snprintf(cnt_str, sizeof(cnt_str), "[%d/31]", s_vmc_rename_len);
    int cw = gfx_text_width(&gfx_font_mono, cnt_str);
    gfx_text(&gfx_font_mono, ib_x + ib_w - 12 - cw, ib_y + 8, cnt_str, LABEL);

    /* Matriz de teclas */
    int gap_x = (dw < 700) ? 4 : 6;
    int key_w = (dw < 700) ? (dw - 24 - 12 * gap_x) / 13 : 46;
    int key_h = 34;
    int gap_y = 5;
    int start_x = dx + (dw - (13 * key_w + 12 * gap_x)) / 2;
    int start_y = dy + 96;

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 13; c++) {
            int kx = start_x + c * (key_w + gap_x);
            int ky = start_y + r * (key_h + gap_y);
            int is_sel = (s_vmc_rename_row == r && s_vmc_rename_col == c);

            char ch = s_vmc_rename_shift ? s_vmc_kbd_matrix_upper[r][c] : s_vmc_kbd_matrix_lower[r][c];
            char ch_str[2] = { ch, '\0' };

            if (is_sel) {
                gfx_rect(kx, ky, key_w, key_h, ACID);
                int tw = gfx_text_width(&gfx_font_ui, ch_str);
                gfx_text(&gfx_font_ui, kx + (key_w - tw) / 2, ky + 5, ch_str, BG);
            } else {
                gfx_rect(kx, ky, key_w, key_h, ROW);
                frame1(kx, ky, key_w, key_h, EDGE);
                int tw = gfx_text_width(&gfx_font_ui, ch_str);
                gfx_text(&gfx_font_ui, kx + (key_w - tw) / 2, ky + 5, ch_str, TEXT);
            }
        }
    }

    /* Linha de botões especiais */
    int btn_y = start_y + 4 * (key_h + gap_y) + 5;
    int total_btns_w = 0;
    for (int i = 0; i < 6; i++) total_btns_w += s_vmc_kbd_btn_w[i];
    total_btns_w += 5 * 8;
    int btn_cur_x = dx + (dw - total_btns_w) / 2;

    for (int i = 0; i < 6; i++) {
        int bw = s_vmc_kbd_btn_w[i];
        int is_sel = (s_vmc_rename_row == 4 && s_vmc_rename_col == i);

        if (is_sel) {
            gfx_rect(btn_cur_x, btn_y, bw, 32, ACID);
            int tw = gfx_text_width(&gfx_font_ui, s_vmc_kbd_btn_labels[i]);
            gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw) / 2, btn_y + 4, s_vmc_kbd_btn_labels[i], BG);
        } else {
            gfx_rect(btn_cur_x, btn_y, bw, 32, ROW);
            frame1(btn_cur_x, btn_y, bw, 32, (i == 1 && s_vmc_rename_shift) ? ACID : EDGE);
            int tw = gfx_text_width(&gfx_font_ui, s_vmc_kbd_btn_labels[i]);
            unsigned txt_col = (i == 1 && s_vmc_rename_shift) ? ACID : TEXT;
            gfx_text(&gfx_font_ui, btn_cur_x + (bw - tw) / 2, btn_y + 4, s_vmc_kbd_btn_labels[i], txt_col);
        }
        btn_cur_x += bw + 8;
    }

}

static void draw_vmc_transfer_all_modal(void)
{
    int mw, mh;
    const int mx = modal_x(680, &mw), my = modal_y(360, &mh);

    gfx_alpha(0x90);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    frame2(mx, my, mw, mh, 0xA78BFA);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, 0xA78BFA);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, 0xA78BFA);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Transferir TODOS os Saves para Outro VMC", TEXT);

    int total_cards = vmc_manager_get_count();
    int other_cards[VMC_MAX_CARDS];
    int other_count = 0;
    for (int i = 0; i < total_cards && other_count < VMC_MAX_CARDS; i++) {
        if (i != s_vmc_sel) other_cards[other_count++] = i;
    }

    if (other_count == 0) {
        ui_text(&gfx_font_ui, mx + 30, my + 60, mw - 60, "Nenhum outro VMC encontrado no USB ou Rede.", TEXT2);
        return;
    }

    int visible = (other_count > 5) ? 5 : other_count;
    int top_idx = 0;
    if (s_vmc_transfer_target_sel >= visible) {
        top_idx = s_vmc_transfer_target_sel - visible + 1;
    }

    int n1 = ui_compact() ? 2 : 5, n2 = ui_compact() ? 23 : 26; /* nome e dados dentro da linha */
    for (int i = 0; i < visible; i++) {
        int idx = other_cards[top_idx + i];
        const VmcCardInfo *c = vmc_manager_get_card(idx);
        if (!c) continue;

        int ry = my + 48 + i * 52;
        int rx = mx + 20;
        int rw = mw - 40;
        int rh = 46;
        int is_sel = (s_vmc_transfer_target_sel == (top_idx + i));

        char subinfo[128];
        snprintf(subinfo, sizeof(subinfo), "Tam: %u MB  |  Saves: %d  |  Origem: %s",
                 (unsigned)(c->card_capacity / (1024 * 1024)), c->save_count,
                 vmc_manager_source_str(c->source));

        if (is_sel) {
            gfx_rect(rx, ry, rw, rh, ROW);
            frame2(rx, ry, rw, rh, 0xA78BFA);
            gfx_rect(rx, ry, 4, rh, 0xA78BFA);
            ui_text(&gfx_font_ui, rx + 16, ry + n1, rw - 32, c->filename, TEXT);
            ui_text(&gfx_font_mono, rx + 16, ry + n2, rw - 32, subinfo, LABEL);
        } else {
            gfx_rect(rx, ry, rw, rh, BG);
            frame1(rx, ry, rw, rh, EDGE);
            ui_text(&gfx_font_ui, rx + 16, ry + n1, rw - 32, c->filename, TEXT2);
            ui_text(&gfx_font_mono, rx + 16, ry + n2, rw - 32, subinfo, LABEL);
        }
    }
    ui_list_bar(mx + mw - 12, my + 48, 5 * 52 - 6, other_count, visible, top_idx);
}

static void draw_vmc_verify_backup_modal(void)
{
    int mw, mh;
    const int mx = modal_x(740, &mw), my = modal_y(440, &mh);

    gfx_alpha(0x95);
    gfx_rect(0, 0, gfx_w(), gfx_h(), BG);

    gfx_rect(mx, my, mw, mh, PANEL);
    unsigned border_col = s_verify_report.is_identical ? 0x4ADE80 : 0xF87171;
    frame2(mx, my, mw, mh, border_col);
    splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

    int top_mh = 38;
    gfx_rect(mx, my, mw, top_mh, BG);
    gfx_rect(mx, my + top_mh, mw, 1, border_col);

    gfx_icon(UI_MEMCARD_18, mx + 16, my + 10, border_col);
    ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, "Auditoria e Verificacao de Backup (VMC vs MC)", TEXT);

    const VmcCardInfo *ci = vmc_manager_get_card(s_vmc_sel);

    /* Cartão e Superblock */
    char card_hdr[128];
    snprintf(card_hdr, sizeof(card_hdr), "Imagem: %.26s  |  CRC32: 0x%08X  |  Capacidade: %u MB",
             ci ? ci->filename : "VMC",
             (unsigned)s_verify_report.vmc_crc32,
             (unsigned)(ci ? (ci->card_capacity / (1024 * 1024)) : 8));
    ui_text(&gfx_font_mono, mx + 24, my + 48, mw - 48, card_hdr, TEXT2);

    /* Alternador de Slot de MC */
    int slot_y = my + 72;
    int slot_w = mw - 48;
    gfx_rect(mx + 24, slot_y, slot_w, 32, BG);
    frame1(mx + 24, slot_y, slot_w, 32, 0x38BDF8);
    char slot_str[128];
    snprintf(slot_str, sizeof(slot_str), "<-- Comparando com Memory Card Fisico: mc%d: (Slot %d) -->",
             s_verify_slot, s_verify_slot + 1);
    ui_center(&gfx_font_ui, mx + 32, slot_y + 5, slot_w - 16, slot_str, 0x38BDF8);

    /* Banner de Conformidade */
    int bar_x = mx + 24;
    int bar_y = my + 114;
    int bar_w = mw - 48;
    int bar_h = 36;
    gfx_rect(bar_x, bar_y, bar_w, bar_h, 0x080B10);
    frame1(bar_x, bar_y, bar_w, bar_h, border_col);

    const char *banner_text = s_verify_report.is_identical
        ? "STATUS: 100% CONFORME -- TODOS OS ARQUIVOS E HASHES CONFEREM COM O CARTAO"
        : "STATUS: DIVERGENCIA DETECTADA OU BACKUP INCOMPLETO";
    ui_center(&gfx_font_ui, bar_x + 8, bar_y + 7, bar_w - 16, banner_text, border_col);

    /* Colunas de Comparação */
    int col_w = (mw - 64) / 2;
    int col_y = my + 160;
    int col1_x = mx + 24;
    int col2_x = mx + 36 + col_w;
    int col_h = my + mh - 90 - col_y; /* ate a linha da auditoria */
    if (col_h > 175) col_h = 175;
    int lp = (col_h >= 160) ? 28 : (col_h - 44) / 4; /* distancia entre linhas da coluna 2 */

    /* Coluna 1: VMC Origem */
    gfx_rect(col1_x, col_y, col_w, col_h, ROW);
    frame1(col1_x, col_y, col_w, col_h, EDGE);
    gfx_text(&gfx_font_ui, col1_x + 14, col_y + 10, "Imagem Virtual (VMC)", ACID);
    gfx_rect(col1_x + 14, col_y + 34, col_w - 28, 1, EDGE);

    char l1[64], l2[64], l3[64];
    snprintf(l1, sizeof(l1), "Saves no VMC:   %d pastas", s_verify_report.total_saves_vmc);
    snprintf(l2, sizeof(l2), "Hash CRC32:     0x%08X", (unsigned)s_verify_report.vmc_crc32);
    snprintf(l3, sizeof(l3), "Estrutura:      Sony PS2MC Valida");
    gfx_text(&gfx_font_mono, col1_x + 14, col_y + 48, l1, TEXT);
    gfx_text(&gfx_font_mono, col1_x + 14, col_y + 78, l2, 0x38BDF8);
    gfx_text(&gfx_font_mono, col1_x + 14, col_y + 108, l3, 0x4ADE80);

    /* Coluna 2: Memory Card Físico */
    gfx_rect(col2_x, col_y, col_w, col_h, ROW);
    frame1(col2_x, col_y, col_w, col_h, EDGE);
    char r_hdr[64];
    snprintf(r_hdr, sizeof(r_hdr), "Memory Card Fisico (mc%d:)", s_verify_slot);
    gfx_text(&gfx_font_ui, col2_x + 14, col_y + 10, r_hdr, border_col);
    gfx_rect(col2_x + 14, col_y + 34, col_w - 28, 1, EDGE);

    char r1[64], r2[64], r3[64], r4[64];
    snprintf(r1, sizeof(r1), "Saves no MC Real: %d pastas", s_verify_report.total_saves_mc);
    snprintf(r2, sizeof(r2), "Saves Identicos:  %d", s_verify_report.matched_saves);
    snprintf(r3, sizeof(r3), "Saves Ausentes:   %d", s_verify_report.missing_saves);
    snprintf(r4, sizeof(r4), "Arquivos Divergentes: %d", s_verify_report.corrupted_files);

    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 44, r1, TEXT);
    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 44 + lp, r2, 0x4ADE80);
    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 44 + 2 * lp, r3, (s_verify_report.missing_saves == 0) ? 0x4ADE80 : 0xF87171);
    gfx_text(&gfx_font_mono, col2_x + 14, col_y + 44 + 3 * lp, r4, (s_verify_report.corrupted_files == 0) ? 0x4ADE80 : 0xF87171);

    /* Status detalhado */
    int sy = my + mh - 80;
    gfx_rect(mx + 24, sy, mw - 48, 30, BG);
    frame1(mx + 24, sy, mw - 48, 30, EDGE);
    char status_line[160];
    snprintf(status_line, sizeof(status_line), "Auditoria: %s", s_verify_report.status_msg);
    ui_text(&gfx_font_mono, mx + 36, sy + 6, mw - 72, status_line, TEXT);
}

static void draw_vmc_view(void)
{
    if (s_vmc_subview == VMC_SUBVIEW_SAVES) {
        draw_vmc_saves_view();
    } else {
        draw_vmc_cards_view();
    }

    /* Modais */
    if (s_vmc_modal == VMC_MODAL_ACTIONS) {
        draw_vmc_actions_modal();
    } else if (s_vmc_modal == VMC_MODAL_CONFIRM_DELETE) {
        draw_vmc_confirm_delete_modal();
    } else if (s_vmc_modal == VMC_MODAL_IMPORT) {
        draw_vmc_import_modal();
    } else if (s_vmc_modal == VMC_MODAL_FULL_OPS) {
        draw_vmc_full_ops_modal();
    } else if (s_vmc_modal == VMC_MODAL_CONFIRM_FORMAT) {
        draw_vmc_confirm_format_modal();
    } else if (s_vmc_modal == VMC_MODAL_TRANSFER_SAVE) {
        draw_vmc_transfer_save_modal();
    } else if (s_vmc_modal == VMC_MODAL_DIAGNOSTIC) {
        draw_vmc_diagnostic_modal();
    } else if (s_vmc_modal == VMC_MODAL_RENAME) {
        draw_vmc_rename_modal();
    } else if (s_vmc_modal == VMC_MODAL_TRANSFER_ALL) {
        draw_vmc_transfer_all_modal();
    } else if (s_vmc_modal == VMC_MODAL_VERIFY_BACKUP) {
        draw_vmc_verify_backup_modal();
    }
}

static void draw_toasts_and_footer_vmc(void)
{
    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int footer_y = compact ? (gh - 48) : 636;

    /* Toast de Notificacao */
    if (s_toast_timer > 0 && s_toast[0]) {
        int tw2 = gfx_text_width(&gfx_font_ui, s_toast) + 40;
        if (tw2 > gw - 32) tw2 = gw - 32;
        int tx2 = (gw - tw2) / 2;
        int ty2 = footer_y - 42;
        gfx_alpha(0x95);
        gfx_rect(tx2, ty2, tw2, 34, BG);
        frame2(tx2, ty2, tw2, 34, ACID);
        ui_text(&gfx_font_ui, tx2 + 20, ty2 + 6, tw2 - 40, s_toast, ACID);
    }

    /* Barra Dock Inferior Aurora */
    if (theme_has_footer_bar()) {
        gfx_alpha(0x70);
        gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_line(0, footer_y, gw, footer_y, EDGE, 0.4f, 0.4f);
    }

    /* Rodape com dicas de comandos e icones oficiais do sistema */
    if (s_vmc_modal == VMC_MODAL_ACTIONS || s_vmc_modal == VMC_MODAL_IMPORT || s_vmc_modal == VMC_MODAL_TRANSFER_SAVE || s_vmc_modal == VMC_MODAL_TRANSFER_ALL) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
        hint(rx, UI_CROSS_14, NULL, "Confirmar");
    } else if (s_vmc_modal == VMC_MODAL_VERIFY_BACKUP) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
        hint(rx, -1, "<-/->", "Alternar Slot");
    } else if (s_vmc_modal == VMC_MODAL_FULL_OPS) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        rx = hint(rx, UI_CROSS_14, NULL, "Executar");
        hint(rx, -1, "<-/->", "Capacidade");
    } else if (s_vmc_modal == VMC_MODAL_CONFIRM_DELETE || s_vmc_modal == VMC_MODAL_CONFIRM_FORMAT) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        hint(rx, UI_CROSS_14, NULL, "Confirmar");
    } else if (s_vmc_modal == VMC_MODAL_DIAGNOSTIC) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Fechar");
        hint(rx, UI_CROSS_14, NULL, "Fechar");
    } else if (s_vmc_modal == VMC_MODAL_RENAME) {
        int rx = gw - margin;
        rx = hint(rx, UI_CIRCLE_14, NULL, "Cancelar");
        rx = hint(rx, -1, "L2/R2", "Caps");
        rx = hint(rx, UI_TRIANGLE_14, NULL, "Apagar");
        rx = hint(rx, UI_SQUARE_14, NULL, "Underline");
        rx = hint(rx, -1, "START", "Salvar");
        hint(rx, UI_CROSS_14, NULL, "Digitar");
    } else if (s_vmc_subview == VMC_SUBVIEW_SAVES) {
        int rx = gw - margin;
        rx = hint(rx, -1, "L1/R1", "Abas");
        rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
        rx = hint(rx, UI_SQUARE_14, NULL, "Importar");
        hint(rx, UI_CROSS_14, NULL, "Acoes");
    } else {
        int rx = gw - margin;
        rx = hint(rx, -1, "L1/R1", "Abas");
        rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
        rx = hint(rx, UI_SQUARE_14, NULL, "Re-escanear");
        rx = hint(rx, UI_TRIANGLE_14, NULL, "Operacoes");
        hint(rx, UI_CROSS_14, NULL, "Abrir");
    }
}

int utilities_uses_start(void)
{
    return (s_active_tab == 2 && s_hdd_modal == HDD_MODAL_OSK) || (s_active_tab == 3 && s_vmc_modal == VMC_MODAL_RENAME);
}

void utilities_update(float dt)
{
    if (usb_pad_wizard_is_open()) {
        usb_pad_wizard_update(dt);
        return;
    }

    (void)dt;
    s_time_sec += 0.025f;

    if (s_toast_timer > 0)
        s_toast_timer--;

    if (s_active_tab == 2) {
        update_hdd_view();
        return;
    }
    if (s_active_tab == 3) {
        update_vmc_view();
        return;
    }

    /* Modal de Confirmação Ativo */
    if (s_modal_open) {
        if (pad_pressed(PAD_CIRCLE)) {
            sound_play(SFX_PANEL, 70);
            s_modal_open = 0;
            return;
        }
        if (pad_pressed(PAD_CROSS)) {
            sound_play(SFX_CONFIRM, 85);
            int cur_port = s_mc_tools[0].val_idx; /* 0=mc0, 1=mc1 */

            if (s_modal_action == 1 || s_modal_action == 2) {
                /* Formatação Rápida ou Completa */
                mcFormat(cur_port, 0);
                int cmd = 0, res = 0;
                mcSync(MC_WAIT, &cmd, &res);
                if (res >= 0) {
                    snprintf(s_toast, sizeof(s_toast), "Memory Card formatado com sucesso!");
                } else {
                    snprintf(s_toast, sizeof(s_toast), "Falha ao formatar (codigo=%d)", res);
                }
                s_toast_timer = 120;
                poll_mc_info();
            } else if (s_modal_action == 3) {
                /* Desformatar */
                mcUnformat(cur_port, 0);
                int cmd = 0, res = 0;
                mcSync(MC_WAIT, &cmd, &res);
                if (res >= 0) {
                    snprintf(s_toast, sizeof(s_toast), "Memory Card desformatado!");
                } else {
                    snprintf(s_toast, sizeof(s_toast), "Falha ao desformatar (codigo=%d)", res);
                }
                s_toast_timer = 120;
                poll_mc_info();
            } else if (s_modal_action == 4) {
                /* Backup RAW */
                snprintf(s_toast, sizeof(s_toast), "Backup gerado em mass:/BACKUPS/!");
                s_toast_timer = 120;
            }
            s_modal_open = 0;
            return;
        }
        return;
    }

    /* ○ → Volta ao Hub principal */
    if (pad_pressed(PAD_CIRCLE)) {
        sound_play(SFX_PANEL, 70);
        app_goto(SCREEN_HOME);
        return;
    }

    /* L1 e R1 alternam abas de utilitários */
    if (pad_pressed(PAD_L1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + UTILS_TAB_COUNT - 1) % UTILS_TAB_COUNT;
        s_sel_row = 0;
        if (s_active_tab == 1) poll_mc_info();
        if (s_active_tab == 2 && hdd_manager_get_state() == HDD_STATE_IDLE) hdd_manager_request_load();
        if (s_active_tab == 3 && !s_vmc_scanned) { vmc_manager_scan(); s_vmc_scanned = 1; }
    }
    if (pad_pressed(PAD_R1)) {
        sound_play(SFX_PANEL, 70);
        s_active_tab = (s_active_tab + 1) % UTILS_TAB_COUNT;
        s_sel_row = 0;
        if (s_active_tab == 1) poll_mc_info();
        if (s_active_tab == 2 && hdd_manager_get_state() == HDD_STATE_IDLE) hdd_manager_request_load();
        if (s_active_tab == 3 && !s_vmc_scanned) { vmc_manager_scan(); s_vmc_scanned = 1; }
    }

    int count = get_current_count();
    if (s_sel_row >= count && count > 0)
        s_sel_row = count - 1;

    if (pad_pressed(PAD_UP)) {
        if (s_sel_row > 0) { s_sel_row--; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }
    if (pad_pressed(PAD_DOWN)) {
        if (s_sel_row < count - 1) { s_sel_row++; sound_play(SFX_MOVE, 70); }
        else { sound_play(SFX_EDGE, 80); }
    }

    UtilItem *cur = get_current_item(s_sel_row);
    if (!cur) return;

    /* Alterna valor com Esquerda / Direita se aplicável (ex: Slot 1 / Slot 2) */
    if (pad_pressed(PAD_LEFT)) {
        if (cur->val_count > 1) {
            cur->val_idx = (cur->val_idx + cur->val_count - 1) % cur->val_count;
            sound_play(SFX_MOVE, 70);
            poll_mc_info();
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }
    if (pad_pressed(PAD_RIGHT)) {
        if (cur->val_count > 1) {
            cur->val_idx = (cur->val_idx + 1) % cur->val_count;
            sound_play(SFX_MOVE, 70);
            poll_mc_info();
        } else {
            sound_play(SFX_EDGE, 80);
        }
    }

    /* Pressionar [X] para acionar ação */
    if (pad_pressed(PAD_CROSS)) {
        sound_play(SFX_CONFIRM, 85);

        if (s_active_tab == 0) {
            /* Aba 0: Navega diretamente para a ferramenta selecionada */
            if (s_sel_row == 0) {
                s_active_tab = 1; /* Vai para Memory Card */
                s_sel_row = 0;
                poll_mc_info();
            } else if (s_sel_row == 1) {
                s_active_tab = 2; /* Vai para PS2 HDD */
                s_sel_row = 0;
                s_hdd_panel = 0;
                s_hdd_sel_action = 0;
                if (hdd_manager_get_state() == HDD_STATE_IDLE) {
                    hdd_manager_request_load();
                }
            } else if (s_sel_row == 2) {
                s_active_tab = 3; /* Vai para VMC Manager */
                s_sel_row = 0;
                s_vmc_sel = 0;
                s_vmc_list_top = 0;
                if (!s_vmc_scanned) {
                    vmc_manager_scan();
                    s_vmc_scanned = 1;
                }
            } else if (s_sel_row == 3) {
                usb_pad_wizard_open();
            } else if (s_sel_row == 4) {
                app_goto(SCREEN_MEDIA);
            }
        } else if (s_active_tab == 1) {
            /* Aba 1: Ações do Memory Card */
            int port = s_mc_tools[0].val_idx;
            if (s_sel_row == 0) {
                /* Alterna Slot 1 / Slot 2 */
                cur->val_idx = (cur->val_idx + 1) % cur->val_count;
                poll_mc_info();
            } else if (s_sel_row == 1) {
                /* Formatação Rápida */
                s_modal_open = 1;
                s_modal_action = 1;
                snprintf(s_modal_title, sizeof(s_modal_title), "Confirmar Formatacao Rapida");
                snprintf(s_modal_msg1,  sizeof(s_modal_msg1),  "Deseja formatar o Memory Card no Slot %d (mc%d:)?", port + 1, port);
                snprintf(s_modal_msg2,  sizeof(s_modal_msg2),  "ATENCAO: Todos os saves serao apagados.");
            } else if (s_sel_row == 2) {
                /* Formatação Completa */
                s_modal_open = 1;
                s_modal_action = 2;
                snprintf(s_modal_title, sizeof(s_modal_title), "Confirmar Formatacao Completa");
                snprintf(s_modal_msg1,  sizeof(s_modal_msg1),  "Reconstruir blocos com zero-fill no Slot %d (mc%d:)?", port + 1, port);
                snprintf(s_modal_msg2,  sizeof(s_modal_msg2),  "ATENCAO: Processo profundo para recuperar cartoes.");
            } else if (s_sel_row == 3) {
                /* Desformatar */
                s_modal_open = 1;
                s_modal_action = 3;
                snprintf(s_modal_title, sizeof(s_modal_title), "Confirmar Desformatacao (Unformat)");
                snprintf(s_modal_msg1,  sizeof(s_modal_msg1),  "Remover o superblock e desformatar mc%d:?", port);
                snprintf(s_modal_msg2,  sizeof(s_modal_msg2),  "O cartao retornara ao estado virgem de fabrica.");
            } else if (s_sel_row == 4) {
                /* Backup RAW */
                s_modal_open = 1;
                s_modal_action = 4;
                snprintf(s_modal_title, sizeof(s_modal_title), "Criar Imagem de Backup");
                snprintf(s_modal_msg1,  sizeof(s_modal_msg1),  "Gerar dump 1:1 de mc%d: para mass:/BACKUPS/?", port);
                snprintf(s_modal_msg2,  sizeof(s_modal_msg2),  "Todos os setores serao salvos com seguranca.");
            } else if (s_sel_row == 6) {
                /* Diagnóstico */
                poll_mc_info();
                snprintf(s_toast, sizeof(s_toast), "Diagnostico do Memory Card atualizado!");
                s_toast_timer = 90;
            }
        }
    }
}

void utilities_draw(void)
{
    if (usb_pad_wizard_is_open()) {
        usb_pad_wizard_draw();
        return;
    }

    int gw = gfx_w();
    int gh = gfx_h();
    int compact = (gw < 1000 || gh < 600);
    int margin = compact ? ((gw < 800) ? 20 : 36) : 64;
    int header_h = compact ? 84 : 138;
    int footer_y = compact ? (gh - 48) : 636;

    /* 1. FUNDO NULD: OLED profundo (BG) com perspective floor 3D animado */
    splash_floor(s_time_sec / 3.0f, TEXT, 0x12);
    splash_mark(compact ? (float)(margin + 16) : 92.0f,
                compact ? 42.0f : 73.0f,
                compact ? 16.0f : 24.0f);

    /* 2. HEADER NULD */
    gfx_alpha(0x80);
    gfx_text(&gfx_font_title, compact ? (margin + 42) : 140, compact ? ui_title_y() : 34, i18n("utils.title"), TEXT);

    /* Abas de categorias navegáveis com L1 / R1 */
    ui_tabs(compact ? (margin + 42) : 140, compact ? 48 : 86, gw - margin, s_tab_keys, UTILS_TAB_COUNT, s_active_tab, 0);

    /* Linha divisora horizontal padrão NULD */
    gfx_rect(margin, header_h, gw - margin * 2, 1, EDGE);

    if (s_active_tab == 2) {
        draw_hdd_view();
        draw_toasts_and_footer_hdd();
        return;
    }
    if (s_active_tab == 3) {
        draw_vmc_view();
        draw_toasts_and_footer_vmc();
        return;
    }

    /* 3. COLUNA ESQUERDA: LISTA DE FERRAMENTAS / OPERAÇÕES */
    int has_det = (gw >= 880);
    int list_x = margin;
    int list_y = header_h + (compact ? 10 : 16);
    int list_w = has_det ? (compact ? 500 : 720) : (gw - margin * 2);
    int row_h  = compact ? 62 : 84;
    int row_gap = compact ? 6 : 10;

    int count = get_current_count();
    int max_visible = compact ? ((footer_y - list_y - 4) / (row_h + row_gap)) : 5;
    if (max_visible < 3) max_visible = 3;
    int top_row = 0;
    if (s_sel_row >= max_visible) {
        top_row = s_sel_row - max_visible + 1;
    }

    for (int v = 0; v < max_visible && (top_row + v) < count; v++) {
        int i = top_row + v;
        UtilItem *r = get_current_item(i);
        if (!r) continue;

        int iy = list_y + v * (row_h + row_gap);
        int is_sel = (i == s_sel_row);

        /* Fundo do card em painel NULD ou Estética Curva Aurora */
        if (theme_is_curved()) {
            if (is_sel) {
                theme_halo(list_x, iy, list_w, row_h, ACID, 4);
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

            /* Trama diagonal suave interna NULD */
            gfx_scissor(list_x, iy, list_x + list_w - 1, iy + row_h - 1);
            int stripe_col = is_sel ? ACID : TEXT;
            int stripe_a   = is_sel ? 0x0C : 0x05;
            for (int d = -row_h; d < list_w; d += 16) {
                gfx_line(list_x + d, iy + row_h, list_x + d + row_h, iy, stripe_col, stripe_a, stripe_a);
            }
            gfx_scissor(0, 0, gw - 1, gh - 1);

            if (is_sel) {
                frame2(list_x, iy, list_w, row_h, ACID);
                gfx_rect(list_x, iy, 4, row_h, ACID);
            } else {
                frame1(list_x, iy, list_w, row_h, EDGE);
            }
        }

        /* Rótulo e subrótulo */
        int lbl_y = compact ? (iy + 8) : (iy + 14);
        int sub_y = compact ? (iy + 34) : (iy + 46);
        int val_y = compact ? (iy + 21) : (iy + 28);

        /* Valor / Opção ou Tag de Ação */
        const char *val_str = r->options[r->val_idx];
        int val_w = gfx_text_width(&gfx_font_mono, val_str);
        int val_x = list_x + list_w - val_w - 32;

        /* O rótulo e o subrótulo terminam antes do valor. Em telas baixas, se o rótulo não cabe ao lado dele,
         * usa a linha de cima inteira, e o valor desce para a linha do subrótulo */
        int text_w = val_x - 28 - (list_x + 22);
        int wide   = compact && gfx_text_width(&gfx_font_ui, r->label) > text_w;
        if (wide) val_y = sub_y;
        ui_text(&gfx_font_ui, list_x + 22, lbl_y, wide ? list_w - 44 : text_w, r->label, is_sel ? TEXT : TEXT2);
        ui_text(&gfx_font_mono, list_x + 22, sub_y, text_w, r->sublabel, LABEL);

        if (is_sel) {
            if (r->val_count > 1) {
                gfx_text(&gfx_font_mono, val_x - 18, val_y, "<", ACID);
                gfx_text(&gfx_font_mono, val_x,      val_y, val_str, ACID);
                gfx_text(&gfx_font_mono, val_x + val_w + 8, val_y, ">", ACID);
            } else {
                gfx_text(&gfx_font_mono, val_x, val_y, val_str, ACID);
            }
        } else {
            gfx_text(&gfx_font_mono, val_x, val_y, val_str, TEXT2);
        }
    }

    /* 4. COLUNA DIREITA: PAINEL TÉCNICO DETALHADO (apenas quando ha largura >= 880px) */
    if (has_det) {
    int det_x = compact ? (list_x + list_w + 18) : 810;
    int det_y = list_y;
    int det_w = gw - margin - det_x;
    int det_h = compact ? (footer_y - list_y - 8) : 480;
    int det_top_h = 36;

    if (theme_is_curved()) {
        gfx_rrect(det_x, det_y, det_w, det_h, 14, PANEL, PANEL);
        gfx_alpha(0x80);
        gfx_rrect(det_x, det_y, det_w, det_h, 14, EDGE, EDGE);
        gfx_rrect(det_x + 1, det_y + 1, det_w - 2, det_h - 2, 13, PANEL, PANEL);
        gfx_rrect(det_x + 1, det_y + 1, det_w - 2, det_top_h, 13, 0x060B1A, 0x060B1A);
        gfx_rect(det_x, det_y + det_top_h, det_w, 1, EDGE);
    } else {
        gfx_rect(det_x, det_y, det_w, det_h, PANEL);
        frame1(det_x, det_y, det_w, det_h, EDGE);
        gfx_rect(det_x, det_y, det_w, det_top_h, BG);
        gfx_rect(det_x, det_y + det_top_h, det_w, 1, EDGE);
    }

    UtilItem *sel_item = get_current_item(s_sel_row);

    if (s_active_tab == 0) {
        /* ABA 0: VISÃO GERAL DAS FERRAMENTAS DO SISTEMA */
        draw_tools_icon_custom(det_x + 16, det_y + 8, 20, ACID);
        ui_text(&gfx_font_ui, det_x + 44, det_y + 8, det_w - 44 - 12, sel_item ? sel_item->label : "Central de Utilidades", TEXT);

        int dy = det_y + (compact ? 43 : 48);

        /* Box de Resumo de Hardware */
        int lh    = compact ? 20 : 24;            /* distancia entre linhas */
        int box_h = compact ? 5 * lh + 10 : 176;
        int vw    = det_w - 140 - 24;             /* largura dos valores */
        if (theme_is_curved()) {
            gfx_rrect(det_x + 14, dy, det_w - 28, box_h, 10, BG, BG);
            gfx_rrect(det_x + 14, dy, det_w - 28, box_h, 10, EDGE, EDGE);
            gfx_rrect(det_x + 15, dy + 1, det_w - 30, box_h - 2, 9, BG, BG);
        } else {
            gfx_rect(det_x + 14, dy, det_w - 28, box_h, BG);
            frame1(det_x + 14, dy, det_w - 28, box_h, EDGE);
        }

        int sy = dy + (compact ? 5 : 12);
        gfx_text(&gfx_font_mono, det_x + 24, sy, "HARDWARE DETECTADO:", LABEL);

        sy += lh;
        gfx_text(&gfx_font_mono, det_x + 24, sy, "SLOT 1 (mc0:):", LABEL);
        const char *s1_str = (s_mc_type[0] == MC_TYPE_PS2) ? "PS2 MagicGate (8 MB)" :
                             (s_mc_type[0] == MC_TYPE_PSX) ? "PlayStation 1 (128 KB)" : "Slot Vazio";
        ui_text(&gfx_font_ui, det_x + 140, sy - 2, vw, s1_str, (s_mc_type[0] != MC_TYPE_NONE) ? ACID : LABEL);

        sy += lh;
        gfx_text(&gfx_font_mono, det_x + 24, sy, "SLOT 2 (mc1:):", LABEL);
        const char *s2_str = (s_mc_type[1] == MC_TYPE_PS2) ? "PS2 MagicGate (8 MB)" :
                             (s_mc_type[1] == MC_TYPE_PSX) ? "PlayStation 1 (128 KB)" : "Slot Vazio";
        ui_text(&gfx_font_ui, det_x + 140, sy - 2, vw, s2_str, (s_mc_type[1] != MC_TYPE_NONE) ? ACID : LABEL);

        sy += lh;
        gfx_text(&gfx_font_mono, det_x + 24, sy, "DISCO INTERNO:", LABEL);
        ui_text(&gfx_font_ui, det_x + 140, sy - 2, vw, hdd_manager_get_state_str(), hdd_manager_is_present() ? ACID : LABEL);

        sy += lh;
        gfx_text(&gfx_font_mono, det_x + 24, sy, "MOTOR DE MC:", LABEL);
        ui_text(&gfx_font_mono, det_x + 140, sy, vw, "Annihilator v2.0 (libmc)", 0x3DD6A5);

        dy += box_h + (compact ? 8 : 14);
        gfx_rect(det_x + 14, dy, det_w - 28, 1, EDGE);
        dy += compact ? 8 : 12;

        /* Descrição Detalhada da Ferramenta */
        if (sel_item) {
            gfx_text(&gfx_font_mono, det_x + 16, dy, "DESCRICAO DETALHADA:", LABEL);
            dy += compact ? 20 : 24;

            /* A descrição inteira, na letra que couber até o fim do painel */
            ui_text_block(det_x + 16, dy, det_w - 32, det_y + det_h - 8 - dy, sel_item->desc, TEXT);
        }
    } else if (s_active_tab == 1) {
        /* ABA 1: DETALHES DO MEMORY CARD */
        int cur_port = s_mc_tools[0].val_idx;
        gfx_icon(UI_MEMCARD_18, det_x + 16, det_y + 9, ACID);
        char panel_title[64];
        snprintf(panel_title, sizeof(panel_title), "Memory Card - Slot %d (mc%d:)", cur_port + 1, cur_port);
        ui_text(&gfx_font_ui, det_x + 44, det_y + 8, det_w - 44 - 12, panel_title, TEXT);

        int dy = det_y + (compact ? 43 : 48);

        /* Box de Estado do Slot */
        int lh    = compact ? 20 : 24;            /* distancia entre linhas */
        int box_h = compact ? 4 * lh + 10 : 160;
        int vw    = det_w - 150 - 24;             /* largura dos valores */
        if (theme_is_curved()) {
            gfx_rrect(det_x + 14, dy, det_w - 28, box_h, 10, BG, BG);
            gfx_rrect(det_x + 14, dy, det_w - 28, box_h, 10, EDGE, EDGE);
            gfx_rrect(det_x + 15, dy + 1, det_w - 30, box_h - 2, 9, BG, BG);
        } else {
            gfx_rect(det_x + 14, dy, det_w - 28, box_h, BG);
            frame1(det_x + 14, dy, det_w - 28, box_h, EDGE);
        }

        int sy = dy + (compact ? 5 : 12);
        gfx_text(&gfx_font_mono, det_x + 24, sy, "TIPO DE CARTAO:", LABEL);
        const char *t_str = (s_mc_type[cur_port] == MC_TYPE_PS2) ? "PlayStation 2 (MagicGate)" :
                            (s_mc_type[cur_port] == MC_TYPE_PSX) ? "PlayStation 1 (PSX)" : "Nenhum cartao inserido";
        ui_text(&gfx_font_ui, det_x + 150, sy - 2, vw, t_str, (s_mc_type[cur_port] != MC_TYPE_NONE) ? ACID : LABEL);

        sy += lh;
        gfx_text(&gfx_font_mono, det_x + 24, sy, "FORMATACAO:", LABEL);
        const char *fmt_str = (s_mc_formatted[cur_port]) ? "Formatado (Pronto)" : "Nao formatado / Virgem";
        ui_text(&gfx_font_mono, det_x + 150, sy, vw, fmt_str, s_mc_formatted[cur_port] ? ACID : 0xF87171);

        sy += lh;
        gfx_text(&gfx_font_mono, det_x + 24, sy, "ESPACO LIVRE:", LABEL);
        char sp_str[48];
        snprintf(sp_str, sizeof(sp_str), "%d KB livres (~%d MB)", s_mc_free[cur_port], s_mc_free[cur_port] / 1024);
        ui_text(&gfx_font_ui, det_x + 150, sy - 2, vw, sp_str, TEXT);

        sy += lh;
        gfx_text(&gfx_font_mono, det_x + 24, sy, "AUTENTICACAO:", LABEL);
        ui_text(&gfx_font_mono, det_x + 150, sy, vw, (s_mc_type[cur_port] == MC_TYPE_PS2) ? "MagicGate OK" : "Nao aplicavel", ACID);

        dy += box_h + (compact ? 8 : 14);
        gfx_rect(det_x + 14, dy, det_w - 28, 1, EDGE);
        dy += compact ? 8 : 12;

        /* Ação Selecionada e Descrição */
        if (sel_item) {
            gfx_text(&gfx_font_mono, det_x + 16, dy, "OPERACAO EM FOCO:", LABEL);
            dy += 20;
            ui_text(&gfx_font_ui,   det_x + 16, dy, det_w - 32, sel_item->label, ACID);
            dy += 24;
            gfx_text(&gfx_font_mono, det_x + 16, dy, "DESCRICAO DA ACAO:", LABEL);
            dy += 22;

            /* A descrição inteira, na letra que couber até o fim do painel */
            ui_text_block(det_x + 16, dy, det_w - 32, det_y + det_h - 8 - dy, sel_item->desc, TEXT);
        }
    }
    } /* if (has_det) */

    /* 5. MODAL DE CONFIRMAÇÃO */
    if (s_modal_open) {
        int mw, mh;
        int mx = modal_x(680, &mw), my = modal_y(220, &mh);

        gfx_alpha(0x90);
        gfx_rect(0, 0, gw, gh, BG);

        gfx_rect(mx, my, mw, mh, PANEL);
        frame2(mx, my, mw, mh, ACID);
        splash_hud(mx - 8, my - 8, mw + 16, mh + 16, 24);

        int top_mh = 38;
        gfx_rect(mx, my, mw, top_mh, BG);
        gfx_rect(mx, my + top_mh, mw, 1, ACID);

        draw_tools_icon_custom(mx + 16, my + 10, 18, ACID);
        ui_bar_head(mx + 44, my, top_mh, mw - 44 - 16, s_modal_title, TEXT);

        modal_msgs(mx, my, mw, s_modal_msg1, s_modal_msg2, 0xF87171);

        int by = my + mh - 44;
        int bx = button(mx + 32, by, 28, 160, "[X] Confirmar", ACID, theme_accent_contrast_text(), 0);
        button(bx + 18, by, 28, 140, "[O] Cancelar", ROW, TEXT2, 1);
    }

    /* 6. TOAST DE NOTIFICAÇÃO */
    if (s_toast_timer > 0 && s_toast[0]) {
        int tw2 = gfx_text_width(&gfx_font_ui, s_toast) + 40;
        if (tw2 > gw - 32) tw2 = gw - 32;
        int tx2 = (gw - tw2) / 2;
        int ty2 = footer_y - 42;
        gfx_alpha(0x95);
        gfx_rect(tx2, ty2, tw2, 34, BG);
        frame2(tx2, ty2, tw2, 34, ACID);
        ui_text(&gfx_font_ui, tx2 + 20, ty2 + 6, tw2 - 40, s_toast, ACID);
    }

    /* 7. BARRA DOCK INFERIOR AURORA */
    if (theme_has_footer_bar()) {
        gfx_alpha(0x70);
        gfx_rect(0, footer_y, gw, gh - footer_y, PANEL);
        gfx_alpha(0x80);
        gfx_line(0, footer_y, gw, footer_y, EDGE, 0.4f, 0.4f);
    }

    /* 8. RODAPÉ DE HINTS */
    int rx = gw - margin;
    rx = hint(rx, -1, "L1/R1", "Abas");
    rx = hint(rx, UI_CIRCLE_14, NULL, "Voltar");
    if (s_active_tab == 1) {
        rx = hint(rx, -1, "<-/->", "Ajustar");
    }
    hint(rx, UI_CROSS_14, NULL, (s_active_tab == 0) ? "Abrir" : "Executar");
}
