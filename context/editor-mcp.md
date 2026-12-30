# The MCP server and the UI tests

Files are how an agent changes a project; they cannot show it the result. The editor answers an agent
over MCP, and the server holds **only what a file cannot do**: to look, to read what the editor said, to
make it take the files, to run the game. No tool edits a world or an asset. For users:
`PandaSDK/docs/reference/mcp.md`, with every tool and its arguments.

## The server

- `Panda::Mcp::Server` (`Panda/Mcp/McpServer.hpp`) knows the protocol and nothing of the editor: a game
  could host one. One endpoint `/mcp`, a POST with a JSON-RPC message, a JSON answer; no session, so a
  restart is invisible to the client.
- It has no thread. `update()` once a frame reads, runs the tools and writes; a tool is like any code
  of the frame. One that takes several frames returns a `PendingResult`.
- **The server sets no limit of time for an answer**: only a tool knows how long its work takes. A tool
  that waits ends the wait itself, by a number of frames, a deadline, or the end of what it started (a
  build, the game of a check run). How long to wait for an answer is the client's own patience.
- It listens on the loopback address and refuses a request from elsewhere (`Host`, `Origin`).
- The section `mcp` of `project.json` switches it, because the port is what the `.mcp.json` of the
  project names. `--mcp <port>` starts it whatever is open, the start screen included.

## The tools

`PandaEditor/src/Mcp/Tools`, a file per group: `status` `logs` `screenshot` `ui` · `reload` `save`
`focus` · `play` `stop` `game_input` · `build` `export` · `open_project` `create_project` `open_world`
`show` `camera` `command` · `pointer` `key` · `restart` `quit`.

- A tool acts as the user does, through the same functions of the application, at the start of a frame.
- **A new ability is a command first** (`editor.md`, "Commands and keys"): the `command` tool runs it by
  name. Pressed keys and clicks are for testing the interface itself.
- `build` and `export` answer with what the compiler and the cook said. `export` can play the built
  game for some frames and return its last picture (`export.md`, "The check run").
- `screenshot` reads the texture of a view; `window` is the chrome of the editor as it was drawn, without
  the menu and the title of the system.
- `game_input` drives the game that plays. From the first gesture until Stop the game has the input
  whatever is in focus, and a cursor it locks is a virtual one: the real one stays with the user.
- Nobody is at the screen while a tool runs: a native dialog is not shown, the tool fails with its
  question (`SystemTools::Unattended`, inside the dialog functions, so new dialogs are covered).

## The window as elements

- `ui` tells the window as elements (`pandaui.md`, "Elements: what a UI test sees"). `pointer` and `key`
  take the path of an element as `target` in place of a point.
- **A click never lands on something else.** The path has to name exactly one element, enabled, in
  sight, standing still for two frames and reached by the press. Else the call waits, then fails and
  says why. So a script needs no pauses.
- What a test has to reach and its label does not name gets an id: a dock its place (`centerDock`), a
  panel its name (`contentBrowser`), a button what it does (`play`).

## An editor nobody sits at

- `--unattended`: the mouse and the keyboard of the machine are not its input, it does not take the
  focus, its window has one size, no native dialog, no look for updates, the changes of the interface
  are shown at once.
- `--user-data <dir>`: settings, session, keymap and plugins of its own.
- `--project <path>`, `--animation-speed <factor>`. A restart carries every flag over.
- Such an editor is behind until the tool `focus` says it is in front: a test decides when "the user
  comes back" (`editor-documents.md`, "The disk watch").
- The log says who closed an editor. A lost answer is more often a closed editor than a fault.

## UI tests

- A test is a client of `ui`, `pointer` and `key` and nothing more; the editor has no code for tests. It
  works on a copy of a project and checks what the editor shows and what it writes.
- The tests live with their project in the repository of the tests, `../PandaTests/EditorUITest`
  (`Tests/README.md`: how to write and run them). What deserves one: the rules of `AGENTS.md`.
