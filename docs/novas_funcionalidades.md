# Documentação das Novas Funcionalidades e Melhorias de UI

Este documento descreve detalhadamente as novas funções, modernizações visuais e correções de arquitetura implementadas recentemente no **PS2 HUB**.

---

## 1. Teclado Virtual OSK Modernizado (Gerenciador de Arquivos e Configurações)

O teclado virtual (*On-Screen Keyboard* - OSK) utilizado para renomear arquivos, pastas e editar campos de texto (como credenciais SMB e caminhos de catálogo) recebeu uma reformulação completa em conformidade com as diretrizes de design NULD.

### 1.1 Navegação do Cursor no Texto (`L1` / `R1`)
- **Controle Preciso**: O usuário pode posicionar o cursor de edição em qualquer ponto da frase utilizando os botões de ombro:
  - `L1`: Move o cursor 1 caractere para a esquerda (com som `SFX_MOVE`).
  - `R1`: Move o cursor 1 caractere para a direita (com som `SFX_MOVE`).
- **Edição no Meio do Texto**: A inserção de caracteres e a tecla de apagar (`BackSpace` / `△`) agora operam diretamente na posição do cursor, permitindo correções rápidas sem necessidade de apagar toda a palavra.

### 1.2 Botão Caps Dinâmico com LED Indicador
- **Texto Adaptativo**: A tecla de caixa alta alterna seu texto entre `caps` (minúsculo) e `CAPS` (maiúsculo) conforme o estado ativo.
- **LED Indicador**: Adicionado um micro-indicador luminoso em estilo de hardware (ponto de 6x6 px) à direita da tecla:
  - Verde Neon (`ACID`): Caps ativado.
  - Cinza Escuro (`LABEL`): Caps desativado.
- **Atalhos de Teclado**: O estado de Caps pode ser alternado rapidamente através de:
  - Gatilhos `L2` ou `R2`.
  - Botão `SELECT` do controle.

### 1.3 Rodapé de Atalhos Integrado à Janela Modal
- **Sem Cortes de Overscan**: Os botões de ajuda do rodapé foram realocados do rodapé da tela para o interior da janela modal (`hy = dy + 342`), logo abaixo de uma linha divisória sutil (`EDGE`). Isso garante visibilidade total em televisores CRT e monitores 4:3 com corte de bordas (*overscan*).
- **Sem Escurecimento**: Estando dentro da moldura da janela, os atalhos não sofrem o efeito de escurecimento (*overlay dimmer*) aplicado ao fundo da tela.
- **Layout Limpo e Despoluído**:
  - Foi removido o atalho redundante `(X) Digitar`, abrindo espaço confortável para os atalhos principais:
    - **`START Confirmar`**: Grava e fecha a edição.
    - **`[□] Espaco`**: Insere espaço na posição atual.
    - **`[△] Apagar`**: Exclui o caractere anterior ao cursor.
    - **`L2/R2 Caps`**: Alterna caixa alta/baixa.
    - **`L1/R1 Cursor`**: Move o cursor de edição.
    - **`(○) Cancelar`**: Descarta as alterações e fecha o teclado.

---

## 2. Aba de Créditos & Reconhecimento da Comunidade (Configurações do Sistema)

A quinta aba do painel de Configurações do Sistema (`s_active_tab == 4`) foi transformada na aba oficial de **Créditos e Reconhecimento**, homenageando os principais projetos de código aberto e desenvolvedores que tornam o ecossistema homebrew do PlayStation 2 viável.

### 2.1 Grade de Cards dos Homenageados
Apresentada em formato de grade com 2 colunas e 3 linhas com cards contendo nome, tag funcional, link de repositório e descrição técnica:

1. **`ps2homebrew`** `[OPL / PS2SDK / BDM]`
   - *URL*: `https://github.com/ps2homebrew`
   - *Contribuição*: Ecossistema base: Open PS2 Loader, PS2SDK, drivers de bloco BDM e wLaunchELF.
2. **`ps2max32`** `[Neutrino / Modular TOML]`
   - *URL*: `https://github.com/ps2max32`
   - *Contribuição*: Desenvolvedor do Neutrino: executor veloz e modular de jogos de PS2 via TOML e módulos IRX dedicados.
3. **`danielnuld`** `[UI / Conceito NULD]`
   - *URL*: `https://github.com/danielnuld`
   - *Contribuição*: Criador da identidade visual NULD e conceitos modernos de interface para consoles clássicos.
4. **`ffgriever-pl`** `[OPL Core / GSM]`
   - *URL*: `https://github.com/ffgriever-pl`
   - *Contribuição*: Pioneiro no desenvolvimento do GSM (*Graphics Synthesizer Mode Selector*) e núcleo do OPL.
5. **`HardLevel`** `[Comunidade & Conteudo]`
   - *URL*: `https://hardlevel.com.br`
   - *Contribuição*: Portal HardLevel: testes em hardware real, documentação, tutoriais técnicos e divulgação da cena brasileira.
6. **`xlenore`** `[Cheats DB & Widescreen]`
   - *URL*: `https://github.com/xlenore`
   - *Contribuição*: Base de dados unificada de Cheats (.cht) e patches de proporção widescreen 16:9.

### 2.2 Banner de Tributo à Comunidade
Na parte inferior da aba, há uma faixa especial em tons dourados (`0xFFD54F` / `0x0A101C`) com o ícone de brilho (`UI_SPARKLE_24`), expressando gratidão a todos os desenvolvedores, entusiastas e pesquisadores que mantêm o console vivo.

### 2.3 Blindagem e Estabilidade MIPS EE
- A estrutura de dados (`CreditEntry`) e a tabela de dados (`s_credits[6]`) foram declaradas em escopo global de arquivo (`file-scope static const`), eliminando riscos de traps de alinhamento e falhas de inicialização em tempo de execução no compilador `ee-gcc`.
- Todas as strings da aba utilizam codificação ASCII pura, evitando falhas de salto de caracteres no renderizador gráfico do GS.

---

## 3. Padronização Visual da Opção "Buscar Capa" (Menu de Jogo △)

No menu flutuante de configurações individuais de cada jogo (acionado via `△` na lista de jogos):
- A opção **Buscar Capa** foi realinhada com a grade vertical e o estilo de moldura das opções do motor (Neutrino/OPL, VMC, GSM e Modos de Compatibilidade).
- O indicador visual anterior `[X]` foi integrado com acabamento nativo NULD, harmonizando com os botões de ação do sistema.

---

## 4. Documentação Técnica dos Modos de Lançamento POPStarter (PS1)

Foram consolidados dois documentos técnicos dedicados ao suporte de jogos de PlayStation 1 via POPStarter:
- **[docs/popstarter_plano_a.md](file:///c:/Projects/PS2_HUB/docs/popstarter_plano_a.md)**: Aborda a tentativa de inicialização direta sem criar arquivos em disco, injetando o caminho do VCD no argumento fictício `argv[0]`.
- **[docs/popstarter_plano_b.md](file:///c:/Projects/PS2_HUB/docs/popstarter_plano_b.md)**: Especifica a arquitetura de contingência oficial: criação transparente e sob demanda de cópias clonadas do `POPSTARTER.ELF` renomeadas para `XX.<NomeDoJogo>.ELF`, com gravação atômica em arquivo `.tmp`, lista de controle em `pops_copies.lst` e rotinas de limpeza automática.

---

## 5. Resumo dos Arquivos Modificados

| Arquivo | Descrição das Modificações |
|---|---|
| `src/ui/filemanager.c` | Navegação `L1/R1`, atalho `SELECT`, LED no Caps, rodapé interno e remoção do botão `(X) Digitar`. |
| `src/ui/settings.c` | Criação da aba de Créditos, tabela `s_credits` global e remoção do atalho `Digitar` no OSK de rede. |
| `src/util/i18n.c` | Atualização das chaves de idioma de `tab.hardware` para `"Creditos"` (PT) e `"Credits"` (EN). |
| `compilado/launcher.elf` | Binário principal compilado e atualizado. |
| `compilado/BOOT/BOOT.ELF` | Stub de inicialização rápida atualizado. |
| `docs/novas_funcionalidades.md` | Este documento de especificação e referência técnica. |
