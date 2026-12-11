#ifndef PS2L_SYSINFO_H
#define PS2L_SYSINFO_H

/* Informacoes do sistema para o log. So leituras seguras: nada que fale com o IOP por RPC. */

/* Uma vez no boot: versao da BIOS (rom0:ROMVER), regiao, prioridade da thread principal, memoria do EE. */
void sysinfo_log_boot(void);

/* Memoria do EE em uso e livre no heap, para a linha "Vida:". */
void sysinfo_mem_line(char *out, int out_sz);

#endif
