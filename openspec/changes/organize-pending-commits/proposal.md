# Proposal

## Why

O último commit é a **v1.0.43** (`36f169b`), mas o código na pasta já está na **v1.0.77**. São 50 arquivos alterados (+14.831 / −5.021 linhas) e 20 arquivos novos, todos sem commit. Com tudo misturado:

- se a 1.0.77 quebrar algo no console real (SCPH-90001), não há como voltar só a parte com problema;
- um único commit gigante não deixa ver o que mudou em vídeo, dispositivos ou jogos;
- qualquer erro no disco ou um `git checkout` acidental perde 34 versões de trabalho.

O momento é agora, antes de investigar o travamento em "Meus Jogos", que vai gerar ainda mais mudanças em cima destas.

## What Changes

- Separar o trabalho pendente em **commits por assunto** (vídeo, IOP/dispositivos, jogos, UI etc.), em vez de um commit por versão. As versões intermediárias (1.0.44 a 1.0.76) nunca foram salvas separadamente, então não dá para recriá-las com fidelidade.
- Incluir os arquivos novos necessários para compilar: os IRX embutidos (`sio2man`, `mcman`, `mcserv`, `padman`, `mmceman`) e `font_data_sd.c`, que o `Makefile` já referencia.
- Decidir o destino dos arquivos que não são código: relatórios `RELATORIO-*.md`, imagens de teste em `tools/`, `.agents/` e `openspec/`.
- Terminar com um commit de release `v1.0.77` (VERSION + CHANGELOG) seguindo o padrão do projeto (`release: PS2 HUB v1.0.xx - ...`).
- **Não** alterar o código. O estado final dos arquivos deve ser idêntico ao atual.
- **Não** fazer push nem criar tag sem aprovação do usuário.

## Capabilities

### New Capabilities
<!-- Nenhuma: só organiza o histórico do Git, sem mudar o comportamento do PS2 HUB. -->

### Modified Capabilities
<!-- Nenhuma. A change usa `skip_specs: true`. -->

## Impact

- **Git:** cerca de 8 a 10 commits novos em `main` (ou em um branch, conforme o design). Nenhum arquivo do programa muda de conteúdo.
- **Fins de linha:** o repositório usa `core.autocrlf=true` e muitos arquivos foram gravados com LF. O Git converte isso no commit, então o diff deve conter só mudanças reais.
- **`src/boot_stub_elf.c`** (~15 mil linhas) é gerado pelo `Makefile` a partir do `boot.elf`. Ele é rastreado, então entra junto com as mudanças do `boot.c`.
- **Risco conhecido, fora deste escopo:** o `.gitignore` ignora `ref_*/`, mas o `Makefile` compila `ref_SMS3.0/src/*.o`, inclusive o novo `SMS_OGG.o`. Um clone limpo não compila. Este plano só registra o problema, sem corrigir.
