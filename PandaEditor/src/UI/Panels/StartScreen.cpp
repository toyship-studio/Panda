#include "UI/Panels/StartScreen.hpp"

#include "Project/Loader/ProjectLoader.hpp"
#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <PandaEditorKit/Widgets/Icons.hpp>
#include <PandaEditorKit/Widgets/Typography.hpp>

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <optional>
#include <utility>

namespace Editor {

using namespace PandaUI;

namespace {

    constexpr float SidebarWidth = 236.f;

    class ProjectRow final : public Control {
    public:
        explicit ProjectRow(std::function<void()> onOpen)
            : m_onOpen(std::move(onOpen)) {
            setCursor(Cursor::PointingHand);
            setBackgroundColor(Color(0x00000000));
            layer().setCornerRadius(Radius::md);
            layout().setFlexDirection(FlexDirection::Row);
            layout().setAlignItems(Align::Center);
            layout().setGap(12.f);
            layout().setPadding(Edge::Horizontal, 10.f);
            layout().setPadding(Edge::Vertical, 9.f);
            layout().setWidth(Length::percent(100.f));
        }

    private:
        void performPrimaryAction() override {
            if (m_onOpen) { m_onOpen(); }
        }

        void controlStateChanged(ControlState, ControlState) override {
            const Theme &t = Theme::current();
            if (hasState(ControlState::Highlighted)) {
                setBackgroundColor(t.controlPressed);
            } else if (hasState(ControlState::Hovered)) {
                setBackgroundColor(t.rowHover);
            } else {
                setBackgroundColor(Color(0x00000000));
            }
        }

        void themeChanged() override {
            controlStateChanged(ControlState::Normal, getState());
        }

        std::function<void()> m_onOpen;
    };

} // namespace

/* ------------------------------- View -------------------------------- */

StartScreenView::StartScreenView(TextureHandle logoTexture, StartScreenOutput *output)
    : m_logoTexture(logoTexture)
    , m_output(output) {
    addSubviews();
    setupLayout();
    setupStyle();
    rebuildContent();
}

void StartScreenView::setModel(const StartScreenModel &model) {
    const bool contentChanged = model.mode != m_model.mode || model.recentProjects != m_model.recentProjects ||
                                model.languages != m_model.languages;
    const bool locationChanged = model.newProjectLocation != m_model.newProjectLocation;
    m_model = model;
    if (m_statusLabel) { m_statusLabel->setText(m_model.statusText); }
    if (m_update) { m_update->setModel(m_model.update); }
    if (contentChanged) {
        rebuildContent();
        return;
    }
    // Targeted form update: choosing a folder in the picker does not rebuild the content —
    // a rebuild would erase the project name the user has already typed.
    if (locationChanged && m_locationField) { m_locationField->setText(m_model.newProjectLocation); }
}

void StartScreenView::addSubviews() {
    m_sidebar = std::make_shared<Panel>();
    m_sidebar->layout().setWidth(Length::points(SidebarWidth));
    m_sidebar->layout().setFlexShrink(0.f);
    m_sidebar->layout().setFlexDirection(FlexDirection::Column);
    m_sidebar->layout().setPadding(20.f);
    m_sidebar->layout().setGap(12.f);
    addSubview(m_sidebar);

    auto identity = std::make_shared<Panel>();
    identity->setBackgroundColor(Color(0x00000000));
    identity->layout().setFlexDirection(FlexDirection::Column);
    identity->layout().setAlignItems(Align::Center);
    identity->layout().setGap(10.f);
    identity->layout().setMargin(Edge::Bottom, 14.f);

    if (m_logoTexture) {
        auto logo = std::make_shared<ImageView>(m_logoTexture);
        logo->layout().setSize({128.f, 128.f});
        logo->setContentMode(ImageContentMode::ScaleAspectFit);
        identity->addSubview(logo);
    } else {
        auto mark = std::make_shared<Panel>();
        mark->layout().setSize({128.f, 128.f});
        mark->layer().setCornerRadius(30.f);
        mark->layer().setBorderWidth(1.f);
        identity->addSubview(mark);
    }

    identity->addSubview(makeLabel("Panda v 0.1", 17.f, FontWeight::Bold));
    identity->addSubview(makeLabel("Create, open, continue", 14.f, FontWeight::Medium, TextRole::Secondary));
    m_sidebar->addSubview(identity);

    auto newProject = makeSidebarButton("New Project", ButtonStyle::Accent);
    newProject->setOnClick([this](Button &) {
        if (m_output) { m_output->startScreenDidRequestNewProject(); }
    });
    m_sidebar->addSubview(newProject);

    auto openProject = makeSidebarButton("Open Project", ButtonStyle::Neutral);
    openProject->setOnClick([this](Button &) {
        if (m_output) { m_output->startScreenDidRequestOpenProjectDialog(); }
    });
    m_sidebar->addSubview(openProject);

    auto spacer = std::make_shared<Panel>();
    spacer->setBackgroundColor(Color(0x00000000));
    spacer->layout().setFlexGrow(1.f);
    m_sidebar->addSubview(spacer);

    // The editor updater: a line above the status, hidden until there is something to say.
    m_update = std::make_shared<UpdateIndicatorView>(this);
    m_update->setModel(m_model.update);
    m_sidebar->addSubview(m_update);

    m_statusLabel = makeLabel(m_model.statusText, 14.f, FontWeight::Medium, TextRole::Muted);
    m_statusLabel->setNumberOfLines(0);
    m_statusLabel->layout().setWidth(Length::percent(100.f));
    m_sidebar->addSubview(m_statusLabel);

    m_content = std::make_shared<Panel>();
    m_content->layout().setFlexDirection(FlexDirection::Column);
    m_content->layout().setFlexGrow(1.f);
    m_content->layout().setFlexShrink(1.f); // a long path of a project is cut, the window keeps the buttons
    m_content->layout().setPadding(28.f);
    m_content->layout().setGap(18.f);
    addSubview(m_content);
}

void StartScreenView::setupLayout() {
    layout().setFlexDirection(FlexDirection::Row);
    layout().setFlexGrow(1.f); // fill the window (parent — the Column root), do not shrink to the content
}

void StartScreenView::setupStyle() {
    const Theme &t = Theme::current();
    setBackgroundColor(t.windowBackground);
    if (m_sidebar) {
        m_sidebar->setBackgroundColor(t.surface);
        m_sidebar->layer().setBorderWidth(1.f);
        m_sidebar->layer().setBorderColor(t.border);
    }
    if (m_content) { m_content->setBackgroundColor(t.windowBackground); }
}

void StartScreenView::themeChanged() {
    setupStyle();
    rebuildContent();
}

void StartScreenView::rebuildContent() {
    if (!m_content) { return; }
    m_nameField = nullptr; // the form fields live in m_content — they die together with it
    m_locationField = nullptr;
    m_languageNotice = nullptr;
    m_languageNoticeLabel = nullptr;
    m_content->removeAllSubviews();
    if (m_model.mode == StartScreenMode::NewProject) {
        buildNewProjectForm();
    } else {
        buildRecentProjects();
    }
    setNeedsLayout();
}

void StartScreenView::buildRecentProjects() {
    // The header keeps its size; what is left of the height is the list, which scrolls.
    auto title = makeLabel("Recent Projects", 26.f, FontWeight::Bold);
    title->layout().setFlexShrink(0.f);
    m_content->addSubview(title);

    auto hint = makeLabel(
        "Open a recent project, choose a project folder, or create a new project.",
        15.f,
        FontWeight::Regular,
        TextRole::Secondary
    );
    hint->setNumberOfLines(0);
    hint->layout().setWidth(Length::percent(100.f));
    hint->layout().setFlexShrink(0.f);
    m_content->addSubview(hint);

    if (m_model.recentProjects.empty()) {
        auto card = makeSectionCard();
        auto emptyTitle = makeLabel("No recent projects", 18.f, FontWeight::Bold);
        auto emptyText = makeLabel("Create a new project or open an existing project folder.", 15.f, FontWeight::Regular, TextRole::Secondary);
        emptyText->setNumberOfLines(0);
        card->addSubview(emptyTitle);
        card->addSubview(emptyText);
        m_content->addSubview(card);
        return;
    }
    // The list takes what is left of the height and scrolls: any number of projects fits.
    auto list = std::make_shared<ScrollView>();
    list->setScrollDirection(ScrollDirection::Vertical);
    list->layout().setFlexGrow(1.f);
    list->layout().setFlexShrink(1.f);
    list->layout().setMaxWidth(Length::points(760.f));
    list->layout().setFlexDirection(FlexDirection::Column);
    for (size_t i = 0; i < m_model.recentProjects.size(); ++i) {
        if (i > 0) { list->addSubview(makeDivider()); }
        list->addSubview(makeProjectRow(i));
    }
    m_content->addSubview(list);
}

void StartScreenView::buildNewProjectForm() {
    m_content->addSubview(makeLabel("New Project", 26.f, FontWeight::Bold));

    auto hint = makeLabel("Choose a name, the parent folder and the language of the scripts.", 15.f, FontWeight::Regular, TextRole::Secondary);
    hint->setNumberOfLines(0);
    m_content->addSubview(hint);

    auto card = makeSectionCard();

    card->addSubview(makeLabel("Project Name", 14.f, FontWeight::Medium, TextRole::Secondary));

    m_nameField = std::make_shared<TextField>();
    m_nameField->setText(m_model.newProjectName.empty() ? "UntitledGame" : m_model.newProjectName);
    m_nameField->layout().setWidth(Length::percent(100.f));
    card->addSubview(m_nameField);

    auto locationLabel = makeLabel("Location", 14.f, FontWeight::Medium, TextRole::Secondary);
    locationLabel->layout().setMargin(Edge::Top, 6.f);
    card->addSubview(locationLabel);

    auto locationRow = std::make_shared<Panel>();
    locationRow->setBackgroundColor(Color(0x00000000));
    locationRow->layout().setFlexDirection(FlexDirection::Row);
    locationRow->layout().setAlignItems(Align::Center);
    locationRow->layout().setGap(10.f);
    locationRow->layout().setWidth(Length::percent(100.f));

    m_locationField = std::make_shared<TextField>();
    m_locationField->setText(m_model.newProjectLocation);
    m_locationField->layout().setFlexGrow(1.f);
    locationRow->addSubview(m_locationField);

    auto chooseLocation = std::make_shared<IconButton>(Ic::Folder, 16.f, 30.f);
    chooseLocation->setIconColor(Color(0xC9A45FFF)); // folder yellow (like folders)
    chooseLocation->setTooltip("Choose folder");
    chooseLocation->setOnClick([this] {
        if (m_output) { m_output->startScreenDidRequestChooseProjectLocation(); }
    });
    locationRow->addSubview(chooseLocation);
    card->addSubview(locationRow);

    // The language the project is written in — one for the whole project, chosen once: asked
    // where the SDK of the editor has more than one.
    if (m_language >= m_model.languages.size()) { m_language = 0; }
    if (m_model.languages.size() > 1) {
        auto languageLabel = makeLabel("Language", 14.f, FontWeight::Medium, TextRole::Secondary);
        languageLabel->layout().setMargin(Edge::Top, 6.f);
        card->addSubview(languageLabel);

        auto language = std::make_shared<Combobox>();
        language->setAccessibilityIdentifier("projectLanguage");
        for (const StartScreenLanguage &item : m_model.languages) {
            language->addItem(item.title);
        }
        language->setSelectedIndex(static_cast<int>(m_language));
        language->layout().setWidth(Length::points(220.f));
        language->setOnSelectionChanged([this](Combobox &box) {
            if (box.selectedIndex() < 0) { return; }
            m_language = static_cast<size_t>(box.selectedIndex());
            showLanguageNotice();
        });
        card->addSubview(language);

        auto notice = std::make_shared<Panel>();
        notice->setAccessibilityIdentifier("projectLanguageNotice");
        notice->setBackgroundColor(Color(0x00000000));
        notice->layout().setFlexDirection(FlexDirection::Row);
        notice->layout().setAlignItems(Align::Center);
        notice->layout().setGap(Spacing::md);
        notice->addSubview(makeIcon(Ic::Warning, Ic::RowSize, ThemeColor::warning));
        m_languageNoticeLabel = std::make_shared<Label>("");
        m_languageNoticeLabel->setFont(Typo::Caption);
        m_languageNoticeLabel->setTextColor(ThemeColor::warning);
        notice->addSubview(m_languageNoticeLabel);
        m_languageNotice = notice;
        card->addSubview(notice);
        showLanguageNotice();
    }

    auto actions = std::make_shared<Panel>();
    actions->setBackgroundColor(Color(0x00000000));
    actions->layout().setFlexDirection(FlexDirection::Row);
    actions->layout().setJustifyContent(Justify::End);
    actions->layout().setGap(10.f);
    actions->layout().setMargin(Edge::Top, 8.f);

    auto cancel = std::make_shared<Button>("Cancel");
    cancel->setOnClick([this](Button &) {
        if (m_output) { m_output->startScreenDidCancelProjectCreation(); }
    });
    actions->addSubview(cancel);

    auto create = std::make_shared<Button>("Create Project");
    create->setStyle(ButtonStyle::Accent);
    create->setOnClick([this](Button &) {
        if (m_output && m_nameField && m_locationField) {
            m_output->startScreenDidRequestCreateProject(m_nameField->getText(), m_locationField->getText(), m_language);
        }
    });
    actions->addSubview(create);

    card->addSubview(actions);
    m_content->addSubview(card);
}

void StartScreenView::showLanguageNotice() {
    if (!m_languageNotice || !m_languageNoticeLabel || m_language >= m_model.languages.size()) { return; }
    const std::string &notice = m_model.languages[m_language].notice;
    m_languageNoticeLabel->setText(notice);
    m_languageNotice->setCollapsed(notice.empty());
    setNeedsLayout();
}

std::shared_ptr<Label>
StartScreenView::makeLabel(const std::string &text, float fontSize, FontWeight weight, TextRole role) {
    auto label = std::make_shared<Label>(text);
    label->setFont(Font(fontSize));
    label->setFont(label->getFont().withWeight(weight));
    label->setTextRole(role);
    return label;
}

std::shared_ptr<Panel> StartScreenView::makeSectionCard() {
    auto card = std::make_shared<Panel>();
    card->setBackgroundColor(ThemeColor::surface);
    card->layer().setCornerRadius(Radius::lg);
    card->layer().setBorderWidth(1.f);
    card->layer().setBorderColor(ThemeColor::border);
    // No shadow: by design only popup layers have shadows; the card is flat, separated by a border.
    card->layout().setFlexDirection(FlexDirection::Column);
    card->layout().setPadding(16.f);
    card->layout().setGap(12.f);
    card->layout().setMaxWidth(Length::points(760.f));
    return card;
}

std::shared_ptr<View> StartScreenView::makeProjectRow(size_t index) {
    const StartScreenRecentProject &project = m_model.recentProjects[index];

    auto row = std::make_shared<ProjectRow>([this, index] {
        if (m_output) { m_output->startScreenDidRequestOpenRecentProject(index); }
    });

    // Project glyph on the left (folder, warm yellow — like folders in the Content Browser).
    row->addSubview(makeIcon(Ic::Folder, 22.f, Color(0xC9A45FFF)));

    auto textColumn = std::make_shared<Panel>();
    textColumn->setUserInteractionEnabled(false);
    textColumn->setBackgroundColor(Color(0x00000000));
    textColumn->layout().setFlexDirection(FlexDirection::Column);
    textColumn->layout().setGap(3.f);
    textColumn->layout().setFlexGrow(1.f);
    textColumn->layout().setFlexShrink(1.f); // a long path is cut, the trash keeps its place

    // A project whose folder is gone stays in the list (it may be on a drive that is not
    // connected) and says so; the row still tries to open it, and the trash removes it.
    auto title = makeLabel(project.name, 17.f, FontWeight::Bold, project.missing ? TextRole::Muted : TextRole::Primary);
    auto path = makeLabel(project.missing ? "Folder not found: " + project.path : project.path, 13.f, FontWeight::Regular,
                          project.missing ? TextRole::Dim : TextRole::Muted);
    path->setFont(Typo::ValueSmall); // the path is monospaced (design)
    path->setNumberOfLines(1);
    path->setLineBreakMode(LineBreakMode::ByTruncatingTail);
    textColumn->addSubview(title);
    textColumn->addSubview(path);
    row->addSubview(textColumn);

    auto remove = std::make_shared<IconButton>(Ic::Trash, 15.f, 26.f);
    remove->setCornerRadius(Radius::sm);
    remove->setTooltip("Remove from recent");
    remove->setOnClick([this, index] {
        if (m_output) { m_output->startScreenDidRequestRemoveRecentProject(index); }
    });
    row->addSubview(remove);

    return row;
}

std::shared_ptr<Panel> StartScreenView::makeDivider() {
    auto divider = std::make_shared<Panel>();
    divider->setBackgroundColor(ThemeColor::borderFaint);
    divider->layout().setHeight(Length::points(1.f));
    divider->layout().setWidth(Length::percent(100.f));
    return divider;
}

std::shared_ptr<Button> StartScreenView::makeSidebarButton(const std::string &text, ButtonStyle style) {
    auto button = std::make_shared<Button>(text);
    button->setStyle(style);
    button->setFont(Font(15.f));
    button->layout().setWidth(Length::percent(100.f));
    return button;
}

/* ---------------------------- Controller ----------------------------- */

namespace {

    const char *DEFAULT_PROJECT_NAME = "UntitledGame";

    // Where a new project goes unless the user says otherwise.
    Panda::path_t defaultProjectParentPath() {
        if (const char *home = std::getenv("HOME")) { return Panda::path_t(home); }
        return std::filesystem::current_path();
    }

} // namespace

StartScreenController::StartScreenController(
    TextureHandle logoTexture, Panda::ProjectLoader &loader, UpdateIndicatorOutput *updates
)
    : m_loader(loader)
    , m_updates(updates)
    , m_view(std::make_shared<StartScreenView>(logoTexture, this)) {
    m_model.newProjectName = DEFAULT_PROJECT_NAME;
    m_model.newProjectLocation = defaultProjectParentPath().string();
    refreshRecentProjects();
    syncView();
}

void StartScreenController::refreshRecentProjects() {
    // A 1:1 mirror of the recent list — the indices of the rows are the indices of the loader.
    std::vector<StartScreenRecentProject> projects;
    const std::vector<Panda::RecentProject> &recent = m_loader.getRecentProjectsList();
    projects.reserve(recent.size());
    for (const Panda::RecentProject &project : recent) {
        std::error_code errorCode;
        const bool missing = !std::filesystem::exists(project.path, errorCode);
        projects.push_back({project.name, project.path, missing});
    }
    if (m_model.recentProjects == projects) { return; }
    m_model.recentProjects = std::move(projects);
    syncView();
}

void StartScreenView::updateIndicatorDidActivate() {
    if (m_output) { m_output->startScreenDidActivateUpdate(); }
}

void StartScreenView::updateIndicatorDidDismiss() {
    if (m_output) { m_output->startScreenDidDismissUpdate(); }
}

void StartScreenController::setUpdateStatus(const UpdateIndicatorModel &model) {
    if (m_model.update == model) { return; }
    m_model.update = model;
    syncView();
}

void StartScreenController::startScreenDidActivateUpdate() {
    if (m_updates) { m_updates->updateIndicatorDidActivate(); }
}

void StartScreenController::startScreenDidDismissUpdate() {
    if (m_updates) { m_updates->updateIndicatorDidDismiss(); }
}

void StartScreenController::setStatus(std::string text) {
    m_model.statusText = std::move(text);
    syncView();
}

void StartScreenController::showRecentProjects() {
    m_model.mode = StartScreenMode::RecentProjects;
    syncView();
}

void StartScreenController::startScreenDidRequestNewProject() {
    m_model.mode = StartScreenMode::NewProject;
    // The languages of the SDK, and what the machine lacks to build each, as it is now.
    m_model.languages.clear();
    for (const Panda::ProjectLanguage &language : Panda::ProjectLanguages::all()) {
        const bool missing = !language.tool.empty() && !Panda::SystemTools::findExecutable(language.tool);
        m_model.languages.push_back({language.title, missing ? language.toolHint : std::string()});
    }
    syncView();
}

void StartScreenController::startScreenDidRequestOpenProjectDialog() {
    m_model.mode = StartScreenMode::RecentProjects;
    syncView();
    const std::optional<Panda::path_t> folder = Panda::SystemTools::openFolderDialog();
    if (!folder.has_value()) {
        setStatus("Project opening cancelled.");
        return;
    }
    std::string problem;
    if (!m_loader.openProject(*folder, &problem)) { setStatus(problem); }
}

void StartScreenController::startScreenDidRequestOpenRecentProject(size_t index) {
    const std::vector<Panda::RecentProject> &recent = m_loader.getRecentProjectsList();
    if (index >= m_model.recentProjects.size() || index >= recent.size()) { return; }
    std::string problem;
    if (!m_loader.openProject(recent[index].path, &problem)) { setStatus(problem); }
}

void StartScreenController::startScreenDidRequestRemoveRecentProject(size_t index) {
    const std::vector<Panda::RecentProject> &recent = m_loader.getRecentProjectsList();
    if (index >= m_model.recentProjects.size() || index >= recent.size()) { return; }
    const std::string name = recent[index].name;
    m_loader.removeRecentProject(static_cast<int>(index));
    m_loader.saveSession();
    refreshRecentProjects();
    setStatus("Removed " + name + " from recent projects.");
}

void StartScreenController::startScreenDidRequestCreateProject(
    const std::string &name, const std::string &location, size_t language
) {
    const std::vector<Panda::ProjectLanguage> &languages = Panda::ProjectLanguages::all();
    const std::string languageId = language < languages.size() ? languages[language].id : Panda::ProjectLanguages::DEFAULT;
    const std::string projectName = name.empty() ? DEFAULT_PROJECT_NAME : name;
    const Panda::path_t parentPath = location.empty() ? defaultProjectParentPath() : Panda::path_t(location);
    const Panda::path_t projectPath = parentPath / projectName;
    if (std::filesystem::exists(projectPath)) {
        setStatus("Project already exists: " + projectPath.string());
        return;
    }
    std::string problem;
    if (!m_loader.createProject(projectName, projectPath, languageId, &problem)) { setStatus(problem); }
}

void StartScreenController::startScreenDidCancelProjectCreation() {
    m_model.mode = StartScreenMode::RecentProjects;
    setStatus("Project creation cancelled");
}

void StartScreenController::startScreenDidRequestChooseProjectLocation() {
    const std::optional<Panda::path_t> folder = Panda::SystemTools::openFolderDialog(defaultProjectParentPath());
    if (!folder.has_value()) { return; }
    m_model.newProjectLocation = folder->string();
    syncView();
}

void StartScreenController::syncView() {
    m_view->setModel(m_model);
}

} // namespace Editor
