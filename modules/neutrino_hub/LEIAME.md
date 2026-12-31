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

- SMB: assina os pedidos, como o Windows 11 24H2 exige. `smb2auth.c` e `smb2auth.h` vêm do RiptOPL
  (`modules/iopcore/cdvdman`, AFL-3.0). Oferece SMB 2.1 e, se o servidor recusar, 3.0. Aceita `port=`. Um login recusado
  não é repetido, porque o Windows bloqueia a conta depois de algumas tentativas.

## SMB no Neutrino atual

`montar_rede.sh` leva o SMB para o Neutrino atual (`7be8de2`), que já abre jogos no console. Ele cria arquivos novos em
`SYS-LOAD/neutrino` e não troca nenhum dos que existem:

- `neutrino-smb.elf`: o mesmo carregador, com a mudança `211e032` do Neutrino, que aceita `-dvd=smb:`;
- `modules/smb_ioman.irx`, `smb_fhi.irx`, `smap_smb.irx` e `ministack_smb.irx`: os da montagem do Neutrino novo.

O HUB grava `config/bsd-smb.toml` ao abrir o jogo, com o endereço, o usuário e a senha da rede. O teste usa
`tools/smb_teste/servidor.py`, que exige senha e assinatura.

## Como montar

Na raiz do repositório, com o Docker aberto:

```
bash modules/neutrino_hub/montar.sh
```

## O que foi conferido

No PCSX2, com um jogo no pendrive e memory card virtual, o jogo abriu e os seis botões voltaram ao HUB. O reinício levou
2,2 s; no Neutrino atual, no mesmo teste, 84 ms. O pedido normal de reinício não termina no motor novo, e a volta usa o
caminho forçado. A causa não foi achada: acontece também sem as mudanças do HUB.

No console, o usuário informou em 2026-12-30 que o motor novo não abre os jogos. A causa não foi investigada.

Com SMB, no PCSX2, os dois motores abriram o jogo com assinatura exigida (SMB 2.1; o novo também em 3.0). A volta pelos
seis botões, pelo Neutrino atual, levou 84 ms. No Top Gun - Combat Zones os botões não responderam.
