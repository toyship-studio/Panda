# Layout

Each view chooses how its subviews are placed. Flexbox is what every view has.

```cpp
// A card: a field 96 wide on the left, a row of buttons takes the rest.
const PandaUI::LayoutItem box(card->layoutID()), input(field->layoutID()), row(actions->layoutID());
card->setChildLayout(PandaUI::ChildLayout::constraints({
    input.left() == box.left(),
    input.top() == box.top(),
    input.bottom() == box.bottom(),
    input.width() == 96.f,
    row.left() == input.right() + 16.f,
    row.right() == box.right(),
    row.top() == box.top(),
    row.bottom() == box.bottom(),
}));
```

| `ChildLayout::` | The subviews lie |
|---|---|
| `flex()` | by Flexbox, as `layout()` of each says: `setFlexDirection`, `setGap`, `setFlexGrow`… |
| `constraints(rules)` | by conditions between their sides, middles and sizes, as with Auto Layout |
| `manual(frames)` | where you say. A view without a frame stays where `setFrame` put it |
| `custom(layout)` | by a class of yours, derived from `LayoutStrategy` |

- **A condition** is `a == k * b + c`, or `<=`, `>=`, over `left`, `right`, `top`, `bottom`, `centerX`,
  `centerY`, `width`, `height`. It has to hold, unless it is a wish:
  `(input.width() == 120.f).withPriority(500.f)`. A stronger wish wins over any number of weaker ones.
- **One kind lies in another.** The card may lie in a Flexbox page, and its row of buttons be a Flexbox row.
- The conditions of a view name the view, its subviews, and what is in a subview whose own layout is
  `manual()`.
- A view that says its size, a label or a button, keeps it where the conditions leave room.
- Changing the layout keeps the views: text, focus and selection stay, and inside `animate` they move
  to their places.

## When the conditions cannot be met

Nothing moves, and the view says why.

```cpp
const PandaUI::LayoutDiagnostic why = card->getLayoutDiagnostic();
if (!why.isOk()) { LOG_INFO("%s", why.message.c_str()); }
```

| `why.status` | |
|---|---|
| `Conflict` | required conditions that cannot hold together |
| `Ambiguous` | a choice is left: a side nothing pins, two wishes of one priority that pull apart |
| `InvalidInput` | a view that is not in the container, a number that is none |
| `LimitExceeded` | more work than `LayoutSolverLimits` allows |
| `OwnerConflict` | a view that another layout places |

- The content of a `ScrollView` is never shorter than the view: write
  `last.bottom() <= content.bottom()`, not `==`.
- Conditions cost more than Flexbox. Use them for a screen or a card, Flexbox for a long list.
- In [C, Swift, Rust and Zig](languages/index.md) a condition is a value, `LayoutConstraint`, with no
  operators. A layout of your own is C++.
