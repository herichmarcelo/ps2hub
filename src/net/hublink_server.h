#ifndef PS2L_HUBLINK_SERVER_H
#define PS2L_HUBLINK_SERVER_H

/* HUB Link: o app do celular gerencia jogos, capas e arquivos pela rede local.
 * Descoberta: UDP 47990 ("HUBLINK?"). API: HTTP na porta 47989, uma conexao por vez.
 * O servidor roda numa thread propria e so fica ligado enquanto a tela HUB Link esta aberta. */

#define HUBLINK_HTTP_PORT 47989
#define HUBLINK_UDP_PORT  47990

typedef struct {
    int  running;            /* 1 = thread no ar */
    int  listening;          /* 1 = porta aberta (rede pronta) */
    char code[8];            /* codigo de 6 digitos mostrado na TV */
    char device[48];         /* ultimo aparelho pareado */
    char status[96];         /* frase curta: "Esperando celular", "Recebendo ..." */
    char last_error[96];
    unsigned long long xfer_done;  /* bytes do envio atual */
    unsigned long long xfer_total; /* tamanho final do arquivo (0 = sem envio) */
    unsigned xfer_kbps;      /* velocidade medida do ultimo bloco */
    char xfer_name[64];
    int  requests;           /* pedidos atendidos desde que abriu */
} HubLinkStatus;

/* Liga a thread. Usa o codigo e o token salvos em <casa>/HUBLINK/pareamento.txt (o celular continua pareado depois
 * do jogo); sem o arquivo, gera um codigo novo. A rede precisa ter sido pedida antes (net_manager_ensure_started). */
void hublink_server_start(void);
/* Codigo novo: o celular pareado perde o acesso e precisa do codigo da TV de novo. */
void hublink_server_new_code(void);
/* Desliga, fecha as portas e espera a thread sair. */
void hublink_server_stop(void);
/* Estado para a tela (copia, pode ler a qualquer momento). */
void hublink_server_status(HubLinkStatus *out);
/* Chamada a cada quadro pela tela (thread principal): faz o que nao pode rodar na thread do servidor,
 * como varrer os jogos de novo. */
void hublink_server_main_tick(void);

#endif
