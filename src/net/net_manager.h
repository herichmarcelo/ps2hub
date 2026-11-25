#ifndef PS2L_NET_MANAGER_H
#define PS2L_NET_MANAGER_H

typedef enum {
    NET_STATE_OFF = 0,
    NET_STATE_STARTING,
    NET_STATE_WAIT_LINK,
    NET_STATE_WAIT_DHCP,
    NET_STATE_CONNECTED,
    NET_STATE_NO_HARDWARE,
    NET_STATE_NO_LINK,
    NET_STATE_DHCP_FAILED
} NetState;

/* Inicia a pilha de rede em thread de segundo plano (não trava a interface 60 FPS) */
void net_manager_start(int use_dhcp, const char *static_ip, const char *netmask, const char *gw, const char *dns);

/* Inicia a rede sob demanda lendo os dados do launcher.ini se ainda estiver desligada */
void net_manager_ensure_started(void);

/* Atualiza a configuração de rede em tempo de execução sem reiniciar o console */
void net_manager_reconfigure(int use_dhcp, const char *static_ip, const char *netmask, const char *gw, const char *dns);

/* Retorna o estado atual da conexão */
NetState net_manager_get_state(void);

/* Retorna uma string descritiva amigável do estado da rede */
const char *net_manager_get_status_str(void);

/* Retorna os parâmetros de rede reais em tempo de execução */
const char *net_manager_get_ip(void);
const char *net_manager_get_netmask(void);
const char *net_manager_get_gateway(void);
const char *net_manager_get_dns(void);

/* 1 se estiver em modo DHCP, 0 se IP estático */
int net_manager_is_dhcp(void);

/* 1 se estiver conectado e respondendo, 0 caso contrário */
int net_manager_is_connected(void);

/* Finaliza a pilha de rede antes de lançar outro ELF (Neutrino/POPStarter) */
void net_manager_shutdown(void);

#endif /* PS2L_NET_MANAGER_H */
