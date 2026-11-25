# Documentação da Pilha de Rede PS2: SMAP, lwIP, DHCP e Ping

**Módulo:** Subsistema de Rede do PS2 NEXUS OS  
**Localização:** `src/net/`  
**Referência:** `ref_nuld/net.c` e `samples/network/tcpip-dhcp/ps2ip.c`  

---

## 1. Módulos Necessários no IOP

| Módulo IRX | Função no Hardware |
| :--- | :--- |
| `ps2dev9.irx` | Interface de barramento para o Network Adapter / Dev9 / Disco Rígido. |
| `netman.irx` | Network Manager do PS2SDK: multiplexa os pacotes entre o driver e a CPU. |
| `smap.irx` | Driver físico do chip Ethernet Sony SMAP (10/100 Mbps). |

---

## 2. Bibliotecas Necessárias no EE (Makefile)

- `-lnetman`: Controle de duplex, ioctl de link status e buffer ring.
- `-lps2ip`: Pilha de protocolos TCP/IP (lwIP 2.x compilada para o EE).

---

## 3. Fluxo de Obtenção de IP (DHCP) Corrigido

1. `SifExecModuleBuffer()` carrega `ps2dev9`, `netman` e `smap`.
2. `NetManInit()` registra a interface `sm0` e inicia o monitoramento Ethernet.
3. `ps2ipInit()` inicia a pilha TCP/IP (lwIP).
4. **Espera de Link Físico Ativo**: A thread de gerenciamento aguarda o link status (`netman_get_link_status() == NETMAN_NETIF_ETH_LINK_UP`). No emulador PCSX2 / hardware real, essa negociação leva tipicamente ~14 segundos (`SMAP: 10BaseT Half Duplex Mode`).
5. `ps2ip_setconfig()` define `dhcp_enabled = 1` e inicia a contagem de timeout (28 segundos **a partir do Link Up**).
6. O console envia `DHCP Discover` e recebe o `DHCP Ack` do roteador físico ou do roteador virtual do DEV9 Sockets (`192.0.2.100`, GW `192.0.2.1`).
7. Ao atingir o estado `DHCP_STATE_BOUND` (IP != `0.0.0.0`), o IP real, máscara e gateway são consolidados.
8. O DNS primário é configurado automaticamente com base no gateway recebido via DHCP (resolvendo requisições no PCSX2 Sockets).
9. O console passa a responder comandos `ping <IP>` na rede local e comunica-se normalmente com servidores SMB e internet.

---

## 4. PCSX2 DEV9 Sockets e Resolução DNS Resiliente

Para detalhes completos sobre a arquitetura no modo Sockets do PCSX2, mitigação do Erro 10013 do Windows, otimização de MTU (1400 bytes estilo NULD), cache de DNS e fallback Anycast para CDNs, consulte o documento dedicado:
* [Arquitetura de Rede, PCSX2 Sockets e Resolução DNS Resiliente](file:///c:/Projects/PS2_HUB/docs/rede_pcsx2_sockets_dns.md)
