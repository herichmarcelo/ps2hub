# Formato do catálogo da Loja

A loja lê um JSON numa URL configurável (`catalog_url` em `launcher.ini`).
Apenas homebrew livre e legal. Proibido: BIOS, jogos comerciais, dumps, links para warez.

```json
{
  "updated_at": "2026-11-13T00:00:00Z",
  "items": [
    {
      "id": "ps2link",
      "name": "ps2link",
      "category": "Ferramentas",
      "version": "3.1.0",
      "description": "Loader de ELF pela rede para desenvolvimento.",
      "url": "https://example.org/homebrew/ps2link.elf",
      "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
      "size": 123456,
      "updated_at": "2026-11-01T00:00:00Z",
      "is_new": true
    }
  ]
}
```

Campos obrigatórios: `id`, `name`, `category`, `version`, `description`, `url`, `sha256`, `size`, `updated_at`, `is_new`.

A faixa "Novidades da Loja" mostra os 4 itens mais recentes (`updated_at` descendente), com cache local em disco.
