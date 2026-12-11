# Tasks

## 0. Teste da hipótese sem build (1.0.79 atual)

- [x] 0.1 No PC, editar `E:\SYS-CONF\launcher.ini`: `video_mode=0`, `boot_video_pending=0`, e logo abaixo dessa linha adicionar `screen_adj_0=2,-3,100` (DX 302 / DY 24)
- [x] 0.2 No console: bootar, confirmar com START e navegar em 720p. Resultado: apagou rápido, em menos de 60 s
- [x] 0.3 Hipótese da borda descartada (D1/D2 no design)

## 1. Atalho de emergência

- [x] 1.1 No laço principal (`src/app.c`), contar quadros com L2+R2+SELECT segurados (`pad_held`) e disparar com ~2 s; zerar ao soltar
- [x] 1.2 Ao disparar: `gfx_set_video_mode(2)`, gravar `video_mode=2` no `launcher.ini`, cancelar qualquer confirmação de modo pendente e registrar "Video: atalho de emergencia -> 480p" no log
- [x] 1.3 Documentar o atalho no CHANGELOG e na ajuda da tela de vídeo das Configurações (tela de padrão de vídeo, 3 layouts)

## 2. Diagnóstico

- [x] 2.1 No fim de `set_mode_ex`, registrar no log o modo, o nome, DX, DY, DW, DH e o ajuste aplicado
- [x] 2.2 No laço principal, gravar a cada 10 s a linha "Vida: t=<s> tela=<n> quadros=<n> modo=<m>" (D5)

## 3. Build e versão

- [x] 3.1 Subir VERSION para a próxima versão, adicionar a entrada no CHANGELOG e gerar `make release` no Docker
- [x] 3.2 Conferir no PCSX2 que 720p, 480p e o atalho ainda mostram imagem, e que o "Vida:" aparece no log. Prova: `docs/testes_1.0.87.md`, teste 31

## 4. Teste no console real (SCPH-90001 + HDMI)

- [ ] 4.1 Tirar `screen_adj_0` do `launcher.ini`. Em 720p, navegar até apagar e então continuar apertando botões por ~30 s. Trazer os logs e dizer se o LED do pendrive piscou
- [ ] 4.2 Pelas linhas "Vida:", dizer se o programa continuou rodando depois de apagar (sinal) ou parou (travamento)
- [ ] 4.3 Testar o atalho L2+R2+SELECT com a tela apagada: volta para 480p, e o próximo boot começa em 480p
- [ ] 4.4 Teste comparativo D6: rodar o SMS 3.0 em 720p no mesmo console e adaptador por ~5 minutos e anotar se apaga
- [ ] 4.5 Com 4.2 e 4.4, registrar a causa provável no design e abrir a change de correção do 720p

## 5. Modo confirmado (1.0.87)

- [x] 5.1 Chave `video_ok` no `launcher.ini`, e o boot abre direto no modo confirmado. Prova: testes 17 e 20
- [x] 5.2 Lista de vídeo: setas só escolhem, [X] aplica, START confirma, [O] ou 30 s sem resposta voltam ao confirmado. Prova: testes 18, 19 e 21
- [x] 5.3 Modo HD pendente da 1.0.86 volta para Auto. Prova: teste 22
- [ ] 5.4 No console: em Configurações > Resolução de Vídeo, aplicar 720p com [X], confirmar com START e reiniciar 2 vezes. Aprovado se abrir em 720p nas 2
