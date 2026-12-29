# Spec: abrir jogos do celular no HUB

## Purpose

O HUB mostra os jogos servidos pelo celular e abre cada um pelo Neutrino em modo UDPFS, com a configuração de rede
certa para o PS2.

## ADDED Requirements

### Requirement: Jogos do celular na lista
O HUB SHALL mostrar os jogos oferecidos pelo celular pareado como uma origem própria ("Celular"), com o nome do
arquivo e a capa pelo serial quando o HUB tiver a capa.

#### Scenario: Celular com jogos
- **WHEN** o app está com o servidor ligado e a pasta tem ISOs
- **THEN** a origem "Celular" aparece em Meus Jogos com esses jogos

### Requirement: IP do PS2 gravado antes de abrir
Antes de abrir um jogo do celular, o HUB SHALL gravar no `bsd-udpfs.toml` do Neutrino o IP que o PS2 usa naquele
momento (fixo ou do DHCP), como o NULD faz (`ref_nuld/docs/phase17-results.md:18-19`).

#### Scenario: PS2 com IP do DHCP
- **WHEN** o PS2 recebeu um IP do roteador e o usuário abre um jogo do celular
- **THEN** o Neutrino sobe a rede com esse IP e encontra o servidor

### Requirement: Conquistas só se a prova permitir
O HUB MUST NOT ligar as conquistas num jogo do celular enquanto o teste da fase 0 não provar que o UDPFS e o agente
funcionam juntos pelo Wi-Fi. Sem essa prova, o HUB SHALL abrir o jogo sem conquistas e avisar.

#### Scenario: Conquistas ligadas e jogo do celular
- **WHEN** as conquistas estão ligadas e o jogo vem do celular, antes da prova
- **THEN** o jogo abre sem conquistas e o HUB mostra "Conquistas: não disponíveis para jogos do celular"
