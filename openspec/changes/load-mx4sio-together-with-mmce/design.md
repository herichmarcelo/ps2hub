# Design

## Context

As provas estão em `docs/sources.md`, "MX4SIO e MMCE no mesmo console", e em `docs/testes_1.0.87.md`, testes 26 a 30.

- O `sio2man` tem duas tabelas de funções, 2.7 e 1.2. O `mmceman` põe a trava dele só na 1.2, e os controles e os
  memory cards usam essa tabela. O driver original do MX4SIO usa a 2.7.
- O driver do MX4SIO guarda as funções de trava na hora em que é carregado.

## Goals / Non-Goals

**Goals:**
- Um driver por vez no barramento, com MMCE, MX4SIO, controles e memory cards.
- O cartão aparece sem o usuário fazer nada, e um travamento não impede o boot seguinte.

**Non-Goals:**
- Mudar o `mmceman`, que vem pronto.

## Decisions

### 1. O driver do MX4SIO pega a trava pela tabela 1.2
- **Escolha:** em `modules/mx4sio_bd/src/sio2man_hook.c`, as funções 46 e 50 da tabela 1.2 no lugar das 23 e 26 da 2.7.
- **Por quê:** com o `mmceman` já carregado, são as funções dele. Prova: os endereços guardados na memória do IOP (teste 26).
- **Sem MMCE** nada muda: nas duas tabelas as funções são as mesmas do `sio2man`.

### 2. A ordem contrária é recusada
- **Escolha:** com o MX4SIO já carregado, `mmce_ensure_loaded` devolve erro e a tela explica.
- **Por quê:** a trava guardada pelo MX4SIO seria a antiga. A 1.0.86 também recusava.
- **Alternativa descartada: o MX4SIO consultar a tabela a cada uso.** Funciona, mas a troca pode cair no meio de uma
  espera, e o caso só existe com o HUB aberto pelo pendrive.

### 3. Carga automática depois do boot
- **Escolha:** 1,5 s depois do menu, com busca por 15 s. Os tempos foram escolhidos, não medidos.
- **Proteção:** o HUB grava a tentativa no `launcher.ini` antes de tocar no slot 2. Duas tentativas seguidas sem
  resultado desligam a carga automática. A aba MX4SIO em Arquivos tenta de novo.

### 4. Menos buscas sem cartão
- **Fato:** sem cartão, cada busca segurou o barramento por 0,16 s no PCSX2, e um toque de botão se perdeu (teste 28).
- **Escolha:** depois de 15 buscas, uma a cada 5 s. Os tempos foram escolhidos, não medidos no console.

## Risks / Trade-offs

- **[Ninguém testou os dois juntos com um cartão de verdade]** O NULD e o RiptOPL recusam esse par. → A carga automática
  para depois de dois travamentos, e SELECT no boot pula o driver.
- **[`mc1:` e `mmce1:` param de responder com o MX4SIO carregado]** → O HUB não toca neles, e o driver não entra se há um
  memory card no slot 2.
