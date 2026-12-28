# Documents and the disk

One file is one document; a tab is a view of a document. Files are the contract of a project: the
editor and any other tool work on them side by side.

## File documents

`PandaEditor/src/Project/Documents`. A `FileDocument` is a file the editor holds in memory: it knows
whether the memory has edits (`isDirty`) and whether the file is another one than the editor last read
or wrote (`isChangedOnDisk`), and it can `save` and `reload`.

| Document | Its file |
| --- | --- |
| `WorldFile` | a world, with the worlds placed in it as entities (`instances.md`) |
| `SettingsFile` | `settings.json` of the user, written on every change; `.Panda/project.json`, written by Save alone |
| `AssetFile` | a loaded asset; the asset database owns it, the document is a view made when needed |

`FileDocuments` owns them and lists what needs attention. A document exists without a tab.

- `project.json` is never written at a close or an exit: a file the user did not ask to change keeps
  its keys, its order and what the editor has no type for.
- **Any number of worlds is open, at most one is active.** The editor edits the active one and Play
  plays a copy of it. Opening a world drops nothing, so it asks nothing. With none open, Play is off.
- The active world does not change while the game plays: a click on another tab is refused, a command
  that changes it stops the game first.
- A saved world reaches its instances in the other open worlds at once.

## Save

`App/DocumentActions`, written once for every kind of file.

- Save writes the document of the tab in focus, Save All every dirty one. In play Save still writes the
  edited world.
- **A file changed on disk since it was read is never overwritten in silence**: `resolveConflict` asks
  which version stays. A save nobody asked for (the session at an exit) leaves such a file alone.
- Before anything that drops the memory — another project, a close, a quit — stands one question
  (`runAfterUnsavedQuestion`).

## The disk watch

`App/DiskWatch`: the editor takes what changes on disk by itself. There is no Reload command and no
Refresh button.

- It takes changes **while the editor is the application in front**, after a quarter of a second of
  silence, and not during play, a held mouse button or an open dialog.
- A document with unsaved edits is never replaced; its next Save asks.
- A module switched on in `project.json` opens the project again, as soon as nothing is unsaved. One
  switched off waits for a restart.
- An agent has the `reload` tool instead: the same walk, which stops the game and answers with the
  conflicts.
- The walk goes in one order: the settings, the assets, the script library, the worlds.
- A changed file costs its own reread. Only news of the tree — a file that came or went — scans it
  (`AssetHandlerEditor::classifyDiskChange`): 0.4 s for 5000 assets in a debug build. The next step
  for larger projects is to update the registry by the told paths.

## Backups

The code of the game runs in the process of the editor, and its crash must not take the unsaved edits.

- Worlds with unsaved edits are copied into the user data folder before a game starts, before a script
  library loads, and at pauses of the work: the dearer the last copy, the rarer the next
  (`BackupSchedule`).
- The session holds a lock on its folder (`Fern::FileLock`). A folder with a free lock is of a session
  that died: at the next open the editor offers Restore. Another editor with the same project keeps
  its lock and is not taken for a crash.
- Restored, a copy is unsaved edits over the file as it was then, so a newer file is a conflict. Asset
  forms and settings are not copied.

## Assets on disk

- The id of an asset is in the sidecar `.pmeta` next to it. A folder is a directory and nothing else.
- **A move and a rename are one operation of the registry** (`AssetHandlerEditor::movePath`): the file,
  its sidecar and both halves of a shader go together, so whatever refers to the asset still finds it.
  Open worlds and `startWorld` follow. A glTF with files beside it moves only with its folder.
- What is dropped into the window is copied under a free name, without foreign sidecars.
- **The import of a model follows the content of its file**, whoever changed it and whenever: the
  sidecar keeps the hash it was imported from (`MeshSettings::sourceHash`). An import writes only what
  it changes, and a value set by hand in a material lasts until the file says something new.
- The icon of a world tells the start world, a world with a main camera and a part of other worlds
  (`EditorHost::assetIcon`). It is read from the text of the file for the rows on screen; a picker shows
  all worlds alike, because reading every world to open a list does not scale.

## Tabs

- A tab document (`PandaEditorKit/Document.hpp`) is what the chrome needs: a title, a view, `isDirty`,
  `save`, `revert`, an undo stack. The title is the name of the file: what Save will write.
- A click selects, a double click opens. There are no preview tabs.
- **The editor has no text editor and will not grow one.** A shader and any other text opens in the
  external editor of the settings, at the line when a build named one (`SystemTools::openInEditor`,
  `Panda::findBuildOutputLocation`). The projects in a language may have an editor of their own
  (`EditorExternalToolsSettings::editorOf`): Xcode for Swift, another for the rest.
- The clipboard of entities is text: a fragment of a world file.
- File → New Window starts another process. The processes share `settings.json` and merge their recent
  projects.
