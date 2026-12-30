#ifndef PS2L_UPDATE_H
#define PS2L_UPDATE_H

/* Atualizacao do HUB pela internet (ideia do NULD, update.c). A release do GitHub traz dois arquivos a mais, feitos por
 * tools/atualizacao/gerar.py:
 *   update.txt  versao, arquivos (nome, destino, tamanho, SHA-256) e as novidades
 *   update.sig  assinatura ECDSA P-256 do update.txt, feita com a chave privada de quem publica
 * A conexao do HUB nao confere certificado (http_client.c), entao nada e instalado sem a assinatura conferir com a
 * chave publica de update_key.h e sem cada arquivo bater com o tamanho e o hash. */

#define UPD_MAXF 8
#define UPD_NOTES_MAX 6144

typedef struct {
    char asset[48], dest[96], sha[65];
    int size;
    int only_if_exists; /* "se-existir": quem apagou esse motor do pendrive nao o recebe de volta */
} UpdFile;

typedef struct {
    char version[16];
    UpdFile f[UPD_MAXF];
    int n;
    char notes[UPD_NOTES_MAX];
} UpdManifest;

typedef enum {
    UPD_IDLE = 0,
    UPD_CHECKING,
    UPD_NONE,        /* conferido: nao ha versao nova */
    UPD_AVAILABLE,
    UPD_DOWNLOADING,
    UPD_WRITING,     /* gravando e trocando: nao da para cancelar */
    UPD_DONE,        /* instalada; falta reiniciar o HUB */
    UPD_ERROR
} UpdState;

typedef struct {
    UpdState state;
    int file, files;      /* arquivo atual (1..files) */
    int done, total;      /* bytes do arquivo atual */
    char name[48];
    char error[96];
} UpdStatus;

int upd_newer(const char *a, const char *b);          /* 1 se a ("2.1") e mais nova que b ("2.0-dev.3") */
int upd_parse(const char *text, UpdManifest *m);      /* 1 se o texto vale */

/* Pede a conferencia numa thread. Nao faz nada se ja houver trabalho em andamento ou versao instalada. */
void update_check_start(void);
void update_install_start(void);
void update_cancel(void);
void update_status(UpdStatus *out);
const UpdManifest *update_manifest(void);             /* vale de UPD_AVAILABLE em diante */
int update_busy(void);                                /* baixando ou gravando */
/* Ha versao nova que o usuario nao pulou */
int update_should_tell(void);

#endif
