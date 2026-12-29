# Proposta: o celular como servidor de jogos (UDPFS)

## Why

O usuário tem 256 GB no celular e quer usar o celular como servidor dos jogos de PS2, pela rede que o Neutrino aceita
(UDPFS). Isso evita copiar ISOs para o pendrive ou para o MMCE. Decisão do usuário em 2026-12-17: é a função nova
principal. A ordem é provar primeiro que funciona e só depois portar.

## What Changes

- **Fase 0, prova antes de programar.** O servidor UDPFS do Neutrino para PC (`udpfs_server.py`) roda num PC ligado
  por Wi-Fi, que faz o papel do celular. Com isso medimos:
  - se o jogo carrega pelo Wi-Fi;
  - a velocidade;
  - se ele trava;
  - se as conquistas funcionam junto.
  O NULD já viu o jogo parar com o servidor no Wi-Fi (`ref_nuld/docs/phase17-results.md:10`). Se a fase 0 falhar, a
  mudança para aqui e o resultado vai para `docs/sources.md`.
- **App: servidor UDPFS em Kotlin.** O app responde à descoberta do PS2 e serve as ISOs de uma pasta do celular,
  somente leitura. O servidor fica ligado com a tela apagada.
- **HUB: abrir jogo do celular.** O HUB lista os jogos que o app oferece e abre cada um com
  `-bsd=udpfs -dvd=udpfs:<caminho>`. Antes de abrir, grava o IP atual do PS2 no `bsd-udpfs.toml`, que hoje vem com
  `ip=192.168.1.10` fixo (`SYS-LOAD/neutrino/config/bsd-udpfs.toml`).
- **Conquistas junto.** Liga as conquistas só se a fase 0 provar que o UDPFS e o agente de conquistas funcionam juntos
  pelo Wi-Fi.

Fica fora:
- gravar no celular (VMC e saves): só leitura na primeira versão;
- o PS2 no Wi-Fi: o PS2 continua no cabo, e só o celular usa o Wi-Fi;
- jogos de PS1 e dos emuladores pela rede;
- o SMB, que continua como está.

## Capabilities

### New Capabilities
- `phone-game-server`: o app serve jogos ao Neutrino pelo protocolo UDPFS.
- `udpfs-game-launch`: o HUB encontra os jogos do celular e abre cada um pelo Neutrino em modo UDPFS.

### Modified Capabilities
- (nenhuma)

## Impact

- **App:**
  - servidor UDPFS;
  - escolha da pasta dos jogos;
  - serviço em primeiro plano.
- **HUB:**
  - origem nova de jogos;
  - `src/games/neutrino.c` (hoje `smb:` vira `-bsd=udpbd`, linhas 385 e 509; não existe caminho `udpfs`);
  - gravação do `bsd-udpfs.toml`.
- **Pacote:** os módulos `smap.irx`, `ministack.irx`, `udpfs_bd.irx`, `udpfs_ioman.irx` e `udpfs_fhi.irx` já estão
  em `SYS-LOAD/neutrino/modules` (fato: lista do pacote 1.0.91-teste).
- **Licença:** o Neutrino e o `udpfs_server.py` são AFL-3.0 (`SYS-LOAD/neutrino/LICENSE`). Um port para Kotlin é
  obra derivada e leva o aviso.
