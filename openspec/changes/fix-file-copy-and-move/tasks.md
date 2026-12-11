# Tasks

## 1. Código

- [x] 1.1 Códigos de abertura certos em `src/fs/filer_ops.c` e `src/games/scan.c`. Prova: testes 37 e 38
- [x] 1.2 Conferência do tamanho e limpeza da cópia incompleta. Prova: teste 41
- [x] 1.3 Aviso na tela com a quantidade de itens que falharam. Prova: testes 41 e 42
- [x] 1.4 Recusa da própria pasta. Prova: teste 42
- [x] 1.5 Vigia avisado durante a cópia. Prova: teste 43
- [x] 1.6 Contagem dos arquivos antes de apagar uma pasta movida. Prova: teste 48
- [x] 1.7 Nome com mais de 32 letras recusado no memory card. Prova: teste 47
- [x] 1.8 Tamanho visível com nome comprido, e espaço livre só quando medido. Prova: teste 49

## 2. Teste no PC

- [x] 2.1 PCSX2: pendrive para memory card e o contrário, arquivo e pasta. Prova: testes 38 e 39
- [x] 2.2 PCSX2: entre dois pendrives. Prova: teste 40
- [x] 2.3 PCSX2: o caminho de gravação do MMCE, imitado num pendrive. Prova: teste 46

## 3. Versão

- [x] 3.1 `make release` da 1.0.87 com esta correção. Prova: teste 51

## 4. Teste de aprovação no console (1.0.87)

- [ ] 4.1 Copiar um arquivo do pendrive para o memory card e conferir o tamanho na tela. Aprovado se for o mesmo
- [ ] 4.2 Copiar um arquivo sem importância entre o MMCE e o pendrive, nos dois sentidos, e depois entre o MX4SIO e o
      pendrive. Anotar o tamanho de cada lado e os segundos
- [ ] 4.3 Copiar de novo o mesmo arquivo para o MMCE, por cima do que já está lá. Aprovado se não aparecer aviso de falha
