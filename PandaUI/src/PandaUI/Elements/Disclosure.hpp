#pragma once

#include "PandaUI/Rendering/UIRenderer.hpp"

namespace PandaUI {

// The arrow of what opens and closes — a row of a tree, the header of a section — about `center`:
// "›" closed (`open` 0), "⌄" open (1), and turned from the one to the other in between.
inline void drawDisclosure(
    UIRenderer &renderer, Point center, float open, float longSide, float shortSide, float thickness, Color color
) {
    const float cx = center.x;
    const float cy = center.y;
    if (open >= 1.f) {
        renderer.drawLine(Point(cx - longSide, cy - shortSide), Point(cx, cy + shortSide), thickness, color);
        renderer.drawLine(Point(cx, cy + shortSide), Point(cx + longSide, cy - shortSide), thickness, color);
        return;
    }
    // The open arrow is the closed one a quarter turn on.
    const bool turned = open > 0.f;
    if (turned) { renderer.pushTransform(AffineTransform::rotation(90.f * open, center)); }
    renderer.drawLine(Point(cx - shortSide, cy - longSide), Point(cx + shortSide, cy), thickness, color);
    renderer.drawLine(Point(cx + shortSide, cy), Point(cx - shortSide, cy + longSide), thickness, color);
    if (turned) { renderer.popTransform(); }
}

} // namespace PandaUI
