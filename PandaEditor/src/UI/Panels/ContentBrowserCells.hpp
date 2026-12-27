#pragma once

// What the Content Browser shows a file with: the look of its kind, and the cells — a folder of
// the tree, a file of the grid, a row of the list, a folder of the path.

#include <Panda/Assets/Base/Asset.hpp>
#include <Panda/Assets/Base/Path.hpp>
#include <PandaUI/PandaUI.hpp>

#include <functional>
#include <memory>
#include <string>

namespace Editor {

// The look of a kind is its entry in the editor registry (EditorExtensions::assetKinds), for the
// kinds of the core and of the modules alike; a file of no kind is a gray generic file.
PandaUI::Color colorForType(const std::string &type, bool folder);
const char *iconForType(const std::string &type, bool folder);
// The icon of a file: of its asset as the editor shows it everywhere (EditorHost::assetIcon: a
// world says what it is in the project), else of its kind.
const char *iconForFile(Panda::AssetId asset, const std::string &type);

// A folder of the tree beside the grid.
class FolderCell final : public PandaUI::Panel {
public:
    FolderCell();
    void setText(const std::string &text);

private:
    std::shared_ptr<PandaUI::Label> m_label;
};

// A file or a folder of the grid: its picture, or the icon of its kind, over its name.
class AssetCell final : public PandaUI::Panel {
public:
    static constexpr float PREVIEW_SIDE = 62.f; // side of the square slot of the picture

    AssetCell();
    // thumbnail (from an FBO, flipped) replaces the type icon when the handle is valid; an
    // unregistered file gets a gray generic icon and a muted caption. broken — the asset's files
    // are incomplete or unreadable (the Output panel says what is wrong): the frame turns red.
    void bind(
        const std::string &name,
        const std::string &type,
        const char *icon,
        bool folder,
        bool registered,
        PandaUI::TextureHandle thumbnail,
        bool broken = false
    );

private:
    std::shared_ptr<PandaUI::Panel> m_preview;
    std::shared_ptr<PandaUI::ImageView> m_icon;
    std::shared_ptr<PandaUI::Label> m_label;
};

// A row of the list: the icon of the kind — or, in a row tall enough, the picture of the asset —,
// the name and — for a found entry — its folder.
class ListCell final : public PandaUI::Panel {
public:
    ListCell();
    // registered — a file the engine knows (an unknown one is muted, as in the grid); broken — its
    // files are incomplete or unreadable. rowHeight — of the list now; thumbnail — the picture of
    // the asset, when the row is tall enough to show one and the asset has it.
    void bind(
        const std::string &name,
        const char *icon,
        PandaUI::ThemeColor tint,
        bool registered,
        bool broken,
        const std::string &detail,
        float rowHeight,
        PandaUI::TextureHandle thumbnail
    );

private:
    std::shared_ptr<PandaUI::Panel> m_slot;
    std::shared_ptr<PandaUI::ImageView> m_icon;
    std::shared_ptr<PandaUI::Label> m_name;
    std::shared_ptr<PandaUI::Label> m_detail;
};

// A folder of the path over the files: a click goes there, a drop goes into it.
class Crumb final : public PandaUI::Control {
public:
    Crumb(const std::string &text, Panda::path_t folder, bool current, std::function<void()> onClick);
    const Panda::path_t &folder() const {
        return m_folder;
    }
    void describeAccessibility(PandaUI::Accessibility &accessibility) const override;

protected:
    void performPrimaryAction() override;
    void controlStateChanged(PandaUI::ControlState before, PandaUI::ControlState now) override;
    void themeChanged() override;

private:
    void applyStyle();

    Panda::path_t m_folder;
    bool m_current;
    std::shared_ptr<PandaUI::Label> m_label;
    std::function<void()> m_onClick;
};

} // namespace Editor
