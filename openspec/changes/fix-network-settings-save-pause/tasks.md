# Tasks

## 1. Código e documentação

- [x] 1.1 `src/ui/settings.c`: tirar as três gravações do `conf_network.cfg` (teclado na tela, editor de IP e troca de opção na aba Rede). Verificar: nenhum arquivo em `src/ui/` cita `opl_smb_sync_network_cfg` nem inclui `opl_smb.h`, fora `games.c`, que abre o jogo
- [x] 1.2 `src/games/opl_smb.c`: montar o conteúdo na memória, comparar com o arquivo e gravar só se mudou; log com o tempo em ms e sem a senha. Verificar: teste no PC contra as funções da 1.0.85, com 19.789 arquivos, 0 diferenças e 0 gravações repetidas
- [x] 1.3 `launch_opl_smb`: mensagem na tela, depois a gravação, depois desligar a rede. Verificar: leitura do código e compilação com os parâmetros da release sem aviso novo
- [x] 1.4 `docs/OPL_SMB_LAUNCHER.md` e `docs/sources.md` descrevem quando o arquivo é gravado e as medidas usadas

## 2. Versão

- [x] 2.1 `VERSION` 1.0.86, `CHANGELOG.md` e `make release`. Verificar no `launcher.elf`: o texto novo `ja estava em dia` está lá e o antigo `conf_network.cfg sincronizado em` não está
  - Prova (2026-12-09): `Release/1.0.86` gerada sem erro e sem aviso novo; `launcher.elf` SHA256 `4b685af6...`. Os dois textos conferem.
  - Na desmontagem da 1.0.85, o código das Configurações chamava a gravação três vezes. Na 1.0.86, a função antiga não existe mais e só `launch_opl_smb` grava o arquivo.

## 3. Teste de aprovação no console (1.0.86)

- [ ] 3.1 Configurações, aba Rede: trocar o modo de IP e voltar ao que estava. O log mostra dois `launcher.ini salvo com sucesso`, nenhuma linha `OPL-SMB:` e nenhum `Vigia: retrato gravado` nessa hora
- [ ] 3.2 Com o SMB conectado, abrir um jogo pela rede duas vezes. Na primeira o log mostra `conf_network.cfg gravado em <ms> ms`; na segunda, `ja estava em dia em <ms> ms`. Anotar os dois tempos em `docs/sources.md`
