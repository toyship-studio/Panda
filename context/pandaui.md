# PandaUI

A retained-mode UI library for games, editor tools and standalone applications. Its API is that of
UIKit ("UIKit is the reference", below), not of an immediate-mode ImGui. Code: `PandaUI/` (structure: `Core`, `Elements`,
`Layout`, `Rendering`, `Runtime`); the gallery is `PandaUI/examples/gallery/` — a library of pure
PandaUI the editor shows in a tab (Help → UI Gallery) and the standalone example runs on a backend.
The folder is complete without the engine, the way Dear ImGui is: `PandaUI/backends/` draws it
and feeds it events — on GLFW and OpenGL for an application that stands on nothing of the engine,
on Fern and Miren for the engine itself and for whoever draws with Miren —, `PandaUI/examples/`
are applications on a backend, and `PandaUI/Readme.md` is the front page of its mirror
("Backends" below).

## Principles and independence

- The UI is a tree of stable objects with lifetime and state. Layout follows the Yoga model.
  Input is events, not polling. Rendering produces draw data, and the backend decides how to draw
  it.
- The library (the target `PandaUI`) does not depend on Panda, Miren, Fern or Foundation, does
  not log, and stores abstract texture handles. What joins it to a window and to a graphics API
  is a backend: a target of its own in `PandaUI/backends/`, which the library never links.
- **Universality.** Only universal elements go into the library (Button, Switch, TextField,
  Combobox, TreeView, Menu, Popup and so on). Editor-specific widgets (those that know about
  Entity, Asset or ScriptFieldType) live in `PandaEditor/src/UI/` (namespace `Editor`: panels in
  `UI/Panels/`, widgets in `UI/Widgets/`) and in `PandaEditorKit`. Every new universal primitive
  must have a demonstration in the gallery.

## UIKit is the reference

The API reproduces UIKit: whoever makes interfaces for iOS finds a thing under the name they
know, and it does what they expect of it. The rule is for what is added as well. Before a public
name is given, UIKit is asked — Core Animation about a layer, SwiftUI about an animation —: the
same word, the same meaning of the number, the same default, the same coordinates, the same
moment of a call. What UIKit has no word for gets one in its manner. A difference is a decision
and is written below; one that is not there is a mistake.

C++ says a property as `setAlpha` / `getAlpha`; Swift has it as UIKit writes it —
`view.alpha = 0.5`, `button.setTitle("Play", for: .highlighted)`, `view.convert(point, to: other)`,
a view of one's own as `class Dial: View`. Where the C++ name does not become the Swift one by
itself, the table of names says it (`names` in `bindings/api/rules.json`; `bindings/README.md`):
a function of UIKit that is added gets its line there. What is set can be read: a setter comes
with its getter, or Swift has no property.

| UIKit | PandaUI |
|---|---|
| `UIView` | `View`: the frame, the bounds and the center, `transform`, `alpha`, `isHidden`, `tag`, `backgroundColor`, `clipsToBounds`, the subviews and their order, `setNeedsLayout`, `layoutIfNeeded`, `layoutSubviews`, `intrinsicContentSize`, `sizeThatFits`, `sizeToFit`, `didMoveToSuperview`, `didMoveToWindow`, `draw`, `setNeedsDisplay`, `hitTest`, `pointInside`, the conversions, the first responder |
| `CALayer` | `Layer`: the corners, the border, the gradient, the picture, `masksToBounds`, `opacity`, and the shadow by its properties — `shadowOpacity` is 0 unless set, so a color alone casts none |
| `UIWindow` | `Window`, over the `Context` that has its state |
| `UIControl`, `UIControl.Event` | `Control` with its three states — `isEnabled`, `isSelected`, `isHighlighted`, each open to a control of one's own —, `ControlEvent`: told by the user, not by a value the code sets |
| `UIButton`, `UILabel`, `UIImageView`, `UIStackView`, `UIScrollView`, `UISwitch`, `UISlider`, `UIStepper`, `UISegmentedControl`, `UIProgressView`, `UIColorWell` | the same names without `UI` |
| `UITextField`, `UITextView` | `TextField`, of one line or of many (`setNumberOfLines(0)`) |
| `UITextInput` | `TextInput` |
| `UICollectionView`, its layout, its data source | `CollectionView`, `CollectionViewLayout`, `CollectionViewDataSource` |
| `UITableView` | `CollectionView` with a list layout; `TreeView` where rows have rows; `ListView` for a few |
| `UIColor` | `ThemeColor` — a color of the theme, which follows it, or a plain `Color` |
| `UIFont`, `UIEdgeInsets`, `CGAffineTransform` | `Font`, `EdgeInsets`, `AffineTransform` |
| the current graphics context, `UIImage.draw(in:)`, `draw(at:)` of a string | `UIRenderer`, the renderer of the context: `drawRect`, `drawRoundedRect`, `drawLine`, `drawImage`, `drawText`, … |
| `UIView.animate`, `performWithoutAnimation` | `animate`, `withoutAnimation` ("Animation", below) |
| `UIAlertController`, a presented controller | `Dialog`, `Modal`, presented by `ModalManager` ("Overlays", below) |
| a popover, a menu | `Popup`, `Menu`, `View::contextMenu` |
| a drag and a drop interaction | `prepareDrag`, `canAcceptDrop`, `performDrop` of a view |
| `accessibilityIdentifier`, the label, the value | the same ("Elements", below) |

**Coordinates** are of two kinds, as there, and a method of a view has its points in the first
unless it says "of the window".

- A view's own: `getBounds()`, from its top left corner. In them are the frames of the subviews,
  what `draw(bounds)` draws, the points of `hitTest`, `pointInside` and `prepareDrag`, the caret
  of a text. They know nothing of where the view is, nor of what scales and turns it or a view
  above it. Those of a scroll view — and of a collection and a tree, which are ones — are the
  coordinates of its content: the bounds start at the content offset. So the frame of an item is
  the same however far the list is scrolled (`frameForItem`: of any item, in sight or not), and
  `scrollRectToVisible` takes a rectangle of the content.
- The window's, as it is seen: the `position` of an event and of a drag, the same for every view
  it comes to; the point a menu is asked for at; the place a popup opens.

`PointerEvent::locationInView(this)` brings an event into the view that handles it.
`convertPointToView`, `convertPointFromView` and the same two of a rectangle go between any two
views of a window; null in the place of a view is the window. `getWorldFrame()` is where the view
is seen: the box around it when it is turned.

**What differs, and why.**

- The layout is flexbox, not constraints: a view stands in the flow of its superview, and
  `layout()` says how much it takes and how it stretches. `setFrame` and `setCenter` place one by
  hand, out of the flow, and the frame is read back at once as it was set — on whole points, as
  every frame is. An edge that names several sides sets each of them, and of two values of a side
  the one set last is in force.
- `layoutSubviews` is told when the layout has given its frames, the innermost view first: by then
  the subviews have theirs, and what it places by hand it places over them. Nothing has to be
  called for the layout itself to happen.
- What a view draws has its color in each call (`drawRect(rect, color)`): the renderer keeps no
  current fill, line or font, and has no path.
- There are no view controllers. A screen is a view (`Window::setRootView`), a modal is presented
  by the manager of its window.
- The events are of a pointer (`pointerDown`, not `touchesBegan`): a mouse has a hover, buttons and
  a wheel. There are no gesture recognizers: a click counts itself, a long press and a menu are
  asked of the views under the finger, a list takes the finger that moves ("Input", below).
- What happened is told to a closure, not to a delegate or a selector: `setOnValueChanged`, a data
  source as a structure of functions, in which what a list has no use for is left out.
- The look of a widget is a value (`SwitchAppearance`), its own or of all that are made
  (`defaultAppearance()`): a game has a skin, not a tint.
- The content insets of a scroll view are its padding: `layout().setPadding`.
- `setCollapsed` beside `setHidden` (out of the layout, as a hidden view of a `UIStackView` is),
  `themeChanged`, `hoverChanged`, `focusChanged`, `Combobox`, `NumberField`, `PropertyRow`,
  `CollapsibleSection`: UIKit has no such thing, or another one under the name.

Not there yet: the paging and the indicators of a scroll view, a secure field and the kinds of a
keyboard, an attributed text.

## Structure

- `View` is the base retained object. `Layer` is the visual layer (a light CALayer: background,
  opacity, clip, corner radius, border, shadow). The opacity is of the view with everything in
  it — its text or picture and its subviews: `View::render` pushes it onto the renderer
  (`UIRenderer::pushOpacity`), which scales the alpha of every primitive drawn until the pop
  (shapes that overlap inside the view show through each other: the view is not composited as
  one picture). Fonts: a context resolves family × weight (`Context::getFontAtlas`); a pair that
  is not there is asked of the host once (`setFontLoader`) before it falls back — the UI of a
  game rasterizes the weights of its default font as its texts first use them, at 40 px on a
  dense screen and 20 px on a plain one (`Bamboo::UI::WindowRegistry`); the editor registers all
  of its faces at its start. A view that draws something of its own overrides
  `draw(Rect bounds)` and draws into the renderer of its context (`Context::getRenderer`), in its
  own coordinates; when its picture is another one it says so — `setNeedsDisplay()` —, because a
  UI at rest draws nothing. What a view draws with (`Rendering/UIRenderer.hpp`) is written with
  the types of the library — a rectangle of the renderer has a `Point` and an `AffineTransform`,
  not a vector and a matrix of GLM —, so a view written in another language draws with the same
  calls (`bindings/README.md`).
  `Control` is the interactive layer: the pointer tracked, the actions, and the states. It is put
  into each of the three by its own setter — highlighted while a press is on it —, and the setters
  are virtual, so a control of one's own that looks otherwise in one of them overrides that one
  (`controlStateChanged` hears of all, of the hover and the focus too).
  `Context` is the state of one UI context: it owns the root, the overlays, the passive layers
  above them — views of the size of the window that take no pointer: the tooltip, the caption
  of a drag —, the layout and the draw list. `Window` is the window abstraction over a context.
  A parent owns its children; lifetime is expressed by the tree.
- Layout: flex, padding, margin, gap, grow, intrinsic sizes. A Label measures text, an ImageView
  its texture, a ScrollView takes its content size from its subviews. Hard-coded sizes are a design
  decision only.
- The size a view asks for (`src/PandaUI/Core/ViewSize.cpp`) is said as in UIKit:
  `intrinsicContentSize()` by what it shows, and `sizeThatFits(room)` when that depends on the room
  there is; the layout asks for the second, which answers with the first unless a view says
  otherwise. `NO_INTRINSIC_METRIC` in a direction leaves it to the subviews. A view that has
  subviews may say a size too — a button larger than its title needs —, and starts from what its
  base class answers. Yoga asks only a node with no children for its size, so such a view is one:
  its subviews lie in a box of their own, laid out in the size the view got
  (`ViewInternal::content`). Which views these are is found out by asking, once, before the first
  layout of a view and after `invalidateIntrinsicContentSize()`: a view that answers with another
  size than its subviews need says its own. A plain container costs nothing by it after that.
- What a layout changes in `layoutSubviews` — a frame set by hand, a size asked for again — is laid
  out in the same update, before the frame is drawn: the pass is repeated while a view asks for it
  (`Context::LAYOUT_PASSES`, a limit for views that never agree).
- The tree is a tree: a view put into itself, or into a view it holds, is refused with
  `std::invalid_argument` in every build. A circle would have no end for whoever walks it.
- Text: one `TextLayout` serves Label (`numberOfLines`) and TextField (0 means multiline). Text is
  one of the most important and complex parts of the library. A line ends at a space, or after a
  joint of a name or a path (`_`, `/`, `\`, a hyphen not before a digit, a point before a letter:
  `blocks_ | albedo.png`, `nightstand. | gltf`), the mark staying on the line; a word with no
  such place is cut where the line is full. A no-break space — U+00A0, and the narrow U+202F a
  system puts into the time and the date it formats (`10:41 AM`, `2026 г.`) — is a space a line
  never ends at. It is as wide as the face has it, and in a face without the character as wide
  as the space of that face: its own gap, not the glyph of another face, so a monospaced face
  keeps its columns (JetBrains Mono has no U+202F). Nothing is drawn for it, a line cut for its
  ellipsis leaves no space of either kind before the dots, and a word of a field ends at it (a
  double click). What measures a text and what draws it read one entry of the atlas
  (`FontAtlas::resolveGlyph`), so the caret of a field stands where the text is drawn;
  `PandaSmoke` ("a no-break space in a text") holds this on the two bundled faces. Every text is
  UTF-8 and an index into a text is an index of a byte; one internal header reads and writes it
  (`src/PandaUI/Core/Utf8.hpp`), and a byte that starts no character is drawn, and counted, as
  "?". An atlas holds what `FontAtlas::rasterizeFromMemory` packs of a face: Latin
  (U+0020–U+00FF), Cyrillic (U+0400–U+052F), the punctuation of U+2010–U+2027, the symbols of
  hints and hotkeys, the minus sign (U+2212) and U+202F, in the smallest picture they fit into.
  It is drawn at one size; a text drawn more than a quarter larger than that takes the glyphs of
  larger pages of the face — twice, four, eight times the size, to 160 pixels, 128 characters a
  page, each made when a text first needs it — when the atlas knows where its font is
  (`FontAtlas::setSource`; the fonts of a game do, the ones of the editor have no text that
  large). Only the drawing chooses a page: the layout reads the atlas. A character the face lacks
  comes from its fallback chain (`FontAtlas::setFallback`); one outside those sets, or one nobody
  has, is drawn as the "?" of the face.
- Input: pointer events that know their type (mouse, touch, pen), hover, scroll, key, text input,
  focus, pointer capture. Hit testing is in the core (`View::hitTest`): the topmost view under
  the pointer takes it — where it is drawn, a scaled or turned view too.
  `setUserInteractionEnabled(false)` takes a view out with everything in
  it — a label or an icon inside a control; `setPassesPointerThrough(true)` takes out the view
  alone and leaves its subviews theirs — a layer that only places controls over something else,
  where the pointer between the controls belongs to what is behind the layer. A disabled view
  (`setEnabled(false)`) is not taken out: it takes no input and no focus, and nothing in it
  does, but it is still what the pointer is over — its tooltip shows, and a press on it reaches
  nothing behind it; what it does not take goes on to the views above it (a click on a disabled
  button of a row is a click on the row). The focus owner is in `Context`, with a Tab chain;
  modifiers travel in `PointerEvent` and in `ScrollEvent`. A `ScrollEvent` is a wheel, a
  two-finger swipe of a trackpad (`isTrackpad`) or a pinch (`magnification`: the share the
  fingers moved apart by; the delta is zero then). A swipe belongs to the view that took its
  first event (`Context::handleScroll`): what moves under the pointer while it lasts — a form
  scrolling a viewport under the fingers — does not take the rest of it.
  The hover is of the mouse alone (`Context::getHoveredView`): a finger hovers nothing, and on a
  phone no control looks hovered and no tooltip shows. It is found anew after every layout, since
  the views move under a mouse that stands still.
  A press knows which one in a row it is (`PointerEvent::clickCount`: 2 — a double click or a
  double tap). The context counts it, for a mouse and a finger alike: a press of the same kind
  within 0.35 s of the last and near it — 5 points for a mouse, 20 for a finger — is the next of
  the chain; a finger that became a drag ends it. The time is that of the events
  (`PointerEvent::timestamp`: the moment the system noted, which the host hands on), not of the
  frames they were handled in, so a double click made while a frame was long is one. The speed
  of a flick is measured by it too. A control compares no times itself: a row is
  activated, a tab pinned, a word taken by the count. `PointerEvent::isPrimaryButton` is the
  press that acts — a finger, or the main button of a mouse.
  The menu of a view is one request, however it is made (`View::contextMenu`): the secondary
  button of a mouse, or a finger held still for half a second (`Context::LONG_PRESS`). The views
  from the one under the pointer up are asked, nearest first; one that has a menu shows it and
  answers, and the press is over with that. A view answers only when it has a menu, so a
  secondary button no view answers is a press like any other (a viewport turns its camera with
  it), and a held finger nobody answers stays the press it was. Before the menu a held finger is
  offered as a long press (`View::longPress`): a view that does something with it takes the
  finger from there on, as a text field does. A view that works with the finger it was pressed
  with (`keepsTouch`) gets neither. The rows of a tree, the cells of a collection, the tabs, a
  property row answer by their menu callbacks; there are no gesture recognizers to set up.
  `PandaSmoke` ("what a press reaches") holds the rules of the disabled view and of the menu.
  A finger scrolls a list from anywhere in it: the press goes to what is under the finger at
  once (a button highlights), and once the finger moved 10 points (`TOUCH_SLOP`) the views from
  it up to the root are offered the finger, nearest first (`View::takesTouch`) — a `ScrollView`
  that can go the way the finger went takes it, and what had the press gets
  `interactionCancelled` (a button lets go without its action). So a row that only goes sideways
  leaves an up-and-down drag to the list around it. The list wins over a button on purpose: a
  plain `UIScrollView` leaves the finger to a control that already has it
  (`delaysContentTouches`, `touchesShouldCancel(in:)`), and a list of buttons scrolls there only
  from a quick swipe. A view that works with the moving finger keeps it (`View::keepsTouch`: a
  slider, a text field selecting, the color picker, a split divider) whichever way the finger
  goes, so a slider in a list on a touch screen holds an up-and-down drag too
  (UIKit hands the view the gesture, `gestureRecognizerShouldBegin(_:)`, and its slider refuses
  only a swipe along it from the thumb); when such a list comes, `keepsTouch` gets the movement
  as `takesTouch` does. A finger that comes down on a list
  still moving (a point a frame or faster) stops it and presses nothing. A mouse drags a list
  only from its background, at once, as before. `PandaSmoke` ("a finger in a scroll view")
  holds these rules.
  A finger gives the focus when it is lifted, and only if it stayed a press: one a scroll view
  took focuses nothing, so a swipe over a form brings no keyboard up and takes none away. (A
  mouse focuses at its press.)
  A finger on a `TextField` says what it is after the down. Lifted within the slop it was a tap:
  the caret goes there (a second and a third tap take the word and the line, as clicks do). Held
  still for half a second (`View::longPress`) it selects the word under it and goes on selecting
  by words — from then on the field keeps it. Moved first, it is neither: the list around the
  field takes it, the caret and the selection stay as they were. A note of a screen and more in
  a list scrolls from anywhere in its text. A mouse selects from its press.
  The caret of the focused text stays in sight (`Context::revealCaret`, `TextInput::caretRect`):
  after the layout of the frame every scroll view above the field moves as little as it takes
  (`ScrollView::scrollRectToVisible`). A text field asks for it when its caret moves — typing,
  deleting, the arrows, a tap, taking the focus; the context does it by itself when a layout
  takes a caret that was in sight out of it (the window got lower, a keyboard came up, what is
  above the text grew). A caret the user scrolled away from is left where it is. `PandaSmoke`
  ("a finger on text in a scroll view") holds these rules.
- Text input: a view that takes typed text is a `TextInput` (`Core/TextInput.hpp`, the
  `UITextInput` of UIKit). It derives from it next to `View`, as `TextField` does; `View` itself
  has nothing of text. The context asks the view that has the focus (`Context::focusedTextInput`):
  what the user types goes to it and to no other view (`insertText` — a key is an event of the
  focus chain, typed text is not), a key it leaves starts no hotkey, and its caret (`caretRect`)
  is kept in sight. A text input of one's own gets all of this by deriving, and what an input
  method will ask — the selection, the marked text — is added there, not to `View`.
- TabView: `setEmptyView` is what the content area shows while there is no tab (a hint, a way
  to open something). A tab is dragged within its bar, to any bar of its drag group, or not at
  all (`TabDrag`). Choosing a tab gives the keyboard focus to its content
  (`focusSelectedContent`; a click on a tab does it), and coming back to a tab is coming back to
  the place: the focus goes to the view of that content that had it last
  (`Context::lastFocusedInside` — the context remembers the views that had the focus, so the
  place stays with the content wherever that is moved), and nothing is scrolled. A tab
  that did not have the focus yet gives it to the first view that takes it, to a text field only
  when there is nothing else: choosing a tab is not the wish to type. A content that is to take
  the focus as a whole — a form, a panel that only shows — is focusable itself. A tab answers a
  finger as it answers the main button: a tap chooses it, a second tap is its double click.
- ScrollView: its subviews are its content, as of a `UIScrollView`, and `layout()` of the view lays
  them out — the padding, the gap, the direction —, in an area as wide as the view and as long as
  they need, but no shorter than the view: what fits may be centered in it or fill it, what does
  not scrolls. For Yoga that area is a node inside the node of the view. `contentOffset` is kept
  within its bounds, and the pull past an end (`overscrollOffset`) apart from it; the bounds of the
  view start at the sum, and that is the whole of scrolling — no view is moved and nothing is laid
  out for it. `setOnScroll` hears of every move, whatever made it. The overscroll is nonlinear, a
  spring takes it back, a throw goes over into a bounce. A drag lets
  the content go with the speed of its last tenth of a second — by the time of its events, so a
  screen that tells of a finger twice as often throws it no farther —, and the content slows down
  as that of a `UIScrollView` does (`decelerationRate` `.normal`); a finger that stood still
  before it was lifted throws nothing. Content that comes to its end gives the spring there the
  speed it came with, so it bounces alike at any frame rate. macOS momentum
  events must be told apart and muted where they break the bounce. Scroll views in one another
  chain: a view at its end leaves a new turn of the wheel (a new swipe of the trackpad) to a
  scroll view around it that can still go that way — a list inside a page scrolls the page once
  it shows its last row; a swipe that began in a view stays there, and with nobody around to
  take it the pull past the end is the view's own bounce. A finger is not chained: the view under
  it bounces. A scroll view that is not laid
  out — the content of a tab that is not the selected one has no size — measures nothing and
  keeps its offset: it is where it was when it is shown again. Its content does not count for its
  size (a panel fills the room its parent gives). `setSizesToContent(true)`
  turns that around for one axis, as a box of a web page with `overflow: auto`: the content takes
  part in the layout (the view is a Yoga scroll box: the content is measured at its whole length),
  the view is as long as it and gives way (flexShrink 1) to a parent with less room or a max size
  of the view itself — only what does not fit scrolls. A popover or a dialog of a length nobody
  knows in advance is made of it: the card of the Display popover has a max height of 100% of
  its popup, that is the window.
- Rendering: `UIRenderer` has a rectangle, a rounded one and its border, a gradient, a shadow, an
  image (also one stretched between its caps), a line with round ends, a triangle and a text,
  each given its color; and the clips, the transforms and the opacities pushed around them. It
  assembles the draw list (`PrimBuffer` holds the geometry of a shape). A window whose picture
  changed anywhere makes all of its draw commands anew: that is acceptable, do not complicate
  things with dirty regions ahead of need.
- A view is drawn apart from where the layout put it by its transform: `setOffset` (the knob of a
  switch, a card that follows a finger), `setScale`, `setRotation` (degrees clockwise), about
  `setTransformAnchor` — a point in shares of its size, its center unless set —, or the three as
  one, `setTransform`. With everything in it, with no layout pass, and with the views around it
  staying where they are: the `transform` of a `UIView`, kept as the properties it is made of (a
  view that has none pays nothing), so in an animation each goes on its way and a turn goes the
  short way round. A skew is no part of it. The view's own coordinates know nothing of it: it is
  applied where a view meets the window, in both directions. The renderer applies it to what is
  drawn (`UIRenderer::pushTransform`, on the vertices — a draw command knows nothing of it; the
  place of an untransformed view is only added to what it draws), and `View::hitTest` takes a
  point of the superview back through the transform of the view. So a view measures, draws and
  answers a press as it always does, and is pressed where it is seen. A view scaled to nothing is
  not drawn and takes no input.
- A clip under a transform: one that keeps the axes (a scale) turns the clip into the scissor of
  what the rectangle becomes; a rounded clip, and any clip under a rotation, is cut by the mask
  of the draw command, which carries the way back to where the rectangle is straight
  (`DrawCommand::Mask::toLocal0`, `toLocal1`). A command has one mask: of clips inside each
  other the innermost that needs one cuts exactly, and those above it by the box around them —
  a turned card inside another rounded clip may show past the outer corners.
- The draw list of a frame has a fixed size (`MAX_VERTICES_COUNT` / `MAX_INDICES_COUNT` in
  `Rendering/DrawList.hpp`, asserted when geometry is written): the backend copies it whole into
  the transient buffers of the frame. Those are shared by every list of the frame and by the rest
  of what the frame draws, so the cap of one list does not promise room for all: the backend on
  Miren asks what is left first, and a list that does not fit is not drawn (the log says so
  once). A view whose geometry grows with the data limits itself.
  The editor's viewport helper lines (collider outlines, tool halos) are such a view: only what is
  in view, detail by the size on screen, and the overlay fills the list at most to a half,
  dropping the tail of the lines, which come ordered by importance.
- Forms: `PropertyRow` is a label and an editor. A filling editor (a field) starts at a fixed
  label column, so the fields of neighboring rows align; an editor that keeps its own size is
  placed by what it is — a `Switch` goes to the right edge and the label takes the rest of the
  row (`PropertyRowPlacement::Trailing`), anything else stays at the start of the field column.
  A filling editor that has a least width (`Layout::setMinWidth`: the well of an asset) goes
  under the label, the whole width of the row, in a form too narrow for the two in a line — the
  row is a wrapping one (`Layout::setFlexWrap`, the lines centered by `setAlignContent`, their
  gap `PropertyRowAppearance::wrapGap` through `setRowGap`); an editor without one shrinks with
  the row as before.
  A row may carry a description under its title and a tooltip over it. A row whose editor is a
  `NumberField` scrubs it: the label is a drag handle (`NumberField::beginScrub` / `scrub` /
  `endScrub`; a pixel is a hundredth of the value, never more than a hundredth of the range,
  and the value lands on round numbers). `NumberField::setStepValue(1)` makes a field of whole numbers.
  A number field reads arithmetic as Unity, Godot and Blender do — "2*3", "(1 + 0.5) / 4", a
  comma as a decimal point ("1,5") — and takes the value when the expression is whole
  (`NumberField::evaluate`; `PandaSmoke`, "arithmetic in a number field").
- `View::setHidden` keeps the place of a view in the layout; `setCollapsed` takes it out. The
  two are states of their own and neither undoes the other: `isHidden()` and `isCollapsed()`
  say what was set, each its own, and `isShown()` what they come to — the view is neither. A
  view shown or not with its place given up is collapsed — not hidden with its display set by
  hand, and not taken out by the display of its layout alone (`layout().setDisplay`): the context
  would go on updating such a view, give it the focus by Tab and list it among the elements of
  the window.
- The safe area of a window is said by its host (`Context::setSafeAreaInsets`). Every view of the
  window, an overlay too, hears of a change (`View::safeAreaInsetsDidChange`, as `themeChanged`),
  and a `SafeAreaView` pads itself by the insets: when they change and when it joins a window.
  No desktop shows it; `PandaSmoke` ("the safe area of a window") holds it.
- Drag and drop with the mouse is one part of a context (`src/PandaUI/Runtime/DragSession`): a
  press that moved 5 points becomes a drag when a view, from the pressed one up, gives a payload
  (`View::prepareDrag`); the nearest view under the pointer that accepts it (`canAcceptDrop`)
  hears `dragEntered` / `dragUpdated` / `dragExited` and gets the drop (`performDrop`); Escape
  ends the drag with no drop. The payload holds the drag, the views do not — its source and its
  target may leave the tree while it lasts. The caption at the cursor (`DragPayload::ghostText`)
  is a passive layer of the context.
- A tree opens and closes a whole branch with Alt (Option) — a click on the arrow or ←/→, as in the
  Finder (`TreeView::setBranchExpanded`).
- `ListView` tells a row that was chosen (`setOnItemActivated`: a click, `activateSelected`)
  from a selection that only moved (the arrows): a palette picks on the first.
- Several contexts and windows are supported; the single-window path stays simple.
- Large data: `CollectionView` and `TreeView` are virtualized (only visible cells exist);
  `ListView` is a simple non-virtualized list. One cell whose data changed is bound again without
  a reload — `CollectionView::reconfigureItem(index)`, `TreeView::reconfigureItem(item)` (a
  picture that arrived for a row on screen). The rows of a `TreeView` are of one height, which may
  change while it shows its data (`setRowHeight`: a list the user zooms) — the row at the top
  stays at the top, the rows on screen are bound again, the model is not walked.
- A `Combobox` whose list is longer than its dropdown shows (`maxVisibleRows`) is searched: the
  dropdown opens with a search field that has the keyboard — typing filters the choices (one that
  starts with the text first, then one that has it), the arrows walk them, Enter takes one, the
  first Escape takes the text back. The card keeps the size of the whole list while it is filtered:
  the field does not move under the typing, and a dropdown that opened above the box (no room
  below) does not jump below it. The pickers of the editor keep their size the same way.
- Files dropped onto the window from the file manager are a drop of the type "files" with their
  paths (`DragPayload::files`): `Context::dropFiles` gives it to the nearest view under the point
  that takes it (`canAcceptDrop` / `performDrop`); a host on Fern calls it for `FilesDropped`.
  `DragInfo::locationInView` is the place of a drag in the view that asks, and
  `CollectionView::indexForItemAt` and `TreeView::itemAt` name the item at such a point — of the
  whole content: whether the pointer is over the list at all is asked first (`pointInside`).
- A view that takes a drop INTO an item (a folder) marks it while the drag is over it:
  `CollectionView::setDropHighlightItem`, `TreeView::setDropHighlightItem` draw the drop border
  of the appearance (`dropBorder`, `dropBorderWidth`) around that cell or row; -1 (null) takes it
  away. What is a target is decided by the view that takes the drop — the collection only draws.
- A tree whose drag payload depends on what is dragged — files of several kinds — fills it itself
  (`TreeDataSource::fillDragPayload`, as `CollectionViewDataSource::fillDragPayload`); the tree is
  still the source, and it reparents only a payload of its own drag type.

## Animation

A change of the UI is made at once, and what is drawn follows it. The code of an application
says what changes, by which animation, and — where something follows — what comes after; it runs
nothing itself and keeps no state of a motion.

```cpp
animate(Motion::standard, [&] { body->setCollapsed(true); });
animate(Animation::spring(0.4f, 0.2f), [&] { card->setScale(1.2f); }, [&] { /* it is at rest */ });
```

- **What a view is, and what is drawn of it.** A view has its frame from the layout, its offset,
  scale, rotation and alpha, the colors of its layer, its place in the tree — the model.
  Everything but the drawing reads the model and nothing else: the layout, hit testing, the
  focus, the elements of a UI test. So a press during a transition goes to where the views are,
  not to where they are still drawn, and a view that left takes no input though it is still
  seen. What is drawn differs from the model only while something moves it (`Presentation`,
  `src/PandaUI/Runtime/Animator.hpp`): a view at rest has none, and a UI where nothing moves
  costs what it did.
- **`animate(animation, changes, completion)`** (`Core/Animation.hpp`) is the one entry (the
  `UIView.animate` of UIKit). A function and no method of a view: it serves the views of every
  window alike, and which views change is said by the changes. The layout of every context is
  brought up to date before the changes — what was changed earlier is not animated —, the
  changes are made, and the layout pass after them is the animated one. Shown on their way: the
  frame the layout gives a view that was shown and stays shown; `setOffset`, `setScale`,
  `setRotation` and `setAlpha`; the background and the border color of a layer; a value of a
  view's own kept as `Animated<T>`; a view that comes or goes — `addSubview`, `insertSubview`,
  `removeSubview`, `setHidden`, `setCollapsed`, an overlay or a passive layer of the context.
  Everything else — a text, an image, a gradient, a corner radius, a border width, a shadow — is
  set at once. A view new to the layout comes as a whole: nothing in it moves from a frame it
  had before. An `animate` inside another one gives its changes its own animation. A view that
  is in no window, or has no frame yet, takes every change at once: a row of a list is bound to
  another item out of the window and put back, and nothing of what it showed before moves.
  Inside a layout pass or a draw, and with the animations off, `animate` is just its changes.
- **What comes after.** `completion` is called once, when nothing of the changes is on its way:
  every run they started is over or was taken over by a later change, every view that left is
  drawn no more, everyone who kept the `Transaction` has let go. It is called from
  `Context::update` — after the deferred tasks and after the draw —, never from inside a layout
  or a draw and never before `animate` returns: with nothing to wait for (the animations are
  off, the animation takes no time, nothing changed) it is the next update, and
  `Context::isAnimating()` is true until then, so a host that draws on events makes that update.
  A chain — a completion that starts the next change — therefore goes on a step per update at
  least. The update may be that of another window than the one that changed: a completion takes
  the context from its views. It has no "finished" flag: a change interrupted by another one is
  over like any other, and what the user sees then is the later change. It is not called when
  what it still waited for went with its window: a window destroyed with the views on their way,
  an overlay on its way out or the task that kept the `Transaction` leaves nothing to be called
  (a level of a game that is closed with its UI). What may be gone by then is captured by a weak
  pointer.
- **`withoutAnimation(changes)`** (the `performWithoutAnimation` of UIKit) makes the changes at
  once whatever `animate` it is called in: what is set inside is not shown on its way, and a
  view that comes or goes there does so with no transition, its own animation or not — a screen
  put back as it was left. `Context::layoutIfNeeded()` called inside places at once what the
  changes moved in the layout.
- **`Transaction`** is the `animate` being run, for a view that makes its changes later.
  `Transaction::current()` inside the call; `isAnimated()`; `perform(changes)` afterwards makes
  changes as a part of it — by its animation, and its completion waits for them. It is kept only
  as long as that work takes — by the task that does it (`Context::postDeferred` runs at the
  start of the next update, whatever is hidden by then), not by a member of a view that may
  never be asked again: a kept transaction holds its completion back. `TreeView` makes its rows
  this way, and the removal of an overlay keeps the one it was asked in.
- **`Animation`** is a description — how long, and how it moves on the way —, a value like a
  color: a timing curve (`linear`, `easeIn`, `easeOut`, `easeInOut`, `curve` — the cubic Bézier
  of CSS and of `CAMediaTimingFunction`) or a spring (`spring(response, bounce)`), `delayed`,
  `repeated(count, autoreverses)` and `repeatedForever(autoreverses)`. A repeated one ends where
  the change put the view; one repeated forever goes on until the same property of the view is
  set again — inside an `animate` or not —, and that change starts from what is drawn (a mark
  that pulses is stopped by setting its scale). The two the library uses are tokens of
  `Core/Style.hpp`: `Motion::quick` (what appears and disappears: a popup, a tooltip, the knob
  of a switch) and `Motion::standard` (what opens and closes and moves its neighbours: a
  section, the rows of a tree).
- **Changes add up.** A value that goes from A to B is at B at once, and a run is added that
  draws it `A − B` away and decays to nothing by the animation; what is drawn is the model plus
  every run still on its way (the additive animations of UIKit). A change made while another is
  on its way therefore starts from what is on the screen, with the speed it has: a section
  closed while it opens turns back from where it is. Colors add up with their alpha multiplied
  in, so one that comes out of nothing keeps its hue.
- **A value of a view's own** (`Core/Animated.hpp`). A view that draws from a number of its own
  — the share of a bar, the angle of an arrow, the color of a mark — keeps it as
  `Animated<T>` (a float, a `Point`, a `Size`, a `Rect`, a `Color`; the custom animatable
  property of a `CALayer`, the `animatableData` of SwiftUI): a member made with its view
  (`Animated<float> m_progress{*this, 0.f}`), set where a plain field was set, read by the logic
  as `value()` and drawn from `presented()`. Its runs are runs of its view: what takes the view
  out of its window, or away, ends them. `ProgressView` keeps its share so, and a tree row and
  the header of a section the turn of their arrow.
- **`Transition`** (`View::setTransition`) is how a view comes and goes: what it differs by,
  while it is away, from the view in its place. `automatic()`, the default: a view in the flow
  of a row or a column that is collapsed, added or removed inside an `animate` opens and closes
  along it, and its neighbours move with it; anything else — a view hidden in its place, placed
  by hand, an overlay — fades. `fade()`; `move(offset)` — from, and to, a place away from its
  own (from behind an edge of a superview that clips); `scale(factor)` — from, and to, that
  many times its size, about the anchor of its transform; `reveal(from, to)` — uncovered by a
  clip that goes from one rectangle of the superview to another (the rows a tree opens under a
  row); `none()`. They add up — `fade().combined(scale(0.9f))` —, and the two ways may differ:
  `asymmetric(coming, going)`. `with(animation)` gives the transition an animation of its own:
  the view comes and goes by it with no `animate` around it — a tooltip, a popup, a dialog.
- **What left is a picture.** The moment a view goes, what it looks like is recorded — its part
  of a draw list (`Animator::takePicture`, `UIRenderer::drawList`) — and the picture is drawn in
  its place, under the clip, the shift, the scale and the opacity of its transition, until that
  ends. A removed view may be destroyed at once: the picture belongs to its superview, of a
  layer to the context. A hidden or collapsed view that is shown again before its picture is
  gone goes on from it; a removed view added again comes as a new one while its picture leaves.
  A picture holds the handles of its textures, not the textures: one destroyed in those tenths
  of a second is drawn as a backend draws a handle that is gone.
- **The order of subviews** changes without taking a view out: `insertSubview(view, index)` puts
  a subview of the same view at another place, and it stays what it is — in the window, with its
  state. Inside `animate` the rows of a stack go to their new places by it.
- **One animator per context** (`Animator`, owned by `Context`) holds every run and every
  picture and moves them on in `Context::update`, by the clock of the context; `update` answers
  true while something moves, and `Context::isAnimating()` says so between frames to a host that
  draws only on events. The `animate` calls being run and the completions that wait are of the
  process: the UI is one thread. It is the render server of Core Animation without what a system
  needs it for: no thread and no process of its own — the UI thread makes every frame here
  anyway, so a second owner of the tree would bring its locks and copies and buy nothing —, and
  no layers kept on the GPU: while something moves the draw list of the window is made anew,
  which the editor does in a fraction of a millisecond.
- **The elements.** A `Switch` moves its knob and changes the color of its track with it
  (`SwitchAppearance::animation`). A `CollapsibleSection` opens and closes by
  `CollapsibleSectionAppearance::animation` when its header is used; `setExpanded` from code is
  at once unless it is called inside an `animate`. A `TreeView` opens and closes a row by
  `TreeViewAppearance::animation` — the arrow, the keys, a branch with Alt —, and `setExpanded`,
  `setExpandedItems` and `reloadData` called inside an `animate` are shown by it too: the rows
  follow their items, the rows of a branch are uncovered and covered together under the row
  that opened it, and rows that come from outside the window slide in. The arrow of a row and of
  a section turns. `ProgressView::setProgress` inside an `animate` fills on its way. `Popup`,
  `Tooltip` and `Modal` fade in and out (`TooltipAppearance::fade`, `ModalAppearance::fade`). A
  control animates what it changes itself and calls the application outside of it: what a
  callback changes is at once unless the callback asks otherwise.
- **The switches** are of the process, like the theme: `setAnimationsEnabled(false)` makes every
  `animate` just its changes and every transition at once — for a program that reads the window,
  for a user who wants no motion; `setAnimationSpeed(0.1f)` runs every animation ten times
  slower, to look at it. The editor has a setting (Settings → Editor → Appearance → Animations),
  shows no motion in an unattended run, and takes `--animation-speed <factor>`
  (`context/architecture.md`, "Editor: the MCP server").
- **What it does not do.** No keyframes: a motion of several legs is a chain of completions, or
  changes with `Animation::delayed`. A spring is not handed the speed of a finger, what is drawn
  of a property cannot be read, and a motion cannot be stopped where it is — a drag that hands a
  card over to a spring starts it at rest. No cross-fade of a content that changes (a text, an
  image): two views and their transitions do it. A view on its way is drawn between two layouts
  with its content as the layout after the change made it (a text wrapped as at the end). Views
  that pass each other keep the order of the subviews. The opacity of a view scales the alpha
  of every primitive in it, so shapes that overlap show through each other while it fades
  (`Structure`, above). `CollectionView` and `ListView` show a reload at once; the panes and the
  tabs of the editor do not move. What changes by itself with time — the caret, the inertia of
  a scroll, a progress bar without a value — is the state of its view in `update`, not an
  animation of a change.
- `PandaSmoke` holds what no picture shows. "An animated change": the change is in the layout
  at once and drawn on its way, one turned back goes on from what is drawn, a removed view is
  drawn to the end of its transition and nothing of it is kept, and with the animations off the
  same code shows its result at once. "What comes after an animated change": the completion is
  called once and only when nothing of the change is on its way — not while a run goes, not
  while somebody keeps its `Transaction` —, by the next update with the animations off, never
  when the window it waited for is destroyed first, and a change inside `withoutAnimation` is at
  once. "A press on a view with a transform": such a view
  is pressed where it is drawn, and is handed the press and the way of a drag in its own
  coordinates. The UI tests of the editor run with the animations off; they pass with them on,
  at any speed, because they read the model.

## Overlays: popup and modal

Overlays live in `Context` (drawn over the root and hit-tested first; while an overlay exists Tab
is locked inside the top one and accelerators are silent). There are two primitives with different
contracts:

- **`Popup`** is NON-blocking and anchored (to a button or the cursor point); a click outside or
  Escape closes it. Use it for menus, the combobox list, pickers and quick in-place input. Show it
  with `context->addOverlay(popup)`. A text field inside may keep the first Escape
  (`TextField::setClearsOnEscape`: with text it clears the text and consumes the key, empty it
  lets the key go up) — a search field is cleared before its popup closes.
- **`Modal`** is BLOCKING: a dimmer over the whole window plus centered content; the UI under it
  receives no input. A click on the dimmer closes it only with
  `setDismissesOnOutsideClick(true)` (pickers); Escape closes it by default.
  **`Dialog : Modal`** is the standard card "title / message / body / buttons": `setBody(view)`
  takes any form; `addAction(title, role, handler)` calls the handler BEFORE closing, and the
  dialog closes after any action; the roles are `Cancel` (Escape), `Default`, `Primary` and
  `Destructive` (the latter two fire on Enter when the button is enabled). Form validation is
  `setEnabled()` on the main button (returned by `addAction`), not a refusal to close.
- **`ModalManager`** (`Context::modals()`) is the ONLY place that presents modals: `present(modal)`,
  `dismiss`, `dismissAll`, `isPresenting()`, `top()`. It holds the stack and the ownership, so the
  caller keeps no pointer and removes no overlay by hand. Closing a lower modal closes everything
  above it and the popups opened from it (a combobox list inside a dialog form).
  `Modal::dismiss()` is safe from a button callback inside the modal (the overlay is removed
  deferred); `onDismiss` is called once.
- A popup and a modal fade in and out ("Animation", above): an overlay that was removed is gone
  from the context at once — the focus, the pointer and the elements no longer know it — and
  what it looked like fades over the window.

Buttons take their size from `ButtonSize` (Regular for forms and dialogs, Small for dense panels,
height 24), not from `layout().setHeight`: fields that do not fit a forced height squash the
header box. A single-line `Label` is centered vertically even when the box is lower than the line
(clamping to the top is kept for multiline text only).

## Elements: what a UI test sees

A UI test does not look at a picture and does not click at coordinates: it finds a control by
what it is and reads what it shows. PandaUI gives that the way UIKit does — an identifier, a
label, a value and the traits — and nothing of it costs a view that is not asked.

- **What a view says about itself** (`Core/Accessibility.hpp`). `View::describeAccessibility`
  fills a `role` ("button", "textField", "toggle", "property", "section", "tab", "row", "cell",
  "menuItem", "dialog", …), a `label` (the text it shows: the title of a button, of a row; a
  button of an icon alone goes by its tooltip), a `value` (the text of a field, "on" / "off",
  "expanded" / "collapsed", the number of rows of a tree), `selected`, and `atomic` — its subviews
  are its parts (the title of a button), not elements of their own. Every control of the library
  describes itself; a new control overrides the one method. A view without a role is a plain
  container and is not an element.
- **The id** (`View::setAccessibilityIdentifier`) is the `accessibilityIdentifier` of UIKit: a name the
  code that builds a screen gives a view, shown nowhere. It is for what a label cannot tell
  apart or does not name: the three fields of a vector ("X", "Y", "Z"), a panel, a row whose
  label is a number. A view that was only given an id is an element of the role "view".
- **The tree** (`Runtime/AccessibilityTree.hpp`). `accessibilityTree(context)` is a snapshot of
  everything the context shows, the lowest first (`Context::subviews`: the root, the
  overlays — popups, menus, modals — and the passive layers: the tooltip, the caption of a drag,
  of the roles "tooltip" and "dragGhost"). Plain containers are not in it: the elements
  inside one stand in its place. An element carries its frame in the window — the box around it
  when it is scaled or turned — and the part of it a press can reach (`visible`: what the frames
  of the views above leave — the rule of `View::hitTest`).
  Hidden views are not elements. The tree is of the views as they are, not as they are drawn
  while an animation moves them: an element is where its view went, and a view that left is no
  element though it is still seen ("Animation").
- **A path** names elements in a tree (`findAccessibilityElements`): segments separated by "/",
  each one an element inside the one before it at any depth. A segment is an id; where nothing
  there has such an id, a label; else a role. An element inside another one the same segment
  names is the same thing said twice (the title label of a row) — the outer one counts.
  `role:name` and `name[2]` tell apart what a name alone does not. A path that names nothing
  comes back with how far it got and where the next segment was looked for, so the caller can
  say what is there.
- **Rows made on demand.** `TreeView` and `CollectionView` make only the rows in sight and reuse
  them, so a row is named by the data, not by the view: `titleForItem` of the data source is the
  label of the row that shows the item, and `View::revealAccessibilityElement(name)` scrolls to
  an item that has no row yet. `ScrollView::scrollRectToVisible` brings a place of its content into
  sight. A caller that wants to press an element reveals it, waits for it to stand still, and
  asks `Context::viewAt` whether the press reaches it.
- The library only describes. Who reads the description is outside: the editor's MCP server
  answers with the tree and plays gestures at elements (`context/architecture.md`, "Editor: the
  MCP server"). Nothing hands it to the assistive technology of a system yet.

## Integration

- The library knows neither Fern nor Miren; its backend `PandaUI/backends/fern-miren` joins them
  once, for every host of a context ("Backends" below). `PandaUI::FernMiren::translate` turns an
  event of a window into a `PandaUI::Event` — which `Context::handleEvent` dispatches — and maps
  the cursor and the clipboard; `PandaUI::FernMiren::Renderer` holds the two UI programs and the
  textures behind the PandaUI handles and submits a draw list into a view. On top of the pair
  there are two hosts and no third: `PandaUI::FernMiren::Platform` for a context that lives in
  the process (the editor's `EditorUI`, any tool built on the engine), and `GameUI` for the UI of
  a game, whose contexts live in the script bundle and reach the same pair through the `ui_*`
  entries of the script ABI.
- The backend knows nothing of the engine, and the engine adds one thing to it: the programs. The
  shader bake of the engine cooks the shaders of the backend with its own, into `panda-ui/` of
  the resources of an application, and `Panda::UIPrograms` (`Panda/UI/UIPrograms.hpp`) reads
  them: the editor, `GameUI` and a tool built on the engine start their renderer with
  `renderer.init(UIPrograms::textured(), UIPrograms::rounded())`. A picture of the resources as a
  UI texture is the caller's two calls (`AssetImporterBase::load2DTexture`,
  `Renderer::createTexture`), not a method of the renderer.
- The gallery is pure PandaUI too. What it needs from an application — textures from pixels, the
  logo image, a serif face for its "Fantasy" skin, extra windows, a theme switch — comes through
  `PandaUI::Gallery::Host` (`examples/gallery/include/PandaUIGallery/Gallery.hpp`); a capability
  the host does not give hides the sections that need it. The editor gives textures and the face
  only: the gallery is a tab of its window and follows the theme chosen in Plugins.
- PandaSDK: scripts work with PandaUI directly as an SDK library (Bamboo does not duplicate its
  concepts; only events, draw data and handles cross the ABI).
  Script bundles are shared libraries: their static SDK graph (`PandaSDK`, `PandaUI`,
  `yogacore`, `PandaAsync`) must be compiled with position-independent code. PandaUI owns its
  CMake target property; the engine root sets it on the vendored `yogacore` target. Rebuild the
  affected archives before packaging the SDK; compiler flags on a script project cannot fix an
  already packaged archive.
- Editor panels follow MVC with explicit Input / Output; the contract is in
  `context/architecture.md`.
- Other languages reach the library through `PandaUI/bindings`: a description of the public API
  read from the headers, a C ABI made from it (`CPandaUI`) and a module per language over that
  (Swift, Rust). Opt-in (`PANDAUI_BINDINGS`), and nothing of it is read by a build that does not
  ask. A view may be written in another language: `View` is made from a table of its virtual
  methods there, so a virtual method added to it is a method of that table.
  The contract is `PandaUI/bindings/README.md`; what the SDK does with it is
  `context/bindings.md`. A public member added to an exported class (`bindings/api/rules.json`)
  needs a rule for its types or a line of the rules with a reason — a build with the bindings
  stops otherwise, a build without them does not notice.

## Backends

The folder `PandaUI/` builds alone (`cmake -S PandaUI -B build`), as its read-only mirror
`toyship-studio/PandaUI` does (`context/infrastructure.md`, decision 12), and then brings what the
engine otherwise gives it.

- **What a backend is.** Four duties: feed a `Context` with the size of its window and the events
  of it; step it and draw its draw list when `Context::update` says there is a new one — two
  programs (textured triangles, and the rounded rectangle from its distance field), both with the
  rounded mask of a command (a rectangle, its radii and the transform that takes a fragment to
  where it is straight), straight alpha, no depth, a scissor per command; own the textures
  behind the `TextureHandle`s (RGBA8, the top row first; a handle that was destroyed draws
  white); lend the cursor, the clipboard (`setClipboardHooks`) and, for more than one window, a
  `WindowHost`. The size, the scale and the safe area may be said every frame: the context takes
  only a value that is new to it, and a UI at rest lays nothing out (`PandaSmoke`, "a UI at
  rest"). The clip of a command is in the points of the list, counted from its top left: the
  scissor is that rectangle on the viewport the list is drawn into, and a command whose clip has
  nothing inside the viewport is skipped — an empty scissor is not a way to say it (to Miren the
  zero rectangle is no scissor). A change of the draw list or of the event types is a change of
  every backend, and a change of what the two programs draw is made twice: in the HLSL of
  `backends/fern-miren/shaders` and in the GLSL inside the renderer of `backends/glfw-opengl`.
- **`backends/fern-miren`** (target `PandaUIFernMiren`, namespace `PandaUI::FernMiren`) is
  PandaUI on the window and render libraries of the engine: the backend of the engine, of its
  editor and of the games, and of an application that draws with Miren without the engine. It
  links `PandaUI` and `Miren` (Fern, Foundation and PandaAsync come with Miren) and nothing of
  `Panda`: being a library of its own is what holds that. `Platform.hpp` is the side of the
  window — `translate` (an event of a window of Fern as a PandaUI event, in the points of the
  window or of a frame inside it), the cursor, the clipboard, and `Platform`: one context on one
  window. `Renderer` is the drawing: the two programs, the textures (from RGBA8 pixels, from a
  `Miren::TextureCreate` of any format, or a texture of the caller wrapped without a copy) and
  the submit of a draw list into a view of Miren — a window, a texture or a part of either: the
  points of the list cover the viewport of the view, which the renderer asks Miren for
  (`Miren::getViewport`), so a view that does not start at the corner of its target is drawn and
  clipped where it is. Memory given to the renderer — the shaders, the pixels of a texture —
  changes hands with the call, also when the call refuses (no pixels, no size, an unknown handle):
  what is not passed on to Miren is released there. It is usable alone by a program that feeds
  its contexts itself. The shaders (`shaders/`: `ui` and `ui_sdf`, a vertex
  and a fragment stage each, HLSL) write one color: a UI is drawn into a target with one color
  attachment. Miren takes shader text in the language of the graphics API of the build, so
  `Renderer::init` takes the two programs cooked, as `Miren::ProgramCreate`. Cooking is the work
  of whoever builds the application, with what cooks its other shaders (the engine:
  `cmake/shader_bake.cmake`; `Miren/Readme.md`, "Shaders"); the folder keeps no cooked copy that
  could fall behind its source.
- **`backends/glfw-opengl`** (target `PandaUIGlfwOpenGL`, namespace `PandaUI::GlfwOpenGL`) is
  PandaUI on GLFW and OpenGL 3.3 core. `Renderer` knows nothing of windows: the two programs in
  GLSL 330, the textures, the draw of a list into the framebuffer that is bound — usable alone by
  a program with a context of its own. `Application` is the rest: the windows, all of one share
  group so one renderer draws them (a vertex array is made per draw, the only object a group does
  not share), each with a `Context`; the GLFW callbacks as PandaUI events (the key codes of
  PandaUI are those of GLFW; positions are converted from the coordinates of the window system to
  points by the content scale); the cursor of a context, cached per window; the clipboard; the
  fonts, bound to every context; a loop that waits for events up to a frame and draws a window
  only when its context changed or the system asked for its contents. A window closed from its own
  event goes at the start of the next frame. `Application::capture` draws a window into a
  texture and returns the pixels, so a window that is hidden can be looked at.
- **`examples/gallery-glfw-opengl`** is the gallery in a window of its own: one `Main.cpp` with
  the whole `Gallery::Host` — textures and the logo through the renderer, a serif of the system
  for the "Fantasy" skin, a second window for the Windows section, `setTheme` for the theme
  switch. `--section <title>` opens the gallery on a section (`Gallery::Host::section`) and
  `--screenshot <file.png>` writes its picture from a hidden window and leaves: the way a change
  of the backend or of the gallery is looked at without the editor. The faces the examples load
  are in `examples/fonts`.
- **CMake.** The options `PANDAUI_BUILD_BACKENDS` (the backend on GLFW and OpenGL),
  `PANDAUI_BUILD_EXAMPLES` and `PANDAUI_BUILD_GALLERY` default to `PROJECT_IS_TOP_LEVEL`; inside
  the engine the root switches the gallery on with the editor and the other two stay off.
  `PANDAUI_BUILD_FERN_MIREN` is off until asked for: the engine root asks for it, and so does the
  `Mirrors` workflow, where the folder is alone and the backend fetches Miren from its mirror as
  any neighbour library is fetched (`context/infrastructure.md`, decision 12). A dependency is
  taken only when its target is not there yet: inside the engine `glm` and `yogacore` are the
  engine's and `glad` is Miren's, alone GLM, Yoga and GLFW are fetched at pinned tags (GLM `1.0.1`
  — the version the engine vendors has no tag —, Yoga `v3.1.0`, GLFW `3.4`, for X11 unless
  `GLFW_BUILD_WAYLAND` is set). stb_truetype lives in `PandaUI/Vendor`, the loader generated by
  glad in `backends/glfw-opengl/Vendor`; the example fetches `stb_image.h` and `stb_image_write.h`
  at a pinned commit, checked by hash.

## Open items

The backend of `PandaUI/backends/glfw-opengl` has run on macOS only: its Windows and Linux paths
were compiled against the headers of those systems and wait for a first run there. The `Mirrors`
workflow builds the folder with its backends and its example on the three systems before it
publishes (`context/infrastructure.md`, decision 12) — a build, not a window that was looked at.

`PandaUI/backends/fern-miren` outside the engine: the folder has no example application on it and
no way of its own to cook the two programs. Direct3D 11 takes the HLSL of `shaders/` as it is;
for Metal and OpenGL an application cooks it with slangc and SPIRV-Cross, as the engine does —
the tool of the engine that wraps the two (`MirenTools`) has no mirror. An example would need the
cooked text of every graphics API kept next to the source, the way the cube of Miren keeps its
own.

Animation ("Animation", above): layers kept on the GPU — a subtree that only moves or fades
drawn from its own vertex range under a transform and an opacity of the draw command, as the
rounded clip is (`DrawCommand::mask`), instead of a new draw list every frame; and with them the
opacity of a group as one picture. Neither is built: a frame of a moving UI costs a fraction of a
millisecond, and a measurement that says otherwise comes first. What "Animation" lists as not
done, in the order it would be asked for: the speed of a finger handed to a spring, with a way
to read what is drawn of a property and to stop it there; a reload of a `CollectionView` shown
by its items; a cross-fade of a content that changes; keyframes; the corner radius, the border
width and the shadow of a layer on their way; an exact clip for every one of several rounded
clips under a rotation (a command has one mask).

Anti-aliasing of fills and lines; scrolling of tall modal content (the content is squeezed into
the window today); virtualization of `ListView`; clipboard and IME basics; accessibility for
people — the elements exist ("Elements: what a UI test sees"), a bridge to the screen reader of a
system does not (see `context/roadmap.md`).
