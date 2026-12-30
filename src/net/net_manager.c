#include "net_manager.h"
#include "net/sif0_guard.h"
#include "irx/irx_modules.h"
#include "util/log.h"
#include "util/ini.h"

#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <netman.h>
#include <ps2ip.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

extern void *_gp;

/* Declaração de auxílio para parser de IP do lwIP */
int ip4addr_aton(const char *cp, struct ip4_addr *addr);

static volatile NetState s_state = NET_STATE_OFF;
static volatile int s_running = 0;
static volatile int s_reconfig_needed = 0;
static volatile int s_contingency = 0;

static int  s_use_dhcp = 1;
static char s_cfg_ip[16]   = "192.168.1.155";
static char s_cfg_mask[16] = "255.255.255.0";
static char s_cfg_gw[16]   = "192.168.1.1";
static char s_cfg_dns[16]  = "1.1.1.1";

static char s_live_ip[16]   = "0.0.0.0";
static char s_live_mask[16] = "0.0.0.0";
static char s_live_gw[16]   = "0.0.0.0";
static char s_live_dns[16]  = "0.0.0.0";

static char s_net_stack[16384] __attribute__((aligned(16)));
static int  s_thread_id = -1;
static int  s_modules_loaded     = 0;
static int  s_netman_initialized = 0;
static int  s_ps2ip_initialized  = 0;

static void apply_network_config(void)
{
    struct ip4_addr a, m, g, d0, d1;
    ip4_addr_set_zero(&a);
    ip4_addr_set_zero(&m);
    ip4_addr_set_zero(&g);
    ip4_addr_set_zero(&d0);
    ip4_addr_set_zero(&d1);

    const char *primary_dns = (s_cfg_dns[0] != '\0') ? s_cfg_dns : "1.1.1.1";
    const char *secondary_dns = (strcmp(primary_dns, "1.1.1.1") == 0) ? "8.8.8.8" : "1.1.1.1";

    ip4addr_aton(primary_dns, &d0);
    ip4addr_aton(secondary_dns, &d1);

    if (!s_use_dhcp) {
        ip4addr_aton(s_cfg_ip, &a);
        ip4addr_aton(s_cfg_mask, &m);
        ip4addr_aton(s_cfg_gw, &g);
    }

    t_ip_info info;
    if (ps2ip_getconfig("sm0", &info) >= 0) {
        info.dhcp_enabled = s_use_dhcp ? 1 : 0;
        if (!s_use_dhcp) {
            memcpy(&info.ipaddr, &a, 4);
            memcpy(&info.netmask, &m, 4);
            memcpy(&info.gw, &g, 4);
        } else {
            memset(&info.ipaddr, 0, 4);
            memset(&info.netmask, 0, 4);
            memset(&info.gw, 0, 4);
        }
        ps2ip_setconfig(&info);

        /* Configura Servidor Primário e Secundário de DNS */
        dns_setserver(0, (ip_addr_t *)&d0);
        dns_setserver(1, (ip_addr_t *)&d1);
    }

    /* Otimização de MTU (1400 bytes, padrão NULD para compatibilidade máxima com roteadores/PCSX2) */
    struct netif *n = netif_find("sm0");
    if (n) {
        u16 *p_mtu = (u16 *)((u8 *)n + 40);
        if (*p_mtu == 1500) {
            *p_mtu = 1400;
        }
    }

    if (!s_use_dhcp) {
        snprintf(s_live_ip, sizeof(s_live_ip), "%s", s_cfg_ip);
        snprintf(s_live_mask, sizeof(s_live_mask), "%s", s_cfg_mask);
        snprintf(s_live_gw, sizeof(s_live_gw), "%s", s_cfg_gw);
        snprintf(s_live_dns, sizeof(s_live_dns), "%s", primary_dns);
        s_state = NET_STATE_CONNECTED;
        log_info("Rede: IP Estatico aplicado: %s (Mask: %s, GW: %s, DNS: %s)",
                 s_live_ip, s_live_mask, s_live_gw, s_live_dns);
    } else {
        snprintf(s_live_ip, sizeof(s_live_ip), "0.0.0.0");
        snprintf(s_live_mask, sizeof(s_live_mask), "0.0.0.0");
        snprintf(s_live_gw, sizeof(s_live_gw), "0.0.0.0");
        snprintf(s_live_dns, sizeof(s_live_dns), "%s", primary_dns);
        s_state = NET_STATE_WAIT_DHCP;
        log_info("Rede: DHCP solicitado ao roteador...");
    }
}

static void net_worker_thread(void *arg)
{
    (void)arg;
    int ret = 0;
    int id;

    s_state = NET_STATE_STARTING;
    log_info("Rede: inicializando pilha de rede sob demanda...");

    /* 1. Garante que DEV9 esteja inicializado de forma segura e sincronizada */
    if (dev9_ensure_loaded() != 0) {
        log_warn("Rede: dev9_ensure_loaded() falhou - Hardware ausente ou desabilitado");
        s_state = NET_STATE_NO_HARDWARE;
        s_running = 0;
        return;
    }

    /* 2. Carrega módulos de rede no IOP sob o semáforo de proteção */
    if (!s_modules_loaded) {
        iop_mod_lock();

        clock_t t0, t1;

        /* NETMAN */
        t0 = clock();
        id = SifExecModuleBuffer(netman_irx, size_netman_irx, 0, NULL, &ret);
        t1 = clock();
        log_info("Rede: NETMAN carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));
        if (id < 0 || ret == 1) {
            log_error("Rede: netman falhou (id=%d ret=%d)", id, ret);
            iop_mod_unlock();
            s_state = NET_STATE_NO_HARDWARE;
            s_running = 0;
            return;
        }

        /* SMAP */
        t0 = clock();
        id = SifExecModuleBuffer(smap_irx, size_smap_irx, 0, NULL, &ret);
        t1 = clock();
        log_info("Rede: SMAP carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));
        if (id < 0 || ret == 1) {
            log_error("Rede: smap falhou (id=%d ret=%d)", id, ret);
            iop_mod_unlock();
            s_state = NET_STATE_NO_HARDWARE;
            s_running = 0;
            return;
        }

        iop_mod_unlock();

        s_modules_loaded = 1;
        log_info("Rede: modulos NETMAN/SMAP carregados no IOP com sucesso.");
    }

    /* 3. Inicializa NetMan */
    if (!s_netman_initialized) {
        if (NetManInit() != 0) {
            log_error("Rede: NetManInit falhou");
            s_state = NET_STATE_NO_HARDWARE;
            s_running = 0;
            return;
        }
        s_netman_initialized = 1;
    }

    /* Auto-negociação de link Ethernet (10/100 Mbps, Full/Half Duplex) */
    NetManSetLinkMode(NETMAN_NETIF_ETH_LINK_MODE_AUTO);

    /* 4. Inicializa pilha TCP/IP ps2ip (lwIP) */
    if (!s_ps2ip_initialized) {
        struct ip4_addr init_ip, init_nm, init_gw;
        if (!s_use_dhcp) {
            ip4addr_aton(s_cfg_ip, &init_ip);
            ip4addr_aton(s_cfg_mask, &init_nm);
            ip4addr_aton(s_cfg_gw, &init_gw);
        } else {
            ip4_addr_set_zero(&init_ip);
            ip4_addr_set_zero(&init_nm);
            ip4_addr_set_zero(&init_gw);
        }

        log_info("Rede: inicializando ps2ipInit...");
        ps2ipInit(&init_ip, &init_nm, &init_gw);
        s_ps2ip_initialized = 1;
    }

    /* Aplica a configuração selecionada pelo usuário (DHCP ou Estático) */
    apply_network_config();

    /* 5. Loop de monitoramento contínuo em segundo plano */
    clock_t t_init = clock();
    clock_t t_link_up = 0;
    int link_was_up = 0;
    int dhcp_wait_ticks = 0;
    int last_log_sec = -1;
    unsigned int guard_seen = 0;
    int guard_ticks = 0;

    while (s_running) {
        /* No maximo uma linha por minuto: quantas vezes a protecao do canal da rede agiu */
        if (++guard_ticks >= 120) {
            guard_ticks = 0;
            unsigned int now = sif0_guard_count();
            if (now != guard_seen) {
                guard_seen = now;
                log_info("Rede: protecao do SIF0 agiu %u vezes desde o inicio", now);
            }
        }

        /* Verifica se foi solicitada reconfiguração em tempo de execução */
        if (s_reconfig_needed) {
            s_reconfig_needed = 0;
            apply_network_config();
            dhcp_wait_ticks = 0;
            link_was_up = 0;
            last_log_sec = -1;
        }

        /* Verifica status físico do link */
        int link = NetManIoctl(NETMAN_NETIF_IOCTL_GET_LINK_STATUS, NULL, 0, NULL, 0);
        if (link != NETMAN_NETIF_ETH_LINK_STATE_UP) {
            s_state = NET_STATE_NO_LINK;
            dhcp_wait_ticks = 0;
            link_was_up = 0;
            last_log_sec = -1;
            usleep(500000); /* 500ms */
            continue;
        }

        /* Se o link físico acabou de subir */
        if (!link_was_up) {
            link_was_up = 1;
            t_link_up = clock();
            log_info("Rede: Link UP detectado em %u ms (NETMAN link status=%d)",
                     (unsigned)((t_link_up - t_init) * 1000 / CLOCKS_PER_SEC), link);
        }

        if (s_use_dhcp) {
            t_ip_info chk;
            if (ps2ip_getconfig("sm0", &chk) >= 0) {
                /* O lwIP marca BOUND antes de gravar o endereco (dhcp_bind chama netif_set_addr depois):
                 * so vale com IP de verdade, e se o roteador trocar o IP os textos sao refeitos. */
                u8 *ipb = (u8 *)&chk.ipaddr;
                char cur_ip[16];
                snprintf(cur_ip, sizeof(cur_ip), "%u.%u.%u.%u", ipb[0], ipb[1], ipb[2], ipb[3]);
                if (chk.dhcp_status == DHCP_STATE_BOUND && (ipb[0] | ipb[1] | ipb[2] | ipb[3])) {
                    if (s_state != NET_STATE_CONNECTED || s_contingency || strcmp(cur_ip, s_live_ip) != 0) {
                        s_state = NET_STATE_CONNECTED;
                        s_contingency = 0;

                        clock_t t_bound = clock();
                        unsigned ms_total = (unsigned)((t_bound - t_init) * 1000 / CLOCKS_PER_SEC);
                        unsigned ms_link = (t_link_up > 0) ? (unsigned)((t_bound - t_link_up) * 1000 / CLOCKS_PER_SEC) : 0;

                        /* Lê os IPs concedidos pelo DHCP do emulador/roteador */
                        u8 *p = (u8 *)&chk.ipaddr;
                        snprintf(s_live_ip, sizeof(s_live_ip), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
                        p = (u8 *)&chk.netmask;
                        snprintf(s_live_mask, sizeof(s_live_mask), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
                        p = (u8 *)&chk.gw;
                        snprintf(s_live_gw, sizeof(s_live_gw), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);

                        /* DNS: se fornecido pelo DHCP, usa o DNS real; se vazio, adota o Gateway */
                        const ip_addr_t *dn = dns_getserver(0);
                        if (dn && *(const u32 *)dn != 0) {
                            p = (u8 *)dn;
                            snprintf(s_live_dns, sizeof(s_live_dns), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
                            log_info("Rede: DNS obtido via DHCP: %s", s_live_dns);
                        } else {
                            /* No PCSX2 DEV9 Sockets o DNS costuma ser o próprio Gateway (192.0.2.1) */
                            snprintf(s_live_dns, sizeof(s_live_dns), "%s", s_live_gw);
                            struct ip4_addr gw_dns;
                            if (ip4addr_aton(s_live_dns, &gw_dns)) {
                                dns_setserver(0, (ip_addr_t *)&gw_dns);
                            }
                            log_warn("Rede: DNS DHCP vazio, adotando Gateway como DNS: %s", s_live_dns);
                        }

                        log_info("Rede: DHCP CONECTADO em %u ms (%u ms apos Link UP). IP: %s, GW: %s, MASK: %s, DNS: %s",
                                 ms_total, ms_link, s_live_ip, s_live_gw, s_live_mask, s_live_dns);
                    }
                } else {
                    /* DHCP ainda em negociação: registra 1 linha por segundo */
                    dhcp_wait_ticks++;
                    int cur_sec = dhcp_wait_ticks / 2;
                    if (cur_sec != last_log_sec) {
                        last_log_sec = cur_sec;
                        log_info("Rede: DHCP tick %d (%d s apos Link UP), status lwIP=%d",
                                 dhcp_wait_ticks, cur_sec, chk.dhcp_status);
                    }

                    /* Timeout de 28 s: NÃO desliga o DHCP; mantém tentando em background */
                    if (dhcp_wait_ticks > 56) {
                        if (s_state != NET_STATE_DHCP_FAILED) {
                            s_state = NET_STATE_DHCP_FAILED;
                            log_warn("Rede: Timeout de DHCP (~28 s). Mantendo DHCP ativo em background sem forcar contingencia.");
                        }
                    } else {
                        s_state = NET_STATE_WAIT_DHCP;
                    }
                }
            }
        } else {
            /* Modo IP Estático manual com Link UP */
            s_state = NET_STATE_CONNECTED;
        }

        usleep(500000); /* 500ms */
    }

    log_info("Rede: worker thread encerrando.");
}

void net_manager_start(int use_dhcp, const char *static_ip, const char *netmask, const char *gw, const char *dns)
{
    if (s_running) {
        net_manager_reconfigure(use_dhcp, static_ip, netmask, gw, dns);
        return;
    }

    s_use_dhcp = use_dhcp;
    s_contingency = 0;
    if (static_ip) snprintf(s_cfg_ip, sizeof(s_cfg_ip), "%s", static_ip);
    if (netmask)   snprintf(s_cfg_mask, sizeof(s_cfg_mask), "%s", netmask);
    if (gw)        snprintf(s_cfg_gw, sizeof(s_cfg_gw), "%s", gw);
    if (dns)       snprintf(s_cfg_dns, sizeof(s_cfg_dns), "%s", dns);

    s_running = 1;
    s_reconfig_needed = 0;

    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = net_worker_thread;
    th.stack = s_net_stack;
    th.stack_size = sizeof(s_net_stack);
    th.gp_reg = &_gp;
    th.initial_priority = 0x48;

    s_thread_id = CreateThread(&th);
    if (s_thread_id >= 0) {
        StartThread(s_thread_id, NULL);
        log_info("Rede: thread de gerenciamento criada (tid=%d)", s_thread_id);
    } else {
        log_error("Rede: falha ao criar thread de rede");
        s_state = NET_STATE_NO_HARDWARE;
        s_running = 0;
    }
}

void net_manager_ensure_started(void)
{
    if (s_state == NET_STATE_OFF && !s_running) {
        LauncherConfig *cfg = ini_get();
        if (cfg) {
            net_manager_start(cfg->net_mode == 0, cfg->ip_addr, cfg->netmask, cfg->gateway, cfg->dns);
        } else {
            net_manager_start(1, NULL, NULL, NULL, NULL);
        }
    }
}

void net_manager_reconfigure(int use_dhcp, const char *static_ip, const char *netmask, const char *gw, const char *dns)
{
    s_use_dhcp = use_dhcp;
    s_contingency = 0;
    if (static_ip) snprintf(s_cfg_ip, sizeof(s_cfg_ip), "%s", static_ip);
    if (netmask)   snprintf(s_cfg_mask, sizeof(s_cfg_mask), "%s", netmask);
    if (gw)        snprintf(s_cfg_gw, sizeof(s_cfg_gw), "%s", gw);
    if (dns)       snprintf(s_cfg_dns, sizeof(s_cfg_dns), "%s", dns);
    s_reconfig_needed = 1;
}

NetState net_manager_get_state(void)
{
    return s_state;
}

const char *net_manager_get_status_str(void)
{
    switch (s_state) {
    case NET_STATE_OFF:         return "Desativado (Modo Economia)";
    case NET_STATE_STARTING:    return "Carregando Drivers DEV9/SMAP...";
    case NET_STATE_WAIT_LINK:   return "Aguardando Cabo de Rede...";
    case NET_STATE_WAIT_DHCP:   return "Aguardando DHCP...";
    case NET_STATE_CONNECTED:   return s_contingency ? "Conectado (Contingencia)" : (s_use_dhcp ? "Conectado (DHCP)" : "Conectado (Manual)");
    case NET_STATE_NO_HARDWARE: return "Adaptador de Rede Ausente";
    case NET_STATE_NO_LINK:     return "Cabo de Rede Desconectado";
    case NET_STATE_DHCP_FAILED: return "Aguardando DHCP...";
    default:                    return "Desconhecido";
    }
}

const char *net_manager_get_ip(void)
{
    return s_live_ip;
}

const char *net_manager_get_netmask(void)
{
    return s_live_mask;
}

const char *net_manager_get_gateway(void)
{
    return s_live_gw;
}

const char *net_manager_get_dns(void)
{
    return s_live_dns;
}

int net_manager_is_dhcp(void)
{
    return s_use_dhcp || s_contingency;
}

int net_manager_is_connected(void)
{
    return (s_state == NET_STATE_CONNECTED);
}

void net_manager_shutdown(void)
{
    if (s_running) {
        s_running = 0;
        if (s_thread_id >= 0) {
            usleep(100000);
            DeleteThread(s_thread_id);
            s_thread_id = -1;
        }
    }

    if (s_netman_initialized) {
        NetManDeinit();
        s_netman_initialized = 0;
    }

    s_state = NET_STATE_OFF;
    log_info("Rede: subsistema finalizado.");
}
