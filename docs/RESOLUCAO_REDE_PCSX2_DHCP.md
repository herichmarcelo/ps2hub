# Resolução Técnica: DHCP Dinâmico e Conectividade Total no PCSX2 DEV9 Sockets

**Data:** 23 de Novembro de 2026  
**Módulo:** Pilha de Rede do PS2 HUB (`src/net/net_manager.c`)  
**Status:** Resolvido e Validado com Sucesso  

---

## 1. O Problema Inicial e o Sintoma

Ao executar o **PS2 HUB** no emulador **PCSX2** configurado com a placa de rede emulada em **DEV9 Sockets** (o modo padrão e mais acessível para os usuários):

1. O HUB iniciava a pilha de rede solicitando DHCP.
2. Segundos depois, declarava:
   ```text
   DHCP nao respondeu ... Aplicando IP Estatico (192.168.1.150, GW 192.168.1.1, DNS 1.1.1.1)
   ```
3. A partir desse momento, a rede ficava inoperante:
   - As consultas DNS UDP para a porta 53 ficavam sem resposta e fechavam ociosas após 162s.
   - O subsistema de arquivos em rede acusava **"Erro de Comunicacao SMB"**.
4. Em contrapartida, o executável de referência **NULD v1.2.14** obtinha com sucesso no mesmo ambiente o endereço **`192.0.2.100 (DHCP)`** e navegava normalmente.

---

## 2. Investigação e Diagnóstico da Causa Raiz

A análise minuciosa dos logs cruzados com o código-fonte revelou dois fatores críticos:

### A. A Falsa Premissa do "DHCP Inexistente no Sockets"
Acreditava-se inicialmente na comunidade que o modo Sockets do DEV9 não possuía servidor DHCP. A investigação provou o contrário: **o PCSX2 DEV9 Sockets possui sim um servidor DHCP virtual nativo**, que atribui concessões na sub-rede virtual reservada **`192.0.2.0/24`** (`192.0.2.100` para o PS2 e `192.0.2.1` para o gateway virtual).

### B. A Dessincronização do Link Físico (PHY)
Inspecionando os registros de tempo do console:
- **11.40s**: O HUB iniciava a thread de rede e chamava `ps2ipInit()` disparando a requisição DHCP. O temporizador de timeout de 4 segundos iniciava aqui.
- **14.37s**: O driver Ethernet do IOP registrava `SMAP: 10BaseT Half Duplex Mode` — ou seja, o link de hardware só subia após quase 15 segundos do boot.
- **15.40s**: Apenas 1 segundo após o link físico estar operacional, o temporizador do HUB estourava seus 4 segundos cegos e abortava o DHCP prematuramente.

### C. O Isolamento de Rota pelo Fallback Estático
Ao desistir do DHCP, o código antigo aplicava estaticamente `192.168.1.150` com gateway `192.168.1.1`.  
No entanto, o roteador virtual do PCSX2 opera exclusivamente na faixa `192.0.2.x`. Como o gateway `192.168.1.1` não existia no barramento emulado, **todas as rotas morriam**: os pacotes UDP para a porta 53 (DNS) e requisições SMB TCP para a porta 445 eram enviados para o vazio.

---

## 3. Engenharia da Solução Implementada

A correção foi implementada em [src/net/net_manager.c](file:///c:/Projects/PS2_HUB/src/net/net_manager.c) com base em 5 diretrizes de engenharia:

### 1. Sincronização com o Hardware Link Up
O temporizador de espera do DHCP não corre mais a partir do boot. A thread de rede monitora o estado físico da interface via PS2SDK:
```c
int link_up = (netman_get_link_status() == NETMAN_NETIF_ETH_LINK_UP);
```
A contagem de tempo para obtenção de IP só tem início no exato instante em que o link físico é estabelecido (`link_up == 1`).

### 2. Janela Ampla de Negociação (28 segundos)
O timeout foi estendido para ~28 segundos (56 ticks de 500 ms) contados estritamente **após o Link Up**. Isso garante tempo de sobra para a troca de pacotes `DHCP Discover`, `DHCP Offer`, `DHCP Request` e `DHCP Ack`, tanto no emulador quanto em roteadores físicos reais lentos.

### 3. Operação Não-Destrutiva do DHCP em Background
Se o tempo limite expirar em modo DHCP, o cliente lwIP **não é desligado** nem é forçado um IP estático fictício. O estado da interface é classificado como `"Aguardando DHCP"`. Caso o roteador responda em qualquer segundo subsequente, a interface é automaticamente promovida a `DHCP Conectado` (`NET_DHCP_BOUND`) e as rotas são ativadas em tempo real.

### 4. Resolução DNS Herdada do Gateway
Em redes virtuais como a do PCSX2, o resolvedor DNS é o próprio gateway virtual (`192.0.2.1`). O HUB agora herda o endereço do gateway fornecido pela negociação DHCP como o DNS padrão:
```c
if (dns_ip == 0 || dns_ip == IPADDR_ANY) {
    dns_setserver(0, (ip_addr_t *)&gw_addr);
}
```
Servidores externos como `1.1.1.1` e `8.8.8.8` ficam reservados apenas para modos manuais ou contingência explícita.

### 5. Telemetria e Transparência na Interface
A interface do PS2 HUB reflete com fidelidade o status da conexão:
- **DHCP Conectado**: Exibe o IP dinâmico real (ex: `192.0.2.100`), máscara e gateway.
- **Aguardando DHCP**: Indica que o link está ativo e a busca por concessão continua ativa.
- **Manual / Estático**: Apenas quando o usuário configura expressamente nas configurações.

---

## 4. Resultado e Homologação

- **Tempo de Link Up**: ~14 segundos.
- **Tempo de Obtenção de IP**: Menos de 2 segundos após o Link Up.
- **IP Obtido**: `192.0.2.100 (DHCP)`
- **Gateway Atribuído**: `192.0.2.1`
- **DNS Efetivo**: `192.0.2.1`
- **Status do Subsistema SMB e Internet**: Totalmente operacional, sem timeouts e com navegação restabelecida no PCSX2 DEV9 Sockets.
