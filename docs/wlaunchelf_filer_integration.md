# Integração do Gerenciador de Arquivos wLaunchELF no PS2 HUB

## Mapeamento de Funções do wLaunchELF para o PS2 HUB

| Operação wLaunchELF | Implementação Original | Implementação no PS2 HUB |
|---|---|---|
| **Cópia de Arquivo** | `copy()` com buffer dinâmico de 128KB a 1MB | `filer_op_copy()` com chunks otimizados e callback de progresso |
| **Cópia Recursiva de Pasta** | `copy()` recursivo via `getDir()` | `filer_op_copy_dir()` com criação automática da árvore de pastas |
| **Mover (Recortar & Colar)** | `rename()` se mesmo dispositivo, senão `copy()` + `delete()` | `filer_op_move()` com fallback automático para transferência cross-device |
| **Nova Pasta** | `newdir()` via `fileXioMkdir(dir, 0777)` | `filer_op_mkdir()` com teclado virtual integrado |
| **Exclusão Recursiva** | `delete()` recursivo via `unlink` e `rmdir` | `filer_op_delete()` com contagem de itens e confirmação visual |
| **Renomear** | `Rename()` via `fileXioRename` / `mcSetFileInfo` | `filer_op_rename()` com teclado virtual integrado |
| **Restaurar PSU** | `psuRestore()` com leitura sequencial e padding | `filer_op_restore_psu()` com wrapper `FopsFile`, pré-validação atômica e rollback |
| **Barra de Progresso** | `drawMsg()` modo texto antigo 480i | Modal gráfico 720p HD nativo com barra gradiente e velocidade |
| **Teclado Virtual** | `keyboard()` matricial 640x448 | Teclado On-Screen estilizado NEXUS OS com D-pad |
