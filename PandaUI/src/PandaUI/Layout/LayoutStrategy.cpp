#include "PandaUI/Layout/LayoutStrategy.hpp"

#include "PandaUI/Core/View.hpp"
#include "PandaUI/Core/ViewInternal.hpp"
#include "PandaUI/Layout/ConstraintLayout.hpp"
#include "PandaUI/Layout/FlexLayout.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace PandaUI {

/* ------------------------------ The layout chosen for a view ------------------------------ */

ChildLayout::ChildLayout()
    : ChildLayout(Kind::Flex, FlexLayout::shared()) {}

ChildLayout::ChildLayout(Kind kind, std::shared_ptr<LayoutStrategy> strategy)
    : m_kind(kind)
    , m_strategy(std::move(strategy)) {}

ChildLayout ChildLayout::flex() {
    return ChildLayout();
}

ChildLayout ChildLayout::manual(std::vector<LayoutFrame> frames) {
    if (frames.empty()) { return ChildLayout(Kind::Manual, ManualLayout::shared()); }
    return ChildLayout(Kind::Manual, std::make_shared<ManualLayout>(std::move(frames)));
}

ChildLayout ChildLayout::constraints(std::vector<LayoutConstraint> constraints, LayoutSolverLimits limits) {
    return ChildLayout(Kind::Constraints, std::make_shared<ConstraintLayout>(std::move(constraints), limits));
}

ChildLayout ChildLayout::custom(std::shared_ptr<LayoutStrategy> strategy) {
    // No layout is the one a view has unless another is chosen.
    return strategy != nullptr ? ChildLayout(Kind::Custom, std::move(strategy)) : ChildLayout();
}

const std::vector<LayoutFrame> &ChildLayout::frames() const {
    static const auto *none = new std::vector<LayoutFrame>();
    return m_kind == Kind::Manual ? static_cast<const ManualLayout &>(*m_strategy).frames() : *none;
}

const std::vector<LayoutConstraint> &ChildLayout::constraints() const {
    static const auto *none = new std::vector<LayoutConstraint>();
    return m_kind == Kind::Constraints ? static_cast<const ConstraintLayout &>(*m_strategy).constraints() : *none;
}

bool ChildLayout::isEqual(const ChildLayout &other) const {
    return m_kind == other.m_kind && m_strategy->isEqual(*other.m_strategy);
}

/* ------------------------------ Manual ------------------------------ */

ManualLayout::ManualLayout(std::vector<LayoutFrame> frames)
    : m_frames(std::move(frames)) {}

const std::shared_ptr<LayoutStrategy> &ManualLayout::shared() {
    static const auto *layout = new std::shared_ptr<LayoutStrategy>(std::make_shared<ManualLayout>());
    return *layout;
}

bool ManualLayout::isEqual(const LayoutStrategy &other) const {
    if (this == &other) { return true; }
    const auto *same = dynamic_cast<const ManualLayout *>(&other);
    if (same == nullptr || same->m_frames.size() != m_frames.size()) { return false; }
    for (size_t index = 0; index < m_frames.size(); ++index) {
        const Rect &frame = m_frames[index].frame, &theirs = same->m_frames[index].frame;
        if (m_frames[index].item != same->m_frames[index].item || frame.origin.x != theirs.origin.x ||
            frame.origin.y != theirs.origin.y || frame.size.width != theirs.size.width ||
            frame.size.height != theirs.size.height) {
            return false;
        }
    }
    return true;
}

// The room the subviews take from the corner of the view: each where it is to be put, or — given
// no frame — where it is.
Size ManualLayout::measure(const LayoutProposal &proposal, LayoutContext &context) {
    (void)proposal;
    const LayoutID container = context.container();
    Size size;
    for (size_t index = 0; index < context.childCount(container); ++index) {
        const LayoutID item = context.childAt(container, index);
        if (context.properties(item).item.display == Display::None) { continue; }
        Rect frame = context.frame(item);
        // In the order of the subviews, as the frames mostly come, none has to be looked for.
        if (index < m_frames.size() && m_frames[index].item == item) {
            frame = m_frames[index].frame;
        } else {
            for (const LayoutFrame &given : m_frames) {
                if (given.item == item) { frame = given.frame; }
            }
        }
        size.width = std::max(size.width, frame.maxX());
        size.height = std::max(size.height, frame.maxY());
    }
    return size;
}

// The frames it was given; a view that has none stays where it was put.
LayoutResult ManualLayout::arrange(const Rect &bounds, LayoutContext &context) {
    (void)bounds;
    (void)context;
    LayoutResult result;
    result.frames = m_frames;
    return result;
}

/* ------------------------------ What a layout sees ------------------------------ */

LayoutContext::LayoutContext(View &container)
    : m_container(container) {}

LayoutID LayoutContext::container() const {
    return m_container.m_internal->id;
}

bool LayoutContext::placesInto(const View &view) const {
    return &view == &m_container || view.m_internal->childLayout.kind() == ChildLayout::Kind::Manual;
}

View *LayoutContext::resolve(LayoutID item) {
    if (item == m_container.m_internal->id) { return &m_container; }
    if (m_last != nullptr && m_last->m_internal->id == item) { return m_last; }
    if (!m_reachKnown) {
        m_reachKnown = true;
        const auto add = [this](const auto &self, const View &view) -> void {
            for (const auto &subview : view.m_subviews) {
                m_reach.emplace(subview->m_internal->id, subview.get());
                if (placesInto(*subview)) { self(self, *subview); }
            }
        };
        add(add, m_container);
    }
    if (const auto found = m_reach.find(item); found != m_reach.end()) {
        m_last = found->second;
        return m_last;
    }
    // No item of this layout: a view of another layout further in, or nobody at all.
    const auto owner = [item](const auto &self, const View &view) -> const View * {
        for (const auto &subview : view.m_subviews) {
            if (subview->m_internal->id == item) { return &view; }
            if (const View *found = self(self, *subview)) { return found; }
        }
        return nullptr;
    };
    if (owner(owner, m_container) != nullptr) {
        fail({
            LayoutStatus::OwnerConflict,
            "item " + std::to_string(item) +
                " lies in a view whose own layout places it: a layout places what is in a subview only when "
                "the layout of that subview is manual",
            item,
            -1,
        });
    } else {
        fail({
            LayoutStatus::InvalidInput,
            "item " + std::to_string(item) + " is no view inside the container",
            item,
            -1,
        });
    }
    return nullptr;
}

size_t LayoutContext::childCount(LayoutID item) {
    const View *view = resolve(item);
    return view != nullptr && placesInto(*view) ? view->m_subviews.size() : 0;
}

LayoutID LayoutContext::childAt(LayoutID item, size_t index) {
    const View *view = resolve(item);
    if (view == nullptr || !placesInto(*view) || index >= view->m_subviews.size()) { return 0; }
    m_last = view->m_subviews[index].get();
    return m_last->m_internal->id;
}

LayoutID LayoutContext::parent(LayoutID item) {
    const View *view = resolve(item);
    return view != nullptr && view != &m_container ? view->m_superview->m_internal->id : 0;
}

const LayoutProperties &LayoutContext::properties(LayoutID item) {
    static const auto *none = new LayoutProperties();
    const View *view = resolve(item);
    return view != nullptr ? view->m_internal->properties : *none;
}

Rect LayoutContext::frame(LayoutID item) {
    const View *view = resolve(item);
    return view != nullptr ? view->m_frame : Rect();
}

Size LayoutContext::measure(LayoutID item, const LayoutProposal &proposal) {
    const View *view = resolve(item);
    if (view == nullptr) { return Size(View::NO_INTRINSIC_METRIC, View::NO_INTRINSIC_METRIC); }
    // The container is what is being laid out: it has the size it has.
    if (view == &m_container) { return view->m_frame.size; }
    return ViewInternal::asked(*view, proposal);
}

void LayoutContext::fail(LayoutDiagnostic diagnostic) {
    if (m_diagnostic.isOk() && !diagnostic.isOk()) { m_diagnostic = std::move(diagnostic); }
}

} // namespace PandaUI
