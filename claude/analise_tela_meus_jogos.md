# Análise e Solução: Tela "Meus Jogos" e Controles L1/R1

**Módulo:** `src/ui/games.c` & `src/games/scan.c`  
**Referência Comparada:** `ref_nuld/launcher.c`  

---

## 1. Por que L1 e R1 não mudavam nada?

No NULD original (`ref_nuld/launcher.c`, linhas 2602-2616), o tratamento das teclas L1 e R1 é feito incondicionalmente no loop de eventos:
```c
int fstep = (pressed & PAD_R1 ? 1 : 0) - (pressed & PAD_L1 ? 1 : 0);
if (fstep) {
    int fl = filter;
    do fl = (fl + fstep + F_N) % F_N; while (fl != F_ALL && !filter_has(fl));
    filter = fl;
    refilter();
    ...
}
```

No entanto, em `src/ui/games.c`, havia uma condição que retornava imediatamente se a quantidade de jogos no filtro selecionado fosse 0:
```c
int total = games_get_count(active_filter());
if (total == 0) {
    if (pad_pressed(PAD_CIRCLE)) app_goto(SCREEN_HOME);
    if (pad_pressed(PAD_TRIANGLE)) games_scan_all();
    return; /* Ignorava completamente L1 e R1 */
}
```
Como não havia jogos detectados na inicialização, a função entrava nesse `return`, impedindo que os botões L1 e R1 chegassem a ser lidos.

### Correção Efetuada:
O tratamento de L1 e R1 foi antecipado para antes da checagem de lista vazia. Agora, mesmo com 0 jogos na tela ou em um filtro específico, o usuário pode livremente alternar entre `ALL`, `PS2`, `PS1` e `APPS`.

---

## 2. Por que os 2 jogos ISO na pasta DVD não foram encontrados?

1. **Prioridade de Detecção:** O código anterior tentava classificar primeiro se um arquivo era diretório ou não. No HostFS do PCSX2, a chamada `stat()` pode falhar para nomes de arquivos longos ou com múltiplos pontos (ex: `Battle Stadium D.O.N (Gravável DVD) (BR) (T1.0) (www.romsportugues.com).iso`).
2. **Caminho HostFS:** O PCSX2 pode mapear o HostFS na raiz do projeto ou na pasta `compilado/`.
3. **Ajuste:** O scanner em `src/games/scan.c` agora:
   - Verifica primeiro a terminação `.iso`, `.zso` e `.vcd`, tratando diretamente como jogo sem depender de `stat()`.
   - Lê dinamicamente o `g_boot_path` e adiciona as pastas relativas ao executável (`%s/DVD`, `%s/CD`, `%s/POPS`).
   - Adiciona alvos com barras adicionais suportadas pelo PCSX2.
