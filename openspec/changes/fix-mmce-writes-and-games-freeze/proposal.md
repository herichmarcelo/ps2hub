# Proposal

## Why

Teste da 1.0.77 no SCPH-90001, com o HUB iniciado pelo MMCE (SD2PSX, cartão SD visto no PC como `E:`):

1. **BOOT.ELF de 4 KB:** o instalador grava `mmce0:/BOOT/BOOT.ELF` com exatamente **4096 bytes**. O correto são **405.524 bytes**. Os primeiros 4 KB são idênticos ao arquivo certo e o resto falta. O assistente diz que deu certo, o BOOT.ELF não sobe e o usuário precisa regravar por outro meio. Já o `launcher.ini` (1.438 bytes, menos de 4 KB) foi gravado corretamente no MMCE.
2. **Log vazio:** não existe nenhum `launcher.log` no cartão SD depois do travamento. Sem log não dá para saber onde o programa trava.
3. **"Meus Jogos" continua travando** e obriga a reiniciar o console.

Os três problemas estão ligados ao MMCE. Gravações maiores que 4 KB se perdem, e arquivos abertos não chegam ao SD se o console trava antes do `fclose`. O travamento provavelmente vem de acessos simultâneos ao barramento SIO2, onde o MMCE fica.

## What Changes

- **Instalador do BOOT.ELF:**
  - grava em blocos pequenos, conferindo cada bloco gravado;
  - depois de fechar, relê o arquivo para conferir o tamanho e o conteúdo;
  - se o arquivo ficar incompleto, apaga-o e mostra o erro (nunca deixa um BOOT.ELF quebrado com mensagem de sucesso).
- **Log em arquivo:**
  - no MMCE (e em qualquer dispositivo), cada linha é gravada abrindo o arquivo, acrescentando a linha e fechando, para que fique salva mesmo se o console travar logo depois;
  - grava sempre na pasta de onde o HUB foi iniciado quando não houver pendrive.
- **Entrada em "Meus Jogos":**
  - impede que as threads de ícones de save e de capas acessem o Memory Card (`mc0:`/`mc1:`) no mesmo slot do MMCE;
  - impede que essas threads acessem o barramento SIO2 ao mesmo tempo que a varredura de jogos;
  - registra no log cada etapa da entrada, com marcação de início e fim.
- **Modo de diagnóstico:** segurar **L1** ao entrar em "Meus Jogos" pula rede, capas, SMB e ícones de save, para isolar o culpado se ainda travar.

## Capabilities

### New Capabilities
- `boot-installer`: gravação e verificação do `BOOT/BOOT.ELF` em Memory Card, USB e MMCE.
- `diagnostic-log`: log em arquivo que sobrevive a um travamento no console real.
- `games-screen-entry`: entrada na tela "Meus Jogos" sem travar, com acesso seguro aos dispositivos SIO2 e modo de diagnóstico.

### Modified Capabilities
<!-- Nenhuma: ainda não há specs no projeto. -->

## Impact

- **Código:**
  - `src/fs/boot_installer.c`;
  - `src/util/log.c/.h` e `src/main.c` (abertura do log);
  - `src/games/save_icon.c` e `src/games/covers_mgr.c` (threads);
  - `src/app.c` e `src/ui/games.c` (entrada na tela e L1);
  - `src/irx/irx_loader.c` (trava compartilhada de acesso ao SIO2).
- **Desempenho:** abrir e fechar o arquivo a cada linha deixa o log mais lento. Por isso o log em arquivo grava só linhas de nível info ou mais alto.
- **Teste:** só no console real (SCPH-90001 + MMCE), porque o PCSX2 não emula o MMCE. O usuário vai precisar copiar a nova versão e mandar o `launcher.log` do cartão SD.
- **Fora do escopo:** gravar em outros arquivos grandes no MMCE (por exemplo, downloads da loja). Pode ter o mesmo problema dos 4 KB e fica para uma change separada se for confirmado.
