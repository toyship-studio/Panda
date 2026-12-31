#include "PandaUI/Layout/ConstraintLayout.hpp"

#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace PandaUI {

namespace {

    // Next to required: the room a container is offered holds unless a required condition
    // says more.
    constexpr float ROOM_PRIORITY = LayoutPriority::REQUIRED - 1.f;

    constexpr float NOTHING_SAID = -1.f; // View::NO_INTRINSIC_METRIC

} // namespace

ConstraintLayout::ConstraintLayout(std::vector<LayoutConstraint> constraints, LayoutSolverLimits limits)
    : m_constraints(std::move(constraints))
    , m_limits(limits) {
    std::unordered_set<LayoutID> seen;
    for (const LayoutConstraint &constraint : m_constraints) {
        for (const LayoutID item : {constraint.first.item, constraint.second.item}) {
            if (item != 0 && seen.insert(item).second) { m_named.push_back(item); }
        }
    }
}

bool ConstraintLayout::isEqual(const LayoutStrategy &other) const {
    if (this == &other) { return true; }
    const auto *same = dynamic_cast<const ConstraintLayout *>(&other);
    if (same == nullptr || same->m_constraints.size() != m_constraints.size()) { return false; }
    if (same->m_limits.work != m_limits.work || same->m_limits.memory != m_limits.memory) { return false; }
    for (size_t index = 0; index < m_constraints.size(); ++index) {
        if (!m_constraints[index].isEqual(same->m_constraints[index])) { return false; }
    }
    return true;
}

// What was found: the views looked for, and the rectangle of each in the coordinates of the
// container.
struct ConstraintLayout::Solved {
    LayoutDiagnostic diagnostic;
    std::vector<LayoutID> items;
    std::vector<Rect> rects;
};

ConstraintLayout::Solved
ConstraintLayout::solve(const Rect *bounds, const LayoutProposal &proposal, LayoutContext &context) const {
    using Mode = LayoutProposal::Mode;
    const LayoutID container = context.container();
    Solved solved;
    std::vector<LayoutKnownRect> known;
    std::vector<LayoutConstraint> constraints = m_constraints;
    if (bounds != nullptr) {
        known.push_back({container, *bounds});
    } else {
        // The container is looked for too: at (0, 0), in the room proposed, and no larger than
        // the conditions make it.
        const LayoutItem box(container);
        solved.items.push_back(container);
        constraints.push_back(box.left() == 0.f);
        constraints.push_back(box.top() == 0.f);
        const auto fit = [&constraints](LayoutAnchor size, Mode mode, float room) {
            if (mode == Mode::Exactly) {
                constraints.push_back(size == room);
                return;
            }
            if (mode == Mode::AtMost) { constraints.push_back((size <= room).withPriority(ROOM_PRIORITY)); }
            constraints.push_back((size == 0.f).withPriority(LayoutPriority::FITTING_SIZE_LEVEL));
        };
        fit(box.width(), proposal.widthMode, proposal.width);
        fit(box.height(), proposal.heightMode, proposal.height);
    }

    // The views the conditions name. Each has to be one this layout may place: the context says
    // so of one it may not.
    for (const LayoutID item : m_named) {
        if (item == container) { continue; }
        if (context.parent(item) == 0) {
            solved.diagnostic = context.diagnostic();
            for (size_t index = 0; index < m_constraints.size() && solved.diagnostic.constraint < 0; ++index) {
                if (m_constraints[index].first.item == item || m_constraints[index].second.item == item) {
                    solved.diagnostic.constraint = static_cast<int32_t>(index);
                }
            }
            return solved;
        }
        solved.items.push_back(item);
    }

    // A view the conditions place something in is as large as they make it: the room its
    // subviews take is what is being found.
    std::unordered_set<LayoutID> placedInto;
    for (const LayoutID item : solved.items) {
        for (LayoutID outer = context.parent(item); outer != container && outer != 0; outer = context.parent(outer)) {
            if (!placedInto.insert(outer).second) { break; }
        }
    }

    // Any other view that says its size keeps to it where the conditions leave room: no larger
    // than what it says rather weakly, no smaller rather strongly (the content hugging and the
    // compression resistance of UIKit, at their priorities there).
    struct Said {
        LayoutID item = 0;
        Size size;
        size_t heightRules = 0; // where its two conditions of the height are
    };
    std::vector<Said> said;
    const auto keepTo = [&constraints](LayoutAnchor size, float value) {
        constraints.push_back((size <= value).withPriority(LayoutPriority::DEFAULT_LOW));
        constraints.push_back((size >= value).withPriority(LayoutPriority::DEFAULT_HIGH));
    };
    for (const LayoutID item : solved.items) {
        if (item == container || placedInto.count(item) != 0) { continue; }
        Said own;
        own.item = item;
        own.size = context.measure(item, LayoutProposal::unspecified());
        if (own.size.width > NOTHING_SAID) { keepTo(LayoutItem(item).width(), own.size.width); }
        if (own.size.height > NOTHING_SAID) {
            own.heightRules = constraints.size();
            keepTo(LayoutItem(item).height(), own.size.height);
        }
        // What says both may be higher where it is narrower.
        if (own.size.width > NOTHING_SAID && own.size.height > NOTHING_SAID) { said.push_back(own); }
    }
    if (context.hasFailed()) {
        solved.diagnostic = context.diagnostic();
        return solved;
    }

    LayoutSolution solution = solveConstraints(known, solved.items, constraints, m_limits);
    if (solution.diagnostic.isOk() && !said.empty()) {
        // A view that came out narrower than it asked to be may be higher there — a text that
        // wraps: it is asked about the width it got, and the rest is found once more.
        std::unordered_map<LayoutID, size_t> place;
        for (size_t index = 0; index < solved.items.size(); ++index) { place.emplace(solved.items[index], index); }
        bool another = false;
        for (const Said &own : said) {
            const float width = solution.rects[place[own.item]].size.width;
            if (width >= own.size.width - 0.5f) { continue; }
            const Size narrower = context.measure(own.item, LayoutProposal().withWidth(Mode::Exactly, width));
            if (narrower.height <= NOTHING_SAID || narrower.height == own.size.height) { continue; }
            constraints[own.heightRules].constant = narrower.height;
            constraints[own.heightRules + 1].constant = narrower.height;
            another = true;
        }
        if (another) { solution = solveConstraints(known, solved.items, constraints, m_limits); }
    }
    solved.diagnostic = std::move(solution.diagnostic);
    // A condition of this layout's own making is none of those given.
    if (solved.diagnostic.constraint >= static_cast<int32_t>(m_constraints.size())) {
        solved.diagnostic.constraint = -1;
    }
    solved.rects = std::move(solution.rects);
    return solved;
}

Size ConstraintLayout::measure(const LayoutProposal &proposal, LayoutContext &context) {
    const Solved solved = solve(nullptr, proposal, context);
    if (!solved.diagnostic.isOk()) {
        context.fail(solved.diagnostic);
        return Size();
    }
    return solved.rects.front().size; // the container is the first that was looked for
}

LayoutResult ConstraintLayout::arrange(const Rect &bounds, LayoutContext &context) {
    Solved solved = solve(&bounds, LayoutProposal(), context);
    LayoutResult result;
    if (!solved.diagnostic.isOk()) {
        result.diagnostic = std::move(solved.diagnostic);
        return result;
    }
    std::unordered_map<LayoutID, size_t> place;
    for (size_t index = 0; index < solved.items.size(); ++index) { place.emplace(solved.items[index], index); }
    // The corner of a view in the coordinates of the container: where it was found to be — on
    // whole points, as its frame will be —, or, of a view no condition names, where it is.
    const LayoutID container = context.container();
    const auto corner = [&](const auto &self, LayoutID view) -> Point {
        if (view == container || view == 0) { return Point(); }
        if (const auto found = place.find(view); found != place.end()) {
            const Point origin = solved.rects[found->second].origin;
            return Point(std::floor(origin.x + 0.5f), std::floor(origin.y + 0.5f));
        }
        const Point outer = self(self, context.parent(view));
        const Point origin = context.frame(view).origin;
        return Point(outer.x + origin.x, outer.y + origin.y);
    };
    result.frames.reserve(solved.items.size());
    for (size_t index = 0; index < solved.items.size(); ++index) {
        const LayoutID item = solved.items[index];
        const Point outer = corner(corner, context.parent(item));
        Rect frame = solved.rects[index];
        frame.origin.x -= outer.x;
        frame.origin.y -= outer.y;
        result.frames.push_back({item, frame});
    }
    return result;
}

} // namespace PandaUI
