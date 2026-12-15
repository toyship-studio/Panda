# The editor

The editor is a tool over the files of a project: every edit made here lands in a text file
(`.world`, `.mat`, `.Panda/project.json`) that reads and diffs like code. This page is what the
hands need to know — the keys and the gestures. Every command of the editor is also in the
command palette, by name, with its keys; the keys on this page are the defaults, and every one
of them can be changed ([Keymap](#keymap)).

The editor follows the files it works on: an edit made in another program — a text editor, an
agent, git — is taken as soon as the editor is the application in front, without a command. A
document with unsaved edits is left as it is; saving it asks which version stays.

## The window

A tab is one file. On the left, the whole height of the window, are the files of the project
(the Content Browser). In the center are the tabs of the files you opened: a world, a material,
a texture. The tab of a world is all of the world: its tree on the left, the world
itself in the middle, the inspector of the selected entities on the right — and its Save, its Undo and the
dot that says it has unsaved edits are of that one file. The output of the builds (Output, CMake,
Statistics, Profiler) waits under the center until it is needed: a build shows it, and so do its
buttons in the strip at the bottom of the window and ⌘J.

The buttons of the strip at the bottom of the window show and hide its panels: the files (⌘0)
on the left, the panels under the center (⌘J) on the right. The tree and the inspector of a world
tab are parts of the tab, and their two buttons are in its bar — at the right of the tab bar, the
signs of a column at the left (⌥⌘1) and at the right (⌥⌘0). A tab or a panel is dragged to another
place by its title. The button at the very end of a tab bar (⇧Space) gives its tabs the whole
window but for the toolbar — Play, Stop and the switch stay at hand — and the strip; a panel
asked for from there brings the window back.

## Finding things

| Keys | What |
| --- | --- |
| ⇧⌘P | **Command palette**: every command of the editor and every item of the menus by name. Type, ↑ ↓, Enter |
| ⌘P | **Go to**: an entity of the open world (it becomes the selection) or an asset of the project (it opens in its tab) by name |
| ⌘F | **Find in Hierarchy**: the entities whose name has the text, as a flat list; Escape brings the tree back |
| ⌘, | **Settings**: a window over the editor — the editor, the project and the keymap. Escape closes it |
| ⌘K | **Keymap**: the same window on its Keymap page |

On Windows and Linux ⌘ is Ctrl.

Every "choose one of these" — an asset for a field, an entity for a reference, a component to
add, a script — is the same list with a search field: type to filter, the arrows move the
selection, Enter takes it. Escape in a search field clears what you typed; Escape in an empty
one closes the list.

## The world

These keys act on the selected entities while the keyboard is in the viewport or in the
Hierarchy (a click there gives it):

| Keys | What |
| --- | --- |
| Delete, ⌫ | Delete |
| ⌘D | Duplicate |
| ⌘C, ⌘X, ⌘V | Copy, Cut, Paste. The clipboard holds text — a fragment of a world file — so entities paste into another world, another project, a text editor |
| F2 | Rename |
| ⌘A, Escape | Select all, deselect |
| F | The camera goes to where the selection fits the frame. A double click on a row of the Hierarchy does the same |
| 1, 2, 3 | The tool of the gizmo: move, rotate, scale |
| F5, ⇧F5 | Play, Stop |
| ⌘B | Build the scripts of the project: the CMake panel shows the build, the editor loads the result |
| ⌘Z, ⇧⌘Z | Undo, Redo — of the document whose tab has the keyboard |
| ⌘S, ⌥⌘S | Save the document of the tab, Save All |
| ⇧Space | The panel under the keyboard takes the whole window, and back |
| ⌘W | Close the tab the keyboard is in |
| ⌘0, ⌥⌘1, ⌥⌘0, ⌘J | Show or hide the files, the tree, the inspector, the panels under the center |

The Hierarchy lists the entities of a level — the roots, the children of an entity — the ones
with children first, then by name: there is no order to arrange by hand, and the world file is
written in the same order.

With the keyboard in the viewport W A S D fly the camera; a drag with the right button (two
fingers on a trackpad) looks around, the wheel moves forward and back. **To look at a thing
from every side, hold ⌥ (Alt)**: the same drag takes the camera round what is selected — round
the point it looks at when nothing is, or when the selection is out of the frame — and ⌥ with
the left button does it too, as in other editors. The button next to Home in the bar of the
viewport makes that the way of the camera in this world (**Camera: Orbit**; Toggle Orbit Camera
in the command palette): a drag then goes round the selection, the wheel comes up to it by a
part of the way, and ⌥ looks around instead. The editor remembers the way with the world — a
level is flown through, a chair is turned in the hand.

A click selects the
entity under the pointer; a drag with the left button selects by a rectangle. The inspector of
the world tab shows what is selected. A file clicked in the Content Browser is selected there
and leaves the inspector as it is, so a file — or several of them — is dragged from there into
a field of the entity it shows.

**How the world looks** is components of its entities, edited in the inspector like any other:
the sky (its environment map, its ambient light, its fog), the sun (its light and its shadows),
the camera (its exposure, bloom, ambient occlusion), the wind. A world uses one of each: the
**Main** one. Main in the section of a second sky makes it the sky of the world and the first a
spare (one step of Undo); a spare says which one the world uses, and a second component marked
Main by mistake — a paste, a duplicate — shows a warning. A script switches the main one (the
sky of the night, the camera of a cutscene). What a frame may cost — the maps of the shadows,
the ambient occlusion, the distances of the terrain — is the same for every world and lives in
the settings of the project.

A script of an entity is a section of its inspector with the fields the class publishes
(`PANDA_FIELD`). A list field (a `std::vector` in the class) is a block of rows: **+** in its
header adds an item, the bin of a row removes it, and a row dragged by its index onto another
takes that place. An asset, an entity or a whole folder of the Content Browser dropped on the
header becomes items of the list. A class that
publishes none says so, a class the last script build does not have is marked, and the link
under the section opens the source of the class in your text editor (Settings → Editor →
External Tools).

**Worlds in worlds.** A world has one root, the top row of its tree, and any world can be
placed in another one any number of times — a lamp in a street, a car in a level. In a world
the entities of an instance of another world are drawn in the accent color, and the inspector
of such an entity marks what it has of its own, with Revert and Apply next to it. A part such as
a lamp is edited and played in its own tab like any world. Everything about it is on its own
page: [Worlds in worlds](instances.md).

A click on a file in the Content Browser selects it; a double click (or Open in its menu) opens
it — a world in a world tab, a material, a texture or a model in a tab of its own, a
shader in your text editor. A world tab comes back as you left it: the open branches of its
tree, the selection. The tabs can be dragged into another order. A world tab closes like any
other tab; with the last one closed the center is empty — the "+" in the middle makes a new
world, a double click on a world file opens one.

The Content Browser shows the `Assets` folder of the project as it is on disk, the names in the
order a person reads them (`level2` before `level10`). As a list — one tree of every folder and
file — or as icons, the grid of one folder with the folder tree beside it; where the browser is
too narrow for both (the column at the left) the icons come without the tree, the path in a row
above them. **The rows of the list grow**: pinch over the list, or ⌘= and ⌘− with the keyboard in
the browser, or Larger Rows in the menu of its empty space — tall rows show what a material, a
texture or a model looks like in the place of the icon of its kind. A right click on the empty space makes a
folder or an asset in the folder shown; a right click on a folder opens it, makes something
inside it (New), or deletes it with everything in it — the editor asks first, and the files do
not come back with Undo. An asset is dragged from here onto a field that takes it and into the
viewport; a folder is dragged onto the header of a list field of a script and gives it every
asset of the kind of the list.

Play needs the scripts of the project. In a project where they were never built, Play offers to
build them; the CMake panel shows the build and the editor loads the result. Build Scripts
(Cmd/Ctrl+B) builds them at any time; a build that ends while the game plays is loaded when the
game stops.

**Play starts in the world on screen — or in the start world of the project.** The small arrow
next to Play opens its menu: **Play This World** and **Play from Start World**. Picking one
starts the game there, and Play (the button, F5) repeats the pick until you pick the other; the
tick in the menu says which. The game from the start world plays in the tab you are in — no tab
opens —, and Stop brings back the world of the tab as you left it: its selection, its camera.

The middle of a world tab is the World view (the editor camera, the selection, the gizmo) or
the Game (the main camera of the world, the game UI and the game input); the switch **World |
Game** next to Play goes from one to the other. Play shows the Game and gives it the keyboard;
Stop shows the World view. The game plays in the tab of its world: the tree and the inspector
show the playing copy while it runs, and Stop takes back whatever happened to it. While the World
view is shown during Play the game goes on — it is simulated and its UI lives — only its picture
is not drawn.

**The Game keeps the panels it was left with.** The tree, the inspector, the files and the
bottom panel are hidden and shown the same way while the game shows (the two buttons in the bar
of the tab, the buttons of the strip, ⌥⌘1, ⌥⌘0, ⌘0, ⌘J) — and what you hide around the Game comes back at Stop and is hidden again at
the next Play. Give the game the whole window once, and every Play has it; keep the inspector
beside the game to watch a field while it runs, and it stays there. The World view keeps its own
panels the same way. The output of a build that Play started goes away by itself when the build
has made the game; a build that failed leaves it, with the errors. From a tab that has the whole
window the build runs out of sight — the strip at the bottom says "Building the scripts…" — and
the game starts in that tab.

The CMake panel builds the C++ scripts of the project: **Configure** runs cmake again
(after a source file was added), **Build** compiles, **Clean** deletes the build folder so that
the next Build starts from nothing, **Stop** stops the build that runs. The game itself is
exported in a window of its own, **File → Export Game** ([Exporting a game](export.md)). What the scripts are
built with — the cmake, the generator (Ninja, Makefiles), the C and C++ compilers — is the
Toolchain section of the editor settings (the Toolchain button of the panel opens it); everything
is found on its own until you choose otherwise, and a change of the generator or of a compiler
cleans the build folder by itself. A file and a line that the output names — an error of the
compiler, a warning of cmake — are a link: a click opens the file there in the external editor
([Working with Zed and coding agents](zed-and-agents.md), "One file, one tab").

## Previews

The tab of a material or a model has a little viewport at its top. It is turned the way the
World view is:

- a two-finger swipe of the trackpad, or a drag with a mouse button, orbits the camera around
  the thing;
- the wheel, or a pinch, moves closer and farther;
- a double click returns to the first view.

A swipe that begins over the preview turns it; one that begins over the form scrolls the form,
also when the preview passes under the fingers. A material is shown on a sphere; the menu in the
corner of its preview puts it on a cube, a cylinder, a capsule or a plane. The Content Browser
and the asset fields show the same pictures small: a material, a model and a texture have a
thumbnail of their own.

## Forms

The inspector, the settings and the asset tabs are made of the same rows.

- **A number** is typed into its field, or changed by dragging: the label of its row is a handle
  (the cursor shows it), and so is the X / Y / Z letter of a vector. Shift makes the drag ten
  times coarser, Alt ten times finer. In a field, ↑ and ↓ step the value the same way. A double
  click on an axis letter resets that component (to 1 for a scale).
- **The label of a row tells what the field is**: hold the pointer over it.
- **A row that does not apply now is not shown**: the cutoff of a material that is not a cutout,
  the softness of a lamp without a cone.
- **A reference field** (an asset, an entity) is `[value | choose | clear]`: a click on the
  value shows where the thing is, a double click opens the asset (or selects the entity), an
  empty field opens the list, and a drop from the Content Browser or the Hierarchy sets it.
- **A component section** has a menu at the right of its title: Copy Values, Paste Values,
  Reset, Remove Component. The values travel as text — `{"pointLightComponent": {...}}`, the
  form of the world file — so they paste into another entity or another project, and a copy made
  while the game plays survives Stop: that is how a value tuned in Play reaches the world being
  edited.
- **Add Component** is a list with a search field; a component of a module is filed under the
  name of the module.

Every edit is a step of Undo; a drag is one step.

## Settings

File → Settings → Open Settings (⌘,) opens the Settings window. It stays over the editor without
covering the viewport's meaning: what is changed shows in the scene behind it.

- **Editor** — this machine: the theme, the fonts, the viewport, the external editor. Applied
  and saved at once.
- **Project** — `.Panda/project.json`: the start world, the rendering features, what a frame
  may cost (the shadow maps, the ambient occlusion, the occlusion volume, the distances of the
  terrain), the modules. Applied when saved: a bar with Save and Revert appears while there are
  unsaved changes, and ⌘S and ⌘Z act on this page while the window has the keyboard.
- **Keymap** — the keys.

A world has no settings: how it looks is the components of its entities (the sky, the sun, the
camera, the wind), in the inspector of its tab.

## Keymap

The Keymap page lists every command with its keys, where the key works (the entity commands —
only with the keyboard in the viewport or the Hierarchy) and whether the binding is the default
or yours. Type in the search field to find a command by its name or by a key. A double click on
a command (or Change Keys…) opens the recorder: press the keys, then Enter. If the keys already
run another command, the recorder says which; both stay bound, and the one that applies takes
the key. Reset returns the default.

The changes are a text file, `keymap.json`, next to the editor's `settings.json` (File →
Settings → Open Keymap File): a command id and its chords, only what differs from the defaults.

```json
{
    "camera.focusSelection": ["f", "z"],
    "world.play": ["cmd-enter"],
    "entity.rename": []
}
```

A chord is modifiers and a key joined by `-`: `cmd`, `ctrl`, `alt`, `shift`, then a letter, a
digit, `f1`…`f25`, `space`, `enter`, `escape`, `tab`, `backspace`, `delete`, `up`, `down`,
`left`, `right`, `home`, `end`, `pageup`, `pagedown` or a punctuation key. Several chords for
one command are alternatives; an empty list unbinds it. The ids are the ones the Keymap page
and the command palette show next to the names (`command` of the MCP server lists them).

## The files behind it

- A world is `Assets/*.world`: its entities and their components ([the format](world-format.md)).
- The settings of the project are `.Panda/project.json`; the settings of the editor and the
  keymap are JSON files of the user (File → Settings → Open Settings File, Open Keymap File).
- The Output panel says what the editor did and what went wrong, in sentences that name the
  file. The same lines reach a coding agent through the `logs` tool
  ([Working with Zed and coding agents](zed-and-agents.md)).
