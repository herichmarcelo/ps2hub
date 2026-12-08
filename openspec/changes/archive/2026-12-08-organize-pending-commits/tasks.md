# Tasks

## 1. Preparação e ponto de volta

- [x] 1.1 Confirmar que `HEAD` é `7ba182f`, que não há nada em stage (`git diff --cached --quiet`) e que `git status --short` lista os mesmos 50 arquivos modificados e os itens não rastreados do design. Se houver qualquer diferença, parar e avisar o usuário.
- [x] 1.2 Criar o backup (design D4) com `git update-ref refs/backup/pre-organize $(git stash create)` e salvar `git diff HEAD` no scratchpad. Verificar com `git rev-parse refs/backup/pre-organize` e conferir que o patch não está vazio.

## 2. Commits por assunto

Em cada tarefa, rodar `git add` só com os arquivos do grupo e verificar com `git diff --cached --stat` que a lista em stage é exatamente a do grupo (design D2) antes de `git commit`. A mensagem é em português, cita assuntos misturados no mesmo arquivo e termina com `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

- [x] 2.1 Commit 1 `build`: Makefile, os 5 IRX novos, irx_modules.h e font_data_sd.c. Verificar no `git show --stat HEAD` que são 8 arquivos.
- [x] 2.2 Commit 2 `feat(log)`: log.c e log.h. Verificar no `git show --stat HEAD` que são 2 arquivos.
- [x] 2.3 Commit 3 `feat(iop)`: irx_loader.c, filer.c, filemanager.c e vmc.c. Verificar no `git show --stat HEAD` que são 4 arquivos.
- [x] 2.4 Commit 4 `feat(jogos)`: os 11 arquivos de `src/games/`, mais `src/ui/games.c` e `src/net/smb_manager.c`. Verificar no `git show --stat HEAD` que são 13 arquivos.
- [x] 2.5 Commit 5 `feat(boot)`: boot.c, boot_stub_elf.c, boot_installer.c/.h e wizard.c. Verificar no `git show --stat HEAD` que são 5 arquivos.
- [x] 2.6 Commit 6 `feat(video)`: gfx.c/.h, splash.c, theme.c, app.c/.h, main.c, pad.c/.h, settings.c e ini.c/.h. Verificar no `git show --stat HEAD` que são 12 arquivos.
- [x] 2.7 Commit 7 `fix(ui)`: hub.c, store.c, downloads.c, text_editor.c, usb_pad_wizard.c, emulators.c e utilities.c. Verificar no `git show --stat HEAD` que são 7 arquivos.
- [x] 2.8 Commit 8 `feat(hms)`: hms_engine.c, hms_avi.c e ui/hms.c. Verificar no `git show --stat HEAD` que são 3 arquivos.
- [x] 2.9 Commit 9 `docs`: os 4 `RELATORIO-*.md`. Verificar no `git show --stat HEAD` que são 4 arquivos.
- [x] 2.10 Commit 10 `chore`: pasta `openspec/` inteira. Verificar com `git ls-files openspec` que `config.yaml` e esta change estão rastreados.
- [x] 2.11 Commit 11 `release: PS2 HUB v1.0.77 - ...`: VERSION e CHANGELOG.md. Verificar que `git show HEAD:VERSION` mostra `1.0.77` e que `git status --short` lista só `.agents/`, `tools/COVER/` e `tools/*.png`.

## 3. Compilação de cada commit

- [x] 3.1 Criar uma worktree temporária no scratchpad e copiar `ref_SMS3.0/` para dentro dela. Verificar que `make debug` no Docker compila o commit 11 (o estado final) sem erro.
- [x] 3.2 Compilar na worktree os commits 1 a 10, cada um com `git checkout <hash>` seguido de `make clean_objs` e `make debug`. Anotar quais falham e por quê.
- [x] 3.3 Corrigir cada commit que falhou movendo o arquivo responsável para um commit anterior ou juntando commits (design D3), refazendo a sequência a partir do último commit que compila. Verificar repetindo 3.2 até todos compilarem.
- [x] 3.4 Remover a worktree com `git worktree remove` e verificar com `git worktree list` que só sobra a pasta principal.

## 4. Conferência final

- [x] 4.1 Verificar que `git diff refs/backup/pre-organize HEAD -- . ':!openspec' ':!RELATORIO-*'` não mostra nada: o conteúdo final é idêntico ao de antes.
- [x] 4.2 Mostrar ao usuário `git log --oneline 7ba182f..HEAD`, com o assunto de cada commit, os arquivos deixados de fora e o aviso sobre `ref_*/` no `.gitignore`. Confirmar que nada foi enviado com `git status -sb` (sem `origin/main` atualizado).

## Workflow follow-up

- Perguntar ao usuário se quer pôr `.agents/` e `tools/COVER/` no `.gitignore`.
- Depois do teste da 1.0.77 no SCPH-90001: criar a tag `v1.0.77` e fazer push, só com aprovação.
- Corrigir o `.gitignore`/`ref_SMS3.0` para um clone limpo compilar, como change separada.
- Arquivar esta change com `openspec archive organize-pending-commits` ao terminar.
- Quando não for mais necessário, apagar o backup com `git update-ref -d refs/backup/pre-organize`, com a confirmação do usuário.
