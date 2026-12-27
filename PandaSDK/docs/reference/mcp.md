# Tools for an agent

The editor is an [MCP](https://modelcontextprotocol.io) server while a project is open. Its tools do what a
file cannot; worlds and assets are edited as files.

| Look | |
|---|---|
| `status` | the project, its worlds, what is unsaved, errors, the speed of a frame |
| `screenshot` | the world, the game, or the window |
| `logs` | Output and the console; `since` gives only what is new |
| `ui` | the window as elements with names, for a test of the editor |

| Do | |
|---|---|
| `reload` | take what changed on disk |
| `build` | the scripts or the exported game, with the errors in the answer |
| `play`, `stop` | the game |
| `game_input` | keys, the mouse, touches and a gamepad for the game that plays |
| `camera` | the camera of the World view |
| `save` | everything |
| `export` | cook the data, run the built game, say what it carries |
| `command` | any command of the editor by its name |

| Open | |
|---|---|
| `open_world`, `show` | a world, a panel, the settings, an asset, an entity |
| `open_project`, `create_project` | |
| `restart`, `quit` | the editor itself |
| `pointer`, `key`, `focus` | the mouse and the keyboard in the window, for a test of the editor |

Where the editor would ask you, a tool fails and says what the question was: `discard: true` lets the disk
win, `overwrite: true` the editor.

## The address

`"mcp"` in [`project.json`](project.md) and `.mcp.json` name the same port. Two projects open at once need
two ports.

```json
{ "mcpServers": { "panda": { "type": "http", "url": "http://127.0.0.1:7717/mcp" } } }
```

It answers programs of this computer only. `"enabled": false` closes it.

## An editor for an agent alone

```sh
PandaEditor --project <folder> --unattended --user-data <folder>
```

| | |
|---|---|
| `--project` | what to open |
| `--unattended` | nobody sits at it: no dialogs, no keyboard and mouse of the machine |
| `--user-data` | settings and plugins of its own, apart from yours |
| `--mcp <port>` | the server without a project |
