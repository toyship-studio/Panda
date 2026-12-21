#include "UI/Host/EditorUI.hpp"

#include <PandaEditorKit/Widgets/Icons.hpp>

#include <Fern/Events/Event.hpp>
#include <Fern/Fern.hpp>
#include <Fern/Fonts/FontCatalog.hpp>
#include <Foundation/Logger.hpp>
#include <Panda/Application/Application.hpp>
#include <Panda/Assets/Base/AssetImporterBase.hpp>
#include <Panda/UI/UIPrograms.hpp>
#include <PandaUI/Core/View.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace Panda {

namespace {
    // The content of a window of the editor in a frame one point wide, of the color of the lines
    // between its panels: where the window ends is seen whatever stands behind it — the desktop,
    // another window of the editor of the same color. The frame is a view around the content, not
    // a border of the content: a part that reaches the edge (a dock, the list of the Settings
    // pages) would cover its own border.
    std::shared_ptr<PandaUI::View> framed(std::shared_ptr<PandaUI::View> content) {
        auto frame = std::make_shared<PandaUI::Panel>();
        frame->setBackgroundColor(PandaUI::ThemeColor::border);
        frame->layout().setFlexDirection(PandaUI::FlexDirection::Column);
        frame->layout().setWidth(PandaUI::Length::percent(100.f));
        frame->layout().setHeight(PandaUI::Length::percent(100.f));
        frame->layout().setPadding(1.f);
        content->layout().setFlexGrow(1.f);
        frame->addSubview(std::move(content));
        return frame;
    }

    // The whole window in pixels, as a view of the frame being built.
    Miren::ViewDescription windowView(Fern::Window *window, Fern::GraphicsContext *graphics) {
        const Fern::Size size = window->getSize();
        const Fern::Size dpi = window->getDpi();
        return {
            .graphicsContext = graphics,
            .viewport = Miren::Rect(0, 0, static_cast<int>(size.width * dpi.width), static_cast<int>(size.height * dpi.height)),
        };
    }
} // namespace

void EditorUI::initialize(Fern::Window *window) {
    if (m_initialized) { return; }
    m_window = window;
    m_renderer.init(UIPrograms::textured(), UIPrograms::rounded());
    m_platform.init(window, m_context); // synchronizes the Context viewport size from the window
    m_initialized = true;
}

void EditorUI::shutdown() {
    if (!m_initialized) { return; }
    closeAuxiliaryWindow();
    // The editor closes with a second window open: the frame it was closed in still draws into
    // that window. The renderer gets through its frames in flight while the window is there —
    // drawing into one that is gone, the render thread waits for a drawable forever.
    uint32_t lastFrame = 0;
    for (const RetiredWindow &retired : m_retiredWindows) { lastFrame = std::max(lastFrame, retired.frame); }
    while (!m_retiredWindows.empty() && Miren::getFrameNumber() < lastFrame) { Miren::frame(); }
    for (const RetiredWindow &retired : m_retiredWindows) { Fern::disposeWindow(retired.window); }
    m_retiredWindows.clear();
    m_platform.shutdown();
    m_renderer.shutdown();
    m_initialized = false;
}

void EditorUI::setRootView(std::shared_ptr<PandaUI::View> view) {
    m_context.setRootView(view ? framed(std::move(view)) : nullptr);
}

void EditorUI::update(double deltaTime) {
    if (!m_initialized) { return; }
    // The editor chrome is drawn ON TOP of the scene every frame: update rebuilds the draw-list on changes,
    // while the cached draw-list is submitted always (otherwise on "clean" frames the scene would show
    // through the UI).
    m_context.update(deltaTime);
    m_renderer.render(m_context.getDrawList(), Miren::addView(windowView(m_window, nullptr)));
    updateAuxiliary(deltaTime);
}

PandaUI::Context *EditorUI::openAuxiliaryWindow(const char *title, PandaUI::Size size, std::shared_ptr<PandaUI::View> root) {
    if (!m_initialized) { return nullptr; }
    if (m_auxiliary) { return &m_auxiliary->context; }
    Fern::Window *window = Fern::createWindow(
        title, Fern::Rect(0, 0, size.width, size.height), Fern::WindowState::WindowStateNormal, Fern::WindowType::Modal,
        FERN_WINDOW_FLAG_RESIZABLE | FERN_WINDOW_FLAG_CLOSABLE
    );
    if (window == nullptr) { return nullptr; }
    m_auxiliary = std::make_unique<AuxiliaryWindow>();
    m_auxiliary->window = window;
    m_auxiliary->platform.init(window, m_auxiliary->context);
    bindFonts(m_auxiliary->context);
    m_auxiliary->context.setRootView(framed(std::move(root)));
    return &m_auxiliary->context;
}

void EditorUI::closeAuxiliaryWindow() {
    if (!m_auxiliary) { return; }
    m_auxiliary->context.setRootView(nullptr);
    m_auxiliary->platform.shutdown();
    m_retiredWindows.push_back({m_auxiliary->window, Miren::getFrameNumber() + 2});
    m_auxiliary.reset();
}

Fern::Window *EditorUI::auxiliaryWindow() const {
    return m_auxiliary ? m_auxiliary->window : nullptr;
}

PandaUI::Context *EditorUI::auxiliaryContext() {
    return m_auxiliary ? &m_auxiliary->context : nullptr;
}

void EditorUI::renderAuxiliaryTo(const Miren::ViewDescription &target) {
    if (m_auxiliary) { m_renderer.render(m_auxiliary->context.getDrawList(), Miren::addView(target)); }
}

void EditorUI::updateAuxiliary(double deltaTime) {
    if (m_auxiliary) {
        Fern::Window *window = m_auxiliary->window;
        Fern::GraphicsContext *graphics = window->getDrawingContext();
        if (graphics != nullptr) { graphics->update(); } // the drawable follows the size of the window
        m_auxiliary->platform.syncViewport();
        m_auxiliary->context.update(deltaTime);
        // A window of its own: where its pass stands among the others means nothing.
        m_renderer.render(m_auxiliary->context.getDrawList(), Miren::addView(windowView(window, graphics)));
    }
    const uint32_t frame = Miren::getFrameNumber();
    for (auto it = m_retiredWindows.begin(); it != m_retiredWindows.end();) {
        if (it->frame > frame) {
            ++it;
            continue;
        }
        Fern::disposeWindow(it->window);
        it = m_retiredWindows.erase(it);
    }
}

void EditorUI::renderTo(const Miren::ViewDescription &target) {
    if (m_initialized) { m_renderer.render(m_context.getDrawList(), Miren::addView(target)); }
}

bool EditorUI::handleEvent(Fern::Event *event) {
    if (!m_initialized) { return false; }
    if (m_pointerOverridden && event != nullptr) {
        switch (event->type) {
            case Fern::EventType::MouseMoved:
            case Fern::EventType::MouseButtonPressed:
            case Fern::EventType::MouseButtonReleased:
            case Fern::EventType::MouseScrolled:
                return true;
            default:
                break;
        }
    }
    if (m_auxiliary && event != nullptr && event->getWindow() == m_auxiliary->window) {
        return m_auxiliary->platform.handleEvent(event);
    }
    return m_platform.handleEvent(event);
}

namespace {
    constexpr float kFontPixelSize = 40.f; // the atlas is rasterized larger than the text and scaled down: sharp at 2x
    constexpr int kWeightCount = 3;
    const PandaUI::FontWeight kWeights[kWeightCount] = {PandaUI::FontWeight::Regular, PandaUI::FontWeight::Medium, PandaUI::FontWeight::Bold};
    const int kWeightClasses[kWeightCount] = {400, 500, 700}; // OS/2 usWeightClass of the three roles
    const char *const kBundledSans[kWeightCount] = {
        "default-fonts/Inter/InterDisplay-Regular.ttf", "default-fonts/Inter/InterDisplay-Medium.ttf",
        "default-fonts/Inter/InterDisplay-Bold.ttf"};
    const char *const kBundledMono[kWeightCount] = {
        "default-fonts/JetBrainsMono/JetBrainsMono-Regular.ttf", "default-fonts/JetBrainsMono/JetBrainsMono-Medium.ttf",
        "default-fonts/JetBrainsMono/JetBrainsMono-Bold.ttf"};

    std::vector<unsigned char> readWholeFile(const std::filesystem::path &path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file.is_open()) { return {}; }
        const std::streamsize size = file.tellg();
        if (size <= 0) { return {}; }
        std::vector<unsigned char> bytes(static_cast<size_t>(size));
        file.seekg(0, std::ios::beg);
        file.read(reinterpret_cast<char *>(bytes.data()), size);
        return bytes;
    }
} // namespace

// One face to rasterize and the slots it fills (a face may serve several weights).
struct EditorUI::FontJob {
    std::vector<unsigned char> bytes;
    int faceIndex = 0;
    std::vector<std::shared_ptr<PandaUI::FontAtlas> *> targets;
};

void EditorUI::loadFonts(const FontSettings &settings) {
    if (!m_bundledFontsLoaded) {
        loadBundledFonts();
        m_bundledFontsLoaded = true;
    }
    loadCustomFamily(m_sansRole, settings.uiFamily);
    loadCustomFamily(m_monoRole, settings.monoFamily);
    m_fontSettings = settings;
    bindFonts();
}

void EditorUI::applyFonts(const FontSettings &settings) {
    if (settings == m_fontSettings) { return; }
    if (settings.uiFamily != m_sansRole.family) { loadCustomFamily(m_sansRole, settings.uiFamily); }
    if (settings.monoFamily != m_monoRole.family) { loadCustomFamily(m_monoRole, settings.monoFamily); }
    m_fontSettings = settings;
    bindFonts();
    m_context.fontsChanged(); // every text re-measures and redraws
    if (m_auxiliary) { m_auxiliary->context.fontsChanged(); }
}

void EditorUI::rasterizeFonts(std::vector<FontJob> &jobs) {
    // CPU pack on the workers (stb is thread-safe, the faces are independent), the GPU texture upload
    // on the main thread in the completion. Blocks: the fonts are needed by the next frame.
    PandaAsync::Scheduler &scheduler = Panda::Application::get()->getScheduler();
    uint32_t count = 0;
    for (FontJob &job : jobs) {
        if (job.bytes.empty()) { continue; }
        count++;
        const unsigned char *memory = job.bytes.data();
        const uint32_t size = static_cast<uint32_t>(job.bytes.size());
        const int faceIndex = job.faceIndex;
        scheduler.submit<PandaUI::FontAtlas::CpuAtlas>(
            PandaAsync::JobDesc{"font.rasterize"},
            [memory, size, faceIndex](PandaAsync::Context &) {
                return PandaUI::FontAtlas::rasterizeFromMemory(memory, size, kFontPixelSize, faceIndex);
            },
            [this, &job](PandaUI::FontAtlas::CpuAtlas &&cpu) {
                std::shared_ptr<PandaUI::FontAtlas> atlas = PandaUI::FontAtlas::createFromCpuAtlas(
                    std::move(cpu), PandaUI::FernMiren::Renderer::createFontAtlasTexture, &m_renderer
                );
                for (std::shared_ptr<PandaUI::FontAtlas> *target : job.targets) { *target = atlas; }
            }
        );
    }
    scheduler.waitAll();
    scheduler.processCompletions(PandaAsync::CompletionBudget{count, 0.0});
}

void EditorUI::loadBundledFonts() {
    std::vector<FontJob> jobs;
    jobs.reserve(kWeightCount * 2);
    for (int w = 0; w < kWeightCount; ++w) {
        for (int role = 0; role < 2; ++role) {
            const char *path = role == 0 ? kBundledSans[w] : kBundledMono[w];
            Panda::FileData data = Panda::AssetImporterBase::loadBinaryData(path);
            FontJob job;
            if (data.memory.data && data.size > 0) {
                const auto *bytes = static_cast<const unsigned char *>(data.memory.data);
                job.bytes.assign(bytes, bytes + data.size);
            } else {
                LOG_ERROR("The bundled font %s is missing from the resources of the editor.", path);
            }
            data.memory.release();
            job.targets.push_back(role == 0 ? &m_sansRole.bundled[w] : &m_monoRole.bundled[w]);
            jobs.push_back(std::move(job));
        }
    }
    rasterizeFonts(jobs);
    // Mono falls back to Sans for the glyphs it lacks (the bundled JetBrains Mono has them all, an
    // installed mono font may not).
    for (int w = 0; w < kWeightCount; ++w) {
        if (m_monoRole.bundled[w]) { m_monoRole.bundled[w]->setFallback(m_sansRole.bundled[w]); }
    }
}

void EditorUI::loadCustomFamily(FontRole &role, const std::string &family) {
    role.custom = {};
    role.family = family;
    if (family.empty()) { return; }
    // The closest installed face of every weight; faces are rasterized once and shared between the
    // weights they serve (a family with one file serves all three).
    std::vector<FontJob> jobs;
    std::vector<std::string> keys;
    for (int w = 0; w < kWeightCount; ++w) {
        const std::optional<Fern::Fonts::Face> face = Fern::Fonts::find(family, kWeightClasses[w]);
        if (!face) {
            LOG_WARN_EDITOR("Font family \"%s\" is not installed: the bundled font is used", family.c_str());
            return;
        }
        const std::string key = face->file.string() + "#" + std::to_string(face->index);
        size_t index = keys.size();
        for (size_t i = 0; i < keys.size(); ++i) {
            if (keys[i] == key) { index = i; }
        }
        if (index == keys.size()) {
            keys.push_back(key);
            FontJob job;
            job.bytes = readWholeFile(face->file);
            job.faceIndex = face->index;
            if (job.bytes.empty()) { LOG_WARN_EDITOR("Font file cannot be read: %s", face->file.string().c_str()); }
            jobs.push_back(std::move(job));
        }
        jobs[index].targets.push_back(&role.custom[w]);
    }
    rasterizeFonts(jobs);
    // What the installed face lacks (Cyrillic, ✓, …) is drawn with the bundled face of the role.
    for (int w = 0; w < kWeightCount; ++w) {
        if (role.custom[w]) { role.custom[w]->setFallback(role.bundled[w]); }
    }
}

PandaUI::FontFamily EditorUI::fontFamilyForAsset(uint32_t assetId, const std::vector<uint8_t> &bytes) {
    const PandaUI::FontFamily family = PandaUI::fontFamily("asset:" + std::to_string(assetId));
    uint64_t hash = 1469598103934665603ull; // FNV-1a
    for (uint8_t byte : bytes) { hash = (hash ^ byte) * 1099511628211ull; }
    auto it = m_assetFonts.find(assetId);
    if (it != m_assetFonts.end() && it->second.hash == hash) {
        return it->second.atlas ? family : PandaUI::FontFamily::Sans;
    }
    const bool replacing = it != m_assetFonts.end();
    std::vector<FontJob> jobs(1);
    jobs[0].bytes.assign(bytes.begin(), bytes.end());
    std::shared_ptr<PandaUI::FontAtlas> atlas;
    jobs[0].targets.push_back(&atlas);
    rasterizeFonts(jobs);
    m_assetFonts[assetId] = {hash, atlas};
    if (!atlas) { return PandaUI::FontFamily::Sans; } // a color or variable face the rasterizer does not read
    atlas->setFallback(m_sansRole.bundled[0]); // the bundled UI font stands in for the glyphs the face lacks
    m_context.setFontAtlas(atlas, PandaUI::FontWeight::Regular, family);
    if (replacing) { m_context.fontsChanged(); } // the texts drawn with the old face re-measure
    return family;
}

PandaUI::TextureHandle EditorUI::loadImage(const std::filesystem::path &path) {
    return m_renderer.createTexture(AssetImporterBase::load2DTexture(path));
}

PandaUI::Gallery::Host EditorUI::galleryHost() {
    PandaUI::Gallery::Host host;
    host.createTexture = [this](const unsigned char *pixels, uint16_t width, uint16_t height) {
        return createTexture(pixels, width, height);
    };
    host.destroyTexture = [this](PandaUI::TextureHandle texture) { destroyTexture(texture); };
    if (!m_galleryLogo) { m_galleryLogo = loadImage("panda-ui-gallery/ship_logo.png"); }
    host.logo = m_galleryLogo;
    // The "Fantasy" skin shows a serif: the first installed one of the usual names, found once.
    if (!m_galleryFontSearched) {
        m_galleryFontSearched = true;
        for (const char *family : {"Georgia", "Palatino", "Baskerville", "Times New Roman", "DejaVu Serif", "Liberation Serif"}) {
            if (loadInstalledFace(family, 700, PandaUI::fontFamily("Fantasy"))) {
                m_galleryDisplayFont = PandaUI::fontFamily("Fantasy");
                break;
            }
        }
    }
    host.displayFont = m_galleryDisplayFont;
    return host;
}

bool EditorUI::loadInstalledFace(const std::string &installedFamily, int weightClass, PandaUI::FontFamily as) {
    const std::optional<Fern::Fonts::Face> face = Fern::Fonts::find(installedFamily, weightClass);
    if (!face) { return false; }
    std::vector<FontJob> jobs(1);
    jobs[0].bytes = readWholeFile(face->file);
    jobs[0].faceIndex = face->index;
    if (jobs[0].bytes.empty()) { return false; }
    std::shared_ptr<PandaUI::FontAtlas> atlas;
    jobs[0].targets.push_back(&atlas);
    rasterizeFonts(jobs);
    if (!atlas) { return false; } // a color or variable face the rasterizer does not read
    const int weight = weightClass >= 700 ? 2 : weightClass >= 500 ? 1 : 0;
    atlas->setFallback(m_sansRole.bundled[weight]);
    m_installedFaces.push_back(atlas);
    m_context.setFontAtlas(atlas, PandaUI::FontWeight::Regular, as);
    return true;
}

void EditorUI::bindFonts() {
    bindFonts(m_context);
    if (m_auxiliary) { bindFonts(m_auxiliary->context); }
}

void EditorUI::bindFonts(PandaUI::Context &context) {
    for (int w = 0; w < kWeightCount; ++w) {
        const std::shared_ptr<PandaUI::FontAtlas> &sans = m_sansRole.custom[w] ? m_sansRole.custom[w] : m_sansRole.bundled[w];
        const std::shared_ptr<PandaUI::FontAtlas> &mono = m_monoRole.custom[w] ? m_monoRole.custom[w] : m_monoRole.bundled[w];
        context.setFontAtlas(sans, kWeights[w], PandaUI::FontFamily::Sans);
        context.setFontAtlas(mono, kWeights[w], PandaUI::FontFamily::Mono);
    }
    context.setTextScale(m_fontSettings.uiSize > 0.f ? m_fontSettings.uiSize / 16.f : 1.f);
}

void EditorUI::loadEditorIcons() {
    // The icon library = all PNGs of the listed folders (icon name = file name): a new icon is
    // a new file, no list is maintained in code. Package icons arrive later (loadIconFolders).
    // Blocks here: the panels read the library when the controller is built right after.
    std::vector<path_t> folders;
    for (const char *folder : {"ui/editor-icons", "ui/file-icons"}) {
        folders.push_back(Fern::getStaticResourcesPath() / folder);
    }
    Editor::setIcons(loadIconLibrary(folders));
    rememberIconSources(folders);
}

void EditorUI::loadIconFolders(const std::vector<path_t> &folders) {
    Editor::addIcons(loadIconLibrary(folders));
    rememberIconSources(folders);
    // A plugin may override the icons of a module that arrived just now.
    if (!m_iconOverrideFiles.empty()) { applyIconOverrides(m_iconOverrideFiles); }
}

void EditorUI::rememberIconSources(const std::vector<path_t> &folders) {
    for (const path_t &folder : folders) {
        std::error_code error;
        for (const std::filesystem::directory_entry &file : std::filesystem::directory_iterator(folder, error)) {
            if (file.path().extension() == ".png") { m_iconSources[file.path().stem().string()] = file.path(); }
        }
    }
}

void EditorUI::applyIconOverrides(const std::vector<path_t> &files) {
    m_iconOverrideFiles = files;
    std::unordered_map<std::string, path_t> wanted; // token → the plugin file that should show
    for (const path_t &file : files) { wanted[file.stem().string()] = file; }

    // What has to change: a token whose override differs from the one in place, and a token whose
    // override went away (back to its source).
    std::vector<std::pair<std::string, path_t>> changes;
    for (const auto &[token, file] : wanted) {
        const auto current = m_iconOverrides.find(token);
        if (current == m_iconOverrides.end() || current->second != file) { changes.emplace_back(token, file); }
    }
    for (const auto &[token, file] : m_iconOverrides) {
        if (wanted.count(token) == 0) {
            const auto source = m_iconSources.find(token);
            changes.emplace_back(token, source == m_iconSources.end() ? path_t() : source->second);
        }
    }
    if (changes.empty()) { return; }

    // Decoding in parallel like the startup load; the textures change on the main thread.
    PandaAsync::Scheduler &scheduler = Panda::Application::get()->getScheduler();
    Editor::IconLibrary added;
    uint32_t count = 0;
    for (const auto &[token, file] : changes) {
        if (file.empty()) { continue; } // a plugin-only icon whose plugin is gone: nothing to go back to
        count++;
        scheduler.submit<Miren::TextureCreate>(
            PandaAsync::JobDesc{"icon.decode"},
            [file](PandaAsync::Context &) { return Panda::AssetImporterBase::load2DTextureFile(file); },
            [this, &added, token](Miren::TextureCreate &&create) {
                const PandaUI::TextureHandle existing = Editor::icons().get(token);
                if (existing) {
                    if (!m_renderer.replaceTexture(existing, std::move(create))) {
                        LOG_ERROR_EDITOR("Icon %s could not be replaced", token.c_str());
                    }
                } else {
                    added.set(token, m_renderer.createTexture(std::move(create)));
                }
            }
        );
    }
    scheduler.waitAll();
    scheduler.processCompletions(PandaAsync::CompletionBudget{count, 0.0});
    Editor::addIcons(added);
    m_iconOverrides.clear();
    for (const auto &[token, file] : wanted) { m_iconOverrides[token] = file; }
    LOG_INFO_EDITOR("Icons: %zu plugin icon(s) applied", wanted.size());
}

Editor::IconLibrary EditorUI::loadIconLibrary(const std::vector<path_t> &folders) {
    // Decoding runs in parallel on the scheduler (stb decoding is thread-safe), the GPU textures
    // are created on the main thread in the completion.
    PandaAsync::Scheduler &scheduler = Panda::Application::get()->getScheduler();
    Editor::IconLibrary library;
    uint32_t iconCount = 0;
    for (const path_t &folder : folders) {
        std::error_code error;
        std::filesystem::directory_iterator files(folder, error);
        if (error) {
            LOG_ERROR("The icon folder %s is missing from the resources of the editor.", folder.string().c_str());
            continue;
        }
        for (const std::filesystem::directory_entry &file : files) {
            if (file.path().extension() != ".png") { continue; }
            const std::string name = file.path().stem().string();
            const path_t path = file.path();
            iconCount++;
            scheduler.submit<Miren::TextureCreate>(
                PandaAsync::JobDesc{"icon.decode"},
                [path](PandaAsync::Context &) { return Panda::AssetImporterBase::load2DTextureFile(path); },
                [this, &library, name](Miren::TextureCreate &&create) {
                    library.set(name, m_renderer.createTexture(std::move(create)));
                }
            );
        }
    }
    scheduler.waitAll();
    scheduler.processCompletions(PandaAsync::CompletionBudget{iconCount, 0.0});
    return library;
}

} // namespace Panda
