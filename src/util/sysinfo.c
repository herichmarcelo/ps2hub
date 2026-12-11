#include "sysinfo.h"
#include "log.h"
#include <kernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

void sysinfo_mem_line(char *out, int out_sz)
{
    struct mallinfo mi = mallinfo();
    /* arena = heap ja pedido ao sistema; uordblks = em uso; fordblks = livre dentro do heap */
    snprintf(out, out_sz, "EE heap: uso=%dKB livre_no_heap=%dKB arena=%dKB", mi.uordblks / 1024,
             mi.fordblks / 1024, mi.arena / 1024);
}

void sysinfo_log_boot(void)
{
    char romver[32] = "?";
    FILE *f = fopen("rom0:ROMVER", "rb");
    if (f) {
        size_t n = fread(romver, 1, sizeof(romver) - 1, f);
        fclose(f);
        romver[n] = '\0';
        for (size_t i = 0; i < n; i++)
            if (romver[i] == '\n' || romver[i] == '\r') romver[i] = '\0';
    }
    /* ROMVER: VVVV R T AAAAMMDD (versao, regiao J/A/E/H/R/C, C=CEX D=DEX, data da BIOS) */
    char reg = strlen(romver) >= 5 ? romver[4] : '?';
    const char *reg_name = reg == 'J' ? "Japao" : reg == 'A' ? "America" : reg == 'E' ? "Europa"
                         : reg == 'H' ? "Asia" : reg == 'R' ? "Russia" : reg == 'C' ? "China" : "?";

    ee_thread_status_t st;
    memset(&st, 0, sizeof(st));
    int tid = GetThreadId();
    int prio = (ReferThreadStatus(tid, &st) >= 0) ? st.current_priority : -1;

    char mem[96];
    sysinfo_mem_line(mem, sizeof(mem));
    log_info("Sistema: BIOS ROMVER='%s' regiao=%c (%s) | thread principal tid=%d prioridade=%d | %s", romver, reg,
             reg_name, tid, prio, mem);
    log_info("Sistema: temperatura nao disponivel (o sensor so e lido por modulo do IOP; ver changelog)");
}
