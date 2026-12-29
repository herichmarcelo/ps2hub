# Tarefas: o celular como servidor de jogos (UDPFS)

## 0. Prova antes de programar (portão)

- [x] 0.1 Combinar com o usuário quantos minutos sem parar valem como aprovado e anotar em `docs/sources.md` — 30 min, aprovado pelo usuário (design, "Decisões do usuário")
- [ ] 0.2 Teste no console com cabo: `udpfs_server.py -d` num PC no cabo e o jogo aberto pelo Neutrino com
      `-bsd=udpfs`. Anotar segundos até abrir, MB/s e reenvios (é a base de comparação)
- [ ] 0.3 Mesmo teste com o PC só no Wi-Fi. Anotar os mesmos números e os minutos até parar, se parar
- [ ] 0.4 Repetir 0.3 com as conquistas ligadas (agente junto). Anotar fotos recebidas, puladas e minutos
- [ ] 0.5 Decisão com o usuário: seguir, ir para D2 (a, b ou c) ou parar. Registrar em design.md

## 1. Servidor no app (só se 0.5 mandar seguir)

- [ ] 1.1 Port para Kotlin da descoberta e das mensagens de leitura (aviso AFL-3.0); só `.iso` na lista
- [ ] 1.2 Teste no PC: o servidor Kotlin responde a um cliente de teste igual ao `udpfs_server.py` (mesmos bytes)
- [ ] 1.3 Escolha da pasta no app, serviço em primeiro plano e `MulticastLock`
- [ ] 1.4 Teste no console: jogo do celular com a tela apagada; anotar minutos sem parar e % de bateria gasta

## 2. HUB

- [ ] 2.1 Origem "Celular" em Meus Jogos, com a lista vinda do app
- [ ] 2.2 `neutrino.c`: caminho `-bsd=udpfs -dvd=udpfs:<caminho>` e IP atual gravado no `bsd-udpfs.toml`
- [ ] 2.3 Conquistas desligadas nessa origem até a prova (spec `udpfs-game-launch`)
- [ ] 2.4 Teste no console: jogo do celular aberto pelo HUB; anotar segundos até abrir e minutos sem parar

## 3. Documentação

- [ ] 3.1 `docs/sources.md` com as medidas e um guia de uso em `docs/`
