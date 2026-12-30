/*
 * Volta ao HUB pelos seis botoes durante o jogo, do lado do HUB.
 *
 * Quem ve os botoes e o ee_core.elf do Neutrino. Com o arquivo original a volta para na tela verde (PCSX2: 6 de 6
 * vezes pelo caminho direto, 5 de 6 pelo menu do NULD); com o deste pacote (modules/ee_core_igr), nao no PCSX2. Quem atualiza so o launcher.elf fica com o arquivo antigo no
 * cartao: por isso o HUB leva o novo dentro dele e faz a troca.
 */
#include "games/igr.h"
#include "games/igr_report.h"
#include "fs/boot_installer.h"
#include "irx/irx_modules.h"
#include "util/log.h"
#include "util/watchdog.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

extern unsigned int size_ee_core_hub_elf; /* 0 = compilado sem o arquivo original do Neutrino */
extern unsigned char ee_core_hub_elf[];

/* O original do pacote ate a 1.0.86 (modules/ee_core_igr/ORIGIN.md) */
#define ORIGINAL_SIZE 38112
#define ORIGINAL_CRC 0x8ed0ea27u
#define MAX_SIZE (256 * 1024)

static unsigned char *read_whole(const char *path, long *size)
{
    static unsigned char buf[2048] __attribute__((aligned(64))); /* alinhado e pequeno, por causa do mmceman */
    unsigned char *data = NULL;
    *size = -1;
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return NULL;
    long total = lseek(fd, 0, SEEK_END), done = 0;
    lseek(fd, 0, SEEK_SET);
    if (total >= 0 && total <= MAX_SIZE && (data = malloc((size_t)total + 1)) != NULL) {
        while (done < total) {
            int n = read(fd, buf, sizeof(buf));
            if (n <= 0)
                break;
            if (n > total - done)
                n = (int)(total - done);
            memcpy(data + done, buf, (size_t)n);
            done += n;
        }
        if (done == total)
            *size = total;
    }
    close(fd);
    return data;
}

/* 0 = sem a correcao do HUB; 1 = a da 1.0.87 e da 1.0.88; 2 em diante = numero depois de " r" */
static int revision(const unsigned char *data, long size)
{
    static const char mark[] = "PS2HUB-IGR1";
    const long n = sizeof(mark) - 1;
    for (long i = 0; i + n + 4 <= size; i++)
        if (data[i] == 'P' && memcmp(data + i, mark, (size_t)n) == 0)
            return data[i + n] == ' ' && data[i + n + 1] == 'r' ? atoi((const char *)data + i + n + 2) : 1;
    return 0;
}

/* Troca o arquivo do cartao pelo que o HUB leva. Sem ele nenhum jogo abre, e no MMCE nao existe "renomear": primeiro
 * grava e confere uma copia ao lado, e so apaga o antigo se este cartao gravou a copia inteira. */
static const char *replace(const char *path, const unsigned char *old, long size, int *ok)
{
    char trial[304];
    snprintf(trial, sizeof(trial), "%s.new", path);
    if (!boot_installer_write_file(trial, ee_core_hub_elf, size_ee_core_hub_elf)) {
        remove(trial);
        return "NAO foi trocado: o cartao nao gravou a copia de teste";
    }
    watchdog_main_tick(); /* cartao lento: o programa esta andando */
    int done = boot_installer_write_file(path, ee_core_hub_elf, size_ee_core_hub_elf);
    remove(trial);
    if (done) {
        *ok = 1;
        return size == ORIGINAL_SIZE ? "era o original, trocado" : size > 0 ? "atualizado" : "faltava, gravado";
    }
    if (size > 0 && boot_installer_write_file(path, old, (unsigned int)size))
        return "NAO foi trocado; o antigo voltou";
    *ok = 0;
    return "NAO foi trocado e o antigo se perdeu: copie a pasta SYS-LOAD/neutrino";
}

int igr_prepare_ee_core(const char *neutrino_elf, void (*on_write)(void))
{
    char path[288];
    const char *slash = strrchr(neutrino_elf, '/');
    if (!slash)
        slash = strchr(neutrino_elf, ':');
    snprintf(path, sizeof(path), "%.*smodules/ee_core.elf", slash ? (int)(slash - neutrino_elf) + 1 : 0, neutrino_elf);

    clock_t t0 = clock();
    const long new_size = (long)size_ee_core_hub_elf;
    int bus = sio2_path_uses_bus(path);
    if (bus)
        sio2_lock();
    long size;
    unsigned char *old = read_whole(path, &size);
    int rev = size > 0 ? revision(old, size) : 0;
    int ok = rev > 0;
    const char *what = ok ? "em dia" : "desconhecido, nao foi trocado";

    if (new_size > 0 && strncmp(neutrino_elf, "host", 4) != 0 &&
        !(size == new_size && memcmp(old, ee_core_hub_elf, (size_t)size) == 0)) {
        int partial = size <= 0 || (size < new_size && memcmp(old, ee_core_hub_elf, (size_t)size) == 0);
        int original = size == ORIGINAL_SIZE && crc32(0, old, (uInt)size) == ORIGINAL_CRC;
        if (partial || original || (rev > 0 && rev <= revision(ee_core_hub_elf, new_size))) {
            on_write();
            what = replace(path, old, size, &ok);
        }
    }
    if (bus)
        sio2_unlock();
    free(old);
    log_info("Volta ao HUB: '%s' %s (tinha %ld bytes, versao %d) (%d ms)", path, what, size, rev,
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC));
    return ok;
}

/* O ee_core do Neutrino novo so serve com o resto da pasta dele, por isso nada e trocado aqui */
int igr_check_new_core(const char *neutrino_elf)
{
    static const char mark[] = "PS2HUB-IGR2";
    char path[288];
    const char *slash = strrchr(neutrino_elf, '/');
    snprintf(path, sizeof(path), "%.*smodules/ee_core.elf", slash ? (int)(slash - neutrino_elf) + 1 : 0, neutrino_elf);
    int bus = sio2_path_uses_bus(path), ok = 0;
    if (bus)
        sio2_lock();
    long size;
    unsigned char *data = read_whole(path, &size);
    if (bus)
        sio2_unlock();
    for (long i = 0; !ok && i + (long)sizeof(mark) <= size; i++)
        ok = data[i] == 'P' && memcmp(data + i, mark, sizeof(mark) - 1) == 0;
    free(data);
    log_info("Volta ao HUB: '%s' (Neutrino novo) %s, %ld bytes", path, ok ? "em dia" : "sem a volta ao HUB", size);
    return ok;
}

/* Endereco da memoria do IOP como "modulo+deslocamento" */
static const char *where(const IgrReport *r, u32 addr, char *out, size_t max)
{
    addr &= 0x1FFFFFFF;
    for (u32 i = 0; i < r->modules; i++)
        if (addr >= r->module[i].text && addr < r->module[i].text + r->module[i].size) {
            snprintf(out, max, "%.12s+%x", r->module[i].name, (unsigned)(addr - r->module[i].text));
            return out;
        }
    snprintf(out, max, "%06x", (unsigned)addr);
    return out;
}

/* Estado do USB pelo campo HCFS do HcControl (bits 6 e 7) */
static const char *usb_state(u32 control)
{
    static const char *const hcfs[] = {"parado", "retomando", "ligado, foi desligado", "suspenso"};
    return control == 0xFFFFFFFFu ? "sem leitura" : hcfs[(control >> 6) & 3];
}

static int s_came_back = 0;
static time_t s_came_back_at = 0;

int igr_came_back(time_t *when)
{
    if (when) *when = s_came_back_at;
    return s_came_back;
}

void igr_log_last_return(void)
{
    static const char *const how[] = {
        "normal", "normal", "desvio na interrupcao", "memoria do IOP apagada", "interrupcoes religadas",
        "nao reiniciou", "IOPBOOT nao encontrado",
    };
    IgrReport *r = (IgrReport *)IGR_REPORT_ADDR;
    char line[220], w[32];

    if (r->magic != IGR_REPORT_MAGIC || r->how < IGR_NORMAL || r->how > IGR_NO_ROM || r->modules > IGR_REPORT_MODULES)
        return;
    r->magic = 0;
    s_came_back = 1; /* o jogo voltou pelo atalho nesta partida: as estatisticas somam o tempo (games/favorites.c) */
    s_came_back_at = time(NULL);
    log_info("Volta do jogo: antes do pedido de reinicio, pausa de %u ms; USB %s (HcControl=%08x, quadro %u e %u)",
             (unsigned)r->pre_ms, usb_state(r->usb_control), (unsigned)r->usb_control,
             (unsigned)(r->usb_frame[0] & 0xFFFF), (unsigned)(r->usb_frame[1] & 0xFFFF));
    if (r->how == IGR_NORMAL) {
        log_info("Volta do jogo: o IOP reiniciou pelo pedido normal em %u ms", (unsigned)r->normal_ms);
        return;
    }
    log_warn("Volta do jogo: o pedido normal de reinicio nao terminou em %u ms. A forca: %s, pronto em %u ms",
             (unsigned)r->normal_ms, how[r->how], (unsigned)r->forced_ms);
    log_warn("  copia da memoria do IOP: %u KB em %u ms", (unsigned)r->copy_kb, (unsigned)r->copy_ms);
    log_warn("  SMFLG=%08x MSFLG=%08x SIF0=%08x SIF1=%08x/%x SR=%08x Cause=%08x", (unsigned)r->smflag,
             (unsigned)r->msflag, (unsigned)r->sif0_chcr, (unsigned)r->sif1_chcr, (unsigned)r->sif1_qwc,
             (unsigned)r->sr, (unsigned)r->cause);
    int n = snprintf(line, sizeof(line), "  IOP parado em:");
    for (int i = 0; i < IGR_REPORT_PCS; i++)
        n += snprintf(line + n, sizeof(line) - n, " %s", where(r, r->pc[i], w, sizeof(w)));
    log_warn("%s", line);
    for (int i = 0; r->stack_addr && i < IGR_REPORT_STACK; i += 6) {
        n = snprintf(line, sizeof(line), "  pilha %06x:", (unsigned)r->stack_addr + i * 4);
        for (int k = i; k < i + 6; k++)
            n += snprintf(line + n, sizeof(line) - n, " %s", where(r, r->stack[k], w, sizeof(w)));
        log_warn("%s", line);
    }
    for (u32 i = 0; i < r->modules; i += 6) {
        n = snprintf(line, sizeof(line), "  modulos:");
        for (u32 k = i; k < i + 6 && k < r->modules; k++)
            n += snprintf(line + n, sizeof(line) - n, " %.12s=%06x", r->module[k].name, (unsigned)r->module[k].text);
        log_warn("%s", line);
    }
}
