#ifndef PS2L_HTTP_CLIENT_H
#define PS2L_HTTP_CLIENT_H

#include <tamtypes.h>

#define HTTP_ERR_DNS          -1
#define HTTP_ERR_CONNECT      -2
#define HTTP_ERR_TLS          -3
#define HTTP_ERR_PROTO        -4
#define HTTP_ERR_TIMEOUT      -5
#define HTTP_ERR_BUF_OVERFLOW -6
#define HTTP_ERR_DISK_FULL    -7
#define HTTP_ERR_CANCELLED    -8

/* Callback de progresso de download:
 * Retorna 0 para continuar.
 * Retorna 1 para pausar (mantendo .part para retomar via Range).
 * Retorna 2 para cancelar (limpando o arquivo .part). */
typedef int (*HttpProgressCb)(u32 downloaded, u32 total, u32 bytes_sec, void *user);

/* Realiza requisição HTTP ou HTTPS GET a partir de uma URL completa.
 * Segue até 3 redirecionamentos (301, 302, 307, 308).
 * Retorna o código de status HTTP (ex: 200) ou HTTP_ERR_*.
 * Em caso de status 200, *body_offset indica o início dos dados e *body_len o tamanho. */
int http_get_url(const char *url, char *buf, int max_buf, int *body_offset, int *body_len);

/* O mesmo, avisando cb a cada pedaco (downloaded inclui o cabecalho; total e bytes_sec vao zerados).
 * cb != 0 desiste e devolve HTTP_ERR_CANCELLED. */
int http_get_url_cb(const char *url, char *buf, int max_buf, int *body_offset, int *body_len, HttpProgressCb cb, void *user);

/* 0 se o endereco IPv4 aceita conexao TCP nesta porta dentro do prazo; senao HTTP_ERR_* */
int http_tcp_probe(const char *ip, int port, int timeout_sec);

/* Realiza requisição HTTP/HTTPS direta especificando parâmetros */
int http_request(const char *host, int port, int is_https, const char *path, char *buf, int max_buf, int *body_offset, int *body_len);

/* Mantém compatibilidade com chamadas HTTPS legadas */
int https_get(const char *host, const char *path, char *buf, int max_buf, int *body_offset, int *body_len);

/* Baixa uma URL diretamente para um arquivo em disco via streaming.
 * Grava inicialmente em <dest_path>.part e renomeia para <dest_path> ao concluir.
 * Suporta Range resume se <dest_path>.part já existir.
 * Segue até 3 redirecionamentos 301/302 (inclusive troca http/https).
 * Verifica espaço livre antes de iniciar o download.
 * Informa o progresso através de cb. Se cb retornar != 0, interrompe o download.
 * Retorna 200 em caso de sucesso, ou código HTTP / HTTP_ERR_*. */
int http_download_file(const char *url, const char *dest_path, HttpProgressCb cb, void *user);

/* Retorna texto explicativo em português para mensagens ao usuário */
const char *http_client_errstr(int err);

#endif
