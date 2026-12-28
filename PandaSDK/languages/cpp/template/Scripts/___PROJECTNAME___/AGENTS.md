# The scripts of ___PROJECTNAME___: C++

The scripts of the game are C++ classes in `src/`, built with the headers of the PandaSDK:
`Bamboo/*` (the game API, scripts and their fields) and `PandaUI/*` (the interface of the game).
When each method is called and what a field may be: PandaSDK `docs/reference/scripts.md` and
`docs/reference/fields.md`.

```cpp
#include <Bamboo/Script.hpp>
#include <Bamboo/Bamboo.hpp>

using namespace Bamboo;

class MoveScript : public Script {
public:
    float speed = 2.f;
    EntityHandle target;
    std::vector<TextureHandle> frames;

    PANDA_FIELDS_BEGIN(MoveScript)
    PANDA_FIELD(speed)
    PANDA_FIELD(target)
    PANDA_FIELD(frames)
    PANDA_FIELDS_END

    void update(float deltaTime) override;
};

REGISTER_SCRIPT(MoveScript)
```

- A class that derives from `Bamboo::Script` and is named by `REGISTER_SCRIPT` is a script: its
  name is the `name` of the script in a world. After a source file was added: `build` with
  `action: "configure"`.
- `PANDA_FIELD` publishes a member: the inspector shows it and a world keeps it. A field is an
  `int`, a `float`, a handle (`EntityHandle`, `TextureHandle`, `MaterialHandle`, `WorldHandle`,
  `FontHandle`, `MeshHandle`, a handle of a module such as `AudioClipHandle`) or a `std::vector`
  of one of them. The world is the only source of its value: the initializer of the member is
  not used.
- `getEntity()` is the entity the script is on. The methods to override: `start`, `fixedUpdate`,
  `update`, `lateUpdate`, `beginCollisionTouch`, `endCollisionTouch`, `beginSensorOverlap`,
  `endSensorOverlap`, `onApplicationFocus`, `onApplicationPause`, `shutdown`.
- The interface of the game is views of PandaUI, a library made after UIKit: its classes, their
  names and what they mean are those of UIKit. The root view is given to the window in `start`
  and taken back in `shutdown`: `PandaUI::Window::main().setRootView(view)`. A screen, a view of
  one's own and how the look is changed: PandaSDK `docs/reference/interface.md`, `own-view.md` and
  `look.md` next to it.
- A library the scripts use is added in the `CMakeLists.txt` of this folder,
  `target_link_libraries(Scripts PRIVATE <library>)`: the editor and the exported game build the
  scripts by it. A static one: an export does not copy a dynamic library into the game.
- `.clangd` (the root of the project) points a language server at `cmake-build-debug`, which the
  first build writes. `format.sh` formats the sources by `.clang-format`.
