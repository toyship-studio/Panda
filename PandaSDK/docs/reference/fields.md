# Fields

A field is a variable of a script: the inspector edits it, the world keeps its value.

| A field holds | In C++ |
|---|---|
| a number | `int`, `float` |
| an entity | `EntityHandle` |
| a world | `WorldHandle` |
| an asset | `TextureHandle`, `MaterialHandle`, `MeshHandle`, `FontHandle`, `AudioClipHandle` |
| a list of any of these | `std::vector<…>` |

```cpp
class Menu : public Bamboo::Script {
public:
    std::vector<Bamboo::WorldHandle> levels;
    float delay = 1.f;

    PANDA_FIELDS_BEGIN(Menu)
    PANDA_FIELD(levels)
    PANDA_FIELD(delay)
    PANDA_FIELDS_END
};
REGISTER_SCRIPT(Menu)
```

## Rules

- **The value is in the world.** The `= 1.f` of the code is a note for the reader: a field the world
  does not have is zero.
- **A name is an identity.** A renamed field starts anew.
- **An asset comes from a field**, never from a number or a path in the code. The export finds what
  a game uses by its fields. To choose among several, publish a list.
- `handle.id()` is a number for a log or a save file. It becomes a handle again by looking for it in
  the list the script was given.
- An edit in the inspector reaches the running script at once.

## For tools

The editor writes the fields of every script to `.Panda/scripts-manifest.json` when it loads them:
take the `fieldId` of a [world file](world-file.md) from there.

```json
{ "scripts": [{ "name": "Menu", "scriptFields": [
    { "fieldId": 123456789, "name": "levels", "type": "world", "list": true }
] }] }
```
