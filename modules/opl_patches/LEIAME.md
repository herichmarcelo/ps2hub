# Mudanças do PS2 HUB nos programas do OPL

O pacote do PS2 HUB leva dois programas feitos a partir do OPL. Estes arquivos têm todas as mudanças, para quem quiser ver
ou compilar. Valem para a 2.1.4-teste (na 2.0.6, o `OPNPS2LD.ELF` não tinha o argumento
`gsm=`). Licença dos dois: AFL 3.0, a mesma dos originais.

| Programa | Projeto de origem | Versão de origem | Mudanças |
|---|---|---|---|
| `RIPTOPL.ELF` | https://github.com/higorhgon/Open-PS2-Loader | `4bc8ddf96556140a955e792ec9056d411aaaf3c6` | `RIPTOPL.patch` |
| `OPNPS2LD.ELF` | https://github.com/NathanNeurotic/RiptOPL | `bf43b04b5c30ed67f88faf475f826d6650081a4e` | `OPNPS2LD.patch` |

```sh
git clone https://github.com/higorhgon/Open-PS2-Loader riptopl && cd riptopl
git checkout 4bc8ddf96556140a955e792ec9056d411aaaf3c6
git apply ../RIPTOPL.patch
make RIPTOPL.ELF        # dentro da imagem ps2hub-builder, com o git instalado (apk add git)
```

Para o `OPNPS2LD.ELF`, troque o endereço, a versão e o patch, e use `make OPNPS2LD.ELF`.

O que cada um faz está em [`docs/motores_neutrino_opl.md`](../../docs/motores_neutrino_opl.md).
