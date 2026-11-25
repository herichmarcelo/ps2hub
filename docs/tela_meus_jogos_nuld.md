# Documentação da Tela "Meus Jogos" (NULD Cover Flow)

**Projeto:** PS2 NEXUS OS (PS2_HUB)  
**Módulo:** `src/ui/games.c` (Interface do Usuário) & `src/games/scan.c` (Scanner de Mídias)  
**Referência Arquitetural:** `ref_nuld/launcher.c`  
**Data:** 18 de Novembro de 2026  

---

## 1. Visão Geral da Tela

A tela **Meus Jogos** é uma implementação nativa de alto desempenho com o visual inspirado no **NULD / Orbit**, projetada para rodar em **720p HD nativo (1280x720)** via GS (`gsKit` / motor próprio em DMA direto) com rendering a 60 FPS.

A interface apresenta um **Carrossel 3D Cover Flow** centralizado com iluminação procedural, gradientes e bordas ativas, tags dinâmicas de metadados, e um rodapé com paginação e abas de filtros.

---

## 2. Diagnóstico dos Problemas Identificados

### Bug 1: Botões L1 e R1 Não Funcionavam (Menu Travado)
- **Causa Raiz:** No arquivo `src/ui/games.c`, a função `games_update()` realizava uma verificação prematura:
  ```c
  int total = games_get_count(active_filter());
  if (total == 0) {
      if (pad_pressed(PAD_CIRCLE)) app_goto(SCREEN_HOME);
      if (pad_pressed(PAD_TRIANGLE)) games_scan_all();
      return; /* <-- Bloqueava a execução aqui! */
  }
  ```
- **Consequência:** Sempre que a lista de jogos do filtro ativo estivesse vazia (como no boot inicial ou na mensagem *"Nenhum jogo encontrado"*), a função retornava imediatamente. Os comandos `PAD_L1` e `PAD_R1`, localizados mais abaixo, **nunca eram executados**.
- **Solução Implementada:** O tratamento de `PAD_L1` e `PAD_R1` foi movido para o topo do ciclo de atualização, tornando a alternância de filtros (`ALL`, `PS2`, `PS1`, `APPS`) **sempre ativa**, haja ou não jogos na tela.

---

### Bug 2: ISOs em `compilado/DVD` Não Apareciam no PCSX2
- **Causa Raiz 1 (Heurística de Pastas no HostFS):** No driver HostFS do PCSX2, `stat()` e `d_type` frequentemente retornam `DT_UNKNOWN` (0). O scanner verificava se o item era diretório antes de verificar a extensão `.iso`. Nomes longos ou complexos com múltiplos pontos ou subpastas (como `Save Tudo Liberado`) induziam o scanner a caminhos incorretos.
- **Causa Raiz 2 (Mapeamento de Caminho HostFS):** Dependendo de como o usuário abre o ELF no PCSX2, o diretório de trabalho do HostFS pode ser `c:\Projects\PS2_HUB\` ou `c:\Projects\PS2_HUB\compilado\`. Sem a resolução dinâmica do diretório base de execução (`g_boot_path`), caminhos como `host:compilado/DVD` podiam falhar.
- **Solução Implementada:** 
  1. A detecção de arquivos `.iso`, `.zso` e `.vcd` agora tem prioridade imediata sobre a checagem de diretórios.
  2. Foi adicionada resolução dinâmica de caminhos a partir de `g_boot_path` (`argv[0]`), garantindo a abertura automática de `%s/DVD`, `%s/CD` e `%s/POPS` na pasta exata onde o executável reside.
  3. Adicionadas variações completas de HostFS com barras finais (`host:DVD/`, `host:/DVD/`, `host:compilado/DVD/`).

---

## 3. Mapeamento Completo de Controles (DualShock 2)

| Botão | Ação na Tela "Meus Jogos" |
| :--- | :--- |
| **L1** | Retrocede o filtro de categoria (`APPS` $\leftarrow$ `PS1` $\leftarrow$ `PS2` $\leftarrow$ `ALL`). Sempre ativo. |
| **R1** | Avança o filtro de categoria (`ALL` $\rightarrow$ `PS2` $\rightarrow$ `PS1` $\rightarrow$ `APPS`). Sempre ativo. |
| **D-PAD Esquerda / Direita** | Navega pelas capas no carrossel de jogos. |
| **✕ (Cross)** | Inicia o jogo selecionado via **Neutrino** (se PS2) ou **POPStarter** (se PS1). |
| **○ (Circle)** | Volta ao Hub Principal do PS2 NEXUS OS (ou fecha o painel de opções). |
| **△ (Triangle)** | **Se houver jogo selecionado:** abre o painel de opções individuais (GSM, GC modes, FastBoot).<br>**Se a lista estiver vazia:** re-escaneia todos os dispositivos e pastas. |
| **START** | Atalho universal para retornar ao Hub inicial. |

---

## 4. Estrutura Visual e Componentes Gráficos

A renderização segue o padrão modular do NULD:

```
+-----------------------------------------------------------------------------+
| (Ø) Meus Jogos            [SLUS_200.62] [DVD] [HOST] [480p]                 |
|     Subtítulo / Status                                     [VMC Status]     |
|-----------------------------------------------------------------------------|
|                                                                             |
|            +---------+       +---------------+       +---------+            |
|            | No Disc |       |   CAPA JOGO   |       | No Disc |            |
|            |  (184)  |       |  ATIVA (256)  |       |  (184)  |            |
|            +---------+       +---------------+       +---------+            |
|                                                                             |
|-----------------------------------------------------------------------------|
| 01 / 02  [L1] [ALL] [PS2] [PS1] [APPS] [R1]     (X) Play (O) Voltar (/\) Opt|
+-----------------------------------------------------------------------------+
```

1. **Floor & Grid Procedural:** Linhas de perspectiva e trama de fundo geradas por `splash_floor()` com cor de acento ciano/azul.
2. **Mark/Emblema NULD:** Ícone vetorial estilizado desenhado no canto superior esquerdo via `splash_mark()`.
3. **Badges de Mídia e Dispositivo:** Etiquetas indicando se o jogo roda de `USB`, `MX4SIO`, `HDD` ou `HOST`.
4. **Carrossel com Profundidade (Cover Flow):** 
   - Capa ativa central: dimensões maiores (`256 x 368` pixels no NULD original, adaptado para proporção PS2) com moldura iluminada e glow.
   - Capas laterais: escala reduzida (`184 x 264` pixels) com atenuação de opacidade (82%).
5. **Rodapé de Navegação:** Contador numérico de página/jogo, botões de ação e pílulas de filtro com destaque em cor viva (`ACID`).

---

## 5. Como os Jogos São Carregados (Neutrino / POPStarter)

- **Jogos PS2 (.ISO / .ZSO):**
  - O lançador cria os parâmetros de linha de comando para o `neutrino.elf` localizado em `SYS-LOAD/neutrino/neutrino.elf` ou no caminho configurado no `launcher.ini`.
  - Passa argumentos como `-bsd=usb`, `-bsd=mx4sio` ou `-bsd=ata` e o arquivo `-dvd=...`.
- **Jogos PS1 (.VCD):**
  - Executados pelo POPStarter (`POPS`).
