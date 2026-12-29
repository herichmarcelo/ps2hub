# Design: o celular como servidor de jogos (UDPFS)

## Context

### Fatos com prova

**Protocolo e servidor do PC**
1. UDPFS roda sobre UDPRDMA:
   - porta UDP 0xF5F6, serviço 0xF5F5;
   - o PS2 manda DISCOVERY por difusão e o servidor responde INFORM;
   - fontes: `modules/network/udpfs_bd/ORIGIN.txt`, `udpfs_shared/src/udprdma.c:114-137,232-236` e
     `udpfs_server.py:56-63,320-323,650-668`.
2. O servidor do PC (`udpfs_server.py`, 1843 linhas) usa:
   - janela de 8 pacotes;
   - 0,1 s de espera pelo ACK da janela;
   - até 4 tentativas e 1408 bytes por pacote;
   - reenvio no NACK e no tempo esgotado;
   - fonte: `udpfs_server.py:95-107,1446-1486`.
3. O servidor do PC lê ZSO, CSO e CHD com descompressão transparente (`udpfs_server.py:20-24`).

**Lado do PS2**
4. O PS2 manda um NACK quando um pacote chega fora de ordem (`udprdma.c:209-216`). Se não chega nada em 5 s, ele
   desliga a sessão (`udprdma.c:624,663-669`).
5. Para a emulação do DVD, o Neutrino pede pelo menos 2,2 MB/s. A tabela do README dá cerca de 10 MB/s para o UDPFS,
   mas vem de testes antigos (`SYS-LOAD/neutrino/README.md:20-36`, "should serve as an indication").
6. O pacote traz o Neutrino `v1.8.0-61-g7be8de2` (`version.txt`), o mesmo commit do teste do NULD
   (`phase17-results.md:7`).
7. O `bsd-udpfs.toml` do pacote tem `ip=192.168.1.10` fixo e carrega `smap` e `ministack`, sem DHCP.

**Testes do NULD**
8. Com cabo (NULD como servidor):
   - 686 leituras, 11,5 MB em cerca de 12 s, sem erro;
   - o jogo Black abriu;
   - o agente de conquistas funcionou junto: 3600 fotos e 1 pulada; o UDPFS fez 2383 leituras, sem reenvio;
   - fonte: `phase17-results.md:3-27`.
9. Com o servidor no Wi-Fi, o mesmo carregamento parou (`phase17-results.md:10`).
10. O agente precisou de `load_order = 30` para subir depois do `ministack` do `bsd-udpfs`
    (`phase17-results.md:22-23`). O `ra.toml` do HUB já grava `load_order = 30` (`src/games/ra_client.c:812-819`).

**Outros**
11. O aviso de "jogo de rede com conquistas para em cerca de 1 minuto" é do RiptOPL com SMB e o `raudp` dele, outra
    pilha de rede (`ref_OPLarg/higorhgon-OPL/docs/RETROACHIEVEMENTS.md:115-121`). Ele não vale direto para o
    Neutrino com UDPFS.
12. O PS2 só tem placa de rede com cabo. O caminho é celular → Wi-Fi → roteador → cabo → PS2.

### Suspeitas (sem prova ainda)

- **S1.** A frase do NULD "UDPRDMA não recupera pacote perdido" (fato 9) explica a parada no Wi-Fi.
  - O código atual tem NACK e reenvio (fatos 2 e 4).
  - A parada pode vir de outra coisa: perdas seguidas que esgotam as 4 tentativas, ou um silêncio de mais de 5 s.
  - Só a fase 0 diz qual é.
- **S2.** O Android pode descartar a difusão do PS2 com a tela apagada (economia do Wi-Fi). O `MulticastLock` pode
  resolver. Falta testar no celular do usuário.
- **S3.** A velocidade do Wi-Fi não é o problema. O limite é a placa de 100 Mb/s do PS2 e o UDPFS (fato 5); perda e
  atraso no Wi-Fi pesam mais. É uma estimativa (E), falta medir.

## Goals / Non-Goals

**Goals:**
- Provar no console, com números, se jogo pelo Wi-Fi do celular funciona.
- Só depois disso, ter o servidor no app.

**Non-Goals:**
- Escrita, VMC no celular, PS1 e emuladores.
- Mudar o protocolo ou os módulos do Neutrino.

## Decisions

### D1. Fase 0 com o servidor do PC no Wi-Fi, antes de portar
- `udpfs_server.py -d <pasta>` roda num notebook só no Wi-Fi, com o PS2 no cabo, e o Neutrino abre por linha de
  comando.
- Medidas:
  - tempo até o jogo abrir;
  - MB/s do log do servidor;
  - reenvios;
  - minutos jogados sem parar.
- O teste se repete com as conquistas ligadas.
- **Por quê:** separa o problema do protocolo no Wi-Fi do problema do código Android. Portar 1843 linhas sem saber se
  o Wi-Fi aguenta seria trabalho perdido.
- **Critério para seguir:** o jogo abre e roda o tempo combinado com o usuário sem parar. O número é decidido antes do
  teste e fica no `docs/sources.md`.

### D2. Se o Wi-Fi falhar, opções a decidir com o usuário (não escolhidas agora)
- (a) Servidor no celular ligado por cabo USB-Ethernet. Muitos Android aceitam adaptador; precisa testar o do usuário.
- (b) Ajustar o servidor do celular para reenviar antes e mais vezes. Os módulos do PS2 não mudam.
- (c) Desistir do celular como servidor e manter o UDPFS só com o PC no cabo.

### D3. Port para Kotlin só da parte de leitura
- Fica a parte de leitura: descoberta, abrir, ler, listar e fechar.
- Ficam fora: escrita, dispositivo de blocos e CHD.
- Só ISO (decisão do usuário, seção "Decisões do usuário"): o port não leva descompressor.

### D4. O HUB lista os jogos pela API do HUB Link
- O app já é pareado com o HUB (porta 47989). Ele entrega a lista de ISOs da pasta numa rota nova do lado do app.
- O HUB não precisa de UDPFS para listar; o UDPFS só é usado pelo Neutrino na hora de jogar.
- **Alternativa:** o HUB listar pelo UDPFS. Isso exigiria carregar `smap`, `ministack` e `udpfs_ioman` no menu, uma
  pilha de rede a mais ao lado da do HUB.

## Risks / Trade-offs

- **[Risco alto] O Wi-Fi perde pacotes e o jogo para (fato 9).** → A fase 0 decide antes de qualquer port.
- **[Risco] Android mata o servidor ou perde a difusão (S2).** → Serviço em primeiro plano e `MulticastLock`. Teste
  com a tela apagada.
- **[Risco] O IP fixo do `bsd-udpfs.toml` não bate com a rede do usuário (fato 7).** → O HUB grava o IP atual.
- **[Risco] Conquistas juntas pelo Wi-Fi.** Com cabo funcionou (fato 8); pelo Wi-Fi não há prova. → Desligadas até
  provar.
- **[Troca] Bateria do celular durante a partida.** Falta medir.

## Decisões do usuário (2026-12-17)

Primeiro foram usados padrões, e depois o usuário os aprovou ("os demais siga com boas práticas"). O formato foi
decidido por ele, com as palavras dele: "no celular seria ISO melhor e mais fácil de achar sem conversão".
- **Fase 0 aprovada:** 30 minutos jogando sem travar, com o servidor no Wi-Fi.
- **Queda do Wi-Fi durante o jogo:** o jogo não mostra mensagem, porque o Neutrino já está rodando e o HUB não tem
  tela ali. O Neutrino para de ler (o PS2 desliga a sessão depois de 5 s sem dados, `udprdma.c:663-669`) e o jogo trava
  ou volta. Isso é um limite e fica documentado no guia.
- **Formato:** só ISO. Sem ZSO, sem CSO ou CHD e sem conversão no celular. Arquivo de outro formato não aparece na lista do app.
- **Save dos jogos do celular:** no VMC do PS2 (USB ou MMCE), nunca no celular.

## Open Questions

- O celular do usuário aceita adaptador USB-Ethernet (opção D2-a)? Só importa se a fase 0 falhar no Wi-Fi.
