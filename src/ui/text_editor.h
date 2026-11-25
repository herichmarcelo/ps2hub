/*
 * text_editor.h — Editor de Texto Leve e Funcional para PS2 HUB
 *
 * Inspirado no editor de texto nativo do wLaunchELF (editor.c),
 * adaptado para a engine gráfica NULD em 720p HD.
 * Suporta arquivos .ini, .txt, .cfg, .cnf, .log com visualização,
 * navegação por linhas, edição via teclado virtual (OSK), inserção,
 * exclusão, atalhos de salvar e syntax highlighting.
 */

#ifndef PS2L_TEXT_EDITOR_H
#define PS2L_TEXT_EDITOR_H

void text_editor_init(void);
void text_editor_update(float dt);
void text_editor_draw(void);

/* Abre um arquivo para edição a partir do caminho físico real */
int text_editor_open(const char *real_path, const char *display_name);

/* Cria um novo arquivo em branco no caminho especificado */
void text_editor_new(const char *path, const char *display_name);

/* Retorna 1 se houver um arquivo aberto no editor */
int text_editor_is_open(void);

#endif /* PS2L_TEXT_EDITOR_H */
