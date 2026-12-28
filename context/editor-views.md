# Views: the world, the game, the previews

`PandaEditor/src/Viewport`, `App/PlaySession`, `Camera`, `Preview`.

## One picture a frame

- The middle of a world tab shows one of two: the **World** view, the world through the camera of the
  editor with its tools, or the **Game**, the frame of the game. In the code they are
  `ViewportKind::Scene` and `ViewportKind::Game`; a user and a tool see "World".
- **The world is drawn once a frame**, through one `WorldView`, for the view on screen
  (`EditorViewports`). Behind the tab of another document it is not drawn at all, while the game goes
  on. Two live cameras were rejected: a second set of passes and fitted light, every frame, for a
  picture nobody works with.
- No layer of the editor lands in the Game. A world without a main camera is shown there through the
  camera of the editor on a stage (`instances.md`, "The stage"), with a note.
- The selection, its outline, the grid and the picking are passes of the editor
  (`EditorWorldPasses`); neither `World` nor `WorldView` knows of them.
- Each of the two keeps its own set of open panels, so the game may have the whole window.

## Play

- `PlaySession` is the game inside the editor: the playing copy, the UI of the game, its input.
  `EditorLayer::play` and `stop` put the steps of the editor around it. During play the World view shows
  the running copy; a separate mode to simulate is gone.
- Play starts in the world on screen or, when asked, in the start world. The choice is kept in the
  session.
- **Play plays the scripts as they are written.** When a source or the script API of the SDK (its headers,
  the library `PandaSDK`) is newer than their build, it builds first and the game starts after
  (`EditorLayer::buildBeforePlay`). A failed build starts nothing and asks whether the last one will do.
- Every world the game gets is read in one place (`FileDocuments::copyWorld`): the open document with
  its unsaved edits, else the file. The worlds placed in it come from their files.

## Input

- **`Panda::Input` is the input of the game and of nothing else.** `EditorLayer::onEvent` gives an event
  to the game or to the editor, never to both. The game gets the pointer where its surface is what
  lies under it, by the hit test of the UI, and the keys while that surface has the focus. A release
  goes where its press went.
- Its own UI sees an event first, then `Input`.
- The game has the input while the Game is on screen and in focus, the window is focused and no modal
  is up. A change is the `onApplicationFocus` of the scripts; a loss lets go of all that was held and
  of the locked cursor.
- A locked cursor points at nothing: the mouse does not go to the UI of the game.
- The World view collects its own input (`ViewportView`); the camera, the gizmo and the tools take it
  once a frame.

## The camera of the editor

- It flies (a turn on the spot) or orbits (a turn round a pivot); Alt swaps the two while held. The way
  and the place stay with the world, in the session.
- The pivot is the middle of the selection while that is in the frame, else what the camera looks at
  (`Viewport/SelectionPivot`): it never swings round a point nobody sees.
- A selection is one gesture from the press to the release. One whose view changed its frame under it
  is dropped.
- On Windows an Alt that was held for a gesture does not open the menu (`Win32_Window`).

## Previews of assets

- **A preview is a little world** (`PreviewStage`): the asset in a studio light, drawn by a `WorldView`.
  Whatever a world learns to show needs no code here. A stage has no shadows, no occlusion and no fog.
- The preview of a form is a lease (`AssetPreviews::lease`): the form says what it wants, the renderer
  fills the texture, and the resources go with the form.
- Thumbnails come from a queue, one a frame, and the stage lets go of the asset at once: a model is
  not kept loaded for its picture.
- A material of a module that reads its vertices its own way brings its primitive
  (`EditorExtensions::materialPreviews`).
