#include "UI/Panels/Toolbar.hpp"

#include "UI/Commands.hpp"

#include "PandaUI/Elements/Menu.hpp"
#include "PandaUI/Elements/Popup.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <optional>

#include <memory>

namespace Editor {

using namespace PandaUI;

namespace {
    constexpr float TOOLBAR_HEIGHT = 42.f; // design.md §3
    constexpr float ACTION_SIZE = 28.f;    // toolbar icon buttons
    constexpr float TRANSPORT_W = 30.f;
    constexpr float TRANSPORT_H = 28.f;
    constexpr float PLAY_MENU_W = 14.f; // the arrow of the Play menu: a narrow part of the same capsule
    constexpr float PLAY_MENU_ICON = 10.f;
    constexpr float PLAY_MENU_WIDTH = 270.f; // "Play from Start World (name)" in a line

    // Vertical 1×20 divider between icon groups.
    std::shared_ptr<Panel> makeDivider() {
        auto divider = std::make_shared<Panel>();
        divider->setUserInteractionEnabled(false);
        divider->layout().setSize({1.f, 20.f});
        divider->layout().setMargin(Edge::Horizontal, 4.f);
        divider->setBackgroundColor(ThemeColor::border);
        return divider;
    }
} // namespace

ToolbarPanelView::ToolbarPanelView(ToolbarOutput *output)
    : m_output(output) {
    addSubviews();
    setupLayout();
    setupStyle();
}

void ToolbarPanelView::addSubviews() {
    // LEFT: actions (back/forward | undo/redo | save/export). flexBasis 0 + flexGrow 1 on the left and right
    // zones: both split the WHOLE width equally (not just the free space) — the capsule is strictly
    // centered regardless of the content on the left.
    auto left = std::make_shared<Panel>();
    left->setBackgroundColor(Color(0x00000000));
    left->layout().setFlexDirection(FlexDirection::Row);
    left->layout().setAlignItems(Align::Center);
    left->layout().setGap(6.f);
    left->layout().setFlexGrow(1.f);
    left->layout().setFlexBasis(0.f);

    // Selection history (editor tabs): back/forward, like in a browser. Restoring a closed
    // tab is also "back": the history stores objects, the tab is recreated by the selection.
    // A UI test finds the button by what it does: its tooltip carries the keys.
    m_back = std::make_shared<IconButton>(Ic::ChevronLeft, Ic::ToolbarSize, ACTION_SIZE);
    m_back->setAccessibilityIdentifier("back");
    m_back->setTooltip("Back (selection history)");
    m_back->setOnClick([this] { m_output->toolbarDidNavigateBack(); });
    m_back->setEnabled(false); // there is no history at startup
    left->addSubview(m_back);

    m_forward = std::make_shared<IconButton>(Ic::ChevronRight, Ic::ToolbarSize, ACTION_SIZE);
    m_forward->setAccessibilityIdentifier("forward");
    m_forward->setTooltip("Forward (selection history)");
    m_forward->setOnClick([this] { m_output->toolbarDidNavigateForward(); });
    m_forward->setEnabled(false);
    left->addSubview(m_forward);

    left->addSubview(makeDivider());

    m_undo = std::make_shared<IconButton>(Ic::Undo, Ic::ToolbarSize, ACTION_SIZE);
    m_undo->setAccessibilityIdentifier("undo");
    m_undo->setOnClick([this] { m_output->toolbarDidUndo(); });
    left->addSubview(m_undo);

    m_redo = std::make_shared<IconButton>(Ic::Redo, Ic::ToolbarSize, ACTION_SIZE);
    m_redo->setAccessibilityIdentifier("redo");
    m_redo->setOnClick([this] { m_output->toolbarDidRedo(); });
    left->addSubview(m_redo);

    left->addSubview(makeDivider());

    m_save = std::make_shared<IconButton>(Ic::Save, Ic::ToolbarSize, ACTION_SIZE);
    m_save->setAccessibilityIdentifier("save");
    m_save->setOnClick([this] { m_output->toolbarDidSave(); });
    left->addSubview(m_save);

    auto exportButton = std::make_shared<IconButton>(Ic::Export, Ic::ToolbarSize, ACTION_SIZE);
    exportButton->setAccessibilityIdentifier("export");
    exportButton->setTooltip("Export Game");
    exportButton->setOnClick([this] { m_output->toolbarDidExport(); });
    left->addSubview(exportButton);

    addSubview(left);

    // CENTER: the switch of the middle of the world tab, then the Play / Stop transport capsule
    // (recessed track, colored icons).
    auto center = std::make_shared<Panel>();
    center->setBackgroundColor(Color(0x00000000));
    center->layout().setFlexDirection(FlexDirection::Row);
    center->layout().setAlignItems(Align::Center);
    center->layout().setGap(8.f);
    m_view = std::make_shared<SegmentedControl>();
    m_view->setAccessibilityIdentifier("view");
    m_view->setSegments({"World", "Game"}); // the world as the editor shows it, or the game it runs
    m_view->setSelectedSegmentIndex(0);
    m_view->setOnSelectionChanged([this](SegmentedControl &control) {
        if (!m_settingView) { m_output->toolbarDidSelectView(control.selectedSegmentIndex() == 1); }
    });
    center->addSubview(m_view);

    auto capsule = std::make_shared<Panel>();
    capsule->setBackgroundColor(ThemeColor::inputDeep);
    capsule->layout().setFlexDirection(FlexDirection::Row);
    capsule->layout().setAlignItems(Align::Center);
    capsule->layout().setGap(2.f);
    capsule->layout().setPadding(3.f);
    capsule->layer().setCornerRadius(Radius::md);
    capsule->layer().setBorderWidth(1.f);
    capsule->layer().setBorderColor(ThemeColor::borderMed);

    // fixed: the constant color of the icon (success, danger); nullopt — neutral (muted → hover primary).
    auto makeTransport = [](const char *icon, std::optional<ThemeColor> fixed) {
        auto button = std::make_shared<IconButton>(icon, Ic::ToolbarSize, TRANSPORT_W);
        button->setButtonSize(TRANSPORT_W, TRANSPORT_H);
        if (fixed) { button->setFixedColor(*fixed); }
        return button;
    };

    m_play = makeTransport(Ic::Play, ThemeColor::success);
    m_play->setAccessibilityIdentifier("play");
    m_play->setOnClick([this] { m_output->toolbarDidTapPlay(); });
    capsule->addSubview(m_play);

    // Where the game starts, as the drop-down of a Start button: Play itself stays one icon.
    m_playMenu = std::make_shared<IconButton>(Ic::ChevronDown, PLAY_MENU_ICON, PLAY_MENU_W);
    m_playMenu->setButtonSize(PLAY_MENU_W, TRANSPORT_H);
    m_playMenu->setAccessibilityIdentifier("playFrom");
    m_playMenu->setTooltip("Where Play Starts");
    m_playMenu->setOnClick([this] { showPlayMenu(); });
    capsule->addSubview(m_playMenu);

    m_stop = makeTransport(Ic::Stop, ThemeColor::danger);
    m_stop->setAccessibilityIdentifier("stop");
    m_stop->setOnClick([this] { m_output->toolbarDidTapStop(); });
    capsule->addSubview(m_stop);

    center->addSubview(capsule);
    addSubview(center);

    // RIGHT: the same basis 0 + grow 1 pair as on the left, with the update indicator at its end.
    auto right = std::make_shared<Panel>();
    right->setBackgroundColor(Color(0x00000000));
    right->layout().setFlexDirection(FlexDirection::Row);
    right->layout().setAlignItems(Align::Center);
    right->layout().setFlexGrow(1.f);
    right->layout().setFlexBasis(0.f);
    auto filler = std::make_shared<Panel>();
    filler->setBackgroundColor(Color(0x00000000));
    filler->layout().setFlexGrow(1.f);
    right->addSubview(filler);
    m_update = std::make_shared<UpdateIndicatorView>(this);
    m_update->layout().setMargin(Edge::Horizontal, 8.f);
    right->addSubview(m_update);
    addSubview(right);
}

// The tooltips name the keys of the commands the buttons run: the keymap's, whatever it is now.
void ToolbarPanelView::setKeyHints(const Commands &commands) {
    m_undo->setTooltip(commands.hint("Undo", "edit.undo"));
    m_redo->setTooltip(commands.hint("Redo", "edit.redo"));
    m_save->setTooltip(commands.hint("Save All", "file.saveAll"));
    m_playHint = commands.hint("Play", "world.play");
    m_playStartHint = commands.hint("Play from Start World", "world.play");
    showPlayTooltip();
    m_stop->setTooltip(commands.hint("Stop", "world.stop"));
}

void ToolbarPanelView::showPlayTooltip() {
    m_play->setTooltip(m_playsStartWorld ? m_playStartHint : m_playHint);
}

void ToolbarPanelView::setPlayChoice(bool startWorld, const std::string &startWorldName) {
    m_playsStartWorld = startWorld;
    m_startWorldName = startWorldName;
    showPlayTooltip();
}

// The two places a game starts in. Picking one starts the game there, and Play — the button, its
// key — repeats the pick: the tick says which.
void ToolbarPanelView::showPlayMenu() {
    Context *context = getContext();
    if (context == nullptr) { return; }
    auto menu = std::make_shared<Menu>();
    MenuAppearance appearance = menu->appearance();
    appearance.width = PLAY_MENU_WIDTH;
    menu->setAppearance(appearance);
    menu->addItem("Play This World", !m_playsStartWorld, [this] { m_output->toolbarDidPickPlay(false); });
    menu->addItem(
        m_startWorldName.empty() ? "Play from Start World" : "Play from Start World (" + m_startWorldName + ")",
        m_playsStartWorld, [this] { m_output->toolbarDidPickPlay(true); }
    );
    auto popup = std::make_shared<Popup>(menu, m_playMenu->getWorldFrame());
    menu->setOnItemSelected([overlay = popup.get()] { overlay->dismiss(); });
    context->addOverlay(popup);
}

void ToolbarPanelView::setUpdateStatus(const UpdateIndicatorModel &model) {
    if (m_update) { m_update->setModel(model); }
}

void ToolbarPanelView::updateIndicatorDidActivate() {
    m_output->toolbarDidActivateUpdate();
}

void ToolbarPanelView::updateIndicatorDidDismiss() {
    m_output->toolbarDidDismissUpdate();
}

void ToolbarPanelView::setCanNavigate(bool back, bool forward) {
    if (m_back) { m_back->setEnabled(back); }
    if (m_forward) { m_forward->setEnabled(forward); }
}

void ToolbarPanelView::setCanUndo(bool canUndo) {
    if (m_undo) { m_undo->setEnabled(canUndo); }
}

void ToolbarPanelView::setCanRedo(bool canRedo) {
    if (m_redo) { m_redo->setEnabled(canRedo); }
}

void ToolbarPanelView::setCanPlay(bool canPlay) {
    if (m_play) { m_play->setEnabled(canPlay); }
    if (m_playMenu) { m_playMenu->setEnabled(canPlay); }
}

void ToolbarPanelView::setCanStop(bool canStop) {
    if (m_stop) { m_stop->setEnabled(canStop); }
}

void ToolbarPanelView::setShownView(bool game, bool enabled) {
    if (!m_view) { return; }
    m_settingView = true;
    m_view->setSelectedSegmentIndex(game ? 1 : 0);
    m_settingView = false;
    m_view->setEnabled(enabled);
}

void ToolbarPanelView::setupLayout() {
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);
    layout().setGap(6.f);
    layout().setHeight(Length::points(TOOLBAR_HEIGHT));
    layout().setFlexShrink(0.f); // the toolbar has a fixed height
    layout().setPadding(Edge::Horizontal, 10.f);
}

void ToolbarPanelView::setupStyle() {
    setBackgroundColor(ThemeColor::surface); // bg/toolbar — a separate strip above the content
}

} // namespace Editor
