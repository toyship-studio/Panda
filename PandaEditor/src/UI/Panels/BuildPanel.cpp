#include "UI/Panels/BuildPanel.hpp"

#include "UI/Widgets/BuildLogView.hpp"

#include <PandaEditorKit/EditorHost.hpp>
#include <PandaEditorKit/Widgets/Icons.hpp>
#include <PandaEditorKit/Widgets/Typography.hpp>

#include <utility>

namespace Editor {

using namespace PandaUI;

namespace {
    constexpr float ACTION_HEIGHT = 24.f; // the buttons of the bar (like Clear in the console)
    constexpr Panda::BuildTargetKind SCRIPTS = Panda::BuildTargetKind::Scripts;
} // namespace

BuildPanelView::BuildPanelView(Panda::ProjectBuilds &builds)
    : m_builds(builds) {
    addSubviews();
    setupLayout();
    setupStyle();
    m_builds.setOutput(this);
}

BuildPanelView::~BuildPanelView() {
    m_builds.setOutput(nullptr);
}

std::shared_ptr<IconButton> BuildPanelView::makeAction(const char *icon, const char *title, const char *tooltip) {
    auto button = std::make_shared<IconButton>(icon, Ic::RowSize, ACTION_HEIGHT);
    button->setCornerRadius(Radius::sm);
    if (title != nullptr) { button->setTitle(title); }
    button->setTooltip(tooltip);
    button->layout().setFlexShrink(0.f);
    return button;
}

void BuildPanelView::addSubviews() {
    /* --- The bar: what is built, then the actions by their names --- */
    auto bar = std::make_shared<Panel>();
    bar->setBackgroundColor(Color(0x00000000));
    bar->layout().setFlexDirection(FlexDirection::Row);
    bar->layout().setFlexWrap(Wrap::Wrap); // a narrow dock: the actions go to a second line
    bar->layout().setAlignItems(Align::Center);
    bar->layout().setFlexShrink(0.f);
    bar->layout().setGap(6.f);
    bar->layout().setPadding(Edge::Horizontal, 8.f);
    bar->layout().setPadding(Edge::Vertical, 4.f);

    m_config = std::make_shared<SegmentedControl>();
    m_config->setSegments({"Debug", "Release"});
    m_config->setSelectedSegmentIndex(m_builds.scriptsConfig() == Panda::BuildConfig::Release ? 1 : 0);
    m_config->setOnSelectionChanged([this](SegmentedControl &config) {
        m_builds.setScriptsConfig(
            config.selectedSegmentIndex() == 1 ? Panda::BuildConfig::Release : Panda::BuildConfig::Debug
        );
    });
    bar->addSubview(m_config);

    const auto start = [this](Panda::BuildAction action) { m_builds.start(SCRIPTS, action); };
    m_buildButton = makeAction(Ic::Build, "Build", "Compile the scripts and load them");
    m_buildButton->setOnClick([start] { start(Panda::BuildAction::Build); });
    bar->addSubview(m_buildButton);

    m_cleanButton = makeAction(Ic::Trash, "Clean", "Delete the build folder");
    m_cleanButton->setOnClick([start] { start(Panda::BuildAction::Clean); });
    bar->addSubview(m_cleanButton);

    m_stopButton = makeAction(Ic::Stop, "Stop", "Stop the build that runs");
    m_stopButton->setOnClick([this] { m_builds.cancel(); });
    bar->addSubview(m_stopButton);

    auto spacer = std::make_shared<Panel>();
    spacer->setBackgroundColor(Color(0x00000000));
    spacer->layout().setFlexGrow(1.f);
    bar->addSubview(spacer);

    auto toolchain = makeAction(Ic::Configure, "Toolchain", "The programs a build runs: the editor settings");
    toolchain->setOnClick([] { editorHost().openSettings(Panda::SettingsScope::Editor, "TOOLCHAIN"); });
    bar->addSubview(toolchain);

    auto reveal = makeAction(Ic::Folder, nullptr, "Show the folder of the scripts in the file manager");
    reveal->setOnClick([this] { m_builds.showFolder(SCRIPTS); });
    bar->addSubview(reveal);

    auto clear = makeAction(Ic::Clear, nullptr, "Clear the output");
    clear->setOnClick([this] {
        m_log->clear();
        showOutput();
    });
    bar->addSubview(clear);
    addSubview(bar);

    // A thin line separates the bar from the output (like the dock borders).
    auto divider = std::make_shared<Panel>();
    divider->setUserInteractionEnabled(false);
    divider->layout().setHeight(Length::points(1.f));
    divider->layout().setFlexShrink(0.f);
    divider->setBackgroundColor(ThemeColor::borderFaint);
    addSubview(divider);

    // What the actions do: shown while there is no output.
    m_help = std::make_shared<Label>(
        "The scripts of the project: Scripts/<name>.\nBuild compiles them and the editor loads the result. Clean "
        "deletes the build folder; the next Build starts from nothing.\nThe game itself is exported in its own "
        "window: File, Export Game."
    );
    m_help->setFont(Typo::Caption);
    m_help->setTextRole(TextRole::Muted);
    m_help->setNumberOfLines(0);
    m_help->layout().setMargin(Edge::Horizontal, 12.f);
    m_help->layout().setMargin(Edge::Vertical, 10.f);
    m_help->layout().setFlexShrink(0.f);
    addSubview(m_help);

    m_log = std::make_shared<BuildLogView>();
    m_log->layout().setFlexGrow(1.f);
    addSubview(m_log);

    updateActions();
    showOutput();
}

void BuildPanelView::update(double deltaTime) {
    EditorView::update(deltaTime);
    // One build at a time: while the game is exported, the scripts wait, and the bar says so.
    if (m_builds.isRunning() != m_running) { updateActions(); }
}

void BuildPanelView::buildStarted() {
    m_log->clear(); // each run starts with a clean output
    m_log->setFolders({m_builds.buildFolder(SCRIPTS), m_builds.folder(SCRIPTS)});
    m_config->setSelectedSegmentIndex(m_builds.scriptsConfig() == Panda::BuildConfig::Release ? 1 : 0);
    updateActions();
    showOutput();
}

void BuildPanelView::buildOutput(const std::vector<std::string> &lines) {
    m_log->append(lines);
    showOutput();
}

void BuildPanelView::buildFinished(bool success, bool canceled) {
    if (canceled) {
        m_log->append("Canceled.", BuildLogView::LineKind::StatusFail);
    } else if (success) {
        m_log->append("Finished.", BuildLogView::LineKind::StatusOk);
    } else {
        m_log->append("Failed.", BuildLogView::LineKind::StatusFail);
    }
    updateActions();
    showOutput();
}

void BuildPanelView::buildForgotten() {
    m_log->clear();
    updateActions();
    showOutput();
}

void BuildPanelView::updateActions() {
    m_running = m_builds.isRunning();
    m_buildButton->setEnabled(!m_running);
    m_cleanButton->setEnabled(!m_running);
    m_stopButton->setEnabled(m_running);
}

void BuildPanelView::showOutput() {
    const bool empty = m_log->lineCount() == 0;
    if (m_help->isCollapsed() == !empty) { return; }
    m_help->setCollapsed(!empty);
    setNeedsLayout();
}

void BuildPanelView::setupLayout() {
    layout().setFlexDirection(FlexDirection::Column);
}

void BuildPanelView::setupStyle() {
    setBackgroundColor(ThemeColor::windowBackground);
}

} // namespace Editor
