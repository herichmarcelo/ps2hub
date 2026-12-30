#ifndef PS2L_LAUNCH_H
#define PS2L_LAUNCH_H

/* Passos comuns antes de passar o controle para um jogo ou programa. A ordem e a mesma em todos os caminhos
 * (Neutrino, OPL, OPL pela rede, emuladores, Ember, POPStarter e .ELF):
 *   1. mensagem na tela;
 *   2. launch_stop_tasks();
 *   3. arquivos que o programa vai ler;
 *   4. SMB, rede, HDD, som, controle e tela;
 *   5. o programa. */

/* Mensagem de inicio: nome em cima, aviso embaixo e, com note, uma linha menor no fim. */
void launch_show(const char *title, const char *msg);
void launch_show_note(const char *title, const char *msg, const char *note);

/* Pede que as tarefas de capas, de icones de save e de downloads parem num ponto sem trava e espera cada uma.
 * Chamar ANTES de smb_manager_shutdown e net_manager_shutdown: a tarefa de capas pode estar usando os dois.
 * path: nome do caminho, so para o log. */
void launch_stop_tasks(const char *path);

/* Espera a procura do HD terminar e desliga o HD. Chamar por ultimo, logo antes de som, controle e video.
 * Sem isso a tela ficava preta: enquanto o ps2hdd espera um disco que nao existe, o IOP nao carrega programa algum. */
void launch_release_hdd(const char *title);
void launch_wait_hdd(const char *title); /* so a espera, sem desligar o HD */

/* Grava no memory card o que falta para a volta ao HUB (boot_installer_prepare_return em mc0:). Se precisar gravar,
 * avisa na tela e depois volta a mostrar title e msg. Chamar depois de launch_stop_tasks.
 * Retorna 1 se mc0:/BOOT/BOOT.ELF pode ser usado. */
int launch_prepare_return(const char *title, const char *msg);

/* O programa nao abriu e o HUB continua: as tarefas e o vigia voltam a rodar. */
void launch_resume_tasks(void);

#endif
