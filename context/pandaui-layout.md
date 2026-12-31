# PandaUI: the layout

**The view above gives a container its frame; the container chooses how what is in it is placed. One
layout answers for each frame in a pass.** Code: `PandaUI/src/PandaUI/Layout`; the contract in full:
`PandaUI/include/PandaUI/Layout/LayoutStrategy.hpp`.

```cpp
card->layout().setFlexGrow(1.f);                        // the card in its page: an item of Flex
card->setChildLayout(ChildLayout::constraints(rules));  // what is in the card: by conditions
actions->setChildLayout(ChildLayout::flex());           // a row of buttons in it: Flex again
```

## The contract

- `View::layout()` is what the application set, kept as it was set in types of PandaUI
  (`LayoutProperties`), in two parts: the view as an item of its container, and as a container. A layout
  gives them a meaning, Flex that of CSS; another takes of them what it has a use for. The same value
  set again asks for nothing.
- `View::setChildLayout` chooses the layout of the subviews: `ChildLayout::flex()`, which every view has,
  `manual(frames)`, `constraints(rules, limits)`, `custom(strategy)`. The objects stay: text, focus,
  selection and the offset of a scroll survive a change, and an animation shows it.
- A `LayoutStrategy` answers two questions. `measure(proposal, context)`: the size the subviews need in
  a room that is free, at most or exactly so much along each axis, zero too. It is asked many times and
  moves nothing. `arrange(bounds, context)`: the frames, or a diagnostic.
- `LayoutContext` is all a layout sees: ids, the hierarchy, the properties, the size an item asks for,
  also of an item with a layout of its own. It sees no `View`, so a layout of one's own needs no
  private header.
- **A result is taken whole or not at all.** A frame that is not a number, an item that is not there, a
  measurement that failed: nothing moves, every view stays where the last good pass put it, and
  `View::getLayoutDiagnostic()` says why. Nothing is logged: a screen that fails each frame would flood.
- **Reach.** A layout places the subviews of its container and, through a subview whose own layout is
  manual, what is in that one: a group of several levels under one layout. A container with any other
  layout gives the group its frame alone; a frame for what lies in it is `OwnerConflict`.

## The three layouts

- **Flex** (`FlexLayout.cpp`) is the only source that sees Yoga: the include directory is given to that
  file alone, so the independence is a property of the build, not of a review. Flex containers that lie
  one in another are one Yoga tree and one calculation. A container of another layout, a view that says
  its own size and the content of a scroll view are one measured item of the tree above and a tree of
  their own inside.
- **Manual** gives the frames it was given; a view without one stays where `setFrame` put it. A frame a
  layout gives is never written into the properties: back in Flex a view lies as it did. `setFrame`
  keeps its meaning — absolute, at that place — and a view that was given one stays absolute.
- **Constraints** (`ConstraintLayout.cpp`) hands the conditions over the container and its reach to the
  solver. The container is a known rectangle when it is arranged and an unknown one when it is measured.
  A view that says a size wants it weakly, no more at `DEFAULT_LOW` and no less at `DEFAULT_HIGH`,
  unless a condition places something into it.

## The solver

`solveConstraints(known, items, constraints, limits)` in `Layout/LayoutConstraint.hpp` stands on
rectangles alone: no view, no window, no renderer.

- Conditions are `a (=, ≤, ≥) k × b + c` over sides, middles and sizes, required or a preference with a
  priority. A stronger preference is never worse for any number of weaker ones: the levels are solved
  one after another, not weighed.
- **Where the conditions leave a choice it chooses nothing** and says `Ambiguous`: a rectangle nobody
  pins, two preferences of one priority that pull apart. A layout that depended on the order of its
  conditions would move when they are sorted. The other answers: `Conflict`, `InvalidInput`,
  `LimitExceeded`. An answer that is not `Ok` has no rectangles.
- Its tables are dense: twice the conditions in one container cost four times as much or more. A screen
  is divided into containers; a list of hundreds of rows is Flex. Dividing the conditions into groups
  that do not touch is the step to take when a measurement asks.

## The pass

- `layoutIfNeeded` runs passes while one is asked for, with a window and without, a limited number of
  times (`Context::LAYOUT_PASSES`).
- A pass (`LayoutPass.cpp`) brings the Yoga nodes in step with what changed, calculates the tree of the
  top view, then walks the views: each takes its frame, and a container that has a tree or a layout of
  its own is arranged, only when something in it changed or its size did.
- **A tree that gives frames is calculated in one way alone**, in the size its view has. Yoga keeps what
  it found for an item (its basis) until the item changes, so a size that is only asked about is found
  in copies of the nodes (`YGNodeClone`): asked of the tree itself it would change the frames that come
  after. The content of a scroll view is always calculated as long as it takes, and there the question
  of the pass is answered by the tree itself.
- Yoga marks a node it gives a frame anew, and only those are read. A frame a view takes by itself
  (`setFrame`, `sizeToFit`) holds until the next pass, which gives the one of the layout again.
- Frames go to whole points where they are given, each tree from its own corner: Yoga does it for its
  trees, `ViewInternal::onWholePoints` for the other layouts. The solver keeps the parts of a point.
- `ScrollView` learns the size of its content from `measure`, `Animator` gets the frames before and
  after from the pass and the line the subviews lie along from the layout (`LayoutStrategy::flow`).

## Traps

- An item with a set basis starts from it wherever the room is known. In a room without end, a page as
  wide as what is in it, Yoga takes what the item holds.
- The content of a scroll view is never shorter than the view: a condition that ends the content at
  the last row is `<=`, not `==`.
- A collapsed view still takes part in conditions.

## Other languages and checks

The data is exported: properties, `ChildLayout` with its frames and conditions, the diagnostic, the
solver. A layout of one's own and the operators that write a condition are C++ (`bindings.md`).

`PandaUISolverSmoke` holds the solver alone, `PandaUISmoke` the layouts on trees without a window and in
a context nothing draws: `scripts/pandaui_run_smoke.sh`. Both run in the mirror of PandaUI too.
