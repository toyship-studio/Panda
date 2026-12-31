# PandaUI

A retained-mode UI library for games, tools and applications: a tree of views, a layout chosen for
each container, events instead of polling, draw data as the result. Code: `PandaUI/`; every element with a live sample:
`PandaUI/examples/gallery` (the editor shows it under Help → UI Gallery).

- The library knows nothing of Panda, Miren, Fern or a window. What joins it to them is a backend
  ("Backends").
- Only universal elements go in. What knows an entity or an asset lives in `PandaEditorKit` or in
  `PandaEditor/src/UI`. A new element gets its sample in the gallery.

## UIKit is the reference

**Whoever makes interfaces for iOS finds a thing under the name they know, and it does what they
expect.** Before a public name is given, UIKit is asked (Core Animation about a layer, SwiftUI about
an animation): the same word, meaning, default, coordinates and moment of a call. A difference is a
decision and stands below; one that does not is a mistake.

- The names are those of UIKit without `UI`: `View`, `Layer`, `Window`, `Control`, `Button`, `Label`,
  `ImageView`, `StackView`, `ScrollView`, `CollectionView`. Not by the name: `TextField` is also
  `UITextView` (`setNumberOfLines(0)`), a table is a `CollectionView` with a list layout or a
  `TreeView`, `UIColor` is `ThemeColor`, an alert is a `Dialog`, a popover is a `Popup`.
- What is set can be read: a setter comes with its getter, or Swift has no property. Where the C++ name
  does not become the Swift one by itself, `PandaUI/bindings/api/rules.json` says it.
- **Coordinates are of two kinds.** A view's own (`getBounds()`): the frames of its subviews, `draw`,
  `hitTest`, a caret; those of a scroll view start at its content offset. The window's: the position of
  an event and of a drag, the place of a popup. `PointerEvent::locationInView` and
  `convertPointToView` go between them.

What differs, and why:

- The layout of a container is flexbox unless another is chosen for it; conditions are one of them,
  not the only way (`pandaui-layout.md`). `setFrame` places a view by hand, out of the flow.
- `layoutSubviews` is told after the layout has given the frames, the innermost view first.
- The renderer has no current color, font or path: each call says its own.
- There are no view controllers, no gesture recognizers and no delegates: a screen is a view, a click
  counts itself, what happened is told to a closure.
- The events are of a pointer: a mouse has a hover, buttons and a wheel.
- The look of a widget is a value, for one or for all of them ("Look"), not a tint.
- `setCollapsed` takes a view out of the layout, `setHidden` keeps its place. `isShown` is neither.

Not there: paging and indicators of a scroll view, secure fields, kinds of keyboards, attributed text.

## Structure

- A parent owns its children. A view put into itself or into its own subview is refused: a circle has
  no end for whoever walks it.
- `Context` is one UI: the root, the overlays, the passive layers above them, the focus, the layout and
  the draw list. `Window` is a window over a context.
- **Size.** A view says `intrinsicContentSize`, or `sizeThatFits` when it depends on the room. A view
  that says a size and has subviews is one item for the layout around it, and its subviews are laid out
  in the size it gets.
- **Layout.** How the subviews of a view are placed is chosen for each view: `pandaui-layout.md`.
- What `layoutSubviews` changes is laid out in the same update, a limited number of times.
- A UI at rest draws nothing. A view whose picture changed says `setNeedsDisplay()`.
- `CollectionView` and `TreeView` make only the rows in sight, `ListView` makes them all.

### Text

- One `TextLayout` serves labels and fields. Text is UTF-8 and an index is a byte (`Core/Utf8.hpp`).
- A face is an atlas (`FontAtlas`): Latin, Cyrillic, punctuation, the symbols of the interface
  (`UI_SYMBOLS` in `Font.cpp`). A missing character comes from the fallback chain, then "?". Larger
  sizes get pages of their own when the atlas knows its font.
- A line breaks at spaces and after the joints of names and paths, never at a no-break space. That
  space is as wide as the face has it, so a monospaced face keeps its columns.
- What measures and what draws read the same glyph (`FontAtlas::resolveGlyph`): the caret stands where
  the text is.

### Input

- The topmost view under the pointer gets the press, where it is drawn, transforms included. A disabled
  view still is what the pointer is over and passes on what it does not take;
  `setUserInteractionEnabled(false)` takes a view out with all in it.
- **A finger scrolls from anywhere.** The press goes to what is under it at once; after ten points of
  movement the scroll view that can go that way takes the finger, and what was pressed is cancelled. A
  view that works with a moving finger keeps it (`View::keepsTouch`: a slider, a color picker).
- A finger focuses when it is lifted and only if it stayed a press, so a swipe brings no keyboard up.
  A finger held still selects a word or asks for the menu.
- The menu of a view is one request, by the secondary button or a held finger (`View::contextMenu`).
- The context counts clicks, by the times of the events, not of the frames.
- **Typed text goes to a `TextInput`**, a protocol beside `View`, not into it. The base view keeps only
  what any view may answer. The caret in focus stays in sight.
- A wheel goes to the scroll view around when the inner one is at its end; a finger does not.

### Drawing

- A window whose picture changed makes all its commands anew. Dirty regions are not worth it yet.
- A transform (`setOffset`, `setScale`, `setRotation`) changes where a view is drawn and pressed, not
  the layout and not its own coordinates.
- A clip that is rounded or turned is cut by the mask of the command. A command has one: of several
  such clips the innermost is exact.
- **The draw list of a frame has a fixed size** (`Rendering/DrawList.hpp`). A view whose geometry grows
  with the data limits itself.

## Look

- A color is a token of the theme (`ThemeColor::border`), resolved at every draw: a view follows a theme
  with no code. `resolve()` is for a value needed at once, never for storing. `themeChanged` is for what
  was derived from the theme.
- Sizes come from `Core/Style.hpp`: `Radius`, `Spacing` on a grid of four, two `Shadow`s; all else is
  flat. A button takes its height from `ButtonSize`, not from the layout.
- **The look of a widget is its appearance struct** (`ButtonAppearance`, …). `defaultAppearance()` is
  the look of all that are made from now on, `setAppearance` of one. A game sets its skin once at start.
- Fonts have roles, `FontFamily::Sans` and `Mono`; the host binds them.

## Animation

```cpp
animate(Motion::standard, [&] { body->setCollapsed(true); });
animate(Animation::spring(0.4f, 0.2f), [&] { card->setScale(1.2f); }, [&] { /* at rest */ });
```

- **A change is made at once; what is drawn follows it.** The layout, the hit test, the focus and the
  elements read the views as they are, never as they are drawn. A UI where nothing moves pays nothing.
- `animate` shows on their way: frames of the layout, transforms, alpha, the background and the border
  color, `Animated<T>` values, views that come and go (`Transition`). The rest is set at once.
- Changes add up as in UIKit: one made on the way starts from what is on the screen, with its speed.
- The completion is called once, from `Context::update`, when nothing of the change is on its way. It
  has no "finished" flag, and it is not called when its window is gone: capture weakly.
- A view that makes its changes later keeps the `Transaction` for as long as that work takes, not in a
  member.
- What left is a picture of it: the view may be destroyed at once.
- `setAnimationsEnabled` and `setAnimationSpeed` are of the process.

Not there: keyframes, the speed of a finger handed to a spring, stopping a motion where it is, a
cross-fade of content, a reload of a `CollectionView` by its items.

## Overlays: popup and modal

- **`Popup`** does not block and has an anchor; a click outside or Escape closes it: menus, pickers.
- **`Modal`** blocks the window under a dimmer; `Dialog` is its card with a title, a body and buttons. An
  action runs its handler, then the dialog closes. A form that is not valid disables the main button;
  it does not refuse to close.
- `Context::modals()` is the only place that presents modals and owns them. Closing one closes what was
  opened over it.

## Elements: what a UI test sees

- A view describes itself (`View::describeAccessibility`): a role, a label, a value. A new control
  overrides that one method. A view without a role is a container and no element.
- An id (`setAccessibilityIdentifier`) is for what a label cannot tell apart.
- `accessibilityTree(context)` is a snapshot of what is shown, with frames and the part a press reaches.
- A path names an element: `centerDock/tab:world.world`, segments at any depth, each an id, else a label, else
  a role; `role:name` and `name[2]` tell equals apart.
- A row that is not made yet is named by the data (`titleForItem`) and scrolled to
  (`revealAccessibilityElement`).
- The library only describes. The MCP server of the editor reads it (`editor-mcp.md`); a screen reader of
  a system does not yet.

## Backends

A backend feeds a `Context` with the size and the events of its window, draws its list when `update`
says there is a new one, owns the textures behind the handles, lends the cursor and the clipboard.

- **`backends/fern-miren`** (`PandaUIFernMiren`) is the backend of the engine, the editor and the games.
  It links PandaUI and Miren and nothing of `Panda`. `Platform` is one context on one window, `Renderer`
  the drawing. The engine gives it the two cooked programs (`Panda/UI/UIPrograms.hpp`).
- Two hosts stand on it: `EditorUI` in the editor and `GameUI` for a game, whose contexts live in the
  script bundle and cross the ABI as draw data and events.
- **`backends/glfw-opengl`** (`PandaUIGlfwOpenGL`) needs nothing of the engine. It runs the standalone
  gallery: `examples/gallery-glfw-opengl`, `--section <title>`, `--screenshot <file>`.
- A change of the draw list, of the events or of what the two programs draw is a change of both backends:
  HLSL in one, GLSL in the other.
- The folder builds alone, as its mirror does. A dependency is fetched only when its target is not there.
- Static libraries of the script bundle are built with position-independent code.

Other languages reach the library through `PandaUI/bindings` ([its README](../PandaUI/bindings/README.md)
and `bindings.md`): a public member added to an exported class needs its rule there.

`PandaSmoke` holds what no picture shows: presses, fingers, carets, animations, the safe area.
`PandaUISmoke` and `PandaUISolverSmoke` hold the layouts, with no window and no GPU.

## Open items

- `backends/glfw-opengl` has run on macOS only. `backends/fern-miren` has no example outside the engine
  and no tool of its own to cook its programs for Metal and OpenGL.
- The opacity of a group as one picture and layers kept on the GPU: only if a measurement asks. A
  moving UI costs a fraction of a millisecond a frame.
- Antialiased fills, tall modals that scroll, a virtual `ListView`, input methods, screen readers.
