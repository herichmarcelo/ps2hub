# Proposal

## Why

Achado no PC ao preparar um teste da 1.0.87. O usuário não relatou este defeito.

Fatos (`docs/sources.md`, "Copiar e gravar arquivos"):

- Na 1.0.86, Copiar do pendrive para o memory card criou um arquivo de 0 byte, sem aviso (teste 37).
- Mover usa a mesma cópia e depois apaga o original: o arquivo se perdeu (teste 37).
- O HUB abria os arquivos com os códigos do C, e a função usada espera outros. A leitura devolvia 0 byte, e o HUB aceitava
  a cópia incompleta como certa. O código era o mesmo desde a 1.0.42.

Sem prova: se no console o resultado é igual. Os módulos que leem o pendrive são os mesmos, porque vão dentro do
`launcher.elf`. Com o MMCE o código errado liga também "criar" e "zerar", e o que o cartão faz com isso não é conhecido.

## What Changes

- Copiar e Mover usam os códigos certos e conferem o tamanho da cópia. Mover só apaga o original depois disso.
- Antes de apagar uma pasta movida, o HUB confere também se todos os arquivos dela foram copiados.
- Se a cópia falhar ou não couber, o HUB apaga o pedaço gravado, mantém o original e diz o motivo na tela.
- Copiar ou mover um item para a própria pasta, ou para dentro dele mesmo, é recusado.
- Nome com mais de 32 letras não é gravado no memory card.
- Com MMCE, memory card e MX4SIO a cópia respeita a vez das outras tarefas no barramento.
- O vigia não acusa parada durante uma cópia demorada.
- Na lista, o nome comprido não cobre mais o tamanho do arquivo. O espaço livre só aparece quando foi medido (hoje, só no
  HD). Antes a tela dizia "0 B livres" em todos os outros aparelhos.

## Capabilities

### New Capabilities
- `file-copy`: o que Copiar e Mover garantem na tela Arquivos.

### Modified Capabilities

Nenhuma.

## Impact

- **Código:** `src/fs/filer_ops.c`, `src/fs/filer.c`, `src/fs/filer.h`, `src/ui/filemanager.c` e uma linha de
  `src/games/scan.c`, que usava o mesmo código errado para ler o tamanho de um jogo.
- **Fora desta mudança:** cancelar uma cópia no meio, mostrar o espaço livre antes de copiar, conferir o conteúdo byte a
  byte no console, renomear no MMCE, que o driver não faz, e salvar pelo Editor de Texto um arquivo do MMCE (ele abre com
  "zerar", o que já deu erro no MMCE; não testado). A lista de Arquivos corta o nome em 63 letras, e um arquivo com nome
  maior não é copiado: aparece o aviso, e o original fica (visto no PCSX2 com um nome de 78 letras).
