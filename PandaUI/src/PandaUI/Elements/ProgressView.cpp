#include "PandaUI/Elements/ProgressView.hpp"
#include <cstdio>

#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <algorithm>

namespace PandaUI {

ProgressViewAppearance &ProgressView::defaultAppearance() {
    static ProgressViewAppearance appearance;
    return appearance;
}

ProgressView::ProgressView()
    : m_appearance(defaultAppearance()) {
    applyAppearance();
}

void ProgressView::setAppearance(const ProgressViewAppearance &appearance) {
    m_appearance = appearance;
    applyAppearance();
}

float ProgressView::radiusFor(float height) const {
    return m_appearance.cornerRadius < 0.f ? height * 0.5f : m_appearance.cornerRadius;
}

void ProgressView::applyAppearance() {
    layout().setHeight(Length::points(m_appearance.height));
    setBackgroundColor(m_appearance.track);
    layer().setCornerRadius(radiusFor(m_appearance.height));
    if (m_appearance.trackImage) {
        layer().setBackgroundImage(m_appearance.trackImage);
    } else {
        layer().clearBackgroundImage();
    }
    setNeedsDisplay();
}

void ProgressView::setProgress(float progress) {
    if (m_indeterminate) {
        m_indeterminate = false;
        setNeedsDisplay();
    }
    m_progress = std::clamp(progress, 0.f, 1.f); // asks for a frame when it changes
}

void ProgressView::setProgress(float progress, bool animated) {
    if (!animated) {
        setProgress(progress);
        return;
    }
    animate(Motion::standard, [this, progress] { setProgress(progress); });
}

void ProgressView::setIndeterminate(bool indeterminate) {
    if (m_indeterminate == indeterminate) { return; }
    m_indeterminate = indeterminate;
    m_phase = 0.0;
    setNeedsDisplay();
}

void ProgressView::update(double deltaTime) {
    if (!m_indeterminate) { return; }
    // Animation: the 0..1 phase is looped. The frame is marked dirty only while the bar is indeterminate
    // and visible — no frames are spent on a determinate/hidden bar.
    m_phase += deltaTime / m_appearance.indeterminatePeriod;
    if (m_phase >= 1.0) { m_phase -= 1.0; }
    setNeedsDisplay();
}

void ProgressView::draw(Rect bounds) {
    Context *context = getContext();
    if (!context) { return; }
    UIRenderer &renderer = context->getRenderer();

    const float w = bounds.size.width;
    const float h = bounds.size.height;
    if (w <= 0.f || h <= 0.f) { return; }

    const float radius = radiusFor(h);
    const float baseX = bounds.origin.x;
    const float baseY = bounds.origin.y;

    // The track is drawn by the layer (background + rounding). Here — only the fill on top.
    float fillX = 0.f;
    float fillW = 0.f;
    if (m_indeterminate) {
        // The leading edge (head) travels from 0 to w+segment; the tail lags behind by segment. Both
        // are clamped to [0,w]: the segment smoothly "grows" from the left edge at the start of the cycle
        // and "drains away" past the right edge at the end — without abruptly appearing at full width.
        const float segment = w * m_appearance.indeterminateSegment;
        const float head = static_cast<float>(m_phase) * (w + segment);
        const float right = std::min(w, head);
        const float left = std::max(0.f, head - segment);
        fillX = left;
        fillW = std::max(0.f, right - left);
    } else {
        fillW = w * std::clamp(m_progress.presented(), 0.f, 1.f); // a spring may pass the ends
    }
    if (fillW <= 0.f) { return; }

    const Rect fill(baseX + fillX, baseY, fillW, h);
    if (m_appearance.fillImage) {
        renderer.drawImage(m_appearance.fillImage, fill);
    } else {
        renderer.drawRoundedRect(fill, std::min(radius, fillW * 0.5f), m_appearance.fill.resolve());
    }
}

void ProgressView::themeChanged() {
    setNeedsDisplay(); // the tokens resolve at draw
}

void ProgressView::describeAccessibility(Accessibility &accessibility) const {
    accessibility.role = "progress";
    if (m_indeterminate) {
        accessibility.value = "indeterminate";
    } else {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%g", m_progress.value());
        accessibility.value = buffer;
    }
    accessibility.atomic = true;
}

} // namespace PandaUI
