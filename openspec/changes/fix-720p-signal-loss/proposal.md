# Proposal

## Why

No SCPH-90001 com adaptador HDMI, o modo 720p (1280x720) mostra a imagem no tamanho certo, mas a tela apaga de forma aleatória depois de um tempo. O PS2 continua rodando: o LED do pendrive pisca ao navegar e o log segue gravando. Em 480p o problema não acontece. Hoje, quando isso ocorre, o usuário fica sem imagem e sem jeito de voltar para um modo que funciona, a não ser editando o `launcher.ini` no PC.

Fato achado nos logs da 1.0.86 (`docs/sources.md`, "Modo de vídeo confirmado"): o usuário confirmou 720p com START e o modo não ficou salvo. A lista passou para 1080i, ninguém confirmou em 30 s, e o HUB gravou "Auto (SD)" por cima.

## What Changes

- **Teste 3:** a hipótese inicial (imagem invadindo a borda do sinal) foi testada pelo `launcher.ini` e **descartada**. Mesmo com DX 302 / DY 24, a tela apagou em menos de 60 s. DX/DY e os limites do ajuste não mudam.
- Um atalho de emergência no controle (L2+R2+SELECT segurado ~2 s) volta para 480p e grava isso no `launcher.ini`. Assim, se a tela apagar no meio do uso, o usuário recupera a imagem sem PC.
- O último modo confirmado fica guardado à parte. Na lista de vídeo as setas só escolhem, [X] aplica e START confirma. Sem resposta, ou com [O], o HUB volta para o modo confirmado e não mexe no arquivo.
- O log ganha:
  - uma linha com os registros de vídeo aplicados a cada troca de modo;
  - um pulso de vida a cada 10 s, para distinguir "sinal sumiu" de "programa travou".
- Um teste comparativo com o SMS 3.0 em 720p no mesmo console e adaptador indica se a causa é nossa ou do par console + adaptador.
- A correção do 720p em si fica para outra change, depois desses dados.
- Fora do escopo: o MX4SIO no slot 2 junto com o MMCE no slot 1, e os testes abertos de `fix-mmce-writes-and-games-freeze`.

## Capabilities

### New Capabilities
- `video-output`: recuperação de emergência quando o usuário perde a imagem e diagnóstico do modo de vídeo no log.

### Modified Capabilities

## Impact

- `src/util/ini.c/.h` (chave `video_ok`), `src/main.c`, `src/app.c/.h`, `src/ui/settings.c` e `src/ui/wizard.c`: modo confirmado.
- `src/gfx/gfx.c`: linha de log no fim de `set_mode_ex`.
- `src/app.c`: atalho de emergência e pulso de vida no laço principal, com gravação do `launcher.ini`.
- `src/ui/settings.c`: texto de ajuda do atalho na tela de vídeo.
- Sem dependências novas. Os testes são no console real, porque o PCSX2 não reproduz o adaptador HDMI.
