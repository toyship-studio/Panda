#pragma once

#include <PandaEditorKit/Widgets/EditorView.hpp>
#include "UI/Widgets/GizmoOverlay.hpp"
#include <PandaEditorKit/Widgets/Icons.hpp>
#include "UI/Panels/ViewportView.hpp"
#include <PandaEditorKit/Viewport/HelperLine.hpp> // Panda::HelperLine — the tools and the overlays of the modules build the geometry

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Editor {

// Viewport intents — implemented by the coordinator. Gizmo/camera reset come from the floating
// viewport overlay toolbar (UI-only, no 3D engine).
class ViewportPanelOutput {
public:
    virtual ~ViewportPanelOutput() = default;
    // LMB selection in the viewport: a click picks one entity, a drag stretches a rectangle
    // (ViewportViewOutput). start/current — local points, additive — adding to the selection. GPU
    // picking via the IDS-FBO is done by the engine.
    virtual void viewportDidRectSelect(
        PandaUI::Point start, PandaUI::Point current, bool additive, RectSelectPhase phase
    ) = 0;
    virtual void viewportDidPickGizmo(int mode) = 0;        // 0 — Move, 1 — Rotate, 2 — Scale
    virtual void viewportDidResetCamera() = 0;              // scene camera reset
    virtual void viewportDidPickCameraWay(bool orbit) = 0;  // the camera: round the selection (true) / flying
    virtual void viewportDidPickSpace(bool worldSpace) = 0; // gizmo: world (true) / local space
    // Assets (models, worlds) dropped into the world from the Content Browser: placed in it.
    virtual void viewportDidDropAssets(const std::vector<std::uint32_t> &assetIds, const std::string &kind) = 0;
    // The overlay gear: the display options popover (the viewport section of the editor scope)
    // next to the anchor.
    virtual void viewportDidRequestDisplayOptions(PandaUI::View *anchor) = 0;
    virtual void viewportDidRequestStopEditing() = 0; // the Stop button of the edit mode banner
};

// VIEW: viewport panel — the scene surface (ViewportView) + a floating overlay toolbar (gizmo, camera
// reset and way, the display options). It has no header of its own — it is the middle of the world tab.
// Implements ViewportViewOutput: bridges the scene input (picking/gizmo keys/focus) to its own
// ViewportPanelOutput.
class Commands;

class ViewportPanelView final : public EditorView, public ViewportViewOutput {
public:
    explicit ViewportPanelView(ViewportPanelOutput *output);

    // The tooltips of the tools name the keys of the keymap, whatever it is now, and the key the
    // steps of the gizmo are held by.
    void setKeyHints(const Commands &commands);

    // The frame of the Scene as the engine rendered it; flip for bottom-left-origin targets.
    void setSceneTexture(PandaUI::TextureHandle texture, bool flip) {
        m_scene->setSceneTexture(texture, flip);
    }
    // On-screen frame (points) of the scene surface — engine sizes its FBO/camera from it.
    PandaUI::Rect sceneWorldFrame() const {
        return m_scene->getWorldFrame();
    }
    // Once a frame, by the engine: the navigation and the pointer the Scene surface collected.
    SceneNavigation takeSceneNavigation() {
        return m_scene->takeNavigation();
    }
    ScenePointer takeScenePointer() {
        return m_scene->takePointer();
    }
    // Gizmo visibility (the engine decides: there is a selection and not PLAY). The overlay reads the
    // geometry from the engine itself.
    void setGizmoVisible(bool visible) {
        m_gizmoOverlay->setVisible(visible);
    }
    void setGizmoActive(bool active) { // the gizmo claims the LMB → the scene does not start a rect-select
        m_scene->setGizmoActive(active);
    }
    void setToolCapture(bool capture) { // a viewport tool takes the LMB away from rect-select
        m_scene->setToolCapture(capture);
    }
    // Edit mode in the viewport (tools of the editor parts of packages, e.g. the terrain
    // brush): an accent border around the whole panel + a banner with a caption and a Stop button.
    // The owner of the state is the coordinator; the panel only draws.
    void setEditingSession(bool active, const std::string &title);
    // The keyboard is on the Scene surface itself — not in the overlay over it.
    bool sceneHasFocus() const {
        return m_scene && m_scene->isFocused();
    }
    // The tool of the gizmo: 0 — Move, 1 — Rotate, 2 — Scale. As a press of its toolbar button.
    void setGizmoMode(int mode) {
        applyGizmoMode(mode);
    }
    // The way the camera of the world on screen is controlled, as its button shows it: the owner
    // of the state is the world (the coordinator tells it every frame).
    void setCameraOrbiting(bool orbiting);
    // Helper lines (collider outlines etc.), recomputed by the engine once per frame; a redraw happens
    // only when the set actually changes (the comparison is inside). The order is the importance:
    // the overlay draws the head of the list that fits into its share of the UI draw list.
    void setHelperLines(std::vector<Panda::HelperLine> lines);

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    // Asset drop target: a model ("asset.mesh") becomes entities of the world on screen, a world
    // ("asset.world") an instance in it.
    bool canAcceptDrop(const PandaUI::DragInfo &drag) override;
    void dragEntered(const PandaUI::DragInfo &drag) override;
    void dragExited() override;
    bool performDrop(const PandaUI::DragInfo &drag) override;

    // ViewportViewOutput.
    void viewportViewDidRectSelect(
        PandaUI::Point start, PandaUI::Point current, bool additive, RectSelectPhase phase
    ) override;

    void showCameraWay();            // the icon and the tooltip of the camera button
    void selectGizmo(int mode);      // highlight the active tool in the group (radio)
    void applyGizmoMode(int mode);   // highlight + outward intent (the toolbar buttons, the commands)
    void setDropActive(bool active); // canvas highlight on drag-over of a compatible asset
    void applyBorder(); // single point for the panel border (drag-over and the edit mode)

    ViewportPanelOutput *m_output;
    std::shared_ptr<PandaUI::Panel> m_sceneHost;      // the scene column: the surface and the overlays over it
    std::shared_ptr<ViewportView> m_scene;            // scene surface (camera/picking input)
    std::shared_ptr<class HelperLinesOverlay> m_helperLines; // wireframe helpers (colliders) above the scene
    std::shared_ptr<GizmoOverlayView> m_gizmoOverlay; // the gizmo drawn over the frame
    std::shared_ptr<PandaUI::Panel> m_topStrip;       // what floats along the top edge: the toolbar, the banner
    std::shared_ptr<PandaUI::Panel> m_overlay;        // floating toolbar (the style is updated in setupStyle)
    std::shared_ptr<PandaUI::Panel> m_editBannerHost; // the cell of the banner in the strip (does not catch input)
    std::shared_ptr<PandaUI::Panel> m_editBanner;     // edit mode banner
    std::shared_ptr<PandaUI::Label> m_editBannerLabel;
    std::vector<std::shared_ptr<IconButton>> m_gizmoButtons; // Move/Rotate/Scale — radio group
    std::shared_ptr<IconButton> m_spaceButton;               // Local/World toggle (swaps the icon)
    bool m_worldSpace = true;
    std::shared_ptr<IconButton> m_cameraButton; // Fly/Orbit toggle (swaps the icon)
    bool m_orbiting = false;
    std::string m_flyHint, m_orbitHint; // its tooltips, with the key of the keymap
    bool m_dropActive = false; // the cursor is dragging a compatible asset over the canvas
    bool m_editActive = false; // the edit mode is in progress (border + banner)
};

} // namespace Editor
