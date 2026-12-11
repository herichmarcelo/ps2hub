# Spec Delta

## Purpose

Define o que o HUB faz com um jogo gravado em pedaços demais para o Neutrino.

## ADDED Requirements

### Requirement: Jogo em pedaços demais não abre em silêncio
Antes de abrir pelo Neutrino um jogo do pendrive ou do MX4SIO, o HUB MUST contar os pedaços do arquivo, somando o memory
card virtual. Acima de 64, o HUB MUST NOT abrir, e a tela MUST dizer quantos pedaços são e como corrigir.

#### Scenario: Jogo em 190 pedaços
- **WHEN** o usuário abre um jogo do pendrive que está em 190 pedaços
- **THEN** a tela mostra a quantidade e diz para copiar o jogo de novo, e o HUB continua aberto

#### Scenario: Jogo dentro do limite
- **WHEN** o jogo está em 60 pedaços, sem memory card virtual
- **THEN** o jogo abre

#### Scenario: Jogo no MMCE
- **WHEN** o jogo está no MMCE
- **THEN** o HUB não conta pedaços, e o jogo abre
