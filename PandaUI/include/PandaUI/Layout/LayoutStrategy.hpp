#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Layout/LayoutConstraint.hpp"
#include "PandaUI/Layout/LayoutDiagnostic.hpp"
#include "PandaUI/Layout/LayoutProperties.hpp"

#include <cstddef>
#include <memory>
#include <unordered_map>
#include <vector>

// How the subviews of a view are placed is chosen for each view apart (View::setChildLayout):
//
//     card->layout().setFlexGrow(1.f);                          // the card in the page: Flex
//     card->setChildLayout(ChildLayout::constraints(rules));    // what is in the card: by rules
//     actions->setChildLayout(ChildLayout::flex());             // a row of buttons in it: Flex
//
// The view a container lies in gives the container its frame; the container chooses how what
// is in it is placed. One layout answers for a frame in one pass.

namespace PandaUI {

class View;

// The room a layout is asked about, each direction apart: whatever it takes, no more than so
// much, or just so much — which may be nothing at all.
struct LayoutProposal {
    enum class Mode : uint8_t {
        Unspecified, // as much as it takes
        AtMost,      // no more than this, where it can
        Exactly,     // this much, zero too
    };

    Mode widthMode = Mode::Unspecified;
    float width = 0.f;
    Mode heightMode = Mode::Unspecified;
    float height = 0.f;

    static LayoutProposal unspecified() {
        return LayoutProposal();
    }
    static LayoutProposal exactly(Size size) {
        return {Mode::Exactly, size.width, Mode::Exactly, size.height};
    }
    static LayoutProposal atMost(Size size) {
        return {Mode::AtMost, size.width, Mode::AtMost, size.height};
    }
    // The same room with another word about one direction.
    LayoutProposal withWidth(Mode mode, float value) const {
        return {mode, value, heightMode, height};
    }
    LayoutProposal withHeight(Mode mode, float value) const {
        return {widthMode, width, mode, value};
    }
};

// The frame a layout gives an item, in the coordinates of the view the item lies in.
struct LayoutFrame {
    LayoutID item = 0;
    Rect frame;
};

// What a layout answers: the frames, or why there are none. Of an answer that is not Ok
// nothing is taken: the items stay where the last one that was put them.
struct LayoutResult {
    LayoutDiagnostic diagnostic;
    std::vector<LayoutFrame> frames;
};

// Whether the subviews of a container lie one after another along a line: a subview that comes
// or goes among them opens and closes along it (Core/Animation.hpp).
enum class LayoutFlow : uint8_t {
    None,
    Horizontal,
    Vertical,
};

// What a layout sees while it works: the container, the items it may place — by their IDs
// (View::layoutID) —, what was set for them and the sizes they ask for. It is there for one
// call of a layout and keeps nothing after it.
//
// The items are the subviews of the container. Through a subview whose own layout is manual
// (ChildLayout::manual) what is in that subview may be placed as well, however deep: a group
// of several levels answered for by one layout. What lies in a subview with any other layout is
// that layout's: asked about it, the context says OwnerConflict.
class LayoutContext {
public:
    LayoutID container() const;
    // The subviews of the container, or of an item whose own layout is manual; of any other
    // item none.
    size_t childCount(LayoutID item);
    LayoutID childAt(LayoutID item, size_t index);
    // The view an item lies in: the container, or an item of it.
    LayoutID parent(LayoutID item);
    const LayoutProperties &properties(LayoutID item);
    // The frame the item has now, in the view it lies in.
    Rect frame(LayoutID item);
    // The size an item asks for in the room proposed: what it says of itself
    // (View::sizeThatFits), and where it says nothing what its own subviews need — found by the
    // layout chosen for them, which this asks. A direction the item has no word about is
    // View::NO_INTRINSIC_METRIC. No frame changes by it.
    Size measure(LayoutID item, const LayoutProposal &proposal);

    // The layout cannot do what it was asked: the first that is said is kept, and the call
    // gives no frames. Asked about an item it cannot serve the context says so itself — an ID
    // nobody has is InvalidInput, an item of another layout is OwnerConflict.
    void fail(LayoutDiagnostic diagnostic);
    bool hasFailed() const {
        return !m_diagnostic.isOk();
    }
    const LayoutDiagnostic &diagnostic() const {
        return m_diagnostic;
    }

private:
    explicit LayoutContext(View &container);
    View *resolve(LayoutID item);
    bool placesInto(const View &view) const; // its subviews are items here

    View &m_container;
    // The size asked for is the one the frames are made in next: the pass asks it of the content
    // of a scroll view before it places it.
    bool m_placing = false;
    View *m_last = nullptr; // what was asked about last: asked again, it is not looked for
    std::unordered_map<LayoutID, View *> m_reach;
    bool m_reachKnown = false;
    LayoutDiagnostic m_diagnostic;

    friend struct ViewInternal;
    friend class FlexLayout;
};

// A way to place the subviews of a container. Flex, manual and by constraints are there
// (ChildLayout); another one is a class derived from this and given to a view
// (ChildLayout::custom).
//
// A layout keeps nothing of a container between two calls: what it needs it reads from the
// context. One object may so place the subviews of many views.
class LayoutStrategy {
public:
    virtual ~LayoutStrategy() = default;
    // The size the subviews need in the room proposed — the container around them, at (0, 0).
    // It may be asked any number of times, with one room and another; no frame changes by it.
    virtual Size measure(const LayoutProposal &proposal, LayoutContext &context) = 0;
    // The frames of the items in a container of this size, `bounds`, which start at (0, 0). An
    // item that gets no frame stays where it is. All the frames are taken, or — when the
    // diagnostic is not Ok, or one of them cannot be given — none.
    virtual LayoutResult arrange(const Rect &bounds, LayoutContext &context) = 0;
    // Whether the two place the same way: a view given a layout equal to the one it has is not
    // laid out anew. The same object, unless a layout knows better.
    virtual bool isEqual(const LayoutStrategy &other) const {
        return this == &other;
    }
    // How the subviews of a container with these properties lie, for what comes and goes among
    // them; None unless they lie along a line.
    virtual LayoutFlow flow(const LayoutContainerProperties &container) const {
        (void)container;
        return LayoutFlow::None;
    }
};

// The layout chosen for the subviews of a view, as a value: View::setChildLayout takes it and
// View::getChildLayout gives it back.
class ChildLayout {
public:
    enum class Kind : uint8_t {
        Flex,
        Manual,
        Constraints,
        Custom,
    };

    // Flex.
    ChildLayout();
    // Flexbox, by what layout() of the view and of its subviews says. The one every view has
    // unless another is chosen.
    static ChildLayout flex();
    // The subviews are put where the application says: at the frames given here, each in the
    // coordinates of the view it lies in. A subview that is given none stays where it is — put
    // there by View::setFrame, or by a layout of a view above that places a group of several
    // levels. Nothing a subview says for another layout is changed by a frame given here: back in
    // Flex it lies as it did. The view asks for the room its subviews take.
    static ChildLayout manual(std::vector<LayoutFrame> frames = {});
    // By conditions between the sides, the middles and the sizes of the views
    // (Layout/LayoutConstraint.hpp). They name the view itself, its subviews and — through
    // subviews whose own layout is manual — what is in those. A view that says its size
    // (a text, a picture) keeps to it where the conditions leave room: it is no wider than what
    // it says at LayoutPriority::DEFAULT_LOW and no narrower at DEFAULT_HIGH, and the same of
    // its height. A subview no condition names stays where it is. `limits` — how much one
    // calculation may take (LayoutSolverLimits).
    static ChildLayout
    constraints(std::vector<LayoutConstraint> constraints, LayoutSolverLimits limits = LayoutSolverLimits());
    // A layout of one's own.
    static ChildLayout custom(std::shared_ptr<LayoutStrategy> strategy);

    Kind kind() const {
        return m_kind;
    }
    // Of Kind::Manual: the frames given; of any other kind none.
    const std::vector<LayoutFrame> &frames() const;
    // Of Kind::Constraints: the conditions; of any other kind none.
    const std::vector<LayoutConstraint> &constraints() const;
    const std::shared_ptr<LayoutStrategy> &strategy() const {
        return m_strategy;
    }
    bool isEqual(const ChildLayout &other) const;

private:
    ChildLayout(Kind kind, std::shared_ptr<LayoutStrategy> strategy);

    Kind m_kind;
    std::shared_ptr<LayoutStrategy> m_strategy;
};

} // namespace PandaUI
