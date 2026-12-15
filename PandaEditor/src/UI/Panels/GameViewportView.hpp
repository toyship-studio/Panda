#pragma once

#include <PandaUI/PandaUI.hpp>

#include <memory>
#include <string>

namespace Editor {

// The surface of the Game, the middle of the world tab in the place of the World view while it
// shows the game: the frame of the game as the game shows it — the main camera, the game UI on
// top, no editor layer (outline, gizmo, helpers). It catches the focus so that the keys go to the
// game, and consumes no pointer event: clicks reach Panda::Input, where the scripts read them.
// The engine feeds the texture of the Game surface (EditorViewports).
class GameViewportView final : public PandaUI::Panel {
public:
    GameViewportView();

    // The output texture of the Game surface; flipVertical for bottom-left-origin render targets.
    void setTexture(PandaUI::TextureHandle texture, bool flipVertical);
    // What the surface says: in its middle while it has no frame to show ("No world is open"), or
    // — `overFrame` — as a note on a plate at the top of the frame ("No main camera…"), readable
    // over any picture. Empty — nothing.
    void setMessage(const std::string &text, bool overFrame = false);

protected:
    bool pointerDown(PandaUI::PointerEvent &event) override;

private:
    std::shared_ptr<PandaUI::ImageView> m_image;
    std::shared_ptr<PandaUI::Label> m_message;
    std::shared_ptr<PandaUI::Label> m_note;
};

} // namespace Editor
