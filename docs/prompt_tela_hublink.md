# Prompt: tela de comunicação PS2 HUB ↔ HUB Link (app Android)

Cole o bloco abaixo, inteiro, numa conversa nova.

---

Você vai cuidar da **comunicação entre o PS2 HUB e o app HUB Link**: a tela "HUB Link" no PS2 e o protocolo que ela usa
para conversar com o celular. As duas pontas já existem e compilam. Seu trabalho é deixá-las prontas para o teste no
**PS2 de verdade** (SCPH-90001) e corrigir o que esse teste mostrar.

## Onde está cada coisa

- **HUB (PS2)**, repositório `C:\Projects\PS2_HUB`, branch `release/1.0.90` (nada commitado ainda):
  - `src/net/hublink_server.c/.h`: servidor. Thread própria (prioridade 0x4A, pilha de 48 KB), uma conexão por vez,
    um pedido por conexão (`Connection: close`).
  - `src/ui/hublink.c`: a tela. Abre em **Configurações > Rede & SMB > HUB Link (celular)** (item 13 da aba 1 em
    `src/ui/settings.c`). O/Círculo volta para Configurações; `app_goto` desliga o servidor ao sair da tela.
  - Ganchos: `SCREEN_HUBLINK` em `src/app.h/app.c`, protótipos em `src/ui/screens.h`, objetos no `Makefile`, e quatro
    funções públicas em `src/games/covers_mgr.c/.h` (`covers_home_root`, `covers_game_file_id`, `covers_file_path`,
    `covers_reload_id`).
  - Testes: `docs/testes_hublink.md` (o que foi provado e o que falta).
  - Banco de teste sem PS2: `sh tools/hublink_teste/rodar.sh` compila o mesmo `hublink_server.c` para Linux no Docker
    (`ps2hub-builder`) com substitutos das funções do PS2 e roda 40 casos. Resultado atual: 40 ok, 0 falha.
- **App (Android)**: `C:\Projects\HUB APK` (Kotlin, Compose, sem git). `net/HubApi.kt` fala com a API,
  `net/Discovery.kt` acha o PS2, `cover/C16.kt` converte capas, `upload/UploadWorker.kt` envia arquivos.
  Compila com `.\build.ps1`; rode no **terminal do app** (no shell da sessão o Gradle falha com "Unable to establish
  loopback connection").

## Protocolo (não mude sem mudar as duas pontas)

- **Descoberta**: o celular manda `HUBLINK?` por broadcast UDP na porta **47990**. O PS2 responde
  `{"nome":"PS2 HUB","versao":"...","ip":"...","porta":47989}`.
- **API**: HTTP/1.1 na porta **47989**, respostas JSON UTF-8 com `"ok"`; erro traz `"erro"` com a frase em português.
- **Pareamento**: a TV mostra um código de 6 dígitos (novo a cada vez que a tela abre). `POST /api/parear`
  `{"codigo","aparelho"}` devolve `token`; todos os outros pedidos levam `X-Hub-Token`. 5 códigos errados travam por
  60 s (429). Sem token: 401.
- **Rotas**: `GET /api/info` · `GET /api/jogos` · `GET|PUT|DELETE /api/capa?id=` (o PUT recebe o `.c16` grande e o
  pequeno juntos: 256x368 + 184x264, ou 256x256 + 184x184 para PS1) · `GET|PUT /api/jogo/opcoes?id=` (juegos.ini) ·
  `POST /api/jogo/renomear?caminho=&novo_nome=` · `DELETE /api/jogo?caminho=&confirmar=sim` ·
  `GET /api/arquivos?caminho=` · `GET /api/arquivo?caminho=` · `PUT /api/arquivo?caminho=&inicio=&total=` (grava em
  `.parcial`; fora de ordem responde 409 com `parcial`) · `GET /api/envio?caminho=` · `GET /api/vmc` ·
  `POST /api/recarregar`.
- **Recusas**: caminhos com `..` ou fora das unidades; escrita só em `mass*`, `mmce*`, `mc0:/mc1:` (até 1 MB);
  arquivos da Sony (POPS.ELF, POPS_IOX.PAK, IOPRP*.IMG, SCPH*); arquivos acima de 4 GB.

## O que a tela mostra hoje (foto no PCSX2, 2026-12-14)

Título "HUB Link", o endereço `IP : 47989` grande, "Código de pareamento" com os 6 dígitos em verde, "Estado:
Esperando o celular". Depois de parear mostra "Celular: <aparelho>  Pedidos: N"; num envio, barra de progresso,
MB recebidos e KB/s medidos; se houve erro, "Último aviso". Rodapé: "O  Sair (desliga o HUB Link)".

## Limites conhecidos

- **PCSX2 não serve para testar a chegada de pedidos**: no modo Sockets o PS2 emulado fica numa rede separada
  (`192.0.2.100`) e nada de fora conecta nele. No emulador só dá para provar que a tela abre e a porta abre (provado).
- Espaço livre das unidades não é lido (`livre_mb: null`).
- A thread é derrubada se um pedido não termina em ~10 s depois de sair da tela (não testado).
- Velocidade de envio no console real: desconhecida (suspeita de ser baixa).

## O que fazer

1. Ler `docs/testes_hublink.md`, `src/net/hublink_server.c`, `src/ui/hublink.c` e `net/HubApi.kt` antes de mudar.
2. Gerar a **release 1.0.91** para o teste no console: subir `VERSION` para `1.0.91`, escrever a entrada `[1.0.91]` no
   `CHANGELOG.md` (HUB Link novo, versão de teste), compilar com `make release` no Docker
   (`docker run --rm -v "C:/Projects/PS2_HUB:/src" -w /src ps2hub-builder make release`). Conferir que o zip saiu sem
   arquivos da Sony. O disco C: tem pouco espaço: confira antes.
3. Passar ao usuário um roteiro curto do teste no console: abrir a tela, foto da TV, parear pelo app, ver a lista de
   jogos, trocar uma capa e ver no menu Jogos, enviar um arquivo pequeno e anotar os KB/s da tela, sair com O.
   Pedir o `launcher.log` do pendrive depois.
4. Com o resultado, corrigir o que falhar nas duas pontas e anotar em `docs/testes_hublink.md` o que foi testado, onde
   (console, modelo) e o resultado.

## Regras do projeto

- Textos da interface e comentários em português do Brasil, simples.
- Nada da Sony no pacote, no app ou no servidor.
- A raiz da unidade muda (`mass0:`, `mmce0:`...): use a casa do HUB (`covers_home_root()`), nunca fixe.
- Fato com prova (log, foto, medição); o que não foi medido é "suspeita", dizendo como conferir.
- Não commitar nem publicar sem o usuário pedir.
