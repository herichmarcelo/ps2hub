#ifndef PS2L_SMB_MANAGER_H
#define PS2L_SMB_MANAGER_H

#include <tamtypes.h>
#include <stdint.h>
#include <stddef.h>

typedef enum {
    SMB_STATE_OFF = 0,          /* Desativado / Não iniciado */
    SMB_STATE_WAIT_NET,         /* Aguardando pilha de rede e IP */
    SMB_STATE_CONNECTING,       /* Conectando ao servidor e negociando sessao */
    SMB_STATE_CONNECTED,        /* Conectado e compartilhamento pronto */
    SMB_STATE_AUTH_FAILED,      /* Falha de login (usuario ou senha invalidos) */
    SMB_STATE_SHARE_NOT_FOUND,  /* Compartilhamento nao encontrado no servidor */
    SMB_STATE_SERVER_DOWN,      /* Servidor inacessivel / timeout de conexao */
    SMB_STATE_ERROR             /* Erro generico */
} SmbState;

/* Inicializa o gerenciador SMB */
void smb_manager_init(void);

/* Solicita conexão assíncrona ao compartilhamento SMB (não trava UI a 60 FPS) */
void smb_manager_connect(void);

/* Desconecta do compartilhamento SMB e libera recursos */
void smb_manager_disconnect(void);

/* Retorna o estado atual da conexão SMB */
SmbState smb_manager_get_state(void);

/* Retorna 1 se conectado e pronto para ler jogos/arquivos, 0 caso contrário */
int smb_manager_is_connected(void);

/* Retorna string amigável em português do status da conexão */
const char *smb_manager_get_status_str(void);

/* Retorna servidor e compartilhamento configurados */
const char *smb_manager_get_server(void);
const char *smb_manager_get_share(void);

/* Callback de listagem de arquivos e diretórios */
typedef void (*SmbDirCallback)(const char *name, uint64_t size_bytes, int is_dir, void *user_data);

/* Lista arquivos de uma subpasta do compartilhamento (ex: "DVD", "CD", "APPS", "POPS", ou "")
 * Retorna número de itens encontrados, ou negativo se erro */
int smb_manager_list_dir(const char *subpath, SmbDirCallback cb, void *user_data);

/* Callback de progresso de download (bytes_done, bytes_total) */
typedef void (*SmbProgressCallback)(size_t bytes_done, size_t bytes_total);

/* Baixa um arquivo do compartilhamento SMB para o armazenamento local.
 * smb_rel_path: caminho no SMB (ex: "APPS/WLE.ELF" ou "smb:/APPS/WLE.ELF")
 * dest_local_path: caminho destino local (ex: "mass:/SYS-LOAD/cache.elf")
 * progress_cb: callback de progresso opcional
 * Retorna 0 em caso de sucesso, negativo em caso de erro */
int smb_manager_download_file(const char *smb_rel_path, const char *dest_local_path, SmbProgressCallback progress_cb);

/* Extrai o Game ID (Serial) do SYSTEM.CNF diretamente de uma ISO remota no compartilhamento SMB.
 * subpath: caminho relativo no SMB (ex: "DVD/Sly 3.iso")
 * out_id: buffer de destino para o serial (ex: "SCES_538.16")
 * max_len: tamanho do buffer
 * Retorna 1 se encontrou e extraiu com sucesso, 0 caso contrario */
int smb_manager_extract_iso_id(const char *subpath, char *out_id, size_t max_len);

/* Finaliza o subsistema SMB antes de transferir controle a outro ELF */
/* 1 se o PC dos jogos aceita conexao agora e o login nao foi recusado. Sem isto, com o PC desligado, o motor do jogo fica
 * na tela preta tentando conectar */
int smb_manager_server_answers(void);

void smb_manager_shutdown(void);

/* Streaming direto de arquivos SMB (SMB1 e SMB2/SMB3) para o HMS Media Player */
typedef struct SmbStreamFile SmbStreamFile;
SmbStreamFile *smb_manager_stream_open(const char *smb_path);
int            smb_manager_stream_read(SmbStreamFile *f, void *buf, size_t len);
int64_t        smb_manager_stream_seek(SmbStreamFile *f, int64_t offset, int whence);
uint64_t       smb_manager_stream_size(SmbStreamFile *f);
uint64_t       smb_manager_stream_tell(SmbStreamFile *f);
void           smb_manager_stream_close(SmbStreamFile *f);

#endif /* PS2L_SMB_MANAGER_H */
