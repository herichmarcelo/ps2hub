# Spec Delta

## Purpose

Instala o inicializador `BOOT/BOOT.ELF` em Memory Card, USB ou MMCE, para o console conseguir iniciar o PS2 HUB, sem nunca deixar um arquivo incompleto no lugar.

## ADDED Requirements

### Requirement: BOOT.ELF gravado por inteiro
O instalador MUST gravar o `BOOT.ELF` com exatamente o mesmo tamanho e o mesmo conteúdo do inicializador embutido no programa, em qualquer dispositivo suportado (mc0, mc1, mass0, mass1, mmce0, mmce1).

#### Scenario: Gravação no MMCE
- **WHEN** o usuário instala o BOOT.ELF em `mmce0:` pelo assistente ou pelas Configurações
- **THEN** o arquivo `mmce0:/BOOT/BOOT.ELF` tem o mesmo tamanho do inicializador embutido (hoje 405.524 bytes), e não 4096 bytes

#### Scenario: Gravação no Memory Card
- **WHEN** o usuário instala o BOOT.ELF em `mc0:`
- **THEN** o arquivo gravado tem o mesmo tamanho e conteúdo do inicializador embutido

### Requirement: Verificação depois de gravar
Depois de fechar o arquivo, o instalador MUST reler o `BOOT.ELF` gravado e comparar tamanho e conteúdo com o inicializador embutido antes de informar sucesso.

#### Scenario: Arquivo confere
- **WHEN** a releitura tem o mesmo tamanho e conteúdo
- **THEN** o instalador mostra a mensagem de sucesso

#### Scenario: Arquivo não confere
- **WHEN** a releitura mostra tamanho ou conteúdo diferente
- **THEN** o instalador mostra um erro com o dispositivo e quantos bytes ficaram gravados, e não mostra sucesso

### Requirement: Nunca deixar BOOT.ELF quebrado
Se a gravação ou a verificação falhar, o instalador MUST apagar o `BOOT.ELF` incompleto que ele mesmo criou, para que o boot não tente carregar um arquivo quebrado.

#### Scenario: Falha no meio da gravação
- **WHEN** a gravação para antes do fim ou a verificação falha
- **THEN** o arquivo `BOOT/BOOT.ELF` incompleto é removido do dispositivo e o erro é registrado no log com o número de bytes gravados
