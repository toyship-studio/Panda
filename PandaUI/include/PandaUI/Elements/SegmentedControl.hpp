#pragma once

#include "PandaUI/Core/Appearance.hpp"
#include "PandaUI/Elements/Control.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace PandaUI {

// Horizontal exclusive selector: several segments, the selected one is always visible.
// Unlike Combobox (a dropdown list for "many" options), there are few options here
// and all are in plain view — tool modes, Local/World, etc. Single-selection.
// Built as a track container with inner segment Controls (like ListView rows).
// The look of a segmented control: the track, the plates of the segments and their text per state,
// the font, the geometry.
struct SegmentedControlAppearance {
    ThemeColor track = ThemeColor::control;
    ThemeColor trackFocusBorder = ThemeColor::borderStrong; // a soft border around the whole control in focus
    LayerImage trackImage;
    ThemeColor segmentSelected = ThemeColor::accentSecondary; // the selected plate; does not depend on the focus
    ThemeColor segmentHovered = ThemeColor::controlHover;
    ThemeColor segmentSelectedDisabled = ThemeColor::controlPressed;
    LayerImage segmentSelectedImage;
    ThemeColor textSelected = ThemeColor::onAccent;
    ThemeColor textNormal = ThemeColor::textMuted;
    ThemeColor textHovered = ThemeColor::textPrimary;
    ThemeColor textDisabled = ThemeColor::textDisabled;
    Font font = Font(16.f);
    float height = 28.f; // the height of the fields and buttons
    float trackRadius = Radius::sm;
    float segmentRadius = Radius::xs; // nested: the track radius less its padding
    float trackPadding = 2.f;
    float segmentPaddingX = 10.f; // breathing room around the label
    float minSegmentWidth = 36.f;
    float focusBorderWidth = 1.f;
};

class SegmentedControl : public Control {
public:
    using SelectionChangedCallback = std::function<void(SegmentedControl &)>;

    SegmentedControl();
    explicit SegmentedControl(std::vector<std::string> items); // setSegments(items)
    ~SegmentedControl() override;

    // The look of the controls created from now on (Appearance.hpp).
    static SegmentedControlAppearance &defaultAppearance();
    void setAppearance(const SegmentedControlAppearance &appearance);
    const SegmentedControlAppearance &appearance() const {
        return m_appearance;
    }

    // The segments, by their titles. The first segment a control gets is selected; the selected
    // index follows its segment when others come or go before it.
    void setSegments(std::vector<std::string> segments);
    const std::vector<std::string> &segments() const {
        return m_segments;
    }
    int numberOfSegments() const {
        return static_cast<int>(m_segments.size());
    }
    // One segment (the functions of a UISegmentedControl): its title — empty for an index
    // there is no segment at —, a new one at an index (the end, when there are fewer), one
    // taken away, all of them.
    std::string titleForSegment(int index) const;
    void setTitle(std::string title, int index);
    void insertSegment(std::string title, int index);
    void removeSegment(int index);
    void removeAllSegments();
    void setSelectedSegmentIndex(int index); // -1 — no selection
    int selectedSegmentIndex() const {
        return m_selectedIndex;
    }
    std::string selectedText() const;

    void setOnSelectionChanged(SelectionChangedCallback callback);

    void setEnabled(bool enabled) override; // its segments with it
    bool keyDown(KeyEvent &event) override; // ←/↑ — previous segment, →/↓ — next (when focused)
    void describeAccessibility(Accessibility &accessibility) const override {
        accessibility.role = "segmentedControl";
        accessibility.value = selectedText();
    }

protected:
    // The segments take the presses: the control itself is pressed nowhere.
    bool acceptsPointer(const PointerEvent &) const override {
        return false;
    }
    void focusChanged(bool focused) override;
    void themeChanged() override;

private:
    class Segment;

    void rebuild();
    void selectFromUser(int index);
    void applyAppearance(); // the geometry of the track; the segments are rebuilt
    void applyStyles();
    void updateFocusBorder(); // soft neutral border around the whole control when focused (not flashy)

    SegmentedControlAppearance m_appearance;
    std::vector<std::string> m_segments;
    std::vector<Segment *> m_segmentViews; // ownership is in m_subviews; non-owning here
    int m_selectedIndex = -1;
    SelectionChangedCallback m_onSelectionChanged;
};

} // namespace PandaUI
