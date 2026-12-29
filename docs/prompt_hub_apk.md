# Prompt: HUB Link (app Android que gerencia o PS2 HUB pela rede)

Cole o texto abaixo, inteiro, numa sessão nova. Ele pede as duas partes: o servidor dentro do HUB (no PS2) e o
app Android. Sem o servidor no PS2, o celular não tem com quem conversar.

---

## O prompt

Você vai criar o **HUB Link**, um app Android que gerencia o **PS2 HUB** (homebrew de PlayStation 2 em C, ps2sdk,
repositório `C:\Projects\PS2_HUB`) pela rede local. O celular e o PS2 ficam na mesma rede (Wi-Fi do celular, cabo de
rede no PS2). O trabalho tem duas partes, nesta ordem:

1. **Servidor no PS2**: um modo novo dentro do HUB que abre uma API HTTP na rede.
2. **App Android**: fala com essa API e mostra jogos, capas e arquivos.

Antes de escrever código, leia no repositório: `src/net/net_manager.c` (como a rede sobe, DHCP, IP), `src/net/http_client.c`
(já usa sockets do lwIP), `src/games/scan.c` (onde e como os jogos são achados), `src/games/covers_mgr.c` (nomes e
pastas das capas), `src/games/config.c` (`juegos.ini`, opções por jogo), `src/fs/vmc_manager.c` (pasta `VMC/`) e
`docs/arquitetura.md`. Use o que já existe; não duplique código de rede ou de varredura.

### Regras do projeto (valem para as duas partes)

- Textos da interface e comentários em **português do Brasil, simples**.
- **Nada da Sony**: o app e o servidor não baixam, não enviam e não empacotam BIOS nem os arquivos do POPS
  (`POPS.ELF`, `POPS_IOX.PAK`, `IOPRP252.IMG`). Também não baixam jogos. O usuário envia os próprios arquivos.
- A letra/raiz da unidade muda (`mass:`, `mass0:`, `mmce0:`, `mx4sio:`, `hdd0:`, `smb:`). Nunca fixe a raiz: pegue a
  "casa" do HUB como o código atual faz (`get_active_root()` / `g_boot_path`). Pendrive e MMCE se reconhecem pelo conteúdo.
- O que você afirmar sobre o hardware (velocidade, limite de memória) tem que ter prova: log, medição ou fonte.
  Se for suspeita, escreva "suspeita" e diga como conferir.

### Parte 1: servidor no PS2 ("Modo HUB Link")

**Como liga:** item novo no menu de Rede do HUB, "HUB Link (celular)". Ao entrar, sobe a rede se ainda não subiu e
mostra na TV: IP do PS2, porta, um **código de pareamento de 6 dígitos** (novo a cada vez) e o status ("esperando
celular", "conectado: <nome do aparelho>", "recebendo X: 45%"). Sai com O/Círculo. Enquanto estiver nesse modo o HUB
não roda jogo; ao sair, fecha os sockets e libera a memória.

**Descoberta:** responder em UDP, porta 47990, a um broadcast com a palavra `HUBLINK?`. Resposta em JSON:
`{"nome":"PS2 HUB","versao":"1.0.90","ip":"192.168.0.50","porta":47989}`. Assim o app acha o PS2 sem o usuário digitar IP.

**API HTTP** (porta 47989, HTTP/1.1 simples, uma conexão por vez está bem). Todo pedido, menos `/api/parear`, leva o
cabeçalho `X-Hub-Token`. Respostas em JSON UTF-8.

| Método e caminho | O que faz |
|---|---|
| `POST /api/parear` `{"codigo":"123456","aparelho":"Pixel 7"}` | Confere o código da TV e devolve um token. 5 erros seguidos travam por 60 s. |
| `GET /api/info` | Versão do HUB, casa ativa, unidades montadas e espaço livre de cada uma. |
| `GET /api/jogos?unidade=mass0:` | Lista jogos PS2 (`DVD/`, `CD/`, ISO e ZSO) e PS1 (`.VCD`): nome, ID (ex. `SLUS-20946`), tamanho, unidade, caminho, se tem capa, opções salvas. |
| `GET /api/capa/{id}` | Devolve a capa (PNG/JPG; `.c16` convertido para PNG no PS2 **ou** com flag `formato=c16` cru para o app converter). |
| `PUT /api/capa/{id}` | Grava a capa em `<casa>/COVER/<ID>.png` ou `.jpg`, pelo mesmo caminho de `covers_save_png`. |
| `DELETE /api/capa/{id}` | Apaga a capa. |
| `GET /api/jogo/{id}/opcoes` · `PUT` | Lê e grava as opções do jogo em `juegos.ini` (modo de vídeo GSM, VMC, motor Neutrino/OPL), pelo `config.c`. |
| `PATCH /api/jogo` `{"caminho":...,"novo_nome":...}` | Renomeia o arquivo do jogo (mantém o ID no nome no padrão que o `scan.c` entende). |
| `DELETE /api/jogo?caminho=...` | Apaga o jogo. Só com `confirmar=sim` no corpo. |
| `PUT /api/arquivo?caminho=...` | Envia arquivo (ISO, VCD, capa, ELF de app) em blocos: cabeçalho `Content-Range`, grava em `<nome>.parcial` e renomeia no fim. Permite retomar se a conexão cair. |
| `GET /api/arquivos?caminho=...` · `GET /api/arquivo?caminho=...` | Navega e baixa arquivos (como o gerenciador de arquivos do HUB). |
| `GET /api/vmc` · `GET/PUT /api/vmc/{nome}` | Lista, baixa e envia memory cards virtuais da pasta `VMC/`. |
| `POST /api/recarregar` | Faz o HUB varrer os jogos de novo. |

**Cuidados no PS2:**
- Recuse caminhos com `..` e qualquer caminho fora das unidades montadas. Recuse gravar em `mc0:`/`mc1:` arquivos
  maiores que 1 MB.
- Buffer de envio/recebimento pequeno e fixo (ex. 64 KB), gravando direto no disco: o EE tem 32 MB e o HUB já usa boa parte.
- Antes de aceitar um envio, confira espaço livre e o limite de 4 GB do FAT32 (ISO maior que isso: recusar com
  mensagem clara, ou orientar a usar ZSO).
- Meça e mostre na TV a velocidade real do envio. A velocidade da placa de rede do PS2 e do USB 1.1 é baixa; trate
  qualquer número esperado como **suspeita** até medir no console de verdade (e também no PCSX2).
- Log de cada pedido no log que o HUB já tem, com o que foi feito e o resultado.
- O código novo fica em `src/net/hublink_server.c/.h` e uma tela em `src/ui/`. Não mexa no fluxo de lançar jogos.

### Parte 2: app Android (HUB Link)

**Tecnologia:** Kotlin, Jetpack Compose, Material 3, minSdk 26, targetSdk atual. OkHttp para HTTP, Coil para imagens,
kotlinx.serialization para JSON, DataStore para guardar PS2 pareados e token, WorkManager para envios longos
(continuam com a tela apagada, com notificação de progresso). Projeto em `android/` na raiz do repositório,
compilando com `./gradlew assembleDebug`.

**Visual:** seguir a identidade do HUB (fundo `#0C0E12`, destaque `#C8FF2E`, apoio `#7CF5D6` e `#FFB454`, como no
README). Tema escuro como padrão.

**Telas:**
1. **Conectar**: busca automática (broadcast UDP) e lista os PS2 achados; opção de digitar IP. Ao escolher, pede o
   código de 6 dígitos que aparece na TV. Lembra o PS2 para a próxima vez.
2. **Jogos**: grade de capas, abas PS2 / PS1, filtro por unidade, busca por nome ou ID, aviso "sem capa" em cada jogo
   que não tem. Toque abre o jogo.
3. **Jogo**: capa grande, nome, ID, tamanho, unidade. Ações: trocar capa (galeria ou câmera, com recorte na proporção
   da capa de PS2), apagar capa, editar opções (GSM, VMC, motor), renomear, apagar (com confirmação que diz o nome e
   que não volta).
4. **Capas em lote**: mostra todos os jogos sem capa; o usuário escolhe imagens do próprio celular para cada um.
   O app redimensiona e comprime antes de enviar (capa pequena = envio rápido no PS2).
5. **Enviar jogos**: escolhe ISO/ZSO/VCD do celular (Storage Access Framework), escolhe unidade e pasta (`DVD/`, `CD/`,
   `POPS/`), mostra espaço livre, velocidade e tempo restante, pausa e retoma. Avisa antes se o arquivo passa de 4 GB.
6. **Arquivos**: navegador simples das unidades, baixar e enviar arquivos.
7. **Memory cards (VMC)**: listar, fazer cópia de segurança no celular, devolver para o PS2.
8. **Sobre o PS2**: versão do HUB, unidades, espaço livre, botão "varrer jogos de novo".

**Comportamento:**
- Sem rede ou PS2 fora do modo HUB Link: mensagem clara ("Abra Rede > HUB Link no PS2") e botão tentar de novo.
- Tempo limite generoso e nova tentativa automática nos envios; nunca deixar arquivo pela metade com o nome final.
- Permissões mínimas: `INTERNET`, `ACCESS_WIFI_STATE`, `CHANGE_WIFI_MULTICAST_STATE` (para o broadcast),
  `POST_NOTIFICATIONS`. Tráfego HTTP em claro liberado **só** para IPs de rede local (network security config).
- Nada de anúncio, conta, nuvem ou envio de dados para fora da rede local.

### Ordem de entrega e como provar que funciona

1. Servidor no PS2 com `/api/parear`, `/api/info` e `/api/jogos`. Prova: `curl` do PC contra o PCSX2 com rede ligada
   (veja `docs/rede_pcsx2_sockets_dns.md`) mostrando o JSON.
2. App com Conectar + Jogos lendo esse servidor. Prova: captura de tela do app com a lista real.
3. Capas (ler, trocar, apagar, lote). Prova: capa enviada pelo app aparecendo no menu do HUB.
4. Opções por jogo, renomear, apagar.
5. Envio de jogos com retomada. Prova: velocidade medida no console real anotada em `docs/`.
6. Arquivos e VMC.

A cada etapa: compile (`make` do HUB e `./gradlew assembleDebug`), teste e escreva em `docs/testes_hublink.md` o que
foi testado, onde (PCSX2 ou console, modelo) e o resultado. Não marque nada como pronto sem essa prova.
