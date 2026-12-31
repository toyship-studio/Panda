# PandaUI

PandaUI is a retained-mode UI library in C++20 for games, tools and applications: a tree of views
laid out by flexbox, by conditions or by hand, text, themes and a full set of controls. It is the UI of the
[Panda](https://github.com/toyship-studio/Panda) engine — the Panda editor is written in it, and so
are the interfaces of the games made with the engine — and it does not depend on the engine: the
library produces a draw list, and a backend draws it.

PandaUI lives in the Panda engine repository;
[toyship-studio/PandaUI](https://github.com/toyship-studio/PandaUI) is its read-only mirror. Issues
and pull requests go to the engine repository.

<img src="Gallery.png" alt="The PandaUI gallery: the same controls with the default look and with a game skin" style="width:1000px;"/>

## What it is

- **The API is that of UIKit.** `View`, `Label`, `StackView`, `Control` are `UIView`, `UILabel`,
  `UIStackView`, `UIControl`: a method has the name it has there and does what it does there —
  `addSubview`, `layoutSubviews`, `sizeThatFits`, `draw`, `hitTest`, `didMoveToWindow` —, and a
  view of one's own is a class derived from `View`. Who has made a screen for iOS reads one of
  PandaUI at sight, and what the headers leave unsaid the documentation of UIKit says.
- **Retained, not immediate.** A view is an object with a lifetime and a state. It is built once
  and changed where it changes; a parent owns its children. A window where nothing changed is not
  laid out and not drawn again.
- **Layout is chosen for each container.** Flexbox (Yoga underneath) is what every view has:
  direction, wrap, gap, padding, margin, grow and shrink, sizes in points or percent. A container
  may place what is in it by conditions between sides, middles and sizes instead — the Auto Layout
  of UIKit —, by frames given by hand, or by a layout of one's own, and one kind lies in another
  ("Layout"). A label measures its text, an image its texture, a scroll view its content.
- **Controls**: Button, Switch, Slider, Stepper, TextField (one line or many, selection,
  clipboard), NumberField, Combobox, SegmentedControl, ProgressView, ColorPicker, Menu and
  MenuButton, Popup, Modal and Dialog, Tooltip, ScrollView, StackView, ListView, CollectionView,
  TreeView, CollapsibleSection, PropertyRow, ImageView, Label.
- **Text**: one text layout for labels and fields, word wrap, fonts by family and weight with
  fallback, rasterized from TrueType files into atlases; a large title gets glyphs of its size and
  is as sharp as a label.
- **Animation is declared, not run.** A change made inside `animate(animation, [&] { … })` is
  made at once and shown on its way: frames the layout moved, views that were added, removed,
  hidden or collapsed, an offset, a scale, a rotation, the alpha, a color, a value of a view's
  own. A curve or a spring, once or over and over; a change made while another is on its way
  goes on from what is on the screen, and a completion says when it is over. A view that is
  scaled or turned is pressed where it is drawn. A section, a tree, a popup and a dialog of the
  library open and close by it.
- **Themes and skins.** Colors are tokens of a theme that can be replaced while the application
  runs (dark and light are built in). A control takes an appearance — nine-slice images,
  gradients, outlines, a font — so the same Button is an editor button and a button of a fantasy
  game.
- **Input is events**: mouse, touch and trackpad pointers, the keyboard with a focus chain, text
  input, drag and drop, files dropped from outside. A finger scrolls a list from anywhere in it,
  its text included: a tap puts the caret, a long press selects. The caret of the text being
  typed stays in sight. A double click is a double tap, and the menu of a row, a cell or a tab
  opens by the secondary button and by a finger held still.
- **Several windows**, each with a context of its own.
- **Described for automation**: every element names its role, label and state, so a test presses
  a control by what it is, not by a point of a picture.

## A first application

```cpp
#include <PandaUI/PandaUI.hpp>
#include <PandaUIGlfwOpenGL/Application.hpp>

#include <memory>
#include <string>

using namespace PandaUI;

class Counter final : public View {
public:
    Counter() {
        m_label = std::make_shared<Label>("Clicked 0 times");
        addSubview(m_label);

        auto button = std::make_shared<Button>("Click");
        button->setStyle(ButtonStyle::Accent);
        button->setOnClick([this](Button &) { m_label->setText("Clicked " + std::to_string(++m_count) + " times"); });
        addSubview(button);

        layout().setFlexDirection(FlexDirection::Column);
        layout().setAlignItems(Align::Start);
        layout().setPadding(24.f);
        layout().setGap(12.f);
        setBackgroundColor(ThemeColor::windowBackground);
    }

private:
    std::shared_ptr<Label> m_label;
    int m_count = 0;
};

int main() {
    GlfwOpenGL::Application application;
    if (!application.init({"Counter", 480, 240})) { return 1; }
    if (!application.loadFont("examples/fonts/Inter/InterDisplay-Regular.ttf")) { return 1; }
    Window::main().setRootView(std::make_shared<Counter>());
    return application.run();
}
```

## Layout

The view above gives a container its frame; the container chooses how what is in it is placed.

```cpp
// Flex, which every view has: what layout() says of the views.
card->layout().setFlexDirection(FlexDirection::Row);
card->layout().setGap(16.f);
field->layout().setFlexGrow(1.f);
actions->layout().setFlexGrow(1.f);

// By conditions: the field 96 wide on the left, the row of buttons takes the rest.
const LayoutItem box(card->layoutID()), input(field->layoutID()), row(actions->layoutID());
card->setChildLayout(ChildLayout::constraints({
    input.left() == box.left(),
    input.top() == box.top(),
    input.bottom() == box.bottom(),
    input.width() == 96.f,
    row.left() == input.right() + 16.f,
    row.right() == box.right(),
    row.top() == box.top(),
    row.bottom() == box.bottom(),
}));

// By hand: frames, as data.
card->setChildLayout(ChildLayout::manual({
    {field->layoutID(), Rect(0.f, 0.f, 128.f, 80.f)},
    {actions->layoutID(), Rect(144.f, 0.f, 176.f, 80.f)},
}));

// Flex again. The row of buttons was a Flex row all along, whatever placed it.
card->setChildLayout(ChildLayout::flex());
```

- The views stay the objects they are: the text, the focus and the selection of the field survive
  a change of the layout, and inside `animate` the change is shown on its way.
- A condition is `a (==, <=, >=) k * b + c` over `left`, `right`, `top`, `bottom`, `centerX`,
  `centerY`, `width`, `height`. It is required, or a preference:
  `(poster.width() == 120.f).withPriority(500.f)`. A stronger preference is never given up for any
  number of weaker ones.
- **Conditions that cannot be met move nothing.** The views stay where they were, and
  `card->getLayoutDiagnostic()` says why: `Conflict`, `Ambiguous` (the conditions leave a choice,
  and the library makes none for you), `InvalidInput`, `LimitExceeded`, `OwnerConflict`.
- The conditions of a container name the container, its subviews and, through a subview whose own
  layout is `ChildLayout::manual()`, what is in that one.
- A layout of one's own is a class derived from `LayoutStrategy` with two methods, `measure` and
  `arrange`, given to a view by `ChildLayout::custom`.

The solver works without a view, a window or a renderer:

```cpp
const LayoutItem area(1), badge(2);
const LayoutSolution solution = solveConstraints(
    {{area.id, Rect(0.f, 0.f, 320.f, 80.f)}}, {badge.id},
    {badge.right() == area.right() - 12.f, badge.centerY() == area.centerY(),
     badge.width() == 2.f * badge.height(), badge.height() == 24.f}
); // solution.rects[0] is (260, 28, 48, 24)
```

## The folder

| | |
| --- | --- |
| `include/PandaUI`, `src/PandaUI` | The library: the target `PandaUI`. `Core` (View, Control, events, themes), `Elements` (the controls), `Layout`, `Rendering` (text, fonts, the draw list), `Runtime` (Context, Window, overlays). |
| `backends/glfw-opengl` | The target `PandaUIGlfwOpenGL`: PandaUI on GLFW and OpenGL 3.3 for Windows, Linux and macOS. `Renderer` draws a draw list and owns the textures; `Application` adds the windows, their events, the cursors, the clipboard, the fonts and the loop. |
| `backends/fern-miren` | The target `PandaUIFernMiren`: PandaUI on the window and render libraries of the Panda engine, Fern and Miren — Metal, Direct3D 11 or OpenGL. The backend of the engine itself, of its editor and of its games; it needs nothing else of the engine. `Platform` feeds a context with the events of a window, `Renderer` draws a draw list into a view of Miren; `shaders` are its two programs in HLSL. |
| `examples/gallery` | The gallery as a library (`PandaUIGallery`): every element with a live example, one section per file in `src/Sections` — the place to see how an element is used. |
| `examples/gallery-glfw-opengl` | The gallery in a window of its own on the backend above: one `Main.cpp`, the start of an application of your own. |
| `examples/fonts` | The faces the examples load: Inter Display and JetBrains Mono. |
| `bindings` | PandaUI for other languages: a description of the API read from the headers, a C ABI made from it (the target `CPandaUI`), a Swift module and a Rust crate over that. Built only when asked for — see "Other languages". |
| `examples/hello-swift` | A screen written in Swift, in a window of the GLFW and OpenGL backend. |
| `Smoke` | The checks that need no window: `PandaUISolverSmoke`, the solver of the conditions built by itself, and `PandaUISmoke`, the layouts on trees of views. |
| `Vendor/stb_truetype` | The font rasterizer, one header. |

## Building

PandaUI needs CMake 3.22 or newer and a C++20 compiler (MSVC 2022, GCC 11, Clang or Apple Clang).
The folder builds on its own. stb_truetype and the OpenGL loader of the backend are in the folder;
GLM, Yoga and GLFW are fetched from their repositories at pinned tags when it is configured, and
the example fetches two stb headers the same way. On Linux the backend needs the X11 and OpenGL
development packages (Debian and Ubuntu: `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev
libxi-dev libxext-dev libgl1-mesa-dev`); `-DGLFW_BUILD_WAYLAND=ON` builds GLFW for Wayland as
well.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/examples/gallery-glfw-opengl/PandaUIGalleryGlfwOpenGL
```

The example takes `--section <title>` to open on a section of the list, and `--screenshot
<file.png>` to draw the gallery in a window nobody sees, write the picture and leave — the picture
above was made so.

In another CMake project, add the folder or fetch the mirror. By default only the library is
built there; the options bring the rest:

```cmake
include(FetchContent)
set(PANDAUI_BUILD_BACKENDS ON) # the GLFW + OpenGL backend
FetchContent_Declare(PandaUI GIT_REPOSITORY https://github.com/toyship-studio/PandaUI.git GIT_TAG main)
FetchContent_MakeAvailable(PandaUI)
target_link_libraries(MyApp PRIVATE PandaUIGlfwOpenGL) # or PandaUI alone, with a backend of your own
```

| Option | Builds | On by default |
| --- | --- | --- |
| `PANDAUI_BUILD_BACKENDS` | `backends/glfw-opengl` | when the folder is the top-level project |
| `PANDAUI_BUILD_FERN_MIREN` | `backends/fern-miren`; fetches Miren, which brings Fern, when the project has no such target | never: only where it is asked for |
| `PANDAUI_BUILD_EXAMPLES` | the example applications, with the backends and the gallery they need | when the folder is the top-level project |
| `PANDAUI_BUILD_GALLERY` | the gallery library alone, for an application that shows it itself | when the folder is the top-level project |
| `PANDAUI_BINDINGS` | `bindings`: `c` — the C ABI, `swift` — the Swift module with it, `rust` — the Rust crate with it | never: only where it is asked for |
| `PANDAUI_BUILD_SMOKE` | `Smoke`: the two checks of the layout | when the folder is the top-level project |

A project that already has the targets `glm`, `yogacore`, `glfw` or `glad` keeps its own: PandaUI
fetches only what is missing.

## Other languages

The library is C++; a program in another language reaches it through one C ABI and a module of
its language over it, both generated from a description of the public API. Nothing of this is
built, or asks for a tool, unless `PANDAUI_BINDINGS` names it.

```sh
cmake -S . -B build -DPANDAUI_BINDINGS=swift -DPANDAUI_BUILD_BACKENDS=ON
cmake --build build --parallel
./build/examples/hello-swift/PandaUIHelloSwift
```

```swift
import PandaUI

@MainActor
public func makeScreen() -> View {
    let label = Label(text: "Hello")
    let button = Button(title: "Turn")
    button.addAction(for: .primaryActionTriggered) { _ in
        View.animate(withDuration: 0.6) {
            label.transform = label.transform.rotated(by: .pi / 2)
        }
    }
    let screen = StackView(arrangedSubviews: [label, button])
    screen.axis = .vertical
    screen.spacing = 24
    screen.alignment = .center
    return screen
}
```

A view of one's own is a subclass there too — `override func draw(_ rect: Rect)`,
`override var intrinsicContentSize: Size`.

`-DPANDAUI_BINDINGS=c` builds the C ABI alone (`CPandaUI/CPandaUI.h`, C99), for a language that
has no module here yet, or that reads the headers of C itself. The window stays the host's: C++
code that takes the root view from the other language. What is exported, the conventions of the ABI, the Swift module and how a language
is added are in [`bindings/README.md`](bindings/README.md). It needs Python 3.8 and a Clang to
read the headers; the Swift module is built by `swiftc` on macOS, and elsewhere a project
compiles its sources with a Swift target of its own.

## A backend of your own

PandaUI knows nothing of a window system or a graphics API. A backend does four things; the one in
`backends/glfw-opengl` is about a thousand lines and is the reference.

1. **Feeds a context with events.** A `PandaUI::Context` is the UI of one window. The backend
   tells it the size of the window in points and the scale of the display
   (`updateViewportSize` — every frame, if that is simpler: a size the context has already
   changes nothing), and passes on what the window reports: `handlePointerDown`, `Up`,
   `Move`, `handleScroll`, `handleKeyDown`, `Up`, `handleTextInput`, `dropFiles`. Key codes are
   those of GLFW.
2. **Steps it and draws.** `Context::update(deltaTime)` returns true when the UI changed and a new
   draw list was built; otherwise the frame on the screen is still right. A draw list
   (`Rendering/DrawList.hpp`) is vertices, 32-bit indices and commands; a command is a range of
   indices with a texture, a clip rectangle, a rounded mask and one of two primitives — textured
   triangles, or a rounded rectangle from its distance field. Two small shaders draw everything,
   with straight alpha blending and no depth. The clip is in the points of the list, as the
   vertices are: the backend makes it the scissor of the draw, in the pixels it draws into, and
   skips a command whose clip has nothing in sight.
3. **Owns the textures.** PandaUI holds abstract `TextureHandle`s. The backend makes a texture
   from RGBA8 pixels — for the font atlases (`FontAtlas::createFromMemory` takes the function) and
   for the images of the application — and finds it by the handle when a command names it.
4. **Lends the rest of the system**: the cursor a context asks for (`getCurrentCursor`), the
   clipboard (`setClipboardHooks`), and — for more than one window — a `WindowHost`, so
   `PandaUI::Window::create` opens a native window.

## On Fern and Miren

`backends/fern-miren` does the same four over the window and render libraries of the Panda engine,
[Fern](https://github.com/toyship-studio/Panda/tree/main/Fern) and
[Miren](https://github.com/toyship-studio/Panda/tree/main/Miren), on Metal, Direct3D 11 and
OpenGL. The engine, its editor and the games made with it draw their UI with it, and it links
nothing of the engine but those two libraries, so an application that draws with Miren takes the
same code:

```cmake
set(PANDAUI_BUILD_FERN_MIREN ON)
FetchContent_MakeAvailable(PandaUI)
target_link_libraries(MyApp PRIVATE PandaUIFernMiren) # PandaUI, Miren and Fern come with it
```

```cpp
#include <PandaUIFernMiren/Platform.hpp>
#include <PandaUIFernMiren/Renderer.hpp>

PandaUI::FernMiren::Renderer renderer;  // one for the application
renderer.init(textured, rounded);       // the two programs, see below
PandaUI::Context context;               // one for a window
PandaUI::FernMiren::Platform platform;
platform.init(window, context);         // a Fern::Window: its size and scale, the cursor, the clipboard

// A frame.
Fern::pollEvents();
Fern::EventQueue *queue = Fern::getEventQueue();
while (Fern::Event *event = queue->poll()) { platform.handleEvent(event); }
queue->reset();
context.update(deltaTime);
renderer.render(context.getDrawList(), Miren::addView({.viewport = pixelsOfTheWindow}));
Miren::frame();
```

`Renderer` alone draws a list into any view — a window, a texture, a part of either: the list
covers the viewport of the view, wherever in its target that is — for a program that feeds its
contexts itself (`translate` of `Platform.hpp` turns one event of Fern into one of PandaUI).
Shaders and pixels given to it change hands with the call: the renderer releases them, also when
it refuses the call.

Miren takes shader text in the language of the graphics API of the build, and the backend takes
its two programs cooked: `Renderer::init(Miren::ProgramCreate textured, Miren::ProgramCreate
rounded)`. Their source is `backends/fern-miren/shaders` — `ui` and `ui_sdf`, a vertex and a
fragment stage each, in HLSL. Direct3D 11 takes that text as it is; for Metal and OpenGL it is
cooked by what cooks the other shaders of the application — slangc to SPIR-V and SPIRV-Cross from
there, as the engine does (the "Shaders" section of the Miren readme). The backend compiles no
shaders and keeps no cooked copies.

## Status

PandaUI changes with the engine and gives no promise of a stable API yet. What UIKit has and
PandaUI does not: view controllers, gesture recognizers, attributed texts, a scroll view that
turns pages. Known gaps besides: anti-aliased fills of arbitrary shapes, virtualization of long lists, input methods (IME), and a bridge from the
elements to the screen reader of a system.

## License

PandaUI is licensed under the MIT License: [LICENSE.txt](LICENSE.txt).

What comes with the folder keeps its own license: stb_truetype in `Vendor/` (MIT or public domain,
the end of the header), the OpenGL loader generated by glad in `backends/glfw-opengl/Vendor/glad`
(public domain, with the Khronos platform header under its notice), and the fonts of the examples —
Inter and JetBrains Mono, both under the SIL Open Font License 1.1 (`examples/fonts/*/LICENSE.txt`).
GLM (MIT), Yoga (MIT), GLFW (zlib) and the stb headers of the example (MIT or public domain) are
fetched when the folder is built and are not part of it; so are Miren and Fern (MIT) for the
backend on them.
