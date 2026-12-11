# Spec Delta

## Purpose

Define quando e como o HUB passa a configuração de rede e do compartilhamento SMB para o `conf_network.cfg` que o
OPL lê, sem parar a tela das Configurações.

## ADDED Requirements

### Requirement: Mudar a rede não espera o arquivo do OPL
Mudar uma opção, um IP ou um texto na aba Rede das Configurações MUST salvar a mudança no `launcher.ini` e aplicar a
rede no HUB, sem ler nem gravar nenhum `conf_network.cfg`.

#### Scenario: Trocar o modo de IP
- **WHEN** o usuário troca o modo de IP na aba Rede
- **THEN** o log mostra `launcher.ini salvo com sucesso` e nenhuma linha `OPL-SMB:`
- **AND** o vigia não registra parada da tela nessa hora

#### Scenario: Editar o servidor SMB
- **WHEN** o usuário confirma outro IP ou outro nome para o servidor SMB
- **THEN** a mudança vai para o `launcher.ini`, e nenhum arquivo em `mc0:/OPL` é lido ou gravado

### Requirement: O OPL recebe a rede atual ao abrir
Ao abrir um jogo pela rede, o HUB MUST deixar o `conf_network.cfg` com a rede e o SMB atuais antes de passar o
controle ao OPL: na pasta do `OPNPS2LD.ELF` e em `mc0:/OPL/`, quando essa pasta existir.

#### Scenario: Rede mudada nas Configurações
- **WHEN** o usuário muda a pasta compartilhada nas Configurações e depois abre um jogo pela rede
- **THEN** o `conf_network.cfg` que o OPL lê tem a pasta nova

#### Scenario: HUB conectado por DHCP
- **WHEN** o HUB já recebeu um IP por DHCP e o usuário abre um jogo pela rede
- **THEN** o arquivo leva esse IP como fixo, com `ps2_ip_use_dhcp=0`

### Requirement: Grava só o que mudou
O HUB MUST comparar o conteúdo novo com o do arquivo atual e gravar só se for diferente. As linhas do arquivo que não
são do HUB MUST continuar nele. O log MUST dizer, para cada arquivo, se gravou ou se já estava em dia e quantos
milissegundos levou, sem mostrar a senha.

#### Scenario: Nada mudou
- **WHEN** o usuário abre jogos pela rede duas vezes sem mudar a configuração
- **THEN** na segunda vez nenhum `conf_network.cfg` é gravado, e o log mostra `ja estava em dia`

#### Scenario: Linhas de outro programa
- **WHEN** o arquivo tem a linha `smb_version=2`, que não é do HUB, e a rede mudou
- **THEN** o arquivo novo continua com `smb_version=2`
