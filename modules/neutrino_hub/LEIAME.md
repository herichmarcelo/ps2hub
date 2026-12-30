# Neutrino novo (teste)

O Neutrino do NULD 1.6 com a volta ao HUB pelos seis botões. Fica em `SYS-LOAD/neutrino16`, separado do atual
(`SYS-LOAD/neutrino`). Os arquivos de um não servem no outro.

## Origem e licença

- Código: [danielnuld/nuld-neutrino](https://github.com/danielnuld/nuld-neutrino), commit `7ab7cf8`, que parte do
  [Neutrino de rickgaiser](https://github.com/rickgaiser/neutrino).
- Licença: AFL-3.0. O texto vai no pacote, em `SYS-LOAD/neutrino16/LICENSE`.
- Submódulos usados na compilação: mmceman, usmb2 e unfs4, cada um com a sua licença.

## O que o PS2 HUB muda

`aplicar.py` faz as mudanças sobre o código original:

- `hub_exit.c` e `hub_exit.h`: a volta ao HUB (`-igrexit=mc0:/BOOT/BOOT.ELF`) e o relatório que o HUB lê ao abrir.
- Espera máxima pelo processador de entrada e saída (IOP): de 5 s + 4 s para 2 s + 0,2 s.

## Como montar

Na raiz do repositório, com o Docker aberto:

```
bash modules/neutrino_hub/montar.sh
```

## O que foi conferido

No PCSX2, com um jogo no pendrive e memory card virtual, o jogo abriu e os seis botões voltaram ao HUB. O reinício levou
2,2 s; no Neutrino atual, no mesmo teste, 84 ms. O pedido normal de reinício não termina no motor novo, e a volta usa o
caminho forçado. A causa não foi achada: acontece também sem as mudanças do HUB.

Falta testar no console.
