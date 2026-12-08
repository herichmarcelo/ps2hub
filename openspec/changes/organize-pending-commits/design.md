# Design

## Context

O motivo está em `proposal.md`. Fatos que definem a forma de fazer:

- Branch `main`, último commit `7ba182f` (o código corresponde à v1.0.43). Tudo da 1.0.44 até a 1.0.77 está só na pasta de trabalho.
- Vários arquivos misturam assuntos diferentes no mesmo diff. O `settings.c` (+794 linhas) junta modos de vídeo, Ajustar Tela e fontes SD. O `gfx.c` junta área de visualização, DISPLAY DX/DY e OSD. O `main.c` junta vídeo, log e boot por MMCE.
- `git add -p` é interativo e não funciona neste ambiente. Separar trechos de um arquivo exigiria montar patches à mão com `git apply --cached`, o que é frágil.
- O `Makefile` compila `ref_SMS3.0/src/*.o`, mas `ref_*/` está no `.gitignore`. Um checkout do Git sozinho não compila.
- Compilação: `docker run ... ps2hub-builder make debug`. O `make release` recusa sobrescrever `Release/<VERSION>`.
- `core.autocrlf=true`: arquivos gravados com LF viram CRLF no commit. Isso já está considerado e não gera diff extra (o diff com `--ignore-cr-at-eol` tem o mesmo tamanho).

## Goals / Non-Goals

**Goals:**
- Commits por assunto, em ordem de dependência, cada um compilando com `make debug`.
- O último commit deixa os arquivos rastreados exatamente iguais aos de hoje.
- Ter como desfazer tudo se algo der errado.

**Non-Goals:**
- Recriar as versões 1.0.44 a 1.0.76 uma a uma.
- Separar trechos de um mesmo arquivo em commits diferentes.
- Corrigir o problema do `ref_*/` no `.gitignore`, mudar código ou fazer push ou tag sem pedir.

## Decisions

### D1. Agrupar por arquivo inteiro, não por trecho
Cada arquivo entra inteiro em um único commit: o do assunto que domina seu diff. As mudanças menores de outro assunto naquele arquivo vão citadas na mensagem do commit.
*Alternativa descartada:* separar por trecho com `git apply --cached`. Daria commits "perfeitos", mas o risco de errar um patch à mão em 15 mil linhas não compensa para um projeto de um desenvolvedor só.

### D2. Grupos e ordem (do que é base para o que depende)

| # | Commit (mensagem resumida) | Arquivos |
|---|---|---|
| 1 | `build: embute IRX sio2man/mcman/mcserv/padman/mmceman e fonte SD` | `Makefile`, `src/irx/{sio2man,mcman,mcserv,padman,mmceman}_irx.c`, `src/irx/irx_modules.h`, `src/gfx/font_data_sd.c` |
| 2 | `feat(log): grava launcher.log no pendrive e guarda launcher_prev.log` | `src/util/log.c`, `src/util/log.h` |
| 3 | `feat(iop): reset do IOP com fallback rom0, MX4SIO por driver e MMCE` | `src/irx/irx_loader.c`, `src/fs/filer.c`, `src/ui/filemanager.c`, `src/fs/vmc.c` |
| 4 | `feat(jogos): dispositivo MMCE, Neutrino -bsd=mmce, capas e icones de save` | `src/games/*` (game.h, scan.c, neutrino.c, popstarter.c, emu_manager.c, opl_smb.c, ember.c, covers_mgr.c/.h, save_icon.c/.h), `src/ui/games.c`, `src/net/smb_manager.c` |
| 5 | `feat(boot): BOOT.ELF com MX4SIO/MMCE e instalador no assistente` | `src/boot/boot.c`, `src/boot_stub_elf.c`, `src/fs/boot_installer.c/.h`, `src/ui/wizard.c` |
| 6 | `feat(video): area de visualizacao, modos HD, Ajustar Tela e confirmacao` | `src/gfx/gfx.c/.h`, `src/gfx/splash.c`, `src/gfx/theme.c`, `src/app.c/.h`, `src/main.c`, `src/input/pad.c/.h`, `src/ui/settings.c`, `src/util/ini.c/.h` |
| 7 | `fix(ui): telas usam gfx_w()/gfx_h() em vez de 1280x720 fixo` | `src/ui/{hub,store,downloads,text_editor,usb_pad_wizard,emulators,utilities}.c` |
| 8 | `feat(hms): OGG e playlists M3U no HMS Player` | `src/media/hms_engine.c`, `src/media/hms_avi.c`, `src/ui/hms.c` |
| 9 | `docs: relatorios de video, fontes e legibilidade` | `RELATORIO-*.md` (4 arquivos) |
| 10 | `chore: adiciona OpenSpec ao projeto` | `openspec/` |
| 11 | `release: PS2 HUB v1.0.77 - video HD ajustavel, MX4SIO/MMCE e log no console` | `VERSION`, `CHANGELOG.md` |

As mensagens seguem o padrão do histórico (`release:`, `docs:`, `feat:`), são em português e terminam com a linha `Co-Authored-By` exigida.

**Resultado da aplicação (D3):** na ordem acima, os commits 1 a 7 não compilavam. Havia dois motivos: `gfx_w()`/`gfx_h()`, criadas no commit de vídeo, já eram usadas pelos arquivos de IOP, jogos, HMS e UI, e o `Makefile` tira a libvorbis da qual o HMS antigo depende. Os grupos 1 (build), 3 (IOP), 6 (vídeo) e 8 (HMS) viraram um único commit. A ordem final, com todas as etapas compilando com `make debug`, ficou assim: log → build+vídeo+IOP+HMS → jogos → boot → UI → docs → OpenSpec → release.

### D3. Verificar a compilação de cada commit numa worktree separada
Depois de criar os commits, cada um é compilado numa `git worktree` temporária, fora da pasta do projeto, com `make debug` no Docker. Antes, a pasta `ref_SMS3.0/` (ignorada pelo Git) é copiada para essa worktree. Se um commit não compilar porque depende de um arquivo de um commit seguinte (por exemplo, o `main.c` chamando uma função nova), o arquivo vai para o commit anterior ou os dois commits são juntados. Ajuste manual de patch não entra.
*Por que depois e não durante:* a pasta de trabalho continua intacta, e refazer commits locais ainda não enviados é barato (`git reset --soft`).

### D4. Ponto de volta antes de começar
Antes do primeiro commit:
- grava o estado atual com `git stash create`;
- guarda o resultado em `refs/backup/pre-organize` com `git update-ref`;
- salva `git diff HEAD` como patch no scratchpad.

Nada é apagado, então os arquivos não rastreados ficam onde estão.

### D5. Arquivos deixados de fora, decisão do usuário
- `tools/COVER/` e `tools/*.png`: capas de jogos usadas em teste. Ficam fora por padrão, porque são arte com direitos autorais e não fazem parte da compilação.
- `.agents/`: cópia de uma skill de terceiros (`ps2-recomp-Agent-SKILL`). Fica fora.
- Se o usuário quiser, esses caminhos podem ir para o `.gitignore` num commit `chore` separado. Isso não acontece sem pedir.

## Risks / Trade-offs

- [Commits por arquivo inteiro misturam um pouco de assunto] → A mensagem de cada commit cita o que entrou junto, por exemplo "settings.c também inclui a seleção de fonte SD".
- [Um commit intermediário não compila] → D3 junta ou reordena até todos compilarem. Se juntar muitos, fica um commit grande. Aceitável.
- [O clone limpo não compila por causa de `ref_*/`] → Risco anterior a esta mudança. A verificação contorna com a cópia, e o relatório final avisa o usuário.
- [Os commits vão para `main` direto] → É o fluxo que o projeto já usa (desenvolvedor único, commits diretos em `main`). Nada é enviado. Se algo sair errado, `git reset --soft 7ba182f` volta ao estado atual sem perder arquivos.
- [Comportamento no console real ainda não testado na 1.0.77] → O commit de release apenas registra o estado. A tag `v1.0.77` só é criada depois do teste no SCPH-90001, se o usuário quiser.

## Migration Plan

1. Fazer o backup (D4).
2. Criar os commits 1 a 11 com `git add <arquivos>` e `git commit`.
3. Compilar cada commit (D3) e ajustar o agrupamento se for preciso.
4. Conferir que `git diff refs/backup/pre-organize HEAD -- <rastreados>` está vazio e que `git status` mostra só os itens de D5.
5. **Para desfazer:** rodar `git reset --soft 7ba182f`. As mudanças voltam a ficar sem commit, como estão hoje.

## Open Questions

- Criar a tag `v1.0.77` e fazer push só depois do teste no console. Isso não muda os commits.
