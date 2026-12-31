# Interface

The interface of a game is PandaUI, made after UIKit: `View` is `UIView`, `Label` is `UILabel`,
`StackView` is `UIStackView`.

A property is a pair: `getAlpha()`, `setAlpha(0.5f)`. What a header leaves unsaid, the documentation of
UIKit says. The differences:

| UIKit | PandaUI |
|---|---|
| Auto Layout | Flexbox, `view->layout()`: `setWidth`, `setPadding`, `setFlexGrow`… A `StackView` is enough for most screens. Conditions are there for a view that needs them: [Layout](view-layout.md) |
| `contentInset` | the padding of the scroll view |
| `setCustomSpacing(_:after:)` | the margin of the view before the space |
| view controllers | a screen is a view: `Window::main().setRootView(view)` |
| targets, delegates | functions: `setOnClick`, `addAction(ControlEvent::ValueChanged, …)`, `setOnScroll` |
| touches, gesture recognizers | one pointer for a mouse and a finger: `pointerDown`, `pointerMove`, `pointerUp`, `longPress` |
| `tintColor`, dynamic colors | `ThemeColor` and [appearances](look.md) |
| `layoutSubviews` before the layout | after it |

Not there: attributed text, password fields, paging.

## Widgets

`Label` `Button` `TextField` `Switch` `Slider` `Stepper` `ProgressView` `SegmentedControl` `Combobox`
`ImageView` `Panel` `StackView` `ScrollView` `ListView` `TreeView` `CollectionView` `TabView`
`CollapsibleSection` `Menu` `Dialog` `Tooltip`

Each has a header in `include/PandaUI/Elements/`. **Help → UI Gallery** in the editor shows them alive.

## Animation

What changes inside `animate` is shown on its way: a frame, an opacity, a transform, a color.

```cpp
PandaUI::animate(PandaUI::Animation::spring(0.35f, 0.4f), [title] { title->setScale(1.2f); });
```
