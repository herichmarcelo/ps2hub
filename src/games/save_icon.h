#ifndef PS2L_SAVE_ICON_H
#define PS2L_SAVE_ICON_H

/* Inicializa sistema de icones de save 3D e cria thread em segundo plano */
void save_icon_init(void);

/* Pausa/retoma downloads de rede (pausar antes de lancar qualquer jogo) */

/* Encerra a thread de icones de save antes de lancar um ELF */
void save_icon_shutdown(void);

/* O programa nao abriu depois de save_icon_shutdown e o HUB continua: a thread volta */
void save_icon_resume(void);

/* Solicita carregamento (cache local primeiro, depois rede se constar no index.txt) */
void save_icon_request(const char *game_id);

/* Atualiza transferencia da fila de RAM no thread da UI (nao bloqueante) */
void save_icon_tick(void);

/* Renderiza icone 3D na caixa 64x64 em (x, y) rotacionado por angle (radianos).
 * Retorna 1 se desenhou o icone 3D, 0 se indisponivel (falha silenciosa). */
int save_icon_draw(const char *game_id, int x, int y, float angle);

/* VMC Manager: icone 3D de uma pasta de save numa VMC (caminho da imagem + nome da pasta).
 * request entra na fila da thread; draw desenha na caixa 64x64 e devolve 0 enquanto nao carregou. */
void save_icon_request_vmc_save(const char *vmc_path, const char *dir_name);
int save_icon_draw_vmc_save(const char *vmc_path, const char *dir_name, int x, int y, float angle);

#endif
