#include "util/i18n.h"
#include "util/log.h"

#include <stdio.h>
#include <string.h>

#define MAX_DYN_ENTRIES 160

typedef struct {
    char key[48];
    char val[128];
} DynEntry;

typedef struct {
    const char *key;
    const char *pt;
    const char *en;
} StaticEntry;

static const StaticEntry s_static_table[] = {
    /* App & Hub */
    {"app.title",           "PS2 HUB",                                      "PS2 HUB"},
    {"home.games",          "Meus Jogos",                                   "My Games"},
    {"home.emulators",      "Emuladores",                                   "Emulators"},
    {"home.files",          "Arquivos",                                     "Files"},
    {"home.utilities",      "Utilidades",                                   "Utilities"},
    {"home.store",          "Loja",                                         "Store"},
    {"home.downloads",      "Downloads",                                    "Downloads"},
    {"home.settings",       "Configurações",                                "Settings"},
    {"home.last",           "Último jogo",                                  "Last played"},
    {"home.recent",         "Jogados há pouco",                             "Recently played"},
    {"home.again",          "Jogar de novo",                                "Play again"},
    {"home.network",        "Rede",                                         "Network"},
    {"home.count",          "%d jogos",                                     "%d games"},
    {"home.update",         "Versão %s disponível: aperte SELECT",          "Version %s available: press SELECT"},
    {"home.count_one",      "%d jogo",                                      "%d game"},
    {"home.welcome",        "Bem-vindo ao PS2 HUB",                         "Welcome to PS2 HUB"},
    {"home.welcome_games",  "Abra um jogo em Meus Jogos. Na próxima vez, ele aparece aqui.", "Open a game in My Games. Next time, it shows up here."},
    {"home.welcome_none",   "Nenhum jogo encontrado ainda. Coloque os jogos na pasta DVD do pendrive ou do cartão.", "No games found yet. Put your games in the DVD folder of the USB drive or card."},

    /* Subtitles */
    {"games.subtitle",      "Iniciar ISOs via OPL / Neutrino",              "Launch ISOs via OPL / Neutrino"},
    {"emu.subtitle",        "Retro SNES e Consoles Classicos",              "Retro SNES and Classic Consoles"},
    {"files.subtitle",      "Gerenciador USB, MC e HDD",                    "USB, MC and HDD File Manager"},
    {"utils.subtitle",      "Memory Card, VMC e PS2 HDD",                   "Memory Card, VMC & PS2 HDD"},
    {"store.subtitle",      "Baixar Homebrews e Apps",                      "Download Homebrews and Apps"},
    {"dl.subtitle",         "Fila e pacotes instalados",                    "Queue and installed packages"},
    {"set.subtitle",        "Rede, Video e Sistema",                        "Network, Video and System"},

    /* Hints */
    {"hint.select",         "Selecionar",                                   "Select"},
    {"hint.open",           "Abrir",                                        "Open"},
    {"hint.back",           "Voltar",                                       "Back"},
    {"hint.navigate",       "Navegar",                                      "Navigate"},
    {"hint.change",         "Alterar Opcao",                                "Change Option"},
    {"hint.apply",          "Aplicar",                                      "Apply"},
    {"hint.save",           "Salvar",                                       "Save"},
    {"hint.cancel",         "Cancelar",                                     "Cancel"},
    {"hint.switch_tab",     "Trocar Aba",                                   "Switch Tab"},
    {"hint.edit_octets",    "Editar Octetos",                               "Edit Octets"},
    {"hint.type_name",      "Digitar Nome",                                 "Type Name"},
    {"hint.type_text",      "Digitar Texto",                                "Type Text"},
    {"hint.launch",         "Iniciar",                                      "Launch"},
    {"hint.options",        "Opcoes",                                       "Options"},
    {"hint.filter",         "Filtro",                                       "Filter"},

    /* Game Options (Triangle menu) */
    {"game_opt.runner",         "Motor",                                        "Engine"},
    {"game_opt.cheats",         "Trapacas (Cheats)",                            "Cheats"},
    {"game_opt.cheats_na",      "Esta opcao nao e usada com o motor Neutrino",  "This option is not used with Neutrino"},
    {"game_opt.video",          "Saida de Video (GSM)",                         "Video Output (GSM)"},
    {"game_opt.video_compat",   "Compatibilidade de Video",                     "Video Compatibility"},
    {"game_opt.mc",             "Memory Card",                                  "Memory Card"},
    {"game_opt.gc_title",       "MODOS DE COMPATIBILIDADE (NEUTRINO -GC)",      "COMPATIBILITY MODES (NEUTRINO -GC)"},
    {"game_opt.gc_fast_read",   "Leitura rapida (0)",                           "Fast Reads (0)"},
    {"game_opt.gc_sync_read",   "Leitura sincrona (2)",                         "Synchronous Reads (2)"},
    {"game_opt.gc_unhook",      "Sem hooks de syscalls (3)",                    "No Syscall Hooks (3)"},
    {"game_opt.gc_emul_dl",     "Emular DVD-DL (5)",                            "Emulate DVD-DL (5)"},
    {"game_opt.gc_fix_overrun", "Corrigir buffer overrun (7)",                  "Fix Buffer Overrun (7)"},
    {"game_opt.search_cover",   "Buscar Capa",                                  "Search Cover"},
    {"cover.found",             "Capa encontrada",                              "Cover found"},
    {"cover.not_found",         "Capa nao encontrada",                          "Cover not found"},
    {"cover.net_error",         "Falha de rede",                                "Network error"},
    {"game_opt.vid_default",    "Predet. (480p)",                               "Default (480p)"},
    {"game_opt.vid_native",     "Nativo",                                       "Native"},
    {"game_opt.vid_480p",       "480p",                                         "480p"},
    {"game_opt.vid_1080i",      "1080i",                                        "1080i"},
    {"game_opt.mc_default",     "Predet. (Virtual do jogo)",                    "Default (Per-game virtual)"},
    {"game_opt.mc_game",        "Virtual do jogo",                              "Per-game virtual"},
    {"game_opt.mc_phys1",       "Fisica (ranura 1)",                            "Physical (slot 1)"},
    {"game_opt.mc_shared",      "Virtual compartilhada",                        "Shared virtual"},
    {"games.vmc_title",         "Memory Card Virtual",                          "Virtual Memory Card"},
    {"games.vmc_sub",           "CRIADO AO INICIAR PELA 1a VEZ (8 MB)",         "CREATED ON FIRST PLAY (8 MB)"},
    {"games.emu_save_title",    "Save & Retorno",                               "Save & Return"},
    {"games.rescan_hint",       "para re-escanear",                             "to rescan"},
    {"game_opt.ps1_runner",     "Motor de Execucao",                            "Execution Engine"},
    {"game_opt.ps1_status",     "Status do Motor",                              "Engine Status"},
    {"game_opt.search_btn",     "BUSCAR",                                       "SEARCH"},
    {"gsm.title",               "GSM (Saida de Video)",                         "GSM (Video Output)"},
    {"gsm.compat_title",        "GSM Compatibilidade",                          "GSM Compatibility"},
    {"gsm.use_default",         "Usar padrao",                                  "Use default"},
    {"gsm.off",                 "Desligado",                                    "Off"},
    {"gsm.fp2",                 "480p/576p (mais nitido)",                      "480p/576p (sharper)"},
    {"gsm.fp1",                 "240p/288p (TV de tubo)",                       "240p/288p (CRT TV)"},
    {"gsm.1080x1",              "1080i x1 (imagem pequena)",                    "1080i x1 (small picture)"},
    {"gsm.1080x2",              "1080i x2 (4:3)",                               "1080i x2 (4:3)"},
    {"gsm.1080x3",              "1080i x3 (tela larga)",                        "1080i x3 (wide)"},
    {"gsm.compat_none",         "Nenhuma",                                      "None"},
    {"gsm.compat_1",            "Tipo 1 (tente primeiro)",                      "Type 1 (try first)"},
    {"gsm.compat_2",            "Tipo 2",                                       "Type 2"},
    {"gsm.compat_3",            "Tipo 3",                                       "Type 3"},
    {"gsm.unavailable",         "Indisponivel nesta versao",                    "Unavailable in this version"},
    {"gsm.help_video",          "480p deixa a imagem mais firme em TV nova. Tela preta, tremida ou cortada? Tente outro modo ou Desligado.",
                                "480p gives a steadier picture on modern TVs. Black, shaky or cropped picture? Try another mode or Off."},
    {"gsm.help_compat",         "So com o video forcado. Se a imagem treme, pisca ou mostra meia tela, tente 1, depois 2 e 3. No OPL os tres sao iguais.",
                                "Only with a forced mode. If the picture shakes, flickers or shows half the lines, try 1, then 2 and 3. All the same in OPL."},
    {"gsm.arg_limit_warn",      "Linha de comando >255 chars: iniciado sem -gsm", "Command line >255 chars: launched without -gsm"},
    {"common.yes",              "Sim",                                          "Yes"},
    {"common.no",               "Nao",                                          "No"},

    /* Alerts & Errors */
    {"err.neutrino_title",  "Neutrino nao Encontrado",                      "Neutrino Not Found"},
    {"err.neutrino_msg1",   "O plugin do Neutrino nao foi localizado na pasta SYS-LOAD/.", "The Neutrino plugin was not found in SYS-LOAD/ folder."},
    {"err.neutrino_msg3",   "Copie os arquivos do Neutrino para o seu pendrive (mass:).", "Copy Neutrino files to your USB drive (mass:)."},
    {"err.ok",              "OK (Fechar)",                                  "OK (Close)"},
    {"emu.err_title",       "Erro ao Iniciar Emulador",                     "Error Launching Emulator"},
    {"emu.err_no_motor",    "Motor ELF nao encontrado em SYS-LOAD/.",       "Emulator core ELF not found in SYS-LOAD/."},
    {"emu.err_no_rom",      "Arquivo de ROM nao encontrado no pendrive.",   "ROM file not found on storage device."},
    {"emu.warn_stub_title", "Stub BOOT.ELF nao Encontrado",                 "BOOT.ELF Stub Not Found"},
    {"emu.warn_stub_msg",   "mc0:/BOOT/BOOT.ELF nao existe. O atalho (L2+R2+START+SELECT) voltara ao Navegador PS2.", "mc0:/BOOT/BOOT.ELF not found. Shortcut (L2+R2+START+SELECT) will exit to PS2 Browser."},

    /* Settings Tabs */
    {"tab.general",         "Geral e Idioma",                               "General & Language"},
    {"tab.network",         "Rede e SMB (SMB2/3)",                          "Network & SMB (SMB2/3)"},
    {"tab.store",           "Loja e Destino",                               "Store & Storage"},
    {"tab.boot",            "Executores e Boot",                            "Launchers & Boot"},
    {"tab.hardware",        "Creditos",                                     "Credits"},

    /* Utilities */
    {"utils.title",         "Utilidades do Sistema",                        "System Utilities"},
    {"utils.tab_tools",     "Central de Ferramentas",                       "Tools Hub"},
    {"utils.tab_mc",        "Memory Card Manager",                          "Memory Card Manager"},
    {"utils.tab_hdd",       "PS2 HDD Manager",                              "PS2 HDD Manager"},
    {"utils.tab_vmc",       "VMC Manager",                                  "VMC Manager"},

    /* Tela de entrada do boot (ui/intro.c) */
    {"intro.games",         "Procurando jogos",                             "Looking for games"},
    {"intro.emus",          "Procurando emuladores",                        "Looking for emulators"},
    {"intro.later",         "depois",                                       "later"},
    {"intro.off",           "desligado",                                    "off"},
    {"intro.none",          "ausente",                                      "absent"}, /* sem acento: a letra SD troca o ã */
    {"intro.consoles",      "consoles",                                     "consoles"},
    {"intro.emulators",     "EMULADORES",                                   "EMULATORS"},

    {NULL, NULL, NULL}
};

typedef struct {
    LangId      id;
    const char *code;
    const char *default_name;
    const char *files[3];
} KnownLang;

static const KnownLang s_known[] = {
    { LANG_EN, "en", "English (US)", { "lang_en.lng", "English.lng", NULL } },
    { LANG_ES, "es", "Espanol",      { "lang_es.lng", "Spanish.lng", NULL } },
    { LANG_FR, "fr", "Francais",     { "lang_fr.lng", "French.lng",  NULL } },
    { LANG_IT, "it", "Italiano",     { "lang_it.lng", "Italian.lng", NULL } },
    { LANG_DE, "de", "Deutsch",      { "lang_de.lng", "German.lng",  NULL } }
};

static const char *s_sysconf_dirs[] = {
    "mc0:/SYS-CONF",
    "mc1:/SYS-CONF",
    "mass:/SYS-CONF",
    "mass0:/SYS-CONF",
    "host:SYS-CONF",
    "SYS-CONF",
#ifdef DEBUG_BUILD
    "debug/SYS-CONF",
#endif
    "./SYS-CONF"
};

typedef struct {
    LangId id;
    char   name[48];
    char   file_path[128];
} AvailableLang;

static AvailableLang s_avail[LANG_COUNT];
static int           s_avail_count = 1;
static LangId        s_lang = LANG_PT_BR;

static DynEntry      s_dyn_table[MAX_DYN_ENTRIES];
static int           s_dyn_count = 0;

static void load_lang_file(const char *path)
{
    s_dyn_count = 0;
    if (!path || !path[0])
        return;

    FILE *f = fopen(path, "r");
    if (!f) {
        log_warn("i18n: nao foi possivel abrir '%s'", path);
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == ';' || *p == '\r' || *p == '\n' || *p == '\0')
            continue;

        char *eq = strchr(p, '=');
        if (!eq) continue;

        *eq = '\0';
        char *k = p;
        char *v = eq + 1;

        /* Trim fim da chave */
        char *end_k = eq - 1;
        while (end_k > k && (*end_k == ' ' || *end_k == '\t')) *end_k-- = '\0';

        /* Trim início do valor */
        while (*v == ' ' || *v == '\t') v++;

        /* Trim fim do valor */
        int vlen = strlen(v);
        while (vlen > 0 && (v[vlen - 1] == '\r' || v[vlen - 1] == '\n' || v[vlen - 1] == ' ' || v[vlen - 1] == '\t')) {
            v[--vlen] = '\0';
        }

        if (k[0] && v[0] && s_dyn_count < MAX_DYN_ENTRIES) {
            snprintf(s_dyn_table[s_dyn_count].key, sizeof(s_dyn_table[s_dyn_count].key), "%.47s", k);
            snprintf(s_dyn_table[s_dyn_count].val, sizeof(s_dyn_table[s_dyn_count].val), "%.127s", v);
            s_dyn_count++;
        }
    }
    fclose(f);
    log_info("i18n: %d chaves carregadas de '%s'", s_dyn_count, path);
}

void i18n_init(void)
{
    i18n_scan_languages();
    i18n_set(LANG_PT_BR);
}

int i18n_scan_languages(void)
{
    /* 1. Idioma padrão fixo: Português do Brasil é sempre nativo e índice 0 */
    s_avail[0].id = LANG_PT_BR;
    snprintf(s_avail[0].name, sizeof(s_avail[0].name), "%s", "Portugues (Brasil)");
    s_avail[0].file_path[0] = '\0';
    s_avail_count = 1;

    /* 2. Escaneia os diretórios SYS-CONF/ em busca de arquivos .lng */
    for (int k = 0; k < (int)(sizeof(s_known) / sizeof(s_known[0])); k++) {
        char found_path[128] = {0};
        char lang_title[48] = {0};

        for (int d = 0; d < (int)(sizeof(s_sysconf_dirs) / sizeof(s_sysconf_dirs[0])); d++) {
            for (int f = 0; s_known[k].files[f] != NULL; f++) {
                char test[128];
                snprintf(test, sizeof(test), "%s/%s", s_sysconf_dirs[d], s_known[k].files[f]);
                FILE *fp = fopen(test, "r");
                if (fp) {
                    snprintf(found_path, sizeof(found_path), "%s", test);
                    /* Lê nome opcional definido em lang_name= */
                    char line[128];
                    while (fgets(line, sizeof(line), fp)) {
                        if (strncmp(line, "lang_name=", 10) == 0) {
                            char *v = line + 10;
                            while (*v == ' ' || *v == '\t') v++;
                            int l = strlen(v);
                            while (l > 0 && (v[l-1] == '\r' || v[l-1] == '\n' || v[l-1] == ' ')) v[--l] = '\0';
                            snprintf(lang_title, sizeof(lang_title), "%s", v);
                            break;
                        }
                    }
                    fclose(fp);
                    break;
                }
            }
            if (found_path[0]) break;
        }

        if (found_path[0] && s_avail_count < LANG_COUNT) {
            s_avail[s_avail_count].id = s_known[k].id;
            if (lang_title[0]) {
                snprintf(s_avail[s_avail_count].name, sizeof(s_avail[s_avail_count].name), "%s", lang_title);
            } else {
                snprintf(s_avail[s_avail_count].name, sizeof(s_avail[s_avail_count].name), "%s", s_known[k].default_name);
            }
            snprintf(s_avail[s_avail_count].file_path, sizeof(s_avail[s_avail_count].file_path), "%s", found_path);

            log_info("i18n: idioma encontrado: '%s' em '%s'", s_avail[s_avail_count].name, found_path);
            s_avail_count++;
        }
    }

    log_info("i18n: total de idiomas disponiveis: %d (PT-BR padrao)", s_avail_count);
    return s_avail_count;
}

int i18n_get_available_count(void)
{
    return s_avail_count;
}

const char *i18n_get_available_name(int idx)
{
    if (idx >= 0 && idx < s_avail_count)
        return s_avail[idx].name;
    return "Desconhecido";
}

LangId i18n_get_available_id(int idx)
{
    if (idx >= 0 && idx < s_avail_count)
        return s_avail[idx].id;
    return LANG_PT_BR;
}

int i18n_find_available_index(LangId lang)
{
    for (int i = 0; i < s_avail_count; i++) {
        if (s_avail[i].id == lang)
            return i;
    }
    return 0;
}

void i18n_set(LangId lang)
{
    int idx = i18n_find_available_index(lang);
    s_lang = s_avail[idx].id;

    if (s_lang == LANG_PT_BR) {
        s_dyn_count = 0;
    } else {
        load_lang_file(s_avail[idx].file_path);
    }
}

LangId i18n_get(void)
{
    return s_lang;
}

const char *i18n_lang_name(LangId lang)
{
    int idx = i18n_find_available_index(lang);
    return s_avail[idx].name;
}

const char *i18n(const char *key)
{
    if (!key) return "";

    /* Se for PT-BR (nativo), busca direto na tabela interna */
    if (s_lang == LANG_PT_BR) {
        for (int i = 0; s_static_table[i].key; i++) {
            if (strcmp(s_static_table[i].key, key) == 0)
                return s_static_table[i].pt ? s_static_table[i].pt : key;
        }
        return key;
    }

    /* Se for outro idioma, busca primeiro no dicionário dinâmico carregado do arquivo .lng */
    for (int i = 0; i < s_dyn_count; i++) {
        if (strcmp(s_dyn_table[i].key, key) == 0)
            return s_dyn_table[i].val;
    }

    /* Fallback estático */
    for (int i = 0; s_static_table[i].key; i++) {
        if (strcmp(s_static_table[i].key, key) == 0) {
            if (s_lang == LANG_EN && s_static_table[i].en) return s_static_table[i].en;
            return s_static_table[i].pt ? s_static_table[i].pt : key;
        }
    }

    return key;
}
