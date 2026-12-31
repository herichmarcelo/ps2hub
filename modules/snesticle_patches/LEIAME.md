# Mudança do PS2 HUB no SNESticle

O pacote leva o SNESticle Revive com uma mudança: abrir direto o jogo pedido pelo HUB. O arquivo `SNESTICLE.patch` tem o
código completo dela. Licença: **GPL-3.0**, a mesma do original.

| | |
|---|---|
| Programa no pacote | `SYS-LOAD/snesticle/SNESticleRevive v1.1.1.elf` (5.367.376 bytes) |
| SHA-1 | `60033e3a11e61d73c03f6cacf32a77450905e93f` |
| Projeto de origem | https://github.com/ReyFxck/SNESticleRevive |
| Versão de origem | `4277e609e94076b6910033162d26974b68a5091b` |

```sh
git clone https://github.com/ReyFxck/SNESticleRevive && cd SNESticleRevive
git checkout 4277e609e94076b6910033162d26974b68a5091b
git apply ../SNESTICLE.patch
```

Compile com o `Makefile` do próprio projeto. Como funciona: [`docs/ENGENHARIA_PS2_HUB.md`](../../docs/ENGENHARIA_PS2_HUB.md),
seção 5.7.
