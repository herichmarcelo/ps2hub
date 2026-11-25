# Diagnóstico Completo: Pilha de Rede Real (SMAP, PS2IP, DHCP e Ping) no PS2

**Projeto:** PS2 NEXUS OS (PS2_HUB)  
**Módulo:** Rede, Protocolo SMB e DHCP  
**Status Atual:** Os valores exibidos na interface eram lidos diretamente do arquivo `launcher.ini` (valores padrão salvos em texto), sem inicialização da controladora de rede física da Sony (`SMAP`) nem da pilha TCP/IP (`ps2ip`).  
**Referência Oficial do PS2SDK:** `samples/network/tcpip-dhcp/ps2ip.c` e `ref_nuld/net.c`  
**Data:** 18 de Novembro de 2026  

---

## 1. Por que o PS2 não responde ao Ping e não busca IP via DHCP?

No PlayStation 2, a CPU principal (**Emotion Engine - EE**) não tem acesso elétrico direto à porta de rede Ethernet. A placa de rede física (**SMAP**) é conectada através do chip de expansão (**DEV9**) gerenciado pelo processador de I/O (**IOP**).

Para que o console obtenha um IP real do roteador via DHCP e responda a requisições ICMP (Ping), é obrigatório que:
1. Os drivers físicos de rede sejam carregados no processador de I/O (**IOP**).
2. O gerenciador de rede (**NETMAN**) e a pilha TCP/IP (**lwIP / ps2ip**) sejam inicializados.
3. A interface `sm0` (SMAP) solicite a concessão de endereço (DHCP Lease) ao roteador da rede local.

Atualmente no código do `PS2_HUB`:
- O `Makefile` não possui as bibliotecas `-lnetman` e `-lps2ip` vinculadas ao executável.
- Os módulos `.IRX` de rede não estão embutidos no binário:
  - `ps2dev9.irx` (Controlador da baía de expansão DEV9 / Ethernet / HDD)
  - `netman.irx` (Gerenciador de pacotes de rede do IOP)
  - `smap.irx` (Driver do chip Ethernet da Sony de 100 Mbps)
- A tela de configurações exibia a string de texto `"192.168.1.150"` configurada no arquivo `launcher.ini`. Como a placa de rede estava "adormecida" (sem driver carregado), o console não existia na tabela de clientes do roteador e não respondia ao comando `ping`.

---

## 2. Arquitetura da Pilha de Rede no PlayStation 2

A comunicação de rede real no PS2 funciona da seguinte forma:

```
[ Emotion Engine (EE) ]
       │
       ├── libps2ip.a (Pilha TCP/IP baseada em lwIP 2.x)
       ├── libnetman.a (Interface de controle e link de rede)
       └── Aplicação PS2_HUB (Lê IP real via ps2ip_getconfig("sm0", &ip))
       │
═══════╪═══════════════════════════════════════════════════════════════ SIF RPC
       │
[ I/O Processor (IOP) ]
       │
       ├── netman.irx (Escuta pacotes da rede e passa ao EE)
       ├── smap.irx (Driver de baixo nível da placa Ethernet de 100M)
       └── ps2dev9.irx (Controladora de hardware DEV9 - Network Adapter)
       │
[ Hardware Físico ]
       └── Porta RJ-45 Ethernet 10/100 -> Roteador / Switch
```

---

## 3. O que falta para a Rede e DHCP funcionarem na prática

Para tornar a rede 100% real e funcional, são necessárias 4 etapas:

### Etapa 1: Embutir os Módulos IRX no Makefile (via `bin2c`)
Assim como fizemos com o BDM (`ps2_bdm.irx`, `usbd.irx`), precisamos embutir os drivers de rede no `Makefile`:
```makefile
src/irx/ps2dev9_irx.c: $(PS2SDK)/iop/irx/ps2dev9.irx
	@mkdir -p src/irx
	bin2c $< $@ ps2dev9_irx

src/irx/netman_irx.c: $(PS2SDK)/iop/irx/netman.irx
	@mkdir -p src/irx
	bin2c $< $@ netman_irx

src/irx/smap_irx.c: $(PS2SDK)/iop/irx/smap.irx
	@mkdir -p src/irx
	bin2c $< $@ smap_irx
```
E adicionar nas bibliotecas do EE (`EE_LIBS`):
```makefile
EE_LIBS += -lnetman -lps2ip
```

---

### Etapa 2: Implementar o Inicializador de Rede em C (`src/net/net.c`)
Baseado no código comprovado do `ref_nuld/net.c` e no sample oficial `samples/network/tcpip-dhcp/ps2ip.c`:

1. **Carregar os módulos no IOP:**
   ```c
   SifExecModuleBuffer(ps2dev9_irx, size_ps2dev9_irx, 0, NULL, &ret);
   SifExecModuleBuffer(netman_irx, size_netman_irx, 0, NULL, &ret);
   SifExecModuleBuffer(smap_irx, size_smap_irx, 0, NULL, &ret);
   ```
2. **Inicializar o NETMAN e a pilha lwIP:**
   ```c
   NetManInit();
   NetManSetLinkMode(NETMAN_NETIF_ETH_LINK_MODE_AUTO);
   ```
3. **Se configurado para DHCP:**
   ```c
   struct ip4_addr ip, nm, gw;
   ip4_addr_set_zero(&ip);
   ip4_addr_set_zero(&nm);
   ip4_addr_set_zero(&gw);

   ps2ipInit(&ip, &nm, &gw);

   t_ip_info info;
   ps2ip_getconfig("sm0", &info);
   info.dhcp_enabled = 1;
   ps2ip_setconfig(&info);
   ```
4. **Verificar estado do Link e Concessão DHCP:**
   - Link de rede: `NetManIoctl(NETMAN_NETIF_IOCTL_GET_LINK_STATUS, ...) == NETMAN_NETIF_ETH_LINK_STATE_UP`
   - Concessão de IP: `ip.dhcp_status == DHCP_STATE_BOUND`
5. **Captura do IP Real para a Tela de Configurações:**
   ```c
   ps2ip_getconfig("sm0", &info);
   // Converte info.ipaddr para string ("192.168.1.xxx")
   snprintf(g_live_ip, sizeof(g_live_ip), "%s", inet_ntoa(info.ipaddr));
   ```

A partir do momento em que `ps2ipInit()` é executado com sucesso e o DHCP obtém a concessão, a pilha lwIP passa a responder automaticamente a pacotes **ICMP Ping** de qualquer computador da rede!

---

### Etapa 3: Execução Assíncrona em Thread de Segundo Plano
No PS2 real, a negociação de link Ethernet (auto-negociação 10/100 Mbps) e a resposta do servidor DHCP do roteador levam entre **1 a 4 segundos**.
- Se fizermos isso de forma síncrona no loop de desenho, o menu congelaria durante esses 4 segundos.
- Por isso, a inicialização de rede deve rodar em uma **thread separada do EE** (exatamente como o NULD faz em `ref_nuld/launcher.c: loader()`).
- O modal da direita mostrará inicialmente:
  `[ STATUS: OBTENDO IP VIA DHCP... ]`
- Assim que o roteador responder, o modal atualiza dinamicamente para:
  `[ CONECTADO / IP: 192.168.x.xxx ]`

---

### Etapa 4: Configuração Necessária no Emulador PCSX2
Para quem testa no emulador **PCSX2**, a placa de rede não vem ligada por padrão:
1. Abra o **PCSX2**.
2. Vá em **Configurações (Settings) -> Rede e HDD (Network & HDD)**.
3. Na seção **Dispositivo Ethernet (Network Device)**:
   - Marque a caixa **Habilitado (Enabled)**.
   - Tipo de dispositivo: selecione **PCAP (Bridged)** (para se conectar diretamente à sua placa de rede Wi-Fi/Ethernet do Windows e pegar um IP real da sua casa) ou **Sockets**.
   - Placa de rede: Selecione seu adaptador de rede ativo (ex: `Realtek PCIe GbE` ou `Intel Wi-Fi`).
*(Nota: Se a rede do PCSX2 estiver desligada nas opções do emulador, o driver `smap.irx` reportará "Cabo Desconectado").*

---

## 4. Próximos Passos Recomendados para Implementação

1. **Adicionar os 3 arquivos IRX de rede** (`ps2dev9.irx`, `netman.irx`, `smap.irx`) nas regras de `bin2c` do `Makefile`.
2. **Criar `src/net/net_manager.c` e `src/net/net_manager.h`** encapsulando a inicialização de rede, verificação de link, DHCP assíncrono e captura de IP real.
3. **Conectar a tela de Configurações** para exibir o IP dinâmico em tempo real retornado por `net_manager_get_ip()`.
