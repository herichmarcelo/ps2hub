#include "loader.h"
#include <string.h>
#include <stdint.h>
#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>

extern unsigned char loader_elf[];

void log_play_save(void) __attribute__((weak));
void watchdog_stop(void) __attribute__((weak)); /* so existe no launcher.elf, nao no boot.elf */

void run_loader(int argc, char *argv[])
{
    if (log_play_save)
        log_play_save();
    if (watchdog_stop)
        watchdog_stop(); /* o vigia nao age durante a troca de programa */
    const u8 *e = loader_elf;
    if (e[0] != 0x7F || e[1] != 'E' || e[2] != 'L' || e[3] != 'F')
        return;

    u32 entry = *(u32 *)(e + 24), phoff = *(u32 *)(e + 28);
    u16 phnum = *(u16 *)(e + 44), phsz = *(u16 *)(e + 42);

    /* Região reservada pelo linkfile do loader: 0x84000 a 0x100000 */
    memset((void *)0x84000, 0, 0x100000 - 0x84000);

    for (int k = 0; k < phnum; k++) {
        const u32 *ph = (const u32 *)(e + phoff + k * phsz);
        /* ph[0] == 1 (PT_LOAD) */
        if (ph[0] == 1) {
            memcpy((void *)ph[2], e + ph[1], ph[4]);
        }
    }

    /* Copia argv e as strings para a zona segura (0x8A000), abaixo de 0x100000,
       pois o loader.elf limpa toda a RAM de 0x100000 em diante! */
    char **safe_argv = (char **)0x8A000;
    char *safe_str = (char *)0x8A100;
    for (int i = 0; i < argc; i++) {
        if (argv && argv[i]) {
            size_t len = strlen(argv[i]);
            memcpy(safe_str, argv[i], len + 1);
            safe_argv[i] = safe_str;
            safe_str += len + 1;
            safe_str = (char *)(((uintptr_t)safe_str + 3) & ~3);
        } else {
            safe_argv[i] = NULL;
        }
    }
    safe_argv[argc] = NULL;

    SifExitRpc();
    FlushCache(0);
    FlushCache(2);
    ExecPS2((void *)entry, NULL, argc, safe_argv);
}
