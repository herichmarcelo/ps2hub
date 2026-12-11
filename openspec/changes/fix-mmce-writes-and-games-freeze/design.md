# Design

## Context

O motivo está em `proposal.md`. O que foi observado no código e no cartão SD do MMCE (`E:`):

- **`E:\BOOT\BOOT.ELF`:**
  - tem **4096 bytes**, e os primeiros 4096 bytes batem com `Release/1.0.77/BOOT/BOOT.ELF` (405.524 bytes);
  - `boot_installer.c` grava tudo com um único `fwrite(boot_stub_elf, 1, size, f)`, não confere o retorno do `fclose` e não relê o arquivo;
  - como o assistente mostrou sucesso, o `fwrite` devolveu o tamanho completo, então quem perdeu os dados foi o driver (`mmceman`/SD2PSX) e não o programa;
  - arquivos pequenos, como o `launcher.ini` de 1.438 bytes, foram gravados corretamente.
- **Log:**
  - `main.c` tenta `mass0:/` e depois a pasta de boot (`mmce0:/`);
  - o `log.c` mantém o `FILE*` aberto durante toda a sessão e só faz `fflush`;
  - não existe `launcher.log` em `E:`. Isso é consistente com um driver que só grava a entrada do arquivo e os dados no SD ao fechar: com o travamento, o `fclose` nunca acontece.
- **Entrada em "Meus Jogos" (`app.c`):**
  - inicia a rede, o downloader de capas (thread) e o SMB (thread);
  - a lista de jogos é varrida na própria tela, e a 1.0.77 já lista os jogos de `mmce0:` (DEV_MMCE);
  - ao selecionar um jogo, `save_icon_request()` faz a thread de ícones abrir `mc0:/` e `mc1:/` com o `mcman`;
  - `save_icon.c` só pula `mc1:` quando o MX4SIO está ativo, nada é pulado para o MMCE;
  - o MMCE (SD2PSX) fica no slot 1, a mesma porta de `mc0:`;
  - o `iop_mod_lock()` protege só a carga de módulos, não o acesso aos dispositivos.
- **Ambiente:** o PCSX2 não emula o MMCE, então o teste só pode ser feito no SCPH-90001.

## Goals / Non-Goals

**Goals:**
- O BOOT.ELF no MMCE fica completo, ou o instalador mostra um erro, nunca um falso sucesso.
- O log aparece no SD mesmo com travamento.
- Corrigir os acessos ao SIO2 com mais chance de causar o travamento e, se ainda travar, ter log e modo L1 para achar o ponto exato.

**Non-Goals:**
- Corrigir o `mmceman`/firmware do SD2PSX.
- Revisar toda gravação grande do programa no MMCE (downloads da loja, VMC). Fica registrado como risco.

## Decisions

### D1. Gravar o BOOT.ELF em blocos de 2 KB com `open`/`write`/`close` e verificar relendo
- Grava com `open(O_WRONLY|O_CREAT|O_TRUNC)`, em laço de `write` de **2048 bytes**, conferindo o retorno de cada bloco e o retorno do `close`.
- Depois relê com `open`/`read` em blocos e compara byte a byte com `boot_stub_elf`.
- Por que 2 KB: fica abaixo do limite de 4 KB observado e é múltiplo do tamanho do setor. Se 2 KB ainda falhar no teste, o tamanho do bloco é uma constante fácil de reduzir.
- *Alternativa descartada:* continuar com `fwrite` e só verificar no fim. Detectaria o erro, mas não corrigiria a gravação.

### D2. Gravar num arquivo temporário e trocar só depois de verificar
- Grava `BOOT/BOOT.TMP`, verifica, apaga o `BOOT.ELF` antigo e renomeia o `.TMP` para `BOOT.ELF`.
- Se o `rename` falhar no dispositivo (o `mmceman` pode não ter rename), grava direto em `BOOT.ELF` usando D1 e verifica.
- Se qualquer verificação falhar, apaga o arquivo incompleto (spec: "Nunca deixar BOOT.ELF quebrado").
- Assim um BOOT.ELF bom que já existia não é destruído por uma gravação que falha.
- O resultado (tamanho gravado, tamanho relido, se usou rename) vai para o log.

### D3. Log em "abre, acrescenta, fecha" a cada linha
- O `log.c` guarda só o caminho do arquivo, não o `FILE*`.
- Cada linha é gravada com `open(O_WRONLY|O_APPEND|O_CREAT)` + `write` + `close`.
- Como a linha tem no máximo 256 bytes, cada `write` fica bem abaixo de 4 KB.
- A troca para `launcher_prev.log` continua: `remove` + `rename`. Se o `rename` falhar, copia o conteúdo em blocos.
- Um semáforo protege a escrita no arquivo, porque as threads de capas, ícones e SMB também registram.
- Só as linhas I/W/E vão para o arquivo (todas as atuais são desses níveis).
- *Alternativa descartada:* `fflush` + `fsync`. O `fsync` não é garantido no `fileXio`/`mmceman`, e o problema observado é justamente o arquivo não existir sem o `close`.

### D4. Trava de acesso ao SIO2 (`sio2_lock`/`sio2_unlock`)
- Um semáforo novo em `irx_loader.c`, separado do `iop_mod_lock`.
- Envolve:
  - cada `opendir`/`readdir` e cada leitura da varredura de jogos em `mmce*:` e no MX4SIO (`mass*` do MX4SIO);
  - os acessos da thread de ícones a `mc*:` e `mmce*:`;
  - os acessos da thread de capas quando a raiz é `mmce*:`.
- A varredura trava e solta **por diretório**, não pela varredura inteira, para não deixar as threads paradas por muito tempo.
- *Alternativa descartada:* desligar as threads quando o MMCE estiver ativo. Resolveria, mas tiraria ícones e capas de quem usa o MMCE.

### D5. Pular `mcN:` no slot do MMCE
- Em `save_icon.c`, se `mmce_is_loaded()` e o boot foi por `mmce0:`, pula `mc0:`; se foi por `mmce1:`, pula `mc1:`. É o mesmo padrão já usado para o MX4SIO.
- Se o `mmceman` estiver ativo mas não der para saber o slot, pula os dois, por segurança.

### D6. Etapas com início e fim no log, e modo L1
- **Log de etapas:** cada etapa em `app.c` (rede, capas, SMB) e em `games.c` (varredura, primeira capa, primeira busca de ícone) registra `Jogos: <etapa> inicio` e `Jogos: <etapa> fim (<ms> ms)`.
- **Modo L1:**
  - ao entrar em SCREEN_GAMES, lê o estado do L1 pelo `pad`;
  - se estiver pressionado, liga uma flag de sessão `g_games_diag` e registra `Jogos: modo diagnostico (L1)`;
  - com a flag ligada, a entrada não inicia rede, capas nem SMB, e `save_icon_request()` não faz nada;
  - a flag se desliga ao sair da tela.

## Risks / Trade-offs

- [O travamento vem de outro lugar (rede no SCPH-90001, SMB)] → O log por etapas (D3 + D6) e o modo L1 mostram isso no próximo teste. O plano tem uma tarefa de ler o log e decidir o próximo passo.
- [Abrir e fechar o arquivo a cada linha deixa o MMCE lento] → São poucas dezenas de linhas por sessão. Se o boot ficar perceptivelmente lento, dá para juntar linhas num buffer pequeno e gravar a cada N linhas, perdendo no máximo N linhas num travamento.
- [Sem `rename` no `mmceman`] → D2 já tem a alternativa de gravar direto e verificar.
- [`sio2_lock` causa deadlock se uma função travada chamar outra travada] → A trava não é reentrante. Só funções folha (abrir, ler, fechar diretório ou arquivo) usam a trava, nunca funções que chamam outras.
- [Gravação de mais de 4 KB falha em outros pontos (downloads, VMC)] → Fica fora do escopo. A proposta registra o risco para uma change futura.

## Migration Plan

1. Implementar e compilar com `make release` (VERSION 1.0.78).
2. O usuário copia a versão para o MMCE, grava o BOOT.ELF pelo assistente e confere no PC que `E:\BOOT\BOOT.ELF` tem o tamanho correto.
3. O usuário entra em "Meus Jogos" normalmente. Se travar, reinicia e manda `launcher_prev.log`. Depois testa com L1.
4. **Para desfazer:** basta voltar à 1.0.77. Não há mudança de formato no `launcher.ini`.

## Open Questions

- O limite exato do `mmceman` (4 KB por gravação ou por arquivo aberto) será confirmado pelo log do instalador. Isso pode mudar o tamanho do bloco, mas não a forma de fazer.

## Resultado do teste 1 (1.0.78 no SCPH-90001 + MMCE, com pendrive)

- **Log:** funcionou e foi gravado em `mass0:/launcher.log`.
- **Meus Jogos:** a entrada não trava mais. A varredura, a rede, as capas e a lista funcionaram, e o usuário navegou por cerca de 25 jogos. O travamento veio depois: o log termina em `Jogos: icone SLUS_562.16 inicio`, sem o `fim`. As duas buscas de ícone anteriores terminaram normalmente.
- **BOOT.ELF:**
  - o `open` do `BOOT.TMP` funcionou, mas o primeiro `write` falhou: `gravado=0` e `close` com errno=1;
  - o `open` do `BOOT.ELF` já existente, com `O_TRUNC`, falhou com errno=1;
  - na 1.0.77 o `fwrite` gravou exatamente 4096 bytes, que é o buffer interno alinhado da newlib.

### D7. Buffer alinhado para gravar (substitui o bloco de 2 KB do D1)
- Hipótese: o `mmceman` não aceita gravar dados que estão num endereço da memória do EE sem alinhamento. O `boot_stub_elf` é um array do programa, sem alinhamento garantido.
- Isso explica as duas falhas: os primeiros 4 KB da 1.0.77 passaram pelo buffer alinhado da newlib e o resto falhou; na 1.0.78 o primeiro bloco já veio direto do array e falhou.
- Cada bloco agora é copiado para um buffer estático de 2 KB alinhado em 64 bytes antes do `write`. O log do arquivo segue o mesmo padrão.
- O arquivo existente é apagado antes e o `open` é feito sem `O_TRUNC`, que deu errno=1 no MMCE.
- O log registra o retorno e o errno do primeiro `write` que falhar.

### D8. Busca de ícones de save sem congelar a tela
- A thread de ícones rodava com prioridade 48 (0x30), maior que a da tela principal. Se ela fica presa ou ocupando a CPU, a tela congela. A prioridade passa para 0x50, abaixo da tela e das capas (0x48).
- Com o `mmceman` ativo, não lê nenhum Memory Card (`mc0:` e `mc1:`). O `mcman` e o `mmceman` no mesmo SIO2 são o suspeito principal.
- O log registra cada passo da busca local (cada VMC tentado e o resultado, cada Memory Card aberto), para localizar o ponto exato se ainda travar.
