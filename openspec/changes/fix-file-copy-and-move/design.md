# Design

## Context

As provas estão em `docs/sources.md`, "Copiar e gravar arquivos", e em `docs/testes_1.0.87.md`, testes 37 a 44 e 46 a 48.

## Goals / Non-Goals

**Goals:**
- Nunca apagar um original sem uma cópia inteira no destino.
- Dizer na tela quando um item não foi copiado.

**Non-Goals:**
- Comparar o conteúdo no console. Só o tamanho é conferido.

## Decisions

### 1. Conferir o tamanho no destino depois de fechar
- **Escolha:** abrir o arquivo copiado e ler o tamanho. Vale a cópia em que os bytes lidos, o tamanho da origem e o do
  destino são iguais.
- **Por quê:** o MMCE já disse que gravou o que não gravou (`src/fs/boot_installer.c`, comentário de
  `write_file_chunked`). O driver dele informa o tamanho pelas duas formas que a cópia usa.
- **Alternativa descartada: reler tudo.** Dobraria o tempo. Um arquivo de 5 MB levou 13 s no PCSX2 (teste 43 com o log no
  pendrive: 15 s).

### 2. Pedidos menores no barramento dos slots
- **Escolha:** trechos de 64 KB com memory card, MMCE ou MX4SIO, e 256 KB nos outros. Para gravar no MMCE, pedidos de
  2 KB, como o resto do HUB já faz.
- **Por quê:** a trava do barramento fica presa durante cada trecho, e as capas esperam. O tamanho de 64 KB foi escolhido,
  não medido no console.

### 3. No MMCE, apagar o arquivo antigo e criar outro
- **Fato:** no console, abrir com "zerar" um arquivo que já existia no MMCE deu erro 1 (log da 1.0.78, em
  `openspec/changes/fix-mmce-writes-and-games-freeze/design.md`, "Resultado do teste 1").
- **Escolha:** a mesma de `src/fs/boot_installer.c`: apagar antes e abrir só com "criar".

### 4. Contar os arquivos antes de apagar uma pasta
- **Escolha:** depois da cópia, contar os arquivos da pasta de origem. Só apaga se a conta bater com os copiados.
- **Por quê:** se a leitura da pasta parar no meio, a cópia termina sem erro e apagar levaria também o que ficou de fora
  (teste 48, com a parada imitada).
- **Alternativa descartada: mover arquivo por arquivo.** Uma falha no meio deixaria metade da pasta em cada lugar. Assim
  a origem fica sempre inteira.

### 5. Recusar nomes com mais de 32 letras no memory card
- **Por quê:** o cartão corta o nome, cria arquivos com nomes repetidos, e o HUB depois não os acha (teste 47).
- **Alternativa descartada: encurtar o nome.** O emulador ou o jogo que criou o save não o acharia com outro nome.

### 6. Recusar a própria pasta
- **Por quê:** abrir o destino zera o arquivo. Se ele é a própria origem, não sobra nada para ler.

### 7. Avisar o vigia a cada trecho
- **Por quê:** a cópia roda dentro de um quadro só, e o vigia acusa parada depois de 3 s sem quadro novo.

## Risks / Trade-offs

- **[MMCE e MX4SIO não foram testados]** O PCSX2 não emula nenhum dos dois. → Teste 4.2 no console, começando por um
  arquivo sem importância.
- **[Falta de espaço só aparece no fim]** O HUB grava até encher, e só então desiste. → O original fica.
