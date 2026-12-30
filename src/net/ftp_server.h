#ifndef PS2L_FTP_SERVER_H
#define PS2L_FTP_SERVER_H

/* Servidor FTP: o computador abre as unidades do PS2 no FileZilla, no WinSCP ou no Explorador do Windows.
 * Roda numa thread propria e so fica ligado enquanto a tela Servidor FTP esta aberta. */

#define FTP_PORT      21
#define FTP_PASV_BASE 50000 /* portas dos dados (modo passivo): 50000 a 50063 */
#define FTP_PASV_N    64
#define FTP_USER      "ps2"

typedef struct {
    int  running;            /* 1 = thread no ar */
    int  listening;          /* 1 = porta aberta (rede pronta) */
    int  clients;            /* conexoes que ja deram a senha */
    int  busy;               /* 1 = arquivo a caminho */
    int  sending;            /* 1 = do PS2 para o computador */
    char status[96];
    char last_error[96];
    char xfer_name[64];
    unsigned long long xfer_done;
    unsigned long long xfer_total; /* 0 = o cliente nao disse o tamanho (envio para o PS2) */
    unsigned xfer_kbps;      /* velocidade medida */
    int  files;              /* arquivos concluidos desde que abriu */
} FtpStatus;

/* A rede precisa ter sido pedida antes (net_manager_ensure_started). password: so numeros, mostrada na TV. */
void ftp_server_start(const char *password);
/* Fecha as portas e espera a thread sair. Um arquivo pela metade e descartado se ia trocar outro. */
void ftp_server_stop(void);
void ftp_server_status(FtpStatus *out);
/* 1 (uma vez) se algo mudou nas unidades e a lista de jogos precisa ser lida de novo */
int ftp_server_take_dirty(void);

#endif
