#pragma once

#include "PandaUI/Elements/Panel.hpp"
#include "PandaUI/Layout/Layout.hpp"

#include <memory>

namespace PandaUI {

enum class StackAxis {
    Vertical,   // children top to bottom (VStack)
    Horizontal, // children left to right (HStack)
};

// A syntactic-sugar container over Panel: lays out children in a column/row with spacing and
// alignment. A thin wrapper over layout() (flexDirection/gap/align) for readable call sites; does
// not scroll and does not virtualize (for many items use CollectionView). VStack/HStack are the
// vertical()/horizontal() factories.
class StackView : public Panel {
public:
    // A row unless said, as a UIStackView.
    explicit StackView(StackAxis axis = StackAxis::Horizontal, float spacing = 0.f);

    void setAxis(StackAxis axis);
    StackAxis axis() const {
        return m_axis;
    }
    void setSpacing(float spacing); // between the views, along the axis
    float spacing() const {
        return m_spacing;
    }
    void setAlignment(Align alignment); // of the views across the axis
    Align alignment() const {
        return m_alignment;
    }
    void setDistribution(Justify distribution); // of the views along the axis
    Justify distribution() const {
        return m_distribution;
    }

    // The views of the stack, in the names of a UIStackView. Every subview of a stack is
    // arranged by it: these are addSubview, insertSubview, removeSubview and getSubviews.
    void addArrangedSubview(std::shared_ptr<View> view) {
        addSubview(std::move(view));
    }
    void insertArrangedSubview(std::shared_ptr<View> view, size_t index) {
        insertSubview(std::move(view), index);
    }
    void removeArrangedSubview(std::shared_ptr<View> view) {
        removeSubview(std::move(view));
    }
    const std::vector<std::shared_ptr<View>> &arrangedSubviews() const {
        return getSubviews();
    }

    static std::shared_ptr<StackView> vertical(float spacing = 0.f);
    static std::shared_ptr<StackView> horizontal(float spacing = 0.f);

private:
    StackAxis m_axis;
    float m_spacing;
    Align m_alignment = Align::Stretch;
    Justify m_distribution = Justify::Start;
};

} // namespace PandaUI
