#pragma once

#include "PandaUI/Layout/LayoutStrategy.hpp"

namespace PandaUI {

// The layout of ChildLayout::constraints: the views named by the conditions are placed where the
// solver (solveConstraints) finds them. It reads the views through the context alone, as a
// layout of one's own does.
class ConstraintLayout final : public LayoutStrategy {
public:
    ConstraintLayout(std::vector<LayoutConstraint> constraints, LayoutSolverLimits limits);

    const std::vector<LayoutConstraint> &constraints() const {
        return m_constraints;
    }

    Size measure(const LayoutProposal &proposal, LayoutContext &context) override;
    LayoutResult arrange(const Rect &bounds, LayoutContext &context) override;
    bool isEqual(const LayoutStrategy &other) const override;

private:
    struct Solved;
    // The rectangles of the views the conditions name, in the coordinates of the container: of
    // a container of the size given, or — `bounds` is null — of one as small as the conditions
    // and the room proposed let it be, which is then the first of them.
    Solved solve(const Rect *bounds, const LayoutProposal &proposal, LayoutContext &context) const;

    std::vector<LayoutConstraint> m_constraints;
    LayoutSolverLimits m_limits;
    std::vector<LayoutID> m_named; // every view the conditions name, once, in the order they come
};

// The layout of ChildLayout::manual: the frames it was given, and nothing for a view it has
// none for.
class ManualLayout final : public LayoutStrategy {
public:
    explicit ManualLayout(std::vector<LayoutFrame> frames = {});
    // The one that was given no frames, for every view that has it.
    static const std::shared_ptr<LayoutStrategy> &shared();

    const std::vector<LayoutFrame> &frames() const {
        return m_frames;
    }

    Size measure(const LayoutProposal &proposal, LayoutContext &context) override;
    LayoutResult arrange(const Rect &bounds, LayoutContext &context) override;
    bool isEqual(const LayoutStrategy &other) const override;

private:
    std::vector<LayoutFrame> m_frames;
};

} // namespace PandaUI
