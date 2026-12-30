#include "input/usb_pad_mgr.h"
#include "input/libds34usb.h"
#include "input/padfile.h"
#include "irx/irx_modules.h"
#include "util/ini.h"
#include "util/log.h"

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>

static int s_initialized = 0;
static pad_def_t s_defs[PAD_DEFS_MAX];
static int s_def_count = 0;
static uint8_t s_menu_block[PAD_BLOCK_SIZE];
static char s_pads_dir[256] = {0};
static int s_port_status[2] = {0, 0};
static int s_status_check_tick = 0;

/* Depois da pasta PADS da casa do HUB (pads_home). Ate a 1.0.87 so havia esta lista, sem o MMCE. */
static const char *s_search_roots[] = {
    "mass:/PADS",
    "mass0:/PADS",
#ifdef DEBUG_BUILD
    "host:debug/PADS",
#endif
    "host:PADS",
    "host:/PADS",
    "mc0:/PADS",
    "mc1:/PADS",
    NULL
};

#define PAD_FILES_MAX 32 /* arquivos .pad olhados na pasta; entram os PAD_DEFS_MAX primeiros validos */

static const char *pads_home(void)
{
    static char dir[sizeof(s_pads_dir)];
    if (!dir[0]) {
        char home[240];
        ini_boot_root(home, sizeof(home));
        snprintf(dir, sizeof(dir), "%s%sPADS", home, strcmp(home, "host:") == 0 ? "" : "/");
    }
    return dir;
}

static int read_file_string(const char *path, char *buf, int max_size)
{
    int bus = sio2_path_uses_bus(path), n = -1;
    if (bus)
        sio2_lock();
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        n = read(fd, buf, max_size - 1);
        close(fd);
    }
    if (bus)
        sio2_unlock();
    if (n >= 0)
        buf[n] = '\0';
    return n;
}

/* Nomes dos perfis da pasta, ou -1 se ela nao existe. Le a lista inteira e fecha antes de abrir os arquivos. */
static int list_profiles(const char *dir, char (*names)[32], int max)
{
    unsigned vid, pid;
    int bus = sio2_path_uses_bus(dir), n = 0;
    if (bus)
        sio2_lock();
    DIR *d = opendir(dir);
    if (d != NULL) {
        struct dirent *ent;
        while (n < max && (ent = readdir(d)) != NULL) {
            if (strlen(ent->d_name) < 32 && padFileId(ent->d_name, &vid, &pid) == 0)
                strcpy(names[n++], ent->d_name);
        }
        closedir(d);
    }
    if (bus)
        sio2_unlock();
    return d != NULL ? n : -1;
}

static void scan_and_load_profiles(void)
{
    char path[sizeof(s_pads_dir) + 33];
    char buf[4096];
    char err[96];
    static char names[PAD_FILES_MAX][32];
    unsigned vid, pid;

    s_def_count = 0;
    s_pads_dir[0] = '\0';

    /* A primeira pasta com perfil; sem nenhuma, a primeira que existe (pode ter so GAMES/<jogo>.pad) */
    const char *dir = pads_home(), *cand = dir;
    int found = -1;
    for (int i = 0; cand != NULL && found < 1; cand = s_search_roots[i++]) {
        int n = list_profiles(cand, names, PAD_FILES_MAX);
        if (n > found) {
            found = n;
            dir = cand;
        }
    }

    if (found < 0) {
        log_info("USB PAD: Nenhuma pasta PADS/ encontrada no armazenamento (a primeira procurada foi %s).", pads_home());
        memset(s_menu_block, 0, sizeof(s_menu_block));
        return;
    }

    snprintf(s_pads_dir, sizeof(s_pads_dir), "%s", dir);
    log_info("USB PAD: Carregando perfis de %s...", s_pads_dir);

    for (int i = 0; i < found && s_def_count < PAD_DEFS_MAX; i++) {
        if (padFileId(names[i], &vid, &pid) != 0)
            continue;

        int n = snprintf(path, sizeof(path), "%s/%s", s_pads_dir, names[i]);
        n = n < (int)sizeof(path) ? read_file_string(path, buf, sizeof(buf)) : -1;
        if (n < 0) {
            log_warn("USB PAD: Falha ao ler %s", names[i]);
            continue;
        }

        if (padDefParse(buf, n, vid, pid, &s_defs[s_def_count], err, sizeof(err)) == 0) {
            log_info("USB PAD: [%04X:%04X] %s carregado", vid, pid, names[i]);
            s_def_count++;
        } else {
            log_warn("USB PAD: [%04X:%04X] %s ignorado: %s", vid, pid, names[i], err);
        }
    }

    if (s_def_count > 0) {
        padBlockPack(s_defs, s_def_count, NULL, s_menu_block);
        log_info("USB PAD: %d perfil(is) empacotado(s) no bloco de 180 bytes", s_def_count);
    } else {
        memset(s_menu_block, 0, sizeof(s_menu_block));
        log_info("USB PAD: Nenhum perfil valido encontrado");
    }
}

int usb_pad_mgr_init(void)
{
    log_info("USB PAD: Inicializando driver USB...");

    if (!ds34usb_init()) {
        log_warn("USB PAD: SifBindRpc para ds34usb falhou (driver nao carregado no IOP?)");
        s_initialized = 0;
        return -1;
    }

    s_initialized = 1;
    s_port_status[0] = 0;
    s_port_status[1] = 0;
    s_status_check_tick = 30; /* Força verificação imediata de status no primeiro poll */
    scan_and_load_profiles();

    /* Envia o bloco de perfis ao driver USB do IOP (learn = 0) */
    ds34usb_set_profiles(s_menu_block, PAD_BLOCK_SIZE, 0);

    return 0;
}

void usb_pad_mgr_shutdown(void)
{
    if (s_initialized) {
        ds34usb_deinit();
        s_initialized = 0;
        log_info("USB PAD: Desinicializado");
    }
}

int usb_pad_mgr_reload_profiles(void)
{
    if (!s_initialized)
        return -1;

    scan_and_load_profiles();
    ds34usb_set_profiles(s_menu_block, PAD_BLOCK_SIZE, 0);
    return s_def_count;
}

void usb_pad_mgr_set_learn(int on)
{
    if (!s_initialized)
        return;

    static const uint8_t zero_block[PAD_BLOCK_SIZE] = {0};

    if (on) {
        /* Modo aprendizado: aceita qualquer dispositivo HID sem associar perfil */
        ds34usb_reinit_ports(3); /* Ambas as portas USB abertas para escuta */
        ds34usb_set_profiles(zero_block, PAD_BLOCK_SIZE, 1);
    } else {
        /* Modo normal: aplica os perfis carregados e restaura escuta */
        ds34usb_set_profiles(s_menu_block, PAD_BLOCK_SIZE, 0);
        ds34usb_reinit_ports(1);
    }
}

int usb_pad_mgr_get_raw(int port, pad_raw_report_t *report)
{
    uint8_t out[72];

    if (!s_initialized || !report)
        return 0;

    memset(out, 0, sizeof(out));
    if (!ds34usb_get_raw(port, out))
        return 0;

    report->status  = out[0];
    report->type    = out[1];
    report->vid     = (uint16_t)out[2] | ((uint16_t)out[3] << 8);
    report->pid     = (uint16_t)out[4] | ((uint16_t)out[5] << 8);
    report->raw_len = out[6];
    report->raw_seq = out[7];
    memcpy(report->data, out + 8, 64);

    return 1;
}

int usb_pad_mgr_poll(uint32_t *out_mask)
{
    uint32_t total = 0;

    if (!out_mask)
        return 0;

    *out_mask = 0;

    if (!s_initialized)
        return 0;

    /* Verifica status de conexão dos controles a cada 30 frames (~500ms) para não sobrecarregar o SIF */
    s_status_check_tick++;
    if (s_status_check_tick >= 30) {
        s_status_check_tick = 0;
        for (int p = 0; p < 2; p++) {
            s_port_status[p] = ds34usb_get_status(p);
        }
    }

    for (int port = 0; port < 2; port++) {
        /* DS34USB_STATE_RUNNING = 0x08. Se a porta não tiver controle rodando, pula! */
        if (!(s_port_status[port] & 0x08))
            continue;

        uint8_t data[18];
        memset(data, 0xFF, sizeof(data));
        if (ds34usb_get_data(port, data)) {
            /* Guarda contra buffer corrompido / vazio (todos zeros é desconectado) */
            if (data[0] == 0 && data[1] == 0 && data[4] == 0 && data[5] == 0)
                continue;

            /* Os 2 primeiros bytes sao active-low (0 = pressionado) */
            uint16_t btns = (uint16_t)data[0] | ((uint16_t)data[1] << 8);
            uint32_t m = 0xFFFFu ^ btns;

            /* Mapeamento dos eixos analogicos do controle USB para o D-Pad do menu */
            uint8_t lx = data[4];
            uint8_t ly = data[5];

            /* LeftStickX */
            if (lx < 0x30) m |= 0x0080; /* PAD_LEFT */
            if (lx > 0xD0) m |= 0x0020; /* PAD_RIGHT */

            /* LeftStickY */
            if (ly < 0x30) m |= 0x0010; /* PAD_UP */
            if (ly > 0xD0) m |= 0x0040; /* PAD_DOWN */

            total |= m;
        }
    }

    *out_mask = total;
    return (total != 0);
}

int usb_pad_mgr_get_block(const char *game_id, uint8_t *out_block_180)
{
    unsigned char map[PAD_B_COUNT];
    int mapped = 0;
    char path[320];
    char buf[4096];
    char err[96];

    if (!out_block_180)
        return 0;

    memset(map, PAD_REMAP_SAME, sizeof(map));

    if (game_id && game_id[0] && s_pads_dir[0]) {
        snprintf(path, sizeof(path), "%s/GAMES/%s.pad", s_pads_dir, game_id);
        int n = read_file_string(path, buf, sizeof(buf));
        if (n >= 0 && padMapParse(buf, n, map, err, sizeof(err)) == 0) {
            mapped = !padMapIsSame(map);
        }
    }

    if (s_def_count == 0 && !mapped)
        return 0;

    padBlockPack(s_defs, s_def_count, map, out_block_180);
    return 1;
}

int usb_pad_mgr_connected(void)
{
    pad_raw_report_t r;
    for (int port = 0; port < 2; port++) {
        if (!usb_pad_mgr_get_raw(port, &r) || r.type != 4 /* GENERIC */ || !(r.status & 0x08 /* RUNNING */))
            continue;
        for (int i = 0; i < s_def_count; i++)
            if (s_defs[i].vid == r.vid && s_defs[i].pid == r.pid)
                return 1;
    }
    return 0;
}

int usb_pad_mgr_get_profile_count(void)
{
    return s_def_count;
}

const char *usb_pad_mgr_get_pads_dir(void)
{
    return s_pads_dir[0] ? s_pads_dir : pads_home();
}

int usb_pad_mgr_is_ready(void)
{
    return s_initialized;
}
