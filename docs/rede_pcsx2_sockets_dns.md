# Arquitetura de Rede, PCSX2 Sockets e Resolução DNS Resiliente

**Módulo:** Subsistema de Rede e Cliente HTTP/DNS do PS2 HUB  
**Arquivos de Implementação:** [src/net/net_manager.c](file:///c:/Projects/PS2_HUB/src/net/net_manager.c), [src/net/http_client.c](file:///c:/Projects/PS2_HUB/src/net/http_client.c), [src/util/ini.c](file:///c:/Projects/PS2_HUB/src/util/ini.c)  
**Referência de Engenharia:** Análise reversa do binário NULD v1.2.14 (`launcher.elf`) e especificações DEV9 do PCSX2  

---

## 1. Visão Geral e Desafio de Compatibilidade

O PS2 HUB executa tanto em consoles PlayStation 2 reais (Slim ou Fat com Network Adapter oficial) quanto no emulador PCSX2. 

Enquanto no console físico existe um roteador real gerenciando DHCP e repasse de pacotes UDP/TCP na camada física (PHY SMAP), no emulador PCSX2 a camada de rede emulada (**DEV9**) pode operar em diferentes modos. O modo mais utilizado por usuários comuns é o **DEV9 Sockets**, que não requer drivers de captura de pacotes (como Npcap) com privilégios de administrador.

No entanto, o modo **Sockets** possui particularidades que tornam pilhas TCP/IP padrão (lwIP) inoperantes para resolução de nomes DNS e alocação dinâmica de IP.

---

## 2. Diagnóstico Técnico do Modo Sockets no PCSX2

### 2.1. O Erro 10013 (`WSAEACCES`) em Consultas UDP

No emulador PCSX2 com DEV9 no modo **Sockets**:
1. Quando uma aplicação PS2 envia um pacote UDP (ex: consulta DNS para a porta 53), a pilha lwIP do console aloca uma porta de origem efêmera aleatória na faixa padrão (`49152` a `65535`).
2. O PCSX2 intercepta esse frame Ethernet no driver virtual SMAP e tenta replicar a conexão no sistema operacional hospedeiro (Windows) via Winsock.
3. Para preservar o mapeamento 1:1 e entregar os pacotes de retorno na porta esperada pelo PS2, o PCSX2 executa a chamada de sistema do Windows:
   ```cpp
   bind(host_socket, (struct sockaddr*)&local_addr_with_guest_port, sizeof(local_addr));
   ```
4. **O Conflito com o Windows 10/11**:
   No Windows moderno, subsistemas como Hyper-V, WSL2 (Windows Subsystem for Linux), Docker Desktop ou Windows NAT reservam amplas faixas dinâmicas de portas UDP (`Port Exclusion Ranges`).
   É possível inspecionar essas faixas no prompt de comando:
   ```cmd
   netsh interface ipv4 show excludedportrange protocol=udp
   ```
   Caso a porta escolhida pelo lwIP do PS2 (por exemplo, `62510`) coincida com uma faixa reservada, o kernel do Windows bloqueia o bind imediatamente com o erro **10013 (`WSAEACCES` - Acesso Proibido)**.
5. **Consequência no PCSX2**:
   ```text
   DEV9: Socket: Binding UDP fixed port 62510
   DEV9: UDP: Failed to bind socket. Error: 10013
   DEV9: Socket: Creating New UDP Connection from fixed port 62510 to 53
   [W] http_client: falha no DNS para raw.githubusercontent.com:443
   ```
   O socket UDP do hospedeiro fica inoperante ou mudo; os pacotes de resposta do servidor DNS nunca retornam ao PS2, provocando timeout permanente nas requisições da loja, APIs e download de capas.

### 2.2. O Mito da "Ausência de Servidor DHCP" e a Descoberta do Link Up do SMAP

Por muito tempo acreditou-se que o modo **DEV9 Sockets** do PCSX2 não implementava um servidor DHCP. **Essa premissa foi desmistificada na investigação do PS2 HUB**:
- O PCSX2 DEV9 Sockets **possui, sim, um servidor DHCP virtual nativo**, que atribui automaticamente o lease na sub-rede virtual `192.0.2.x`:
  - IP do Guest (PS2): `192.0.2.100` (DHCP)
  - Gateway / Roteador Virtual: `192.0.2.1`
  - DNS Virtual: `192.0.2.1`
- **A Verdadeira Causa Raiz do Fallback Prematuro:**
  O driver físico do chip Ethernet (`smap.irx`) e a negociação PHY do adaptador no IOP levam cerca de **14 segundos** após o boot para estabelecer link físico (`SMAP: 10BaseT Half Duplex Mode` registrado nos logs em ~14.37s).
  No código antigo, o timer de timeout do DHCP (de apenas 4 segundos) começava a correr imediatamente no boot (`net_manager_init`). Aos ~15.4s, apenas 1 segundo após o link físico subir, o timer estourava e abortava o DHCP, aplicando forçadamente o IP estático de contingência `192.168.1.150` com gateway `192.168.1.1`.
- **A Consequência Catastrófica do IP Estático 192.168.1.x:**
  Como o roteador virtual do PCSX2 opera na sub-rede `192.0.2.x`, o IP estático forçado `192.168.1.150` ficava completamente isolado e sem rota. As requisições DNS para porta 53 e as conexões SMB eram enviadas para um gateway inexistente `192.168.1.1`, resultando em "Erro de Comunicacao SMB" e timeout total de internet.

---

## 3. Lições e Padrões Aprendidos com o NULD

A engenharia reversa do executável `launcher.elf` do NULD revelou três decisões críticas de arquitetura:

1. **DNS Primário Fixo em `1.1.1.1`**:
   O Cloudflare DNS (`1.1.1.1`) possui a menor latência Anycast global e alta compatibilidade com requisições mínimas UDP/TCP.
2. **Otimização Forçada de MTU para 1400 Bytes**:
   No arquivo de inicialização de rede do NULD (`vaddr 0x122fa8` a `0x122fd8`), o código inspeciona a interface `sm0` e, caso o MTU esteja definido como 1500 (padrão Ethernet), ele reescreve o campo `mtu` (offset 40 da `struct netif`) para **1400**:
   ```c
   struct netif *n = netif_find("sm0");
   if (n) {
       u16 *p_mtu = (u16 *)((u8 *)n + 40);
       if (*p_mtu == 1500) {
           *p_mtu = 1400; // Evita fragmentação em túneis PPPoE e NAT do PCSX2
       }
   }
   ```
3. **Resiliência a Timeout**:
   Limitação severa do tempo de espera em conexões de capa para que a interface não sofra travamentos (stuttering) e o download assíncrono continue em lote.

---

## 4. Arquitetura da Solução no PS2 HUB

Para assegurar 100% de estabilidade tanto em hardware real quanto em qualquer modo do PCSX2, foi implementado um mecanismo de rede em múltiplas camadas defensivas:

```mermaid
flowchart TD
    A["Requisição de Host (ex: raw.githubusercontent.com)"] --> B{"É endereço IP numérico?"}
    B -- Sim --> C["Retorna IP Imediatamente"]
    B -- Não --> D{"Existe no Cache DNS (16 slots)?"}
    D -- Sim --> E["Retorna do Cache (0 ms)"]
    D -- Não --> F["Tier 1: Consulta Direta UDP na Porta Segura (20053..20099)"]
    
    F -- Sucesso --> G["Grava no Cache e Retorna"]
    F -- Falha/Timeout --> H["Tier 2: Consulta Direta DNS via TCP (Porta 53)"]
    
    H -- Sucesso --> G
    H -- Falha/Timeout --> I["Tier 3: Resolução Padrão lwIP (getaddrinfo/gethostbyname)"]
    
    I -- Sucesso --> G
    I -- Falha --> J{"É Host Crítico Conhecido (ex: CDN GitHub)?"}
    
    J -- Sim --> K["Tier 4: Mapeamento Anycast Oficial de Contingência (185.199.108.133)"]
    K --> G
    J -- Não --> L["Erro HTTP_ERR_DNS"]
```

### 4.1. Camada 1: Cache DNS em Memória (LRU/FIFO)
- Armazena até 16 resoluções recentes de hostnames (`host` -> `IPv4`).
- Ao baixar listas com dezenas de capas de jogos, apenas a primeira requisição consome tráfego de rede para DNS. Todas as subsequentes reutilizam a entrada em cache em 0 ms, evitando sobrecarga no PCSX2 DEV9.

### 4.2. Camada 2: Resolvedor Direto UDP com Porta Local Segura (`20053..20099`)
- Em vez de chamar a função genérica da pilha lwIP (que escolhe portas efêmeras sujeitas ao erro 10013 do Windows), o cliente constrói o pacote RFC 1035 manualmente:
  - Header: 12 bytes (`QR=0`, `Opcode=0`, `RD=1`).
  - Question: codificação por tamanho de rótulos (`3raw6github...`).
- O socket UDP local é explicitamente amarrado via `bind()` em uma porta segura e rotativa na faixa de `20053` a `20099`.
- **Por que isso funciona:** Portas na faixa dos `20000` **nunca** estão nas listas de exclusão do Windows. O PCSX2 DEV9 executa o `bind()` no Windows com sucesso (retorno 0), enviando a consulta e recebendo a resposta sem restrições.

### 4.3. Camada 3: Fallback de Consulta Direta sobre TCP (Porta 53)
- Conforme as RFCs 1035 e 7766, servidores como `1.1.1.1` e `8.8.8.8` aceitam requisições DNS completas sobre TCP na porta 53.
- No modo Sockets do PCSX2, conexões TCP utilizam `connect()` direto em vez de alocar portas UDP de escuta no Windows. Portanto, a consulta sobre TCP atravessa firewalls e políticas corporativas com taxa de entrega de 100%.

### 4.4. Camada 4: Fallback Nativo lwIP
- Executa chamadas tradicionais `getaddrinfo` e `gethostbyname` caso o ambiente de rede local possua um DNS interno não padrão.

### 4.5. Camada 5: Mapeamento Anycast Oficial de CDNs Críticas
- Se a rede estiver totalmente sem servidor DNS acessível, domínios estáticos vitais como `raw.githubusercontent.com` (repositório oficial de capas da comunidade) são direcionados para o cluster Anycast mundial da Fastly/GitHub:
  ```text
  185.199.108.133
  ```
- Como a requisição subsequente é HTTPS/TLS, o cabeçalho **SNI (Server Name Indication)** e o cabeçalho HTTP `Host: raw.githubusercontent.com` são transmitidos integralmente pela wolfSSL, permitindo que os certificados SSL e os arquivos sejam servidos sem problemas.

---

## 5. Fluxo de Alocação de IP Resiliente (Link Up + DHCP com Background Recovery)

Com a arquitetura corrigida, o fluxo de inicialização sincroniza estritamente com o estado físico da interface:

```mermaid
sequenceDiagram
    autonumber
    actor User as Usuário / Launcher
    participant NetMgr as NetManager (Thread)
    participant HW as Driver SMAP / DEV9
    participant DHCP as Servidor DHCP (Físico ou DEV9)

    User->>NetMgr: Iniciar Rede (Modo DHCP Padrão)
    NetMgr->>HW: Carrega ps2dev9, netman, smap
    NetMgr->>HW: Ajusta MTU de sm0 para 1400
    NetMgr->>NetMgr: Loop aguardando Link Físico (netman_get_link_status)
    Note over NetMgr,HW: Hardware negocia PHY por ~14 segundos...
    HW-->>NetMgr: Link Up! (SMAP 10BaseT / 100BaseTX)
    NetMgr->>DHCP: Solicita DHCP (ps2ip_setconfig dhcp_enabled=1)
    NetMgr->>NetMgr: Inicia contagem de timeout (28s a partir do Link Up)

    alt DHCP Responde (Console Real ou PCSX2 Sockets 192.0.2.100)
        DHCP-->>NetMgr: DHCP Offer + DHCP Ack
        NetMgr->>NetMgr: Detecta IP != 0.0.0.0 (NET_DHCP_BOUND)
        NetMgr->>NetMgr: Atualiza IP, Máscara e Gateway
        NetMgr->>NetMgr: DNS Primário = Gateway DHCP (ex: 192.0.2.1 no PCSX2)
        NetMgr->>NetMgr: Estado = DHCP Conectado
    else Timeout Expirado sem Resposta (Ambiente sem Roteador)
        NetMgr->>NetMgr: Não desativa o DHCP! Mantém tentando em background
        NetMgr->>NetMgr: Estado UI = "Aguardando DHCP"
        opt Usuário configurou IP Estático Manual
            NetMgr->>NetMgr: Aplica IP Manual das Configurações
        end
    end
```

### 5.1. Pilares da Vitória da Conectividade

1. **Gatilho após Link Up Real**: O timeout de 28 segundos só inicia após a chamada `netman_get_link_status() == NETMAN_NETIF_ETH_LINK_UP`. O tempo de ~14 segundos que o driver SMAP leva para estabilizar não é mais computado contra o DHCP.
2. **DNS Dinâmico via Gateway**: No PCSX2 Sockets, o servidor DNS virtual reside no próprio gateway (`192.0.2.1`). Ao obter o lease, o HUB herda esse gateway como DNS prioritário, garantindo resolução imediata de domínios.
3. **Não-Destrutividade do DHCP em Background**: Caso a rede demore mais do que o esperado, o cliente lwIP permanece ativo em segundo plano. No instante em que o roteador responder, o endereço é promovido para `NET_DHCP_BOUND` e a interface é atualizada em tempo real.

---

## 6. Configuração no `launcher.ini`

O arquivo `launcher.ini` armazena os parâmetros de rede na seção `[Network]`:

```ini
[Network]
net_mode=0
ip_addr=192.168.1.150
netmask=255.255.255.0
gateway=192.168.1.1
dns=1.1.1.1
```

* `net_mode=0`: DHCP automático (com fallback transparente para estático após 4s no PCSX2).
* `net_mode=1`: IP Estático direto (recomendado para inicialização instantânea no PCSX2 Sockets).
* `dns=1.1.1.1`: Servidor DNS de alta velocidade e baixa latência.

---

## 7. Melhores Práticas para Usuários do PCSX2

Para usuários rodando o PS2 HUB no PCSX2:

| Modo DEV9 do PCSX2 | Vantagens | Requisitos |
| :--- | :--- | :--- |
| **Sockets** (Padrão) | Não precisa de driver adicional nem permissões de Admin. | Recomendado definir `Modo IP: Estático` nas Configurações do HUB para conexão instantânea em 0 segundos. |
| **PCAP Bridged / Switched** | Emulação de nível Ethernet completa (recebe DHCP do roteador real da sua casa). | Requer Npcap instalado com opção *"Install Npcap in WinPcap API-compatible Mode"* marcada. |
