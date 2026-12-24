#pragma once

#include "PandaUI/Core/Animated.hpp"
#include "PandaUI/Core/Appearance.hpp"
#include "PandaUI/Core/View.hpp"

namespace PandaUI {

// The look of a progress view: the track and the fill, their images, the height and the radius.
struct ProgressViewAppearance {
    ThemeColor track = ThemeColor::control;
    ThemeColor fill = ThemeColor::accent;
    LayerImage trackImage;
    LayerImage fillImage;
    float height = 6.f;
    float cornerRadius = -1.f;          // < 0: a pill, half the height
    float indeterminateSegment = 0.35f; // the fraction of the width the running segment takes
    double indeterminatePeriod = 1.1;   // seconds per pass from left to right
};

// Determinate (0..1) or indeterminate progress. A share set inside animate() is drawn on its
// way there (Core/Animation.hpp): a bar of health that drains, a download that catches up.
class ProgressView : public View {
public:
    ProgressView();

    // The look of the bars created from now on (Appearance.hpp).
    static ProgressViewAppearance &defaultAppearance();
    void setAppearance(const ProgressViewAppearance &appearance);
    const ProgressViewAppearance &appearance() const {
        return m_appearance;
    }

    // 0..1, clamped; turns indeterminate off. `animated` — the bar goes there on its way (the
    // setProgress(_:animated:) of a UIProgressView); inside animate() it does so by itself.
    void setProgress(float progress);
    void setProgress(float progress, bool animated);
    // Where it is set to, whatever is drawn on the way.
    float getProgress() const {
        return m_progress.value();
    }
    void setIndeterminate(bool indeterminate);
    bool isIndeterminate() const {
        return m_indeterminate;
    }
    void describeAccessibility(Accessibility &accessibility) const override;

protected:
    void update(double deltaTime) override;
    void draw(Rect bounds) override;
    void themeChanged() override;

private:
    void applyAppearance();
    float radiusFor(float height) const;

    ProgressViewAppearance m_appearance;
    Animated<float> m_progress{*this, 0.f};
    bool m_indeterminate = false;
    double m_phase = 0.0; // indeterminate animation phase, [0..1)
};

} // namespace PandaUI
