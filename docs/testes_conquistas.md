# Testes das conquistas (RetroAchievements pelo celular)

Guia de uso e funcionamento: `docs/conquistas.md`. Plano completo: `openspec/changes/add-retroachievements-via-hublink/`.
As partes do cliente próprio no app (pareamento salvo, `/api/conquistas`, login e Ao vivo) estão em `docs/testes_hublink.md`. Fontes de cada fato: `docs/sources.md`, seção
"Conquistas (RetroAchievements)".

## 2026-12-16: primeira versão (lado PS2 e app), só testada no PC

### O que foi feito

- **PS2 (`src/games/ra_client.c`, novo):**
  - Calcula o hash do jogo pelo método do rcheevos e guarda em `<casa>/RA/<serial>.txt`.
  - Pergunta ao celular (UDP 18194, protocolo do xeRAbora): RAP1, RAQ1 e RAG1.
  - Na partida, grava `ra.wl` e `ra.toml` em `<pasta do neutrino>/config/` e abre o Neutrino com `-cfg=ra -ra=...`.
- **Menu Jogos:**
  - Selo "CONQUISTAS n" no jogo selecionado.
  - R2 abre o painel com a lista: ganhas primeiro, com "ganhas / total - pontos".
- **Configurações, aba 1:**
  - Item "Conquistas (RetroAchievements)", desligado por padrão.
  - Item "HUB Link sempre ligado".
- **App HUB Link 0.2.0:**
  - Aba Conquistas: liga e desliga o cliente xeRAbora v2.2.0 (MIT), que roda dentro do app e mostra a página dele.
  - Aba Controle: botões do controle e a tela atual do PS2.
  - Botão "Jogar no PS2" na tela do jogo.

### Provado no PC

| O quê | Como | Resultado |
|---|---|---|
| Hash igual ao do rcheevos | `sh tools/ra_teste/rodar.sh`: 3 ISOs geradas (executável na raiz com 200.001 bytes, numa pasta `DATA\MAIN.ELF`, 2048 bytes exatos), hash do HUB x `rc_hash_generate_from_file` do rcheevos commit 1433173 | 3 de 3 iguais |
| Conversa com o cliente | o mesmo script; cliente falso em outro contêiner responde como o `client/src/console.c` do xeRAbora 2.2.0 (WAIT antes do OK, cada resposta duas vezes, NO) | 15 de 15 casos |
| Lista de endereços | `ra.wl` igual, byte a byte, ao cabeçalho e aos 300 endereços do cliente (2 pedaços de 896); cauda de ponteiros (RAN2) e RAH1 cortadas | ok |
| Títulos para o aviso no jogo | bloco RATL com as 2 que faltam, em maiúsculas e sem acento ("CORACAO DE LEAO") | ok |
| Lista do painel | `GET /state` com aspas, `ó` e UTF-8 cru; quando o celular está com outro jogo, pergunta RAQ1 de novo | ok |
| Fora das regras | SMB e ZSO não perguntam; jogo sem conjunto e opção desligada não ganham `-ra=` | ok |
| API do controle remoto | `sh tools/hublink_teste/rodar.sh` | 51 ok, 0 falha |
| HUB compila | `make launcher.elf` no Docker | sem aviso novo |
| App compila | `.\build.ps1` | APK de 19.871.026 bytes com `libxerabora.so` em arm64-v8a, armeabi-v7a e x86_64 |

Dois erros achados e corrigidos por esses testes:

1. **Acentos da lista:** UTF-8 que já vinha pronto no JSON era codificado de novo.
2. **Respostas antigas:** uma resposta repetida de um pedido anterior era lida como a do jogo seguinte. Agora o HUB
   esvazia a porta antes de cada pedido.

### Ainda não provado (fazer antes de chamar de pronto)

- [ ] App aberto num celular: abas Controle e Conquistas, login no RA pela página, notificação com a tela apagada.
  Nenhum aparelho Android estava ligado ao PC.
- [ ] PCSX2: o selo e o aviso "celular nao encontrado" sem travar o menu. O tempo do hash de um jogo real ainda não foi
  medido no HUB; no NULD, o Black levou 2526 ms no console.
- [ ] Console (SCPH-90001), com o Black (SLUS-21376) no pendrive: conquistas no menu, painel no R2, retratos chegando ao
  celular por 5 minutos, um desbloqueio no perfil do RA e a volta ao HUB pelos seis botões.
- [ ] Se o agente do pacote (NULD v1.2.14) não conversar com o xeRAbora 2.2.0, trocar a versão (tarefa 3.4).
- [ ] Jogo com conjunto que usa ponteiros: as conquistas de ponteiro não desbloqueiam com este agente (ele só lê
  endereços diretos).
