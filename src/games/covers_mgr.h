#ifndef PS2L_COVERS_MGR_H
#define PS2L_COVERS_MGR_H

#include <tamtypes.h>
#include <stddef.h>
#include "games/game.h"

/* Inicializa o gerenciador de capas e a thread assíncrona de carregamento */
void covers_mgr_init(void);

/* Encerra threads de capas antes de carregar outro ELF */
void covers_shutdown(void);
/* O programa nao abriu depois de covers_shutdown e o HUB continua: o carregador e a conferencia voltam. */
void covers_resume(void);

/* Atualiza o contador de frames do gerenciador de capas (chamado 1x por frame no renderizador) */
void covers_frame_tick(void);

/* Atualiza temporizadores e executa download agendado de capas apos o delay de boot (chamado a cada frame com dt) */
void covers_tick(float dt);

/* Converte serial OPL (ex: MALL_026.04) para padrão dash (ex: MALL-02604) */
void covers_serial_to_dash(const char *in, char *out, int max_len);

/* Converte padrão dash (ex: MALL-02604) para padrão OPL (ex: MALL_026.04) */
void covers_serial_to_opl(const char *in, char *out, int max_len);

/* Valida se a string é um serial real do PlayStation (ex: SLUS-21065, SCES_512.34, etc.) */
int covers_is_valid_serial(const char *s);

/* Jogos PS2 (modelo NULD): a capa existe se <casa>/COVER/<id>_s.c16 existe com o tamanho certo.
 * <casa> = pasta de onde o launcher.elf foi carregado (mass0: se for memory card). 1 arquivo aberto.
 * key = chave da tela (games_cover_key). Pega a trava do SIO2 sozinha: nao chamar com ela presa. */
int covers_has_cover(const char *key, int is_square);

/* Salva arquivo PNG puro no disco (sem conversão para .c16) */
int covers_save_png(const char *root, const char *serial, const void *data, size_t len);

/* Salva arquivo PNG de emulador em mass:/EMULADORES/<CONSOLE>/COVER/ */
int covers_save_emu_png(const char *cover_dir, const char *name, const void *data, size_t len);

/* Verifica se ROM de emulador já possui PNG na pasta do console */
int covers_has_emu_cover(const char *cover_dir, const char *slug, const char *stem);

/* Cache de falhas definitivas (404 Not Found) */
int  covers_failure_cache_has(const char *type, const char *id);
void covers_failure_cache_add(const char *type, const char *id, const char *reason);
void covers_failure_cache_remove(const char *type, const char *id);
void covers_failure_cache_clear_type(const char *type);

/* Limpa o cache de falhas em memória da sessão de emuladores */
void covers_emu_session_clear(const char *console_id);

/* Busca manual disparada pelo menu de opções do triângulo.
 * covers_manual_search_game: jogo PS2 (modelo NULD): confere <casa>/COVER, converte imagem local, baixa.
 * covers_manual_search: menu de PS1 do modo emulador (busca antiga). */
int covers_manual_search_game(const GameItem *g, char *out_msg, size_t msg_sz);
int covers_manual_search(const char *game_id, int platform, char *out_msg, size_t msg_sz);
int covers_manual_search_emu(const char *console_id, const char *rom_filename, const char *clean_title, char *out_msg, size_t msg_sz);

/* Conta arquivos .c16 legados no disco */
int covers_count_legacy_c16(void);

/* Migra capas de emuladores que foram salvas indevidamente em covers/ para <CONSOLE>/COVER/ */
void covers_migrate_emu_pngs(void);

/* Grava <root>/COVER/<serial>.c16 e, so se o grande deu certo, <serial>_s.c16 (o _s e o ultimo, como
 * no NULD: ele existindo, o par existe). Nao pega trava: quem chama segura o SIO2 se precisar. */
int covers_save_c16(const char *root, const char *serial, const void *big_px, const void *small_px, int is_square);

/* Carrega textura PNG em memória alinhada (64-byte).
 * is_big: 1 para selecionado (256x368), 0 para carousel (184x264). */
void *covers_load_c16(const char *serial, int is_big, int is_square);

/* Carrega textura PNG retornando as dimensões da textura gerada */
void *covers_load_c16_dim(const char *serial, int is_big, int is_square, int *out_w, int *out_h);

/* Obtém textura em cache (LRU) para exibição imediata nos cards central (is_big=1) e laterais (is_big=0) */
void *covers_get_texture(const char *serial, int is_big, int is_square, int *out_w, int *out_h);

/* Libera pixels carregados com covers_load_c16 */
void covers_free(void *pix);

/* Tenta importar e converter a capa do jogo diretamente da pasta ART/ (mass:, mass0:, host:) */
int covers_import_single_from_art(const char *serial, int is_square);

/* Escaneia todos os jogos carregados e importa capas faltantes da pasta ART/ */
void covers_import_all_from_art(void);

/* Inicia a tarefa de capas (agendada para os 60 s de boot): confere <casa>/COVER (1 arquivo por jogo),
 * converte uma vez as imagens locais e, se o download estiver ligado, baixa as que faltam (xlenore). */
void covers_start_downloader(void);

/* A rede acabou de conectar. Conferindo ou esperando a rede, a tarefa de capas ja segue sozinha para o download:
 * pedir de novo so repetiria a conferencia inteira. Parada, recomeca. Baixando, a rede caiu e voltou no meio:
 * confere de novo, para baixar as capas que ficaram para tras. */
void covers_network_ready(void);

/* Retorna o status atual do downloader (0=Inativo, 1=Conectando, 2=Baixando, 3=Concluido, <0=Erro) */
int covers_get_dl_status(int *out_done, int *out_total, int *out_got);

/* Retorna o contador de revisões (incrementado sempre que uma nova capa é gravada em disco) */
int covers_get_revision(void);

/* HUB Link (celular) */
/* Casa das capas (<casa>/COVER), a mesma que a tela de jogos usa. */
const char *covers_home_root(void);
/* Nome do arquivo da capa do jogo (sem extensao), ex. SLUS-20946. 1 se achou. */
int covers_game_file_id(const GameItem *g, char *out_id, size_t id_sz);
/* Caminho de <casa>/COVER/<id>.c16 (small=0) ou <id>_s.c16 (small=1). */
void covers_file_path(const char *id, int small, char *out, size_t out_sz);
/* A capa desse id mudou no disco: o card do jogo rele o arquivo. */
void covers_reload_id(const char *id);

#endif /* PS2L_COVERS_MGR_H */
