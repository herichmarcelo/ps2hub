# Design

## Context

- `set_mode_ex` em `src/gfx/gfx.c`:
  - chama `graph_set_mode(..., GRAPH_MODE_HDTV_720P, ...)`;
  - em seguida reescreve DISPLAY1/2 com `GS_SET_DISPLAY(DISPLAY_DX + adj_x, DISPLAY_DY + adj_y, 0, 0, 1279, 719)`.
- `DISPLAY_DX=300` e `DISPLAY_DY=27` vieram do NULD, calibrados num SCPH-75001.
- A referência SMS 3.0 (`ref_SMS3.0/src/SMS_GS_1.c`) ancora 720p no início da área ativa com **DX 302 / DY 24**. O quadro dela é menor (1216x676), então nunca encosta no fim da área ativa.
- O sinal 720p tem 750 linhas no total, 720 delas ativas. Com DY=24, a área ativa vai da linha 24 até a 743. Com o nosso DY=27, as 3 últimas linhas (744–746) caem no apagamento vertical.
- Ajuste em hardware (`hw_position_mode`, só no modo 0): `HWPOS_MAX_X=240`, `HWPOS_MAX_Y=60`. Hoje dá para empurrar o quadro até 60 linhas para baixo, bem dentro do apagamento.
- Os logs 1.0.79 confirmam que o console não trava quando a tela apaga (os passos de navegação seguem). Também confirmam que nada chama `graph_set_mode` sozinho em segundo plano. A perda de imagem é do sinal, não do programa.
- No `launcher.ini` atual o usuário está em `video_mode=6` (auto), sem `screen_adj_0` salvo.
- **Teste 2 (logs de 2026-12-08):**
  - `launcher_prev.log`: boot em 720p (`video_mode=0`). O log para logo depois de "aguardando confirmacao (START) do modo de video 0" e da rede.
    - Não aparece "confirmado" nem "nao confirmado". O usuário reiniciou antes dos 30 s, com a tela preta já no boot.
    - Então em 720p a imagem às vezes some já no início, não só depois de um tempo.
  - `launcher.log`: no boot seguinte, a rede de segurança existente agiu ("boot anterior em modo 0 falhou -> voltando para Auto (SD)").
    - A sessão inteira rodou em Auto (480i), não em 480p.
    - Foram ~45 jogos navegados, todas as buscas de ícone com "fim", sem tela apagada e sem travamento.
- **Saídas de emergência que já existem:**
  1. Segurar SELECT no boot força Auto (480i/576i) e grava.
  2. Um boot HD não confirmado com START/X em 30 s volta para Auto.
  3. Um boot HD que não chegou a ser confirmado faz o boot seguinte voltar para Auto.
  - Nenhuma delas cobre a tela apagar **no meio da sessão, depois de confirmada**. Esse é o buraco que D3 fecha.
- O ajuste salvo no `launcher.ini` (`screen_adj_0=x,y,pct`) é somado a DX/DY. Isso permite testar a hipótese de D1 **sem nova build**: `screen_adj_0=2,-3,100` dá exatamente DX=302/DY=24.

## Goals / Non-Goals

**Goals:**
- Manter 1280x720 de quadro (sem margens, como o usuário aprovou: "imagem no tamanho ideal") e mesmo assim ficar inteiro na área ativa.
- Dar uma saída sem PC quando a TV fica sem imagem.
- Deixar no log os números necessários para calibrar outros consoles ou adaptadores.

**Non-Goals:**
- Mexer em 1080i, 576p ou nos modos SD. Eles não estão no relato, e 480p está bom.
- Trocar o framebuffer para CT32 ou mudar o uso de VRAM.
- Corrigir o conflito MX4SIO + MMCE no SIO2.

## Decisions

### D1. ~~DY padrão 27 → 24 e DX padrão 300 → 302 (valores do SMS)~~ — DESCARTADA pelo teste 3
- **Teste 3 (2026-12-08):** 720p com `screen_adj_0=2,-3,100` (DX 302 / DY 24). A imagem apareceu e foi confirmada com START, mas apagou rápido: o log termina menos de 60 s após o boot, sem a linha "covers_dl: 60 segundos". A borda no apagamento vertical não explica o problema. DX/DY ficam como estão.
- O SMS é a referência validada em console real para o início da área ativa em 720p.
- Com DY=24, o quadro de 720 linhas termina exatamente na última linha ativa (743).
- DX=302 com 1280 colunas termina na coluna 1581. Isso fica dentro da linha de 1650 ciclos, com os mesmos ~70 de folga para o pulso de sincronismo que o NULD já tinha.
- O deslocamento de 2–3 pixels/linhas é imperceptível.
- Alternativa descartada: reduzir o quadro para 1216x676 como o SMS. Isso resolveria com folga, mas criaria bordas pretas e exigiria refazer o layout `gfx_w()/gfx_h()`. Fica como plano B se D1 não resolver.

### D2. ~~Limites assimétricos do ajuste em 720p~~ — DESCARTADA junto com D1 (o ajuste não é a causa)
- O quadro preenche toda a área ativa, então qualquer deslocamento para baixo passa do fim dela.
- Limite vertical: de `-DY` (já existe) até **0**. Limite horizontal: **±8** colunas, a folga medida entre o fim do quadro e o sincronismo.
- Ao carregar valores salvos maiores, o código já passa por `gfx_screen_adjust_set`, que faz o clamp. Basta trocar as constantes e o clamp vale também para o `launcher.ini` antigo.
- Alternativa descartada: remover o ajuste em 720p. Ainda é útil para TVs com overscan, só que para cima e para os lados.

### D3. Atalho L2+R2+SELECT segurado por ~2 s
- É verificado no laço principal, antes do despacho para as telas, usando `pad_held`. Conta quadros por vsync (cerca de 120 a 60 Hz).
- Ao disparar:
  - chama `gfx_set_video_mode(2)` (480p);
  - grava `cfg->video_mode = 2` e salva o ini;
  - escreve no log "Video: atalho de emergencia -> 480p".
- Usa o 480p porque o usuário relatou esse modo como estável nesse console. O teste 2 confirmou o Auto (480i), não o 480p. A tarefa 4.3 confere o 480p, e se ele falhar o destino passa a ser Auto (6), igual às outras saídas de emergência.
- Nenhuma tela usa hoje L2+R2+SELECT juntos (só L2/R2/SELECT isolados com `pad_pressed`). O "segurar" evita disparo acidental.
- Alternativa: L2+R2 como no NULD. Descartada porque algumas telas usam L2/R2 sozinhos para paginar, e segurar os dois pode acontecer sem querer.

### D4. Linha de log por troca de modo
- No fim de `set_mode_ex`, escreve um `LOG_I` com: modo, nome, DX, DY, DW, DH e `adj_x/adj_y`.
- O custo é nulo: só roda ao trocar de modo.

### D5. Pulso de vida no log (heartbeat)
- O log do teste 3 não diz se o programa travou junto com a imagem ou se só o sinal sumiu. A única pista é a falta da linha dos 60 s, que pode ser só porque o usuário desligou.
- Solução: a cada 10 s o laço principal grava "Vida: t=<s> tela=<n> quadros=<n> modo=<m>". Se o log continuar depois que a TV apagou, o programa está vivo e o problema é de sinal. Se parar, é travamento.
- Custo: uma linha a cada 10 s, desprezível.

### D6. Teste comparativo com o SMS em 720p
- Antes de mexer em timings, rodar o SMS 3.0 em 720p no mesmo console e adaptador por alguns minutos.
  - SMS também apaga: a causa é o par console + adaptador com 720p. A saída é o atalho de emergência e avisar na tela de vídeo que 720p pode não funcionar nesse adaptador.
  - SMS não apaga: a diferença está no nosso setup de vídeo (quadro 1280x720 inteiro, CT16, DX/DY). O próximo passo é imitar o SMS (quadro 1216x676) num teste.

### D7. O último modo confirmado fica guardado à parte (1.0.87)
- **Fato:** na 1.0.86 o `launcher.ini` guardava um modo só. Passar por 1080i na lista já trocava o modo em teste, e a falta de resposta gravava Auto por cima do 720p confirmado (`docs/sources.md`, 86b:293-302).
- **Escolha:** a chave `video_ok` guarda o último modo com START. Um modo em teste nunca a altera. Sem resposta em 30 s, ou com [O], o HUB volta para `video_ok`.
- **Boot:** se `video_mode` é igual a `video_ok`, abre direto, sem pergunta. Se o boot anterior ficou num modo HD sem confirmação, volta para o modo confirmado ou, se não houver, para Auto (480i).
- **`launcher.ini` antigo com 720p:** vale como confirmado, porque a 1.0.86 só deixava um modo HD gravado sem pendência depois do START.
- **Relato do usuário sobre a 1.0.86 (2026-12-10):** abriu em 1280x720 sem travar nem reiniciar. Ele não disse se a tela apagou depois.

## Risks / Trade-offs

- **[Causa ainda desconhecida]** Esta change não promete corrigir o 720p. Ela entrega a saída sem PC (D3) e os dados para achar a causa (D4, D5, D6). A correção em si vira outra change, quando a causa aparecer.
- **[Atalho disparado sem querer]** Exigir três botões segurados por 2 s torna isso improvável. O resultado é só voltar para 480p, que é reversível.
