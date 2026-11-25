#ifndef PS2L_LOADER_H
#define PS2L_LOADER_H

#include <tamtypes.h>

/**
 * Executa um ELF secundário (como neutrino.elf) através do loader de estágio 2,
 * sem reiniciar a IOP, preservando todos os módulos USB/BDM e fileXio ativos.
 *
 * @param argc Número total de argumentos em argv
 * @param argv argv[0] = caminho do ELF; argv[1] = argv[0] do programa ("" para herdar); argv[2..] = opções
 */
void run_loader(int argc, char *argv[]);

#endif /* PS2L_LOADER_H */
