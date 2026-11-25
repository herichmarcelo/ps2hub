# Resolução e Arquitetura: Conexão SMB (SMB2/3), Windows 11 e Isolamento no HUB

Este documento registra a causa raiz, diagnóstico detalhado, arquitetura e soluções implementadas para a integração SMB (Server Message Block v2/v3), suporte a autenticação do Windows 11, configuração dinâmica da pasta compartilhada na UI e isolamento de navegação no Gerenciador de Arquivos (Filer).

---

## 1. Visão Geral da Arquitetura

```mermaid
flowchart TD
    subgraph PS2_EE["PlayStation 2 / PCSX2 (EE)"]
        UI_Settings["Configurações: Rede e SMB<br/>(IP, Porta, Share, Auth, User, Pass)"]
        UI_OSK["Teclado Virtual (OSK)"]
        UI_Filer["Gerenciador de Arquivos (Filer)"]
        SMB_Mgr["smb_manager.c<br/>(Worker Thread & State Machine)"]
        libsmb2["libsmb2 (Port PS2SDK)<br/>(Dialeto SMB2/3, Assinatura, NTLMv2)"]
    end

    subgraph PS2_IOP["IOP / ps2ip"]
        LWIP["Pilha lwIP / SMAP<br/>(DHCP 192.0.2.100 / GW 192.0.2.1)"]
    end

    subgraph Host_PC["Host PC (Windows 11)"]
        PCSX2_DEV9["PCSX2 DEV9 Sockets Engine<br/>(Virtual 192.0.2.x -> Windows Sockets)"]
        Win_SMB["Servidor SMB Windows (Porta 445)<br/>- RequireSecuritySignature: True<br/>- Guest Desativado por Padrão"]
        Shared_Folder["C:\\ps2smb (Share: ps2smb)<br/>/DVD /CD /APPS /ART /VMC"]
    end

    UI_Settings -->|Edita Share/User/Pass| UI_OSK
    UI_Settings -->|Persiste no INI| SMB_Mgr
    UI_Filer -->|Navega estritamente smb:/| SMB_Mgr
    SMB_Mgr --> libsmb2
    libsmb2 --> LWIP
    LWIP --> PCSX2_DEV9
    PCSX2_DEV9 --> Win_SMB
    Win_SMB --> Shared_Folder
```

---

## 2. Diagnóstico e Causas Raízes Identificadas

### 2.1 Causa Raiz do "STATUS SMB: Erro de Comunicacao SMB"
* **Sintoma:** O painel de status exibia `STATUS SMB: Erro de Comunicacao SMB` mesmo com IP, Usuário e Senha configurados.
* **Mapeamento no Código:** A string provém de `smb_manager.c:266` quando o estado é `SMB_STATE_ERROR`.
* **Causa Real:** Em `smb_manager.c:93-97`, o código verificava:
  ```c
  if (!cfg || cfg->smb_server[0] == '\0' || cfg->smb_share[0] == '\0') {
      log_warn("SMB: Servidor ou compartilhamento nao definidos nas configuracoes");
      s_smb_state = SMB_STATE_ERROR;
      continue;
  }
  ```
  Na interface de usuário (`src/ui/settings.c`), **não existia nenhum campo** para visualizar ou editar `smb_share`. Se o INI no Memory Card ou USB estivesse sem essa chave ou com valor em branco, o sistema abortava a conexão antes de emitir qualquer pacote pela rede.

### 2.2 Requisitos de Segurança do Windows 11
* **Conta Convidado (Guest) Desativada:** Por padrão, o Windows 11 desativa a conta de convidado e rejeita acessos anônimos em compartilhamentos de rede (`System error 1331: This user can't sign in because this account is currently disabled`).
* **Assinatura Obrigatória (RequireSecuritySignature):** O Windows 11 exige assinatura de pacotes SMB2 (`RequireSecuritySignature : True`). Se o cliente não sinalizar suporte e obrigatoriedade de assinatura (`SMB2_NEGOTIATE_SIGNING_REQUIRED`), a negociação é encerrada pelo servidor Windows.

### 2.3 Exposição de "Toda a Rede" / Todo o Computador no Filer
* **Sintoma:** Ao tentar acessar o compartilhamento, o usuário via todo o disco C:/D: ou arquivos do PC host.
* **Causa:** No Filer (`src/fs/filer.c`), o dispositivo de índice 4 estava registrado como `host:` (o driver HostFS do PCSX2). O PCSX2 mapeia `host:` para o diretório raiz ou do emulador, expondo arquivos locais. O compartilhamento de rede estava mascarado como uma pasta virtual `[SMB_Share]/` dentro do `host:`.

---

## 3. Soluções Implementadas

### 3.1 Paridade com OPL: Adição de "Pasta Compartilhada (Share)" na UI
* **Arquivo:** `src/ui/settings.c`
* **Implementação:**
  * Adicionado o item `s_tab1_items[9]` ("Pasta Compartilhada (Share)") logo abaixo de "Servidor de Jogos (IP)".
  * Adicionado `TARGET_SMB_SHARE` ao enum do Teclado Virtual (OSK).
  * Ao pressionar `[X]`, abre o teclado virtual com o título *"Digitar Nome da Pasta Compartilhada (Share)"*.
  * Ao confirmar com `[START]`, atualiza `cfg->smb_share`, salva em `launcher.ini` via `ini_save(cfg)`, e reinicia a conexão SMB via `smb_manager_disconnect()` + `smb_manager_connect()`.
  * Atualizados os contadores de itens da aba (`get_active_item_count`) e o ponteiro dinâmico (`get_active_item`).

### 3.2 Compatibilidade SMB2/3 com Assinatura do Windows 11
* **Arquivo:** `src/net/smb_manager.c`
* **Implementação:**
  * Atualizada a configuração de segurança da `libsmb2`:
    ```c
    smb2_set_security_mode(s_smb2_ctx, SMB2_NEGOTIATE_SIGNING_ENABLED | SMB2_NEGOTIATE_SIGNING_REQUIRED);
    ```
    Isso assegura interoperabilidade total tanto com servidores que apenas habilitam assinatura quanto com os que a exigem obrigatoriamente (como o Windows 11).
  * Adicionado fallback de segurança: se `cfg->smb_share` estiver vazio, adota automaticamente `"ps2smb"` em vez de falhar com `SMB_STATE_ERROR`.

### 3.3 Isolamento Nativo do Dispositivo SMB no Filer
* **Arquivo:** `src/fs/filer.c`
* **Implementação:**
  * O dispositivo 4 da tabela (`s_device_names` / `s_device_roots`) foi alterado de `"host:"` / `"host:/"` para **`"SMB"` / `"smb:/"`**.
  * Eliminada a dependência do `host:` para navegação de rede.
  * Ao acessar o dispositivo `SMB`, o Filer conecta-se diretamente à raiz `smb:/`, que é o volume delimitado pela pasta compartilhada (`C:\ps2smb`), exibindo unicamente `DVD`, `CD`, `APPS`, `ART`, etc.
  * No retrocesso com Triângulo (`filer_go_up`), o caminho é travado na raiz `smb:/`, impossibilitando a visualização de pastas externas ou do computador hospedeiro.

---

## 4. Matriz de Configurações no `launcher.ini`

```ini
[Network]
net_mode=0               # 0 = DHCP (Automático), 1 = Manual/Estático

[SMB]
smb_proto=0              # 0 = SMB2/3 (Moderno - Win 10/11), 1 = SMB1 (Legado)
smb_port=445             # Porta padrão SMB2/3
smb_server=192.168.1.154 # IP do PC servidor ou Gateway 192.0.2.1 no emulador
smb_share=ps2smb         # Nome do compartilhamento criado no Windows
smb_user=Herich_Marcelo  # Usuário da conta do Windows com permissão no share
smb_password=******      # Senha da conta do Windows
```

---

## 5. Procedimento de Teste e Validação

1. **Validação do Compartilhamento no Windows:**
   ```powershell
   net share
   Test-NetConnection -ComputerName 192.168.1.154 -Port 445
   Get-ChildItem -Path "\\192.168.1.154\ps2smb"
   ```
2. **Execução no PCSX2:**
   * Abrir `launcher.elf`.
   * Em *Configurações* -> *Rede e SMB*:
     * Conferir que a rede obtém IP via DHCP (`192.0.2.100`, GW: `192.0.2.1`).
     * Conferir que o campo *Pasta Compartilhada (Share)* exibe `ps2smb`.
     * `STATUS SMB` deve transicionar de `Conectando...` para `Conectado e Operacional`.
3. **Validação no Gerenciador de Arquivos:**
   * Abrir *Gerenciador de Arquivos*.
   * Alternar dispositivos até **`SMB`**.
   * Conferir que a lista exibe exclusivamente as pastas do compartilhamento (`APPS/`, `ART/`, `CD/`, `DVD/`, `VMC/`), sem acesso ao sistema de arquivos do PC hospedeiro.
