# Tasks

## 1. Casa do HUB

- [x] 1.1 `ini_boot_root()` pública em `src/util/ini.h`

## 2. Temas

- [x] 2.1 Lista de busca com a casa primeiro, o MMCE depois e a lista antiga no fim, sem repetir a mesma pasta
- [x] 2.2 Cada tema guarda a pasta onde foi achado; imagem e ícones vêm dela
- [x] 2.3 Trava do SIO2 em cada acesso; imagem lida em blocos, avisando o vigia
- [x] 2.4 Linhas de log: pasta, número de temas e tempo; e a linha de quando não acha nenhuma

## 3. Mesma falha em outros lugares

- [x] 3.1 `PADS`: casa primeiro, com a trava
- [x] 3.2 `juegos.ini`: lê e grava no arquivo que existe; sem nenhum, cria na casa

## 4. Teste no PC

Resultados em `docs/testes_1.0.88.md`, pelo número do teste.

- [x] 4.1 HUB numa pasta do pendrive (`mass0:/PS2HUB`), com `THEMES` só nela: a 1.0.87 não acha e a nova acha (teste 1)
- [x] 4.2 HUB na raiz, como hoje: os mesmos temas de antes, sem tema repetido (teste 2)
- [x] 4.3 Trocar de tema várias vezes com as capas carregando, sem travar (teste 7)
- [x] 4.4 Opção de jogo gravada e lida de novo na próxima abertura, nos dois casos (testes 4 e 5)

## 5. Teste de aprovação no console

- [ ] 5.1 Abrir o HUB do MMCE com `THEMES` na raiz do cartão. O log mostra `mmce0:/THEMES`, o número de temas e o
  tempo. Anotar os dois em `docs/sources.md`
- [ ] 5.2 Aplicar os 4 temas do pacote, um a um, e reiniciar: o último escolhido continua
