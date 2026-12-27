# Keys

Every command has a name in the palette and takes any key you like.

## Find

| Keys | |
|---|---|
| <kbd>⇧⌘P</kbd> | a command, by name |
| <kbd>⌘P</kbd> | an entity of the world or an asset of the project |
| <kbd>⌘F</kbd> | an entity in the tree, a file in the Content Browser |
| <kbd>⌘,</kbd> <kbd>⌘K</kbd> | the settings, the keymap |

## World

They work while the world or its tree has the keyboard: click there first.

| Keys | |
|---|---|
| <kbd>1</kbd> <kbd>2</kbd> <kbd>3</kbd> | move, rotate, scale |
| <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> | fly |
| <kbd>F</kbd> | bring the selection into view |
| <kbd>⌘D</kbd> | duplicate |
| <kbd>⌘C</kbd> <kbd>⌘X</kbd> <kbd>⌘V</kbd> | copy, cut, paste. Entities travel as text, into another project too |
| <kbd>F2</kbd> <kbd>⌫</kbd> | rename, delete |
| <kbd>⌘A</kbd> <kbd>Esc</kbd> | select everything, nothing |

## Run and save

| Keys | |
|---|---|
| <kbd>F5</kbd> <kbd>⇧F5</kbd> | Play, Stop |
| <kbd>⌘B</kbd> | build the scripts |
| <kbd>⌘S</kbd> <kbd>⌥⌘S</kbd> | save the tab, save everything |
| <kbd>⌘Z</kbd> <kbd>⇧⌘Z</kbd> | undo, redo |

## Window

| Keys | |
|---|---|
| <kbd>⌘0</kbd> | the files |
| <kbd>⌥⌘1</kbd> <kbd>⌥⌘0</kbd> | the tree, the inspector |
| <kbd>⌘J</kbd> | the panels at the bottom |
| <kbd>⇧Space</kbd> | the panel takes the whole window, and back |
| <kbd>⌘W</kbd> | close the tab |

## Your own keys

Double-click a command on the Keymap page and press the keys. The changes are a text file (**File →
Settings → Open Keymap File**) with only what differs from the defaults; an empty list takes the
key away.

```json
{
    "camera.focusSelection": ["f", "z"],
    "world.play": ["cmd-enter"],
    "entity.rename": []
}
```

- Modifiers: `cmd` (Ctrl on Windows and Linux), `ctrl`, `alt`, `shift`.
- Keys: a letter, a digit, a punctuation mark, `f1`…`f25`, `space`, `enter`, `escape`, `tab`,
  `backspace`, `delete`, `up`, `down`, `left`, `right`, `home`, `end`, `pageup`, `pagedown`.
- The names of the commands stand next to them in the palette and on the Keymap page.
