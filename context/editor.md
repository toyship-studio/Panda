# Editor

How `PandaEditor` is put together. The documents and the disk: `editor-documents.md`; the World view,
the Game, Play and the previews: `editor-views.md`; the builds: `editor-builds.md`; the MCP server and
the UI tests: `editor-mcp.md`.

| Folder of `PandaEditor/src` | What is in it |
| --- | --- |
| `App` | `EditorLayer` (the application) and its parts |
| `Project` | the project on disk: assets, documents, builds, the cook, settings, plugins, the system |
| `UI` | the window: `EditorController`, panels, forms, dialogs, commands |
| `Viewport`, `Camera`, `Preview` | the pictures of worlds and assets |
| `Mcp` | the tools of an agent, a file per group |

## Parts

- **The model** is the engine's own objects and `Editor::selection()`. There is no copy of the state
  beside them. The selection calls nobody back: who shows it compares its `version()` once a frame.
  The entities of the world and the assets of the project are selected apart.
- **A view** (`Editor::EditorView`) is passive: data comes in by setters, intentions go out through its
  `Output`. Panels do not know of each other.
- **`EditorController`** is the workspace of an open project: the docks, the panels, the tabs, the
  `EditorHost` of the modules. What the user does goes to the part it belongs to — `EntityActions`,
  `AssetActions`, `WorldTabs` — which changes the model and asks by name for what has to be refreshed
  (`refreshFromWorld`, `selectionChanged`, `refreshAssetPanels`). There are no subscriptions.
- **`EditorLayer`** is the application: the frame, the events, what joins the parts. The parts are
  public and used directly (`documents()`, `project()`, `builds()`, `viewports()`, `commands()`). An
  interface with one implementation between them was removed and does not come back. What a part does
  by itself is in the part, not in the layer.
- **`ProjectLoader`** opens and closes a project. Before it goes, everything that holds an asset of it
  lets go (`loaderWillCloseProject`); then the worlds go, the scripts, the registry of the assets. A
  reference kept across this names an asset the next project does not have.

## The window

- The files on the left, the documents in the center, the output of the builds under them, and on the
  right what is edited with the world in sight (the form of a terrain).
- **Every kind of window names the dock it opens in** (`Editor::Dock`): a panel in
  `EditorController::buildLayout`, an asset by `AssetKindUi::dock`, a document by
  `DocumentType::dock`. A tab the user moved stays where it was put.
- **A world tab is the world** (`WorldEditorView`): its tree, its view, its inspector. One instance
  lives in the tab of the active world and moves with it.
- The inspector and the asset tabs are built from the registries only (`componentInspectors`,
  `assetKinds`). The core registers its own the way a module does.
- The second native window shows one thing at a time: the settings or the export. It is replaced from
  a tick of the main window, never from a click of its own, whose tree the closing destroys. The
  renderer finishes the frames in flight before a window goes, or it waits for ever.

## Commands and keys

- **Whatever a key, a menu item or a name can ask for is a command** of one registry
  (`UI/Commands.hpp`), registered where its action lives. It is then in the palette, in the Keymap and
  in the `command` tool with no more code.
- **Keys live in one place.** No command, menu, tooltip or view names a key. The defaults are rows of
  `UI/DefaultKeymap.cpp`; `keymap.json` of the user holds only what differs.
- A key reaches the registry when no view took it, no text field has the focus and no overlay is open.
  A command of `CommandScope::World` works by key only while the world has the keyboard. Of two
  commands on one chord the first whose handler applies takes it: this is how Delete and F2 mean the
  files in the Content Browser and the entities elsewhere.

## Editing

- An edit of a world is a command of its history, whatever made it. After an undo the inspector reads
  the entities again; an edit made in the form does not rebuild it, or the field would go from under
  the caret.
- A form is never destroyed from a callback of its own control: the rebuild waits
  (`Context::postDeferred`).
- An open asset tab is a reference to its asset (`setAssetOpenedInTab`): the editor frees what nobody
  holds at the end of a frame, edits and all.
- A form of the settings writes its own field into the section as it is then (`editSettings`), so two
  forms never undo each other.

## Dialogs

- A popover (`UI/EditorDialogs.hpp`) is quick input or a picker at the point of the click; the window
  under it stays live. A modal is a confirmation or a form with parameters: an operation with an
  "apply" button is a dialog, not a form inside a section.
- The question before a destructive action belongs to the part that performs it.
- Under a modal the keys and the menu are silent: its form is of the state it was opened in.
- A native blocking dialog stands only where the answer is needed in the middle of closing
  (`SystemTools::showSaveChangesDialog`; GTK3 on Linux). A dialog that fails to open answers Cancel.
- The first Escape clears a search field, the second closes what holds it.

## Texts and messages

- The interface is short: a tooltip is a few words, a state is a conventional sign.
- The Output panel is for what the user has to know. A line of `LOG_*_EDITOR` names the file and, for
  an error, what to do. One event is one line, written by the code that did the work; nothing gets
  into the panel past the log.
- A button always does something: Play is enabled whenever a world is open.
