# Fern: the platform

Windows and their events, graphics contexts, the fonts of the system, files, haptics; the network has
a document of its own (`networking.md`). The API is `Fern/include/Fern`, a system is a folder or a
file of its name in `Fern/src`.

## Input and events

- Every input event carries the modifiers of its moment (`Fern::Modifiers`). Nobody tracks them.
- **Every press gets its release.** A window that loses the focus posts the releases of the keys
  still held, because the system swallows them; on macOS a modifier released out of sight (⌘⇧4, ⌘Tab)
  is released by the next event. `Panda::Input` lets go of everything too (`Input::releaseAll`).
- The system may hold the application in a loop of its own: an open menu, a window dragged by its
  edge. The events wait in the queue, which grows, and are read afterwards. On macOS a request to
  quit closes an open menu, or it would wait as long as the menu does.
- **A loop of ours that calls the code of a game or of Apple has an autorelease pool around every
  turn**: `PandaAsync::AutoreleasePool` in `Application::tick`, around a job and around a request of the
  network. The system gives a pool to its own loops only, and what is autoreleased without one lives as
  long as the thread: a script would lose memory with every frame on the Mac, and with every job on a
  phone too.
- Fern does not count on the loop of its program. On macOS every entry of the layer makes a pool, or a
  former menu bar goes on answering clicks.
- `Fern::waitEvents` sleeps until an event of a window or the time given. `PandaSmoke` holds it.
- `Fern::setUnattended` is an application nobody sits at: the input of the machine and dropped files
  never reach its queue, and it does not take the keyboard from the application the user works in.

## Files

- **`Fern::FileWatcher`** tells which paths changed, not what happened to them: its owner takes the
  paths on its own thread (`take`) and looks at each as it is now. Paths have their links resolved.
  A folder moved in whole may be told alone, so the owner reads a folder it is told of.
  `Changes::everything` means the system lost track.
  - Folders are watched by FSEvents, `ReadDirectoryChangesW` and inotify. Single files are compared
    by a scan, and so is a folder the system cannot watch: a network drive (`Backend::Scan`), more
    folders than the user has inotify watches.
- **`Fern::writeFileAtomically`** writes a new file next to the target (`.<name>.<process>-<n>~`),
  flushes it and renames it over the target. A link is written through, the permissions stay, a
  read-only file is refused.
- **`Fern::FileLock`** is let go by the system however the process ends, and no child process
  inherits it. It tells a folder whose owner is alive from one a dead process left.

`FernFilesSmoke` checks the three on every system.

## Graphics contexts

- GL cannot be asked for the size of the back buffer of a window, so its context answers
  (`GraphicsContext::getDefaultFrameBufferSize`): the window tells it on its thread, the renderer
  reads it on the thread that draws.

## An application on iOS

- It lives by scenes and adopts them in code (`WonderSceneDelegate`): the Info.plist of a game has no
  scene manifest. The controller and the view of the engine live as long as the process, and every
  scene that connects puts a window around them, because UIKit may let a scene go and connect it
  again.
- The screen is the game's, whole: the status bar is hidden, the gestures of the screen edges wait for
  a second swipe.
- What devices a game is for and how it may be held are files of its Export project. The orientation
  is not locked: a lock keeps whatever the screen showed when it was taken.
- No frame comes in the background, so the event that the application went there is given at once
  (`Fern::dispatchEvents`), before the system holds the process.
