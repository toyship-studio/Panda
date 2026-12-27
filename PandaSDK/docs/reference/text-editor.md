# Your text editor

**Settings → Editor → External Tools** names it: `zed`, `code`, `cursor`, `subl`, or a command with places
to fill in.

```json
{ "externalTools": { "editor": "clion --line {line} {file}" } }
```

A click on an error in Output opens the file at its line.

## Changes on disk

- The editor takes them by itself: files, worlds, shaders, settings, scripts you built elsewhere. While the
  game plays they wait for Stop.
- A file with unsaved edits is left alone. Saving it asks which version stays.
- Right-click a tab or a file for its path and **Open in External Editor**.

## Hints as you write

After the first build your language server knows the engine:

| | | |
|---|---|---|
| C++, C | clangd | `.clangd` |
| Swift | SourceKit-LSP | `.sourcekit-lsp/config.json` |
| Rust | rust-analyzer | `Cargo.toml` |
| Zig | zls | `build.zig` |

In Zed the tasks are there too: build the scripts, open the exported game in Xcode or Visual Studio, format
the code (`.zed/tasks.json`).
