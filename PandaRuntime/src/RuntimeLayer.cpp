#include "RuntimeLayer.hpp"

#include <Foundation/Profile.hpp>

#include <filesystem>
#include <Fern/Events/WindowEvents.hpp>
#include <Fern/Fern.hpp>
#include <Fern/Window/Window.hpp>
#include <Miren/Miren.hpp>
#include <Panda/Application/Application.hpp>
#include <Panda/Assets/StaticResources.hpp>
#include <Panda/GameLogic/GameContext.hpp>
#include <Panda/GameLogic/Input.hpp>
#include <Panda/GameLogic/Systems/ScriptSystem.hpp>
#include <Panda/Packages/BuiltinModules.hpp>
#include <Panda/Packages/PackageLoader.hpp>
#include <Panda/Runtime/GameFiles.hpp>

#include <Foundation/GraphicsAPI.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>
#include <Panda/ScriptEngine/ABI/ScriptApi.hpp>
#include <Panda/UI/GameUI.hpp>

extern "C" const Panda::ScriptPluginApi *pandaLoadScriptBundle(const Panda::ScriptHostApi *hostApi);

namespace Panda {

namespace {
    int s_exitCode = 0;

    // The frames the process is asked to play as a check run; 0 — it is an ordinary one.
    uint32_t checkRunFrames() {
        const char *frames = std::getenv(CheckRun::FRAMES_VARIABLE);
        return frames != nullptr ? static_cast<uint32_t>(std::max(std::atoi(frames), 0)) : 0;
    }
} // namespace

int RuntimeLayer::exitCode() {
    return s_exitCode;
}

bool RuntimeLayer::isCheckRun() {
    return checkRunFrames() > 0;
}

void RuntimeLayer::reportMissingData(const path_t &runtimeDataPath) {
    const std::string where = runtimeDataPath.string();
    LOG_ERROR("RUNTIME: The data of the game did not load from %s: the game leaves", where.c_str());
    if (!isCheckRun()) {
        const std::string text =
            "Its data did not load: the files of the game are missing or were made for another version of it. "
            "Install the game again.\n\n" +
            where;
        Fern::showAlert("The game cannot start", text.c_str());
    }
    s_exitCode = CheckRun::EXIT_NO_DATA;
}

RuntimeLayer::RuntimeLayer(const path_t &runtimeDataPath, RuntimeManifest manifest)
    : Layer("RuntimeLayer")
    , m_runtimeDataPath(runtimeDataPath)
    , m_manifest(std::move(manifest))
    , m_assetHandler(nullptr)
    , m_scriptEngine(nullptr)
    , m_world(nullptr)
    , m_projectLoader(nullptr)
    , m_gameUI(nullptr)
    , m_pendingWorldLoad(0)
    , m_viewportSize()
    , m_viewportDpi() {}

RuntimeLayer::~RuntimeLayer() = default;

void RuntimeLayer::registerModules() {
    const std::vector<BuiltinModule> &modules = builtinModules();
    for (const std::string &id : m_manifest.modules) {
        const auto module =
            std::find_if(modules.begin(), modules.end(), [&](const BuiltinModule &each) { return id == each.id; });
        if (module == modules.end()) {
            LOG_ERROR("RUNTIME: The game uses the module %s, and this engine has none", id.c_str());
            continue;
        }
        GameContext::getPackageLoader().loadStatic(module->id, module->version, module->engine);
    }
}

void RuntimeLayer::setupPersistentDataPath() {
    const std::string gameName = m_manifest.gameName.empty() ? "PandaGame" : m_manifest.gameName;
    // The platform directory layout is in Fern (Application Support / %APPDATA% / Documents / XDG).
    // The folder itself is made when the game asks for it (GameContext).
    path_t saveDataPath = Fern::getPersistentDataPath(gameName.c_str()) / "SaveData";
    if (isCheckRun()) {
        std::error_code error;
        const std::string name = gameName + "-check-" + std::to_string(std::random_device()());
        m_check.saves = std::filesystem::temp_directory_path(error) / name;
        saveDataPath = m_check.saves;
    }
    GameContext::setPersistentDataPath(saveDataPath);
    LOG_INFO("RUNTIME: persistent data path %s", saveDataPath.string().c_str());
}

void RuntimeLayer::onAttach() {
    m_assetHandler = F_NEW(Foundation::getAllocator(), AssetHandlerRuntime)();
    GameContext::setAssetHandler(m_assetHandler);
    registerModules(); // their contributions — before the static resources and the first world

    m_scriptEngine = F_NEW(Foundation::getAllocator(), ScriptEngine)();
    GameContext::setScriptEngine(m_scriptEngine);

    StaticResources::initStaticResources();
    m_view = std::make_unique<WorldView>();
    m_gameUI = F_NEW(Foundation::getAllocator(), GameUI)(Application::get()->getMainWindow());
    m_gameUI->initialize();

    m_world = F_NEW(Foundation::getAllocator(), World)();
    GameContext::setWorldLoadRequestHandler([this](AssetId worldAssetId) { requestWorldLoad(worldAssetId); });

    beginCheckRun();
    m_projectLoader = F_NEW(Foundation::getAllocator(), RuntimeProjectLoader)();
    if (!m_projectLoader->load(m_runtimeDataPath, m_manifest, *m_assetHandler, *m_world)) {
        reportMissingData(m_runtimeDataPath);
        m_check.frames = 0;
        Application::get()->close();
        return;
    }
    m_loaded = true;
    setupPersistentDataPath();
    syncViewportWithWindow();

    if (loadStaticScripts()) {
        m_world->updateScriptsAndFields();
        LOG_INFO("RUNTIME: Static scripts loaded successfully");
    } else {
        LOG_ERROR("RUNTIME: Failed to load static scripts");
    }

    m_world->startRunning();
    loadPendingWorldRequest();
    LOG_INFO("RUNTIME: Game started");
}

void RuntimeLayer::onUpdate(double deltaTime) {
    PANDA_PROFILE_SCOPE_N("Panda::RuntimeLayer::onUpdate");
    if (m_world && m_world->isRunning()) {
        m_world->update(deltaTime);
        // The camera is asked after the simulation: the scripts move it in the same frame. A
        // world without a main camera is drawn through an identity one.
        ViewCamera camera;
        ViewCamera::main(*m_world, camera);
        m_view->render(*m_world, camera);
        const Miren::Rect screen(0, 0, static_cast<int>(m_view->width()), static_cast<int>(m_view->height()));
        developFrame({.viewport = screen});
        // The frame of a check run that is photographed: the same frame once more, into a texture.
        if (isCheckShotFrame()) {
            ensureCheckShotTarget();
            developFrame({.frameBuffer = m_check.shotBuffer, .viewport = screen});
        }
    }
    // After the frame of the game: the UI is the pass over it — over the photograph in the frame
    // that is photographed (the window misses its UI for that one frame).
    if (m_gameUI) {
        const bool intoShot = isCheckShotFrame() && m_check.shot.isValid();
        if (intoShot) {
            m_gameUI->setMainViewportFrame(Rect(0, 0, m_viewportSize.width, m_viewportSize.height), m_viewportDpi, m_check.shotBuffer);
        }
        m_gameUI->update(static_cast<float>(deltaTime));
        if (intoShot) { m_gameUI->clearMainViewportFrame(); }
    }
    loadPendingWorldRequest();
    updateCheckRun();
}

/* ------------------------------ A check run ------------------------------ */

void RuntimeLayer::beginCheckRun() {
    m_check.frames = checkRunFrames();
    if (m_check.frames == 0) { return; }
    if (const char *shot = std::getenv(CheckRun::SHOT_VARIABLE); shot != nullptr && shot[0] != '\0') {
        m_check.shotFile = shot;
    }
    m_check.started = std::chrono::steady_clock::now();
    // Whatever happens to the game, the check ends: a watchdog of the process.
    int timeout = 60;
    if (const char *seconds = std::getenv(CheckRun::TIMEOUT_VARIABLE); seconds != nullptr && std::atoi(seconds) > 0) {
        timeout = std::atoi(seconds);
    }
    std::thread([timeout] {
        std::this_thread::sleep_for(std::chrono::seconds(timeout));
        std::fprintf(stderr, "RUNTIME: the check run did not leave in %d seconds\n", timeout);
        std::fflush(nullptr);
        std::_Exit(CheckRun::EXIT_TIMED_OUT);
    }).detach();
    LOG_INFO("RUNTIME: check run: %u frames%s", m_check.frames, m_check.shotFile.empty() ? "" : ", the last one is photographed");
}

bool RuntimeLayer::isCheckShotFrame() const {
    return m_check.frames > 0 && !m_check.shotFile.empty() && !m_check.reading && m_check.frame + 1 >= m_check.frames;
}

void RuntimeLayer::ensureCheckShotTarget() {
    const uint32_t width = m_view->width();
    const uint32_t height = m_view->height();
    if (m_check.shot.isValid() && m_check.width == width && m_check.height == height) { return; }
    if (m_check.shot.isValid()) {
        Miren::deleteFrameBuffer(m_check.shotBuffer);
        Miren::deleteTexture(m_check.shot);
    }
    Miren::TextureCreate create;
    create.m_format = Miren::TextureFormat::RGBA8;
    create.m_width = static_cast<uint16_t>(width);
    create.m_height = static_cast<uint16_t>(height);
    create.m_wrap = Miren::CLAMP;
    m_check.shot = Miren::createTexture(create);
    Miren::FrameBufferAttachment attachments[] = {m_check.shot};
    m_check.shotBuffer = Miren::createFrameBuffer(Miren::FrameBufferSpecification(attachments, 1));
    m_check.width = width;
    m_check.height = height;
}

void RuntimeLayer::updateCheckRun() {
    if (m_check.frames == 0) { return; }
    if (m_check.reading) {
        if (Miren::getFrameNumber() > m_check.readyFrame) { finishCheckRun(); }
        return;
    }
    m_check.frame++;
    if (m_check.frame < m_check.frames) { return; }
    if (m_check.shot.isValid()) {
        // The pixels arrive two Miren frames later: the game plays on until then.
        m_check.pixels.assign(static_cast<size_t>(m_check.width) * m_check.height * 4, 0);
        m_check.readyFrame = Miren::readTexture(m_check.shot, m_check.pixels.data());
        m_check.reading = true;
        return;
    }
    finishCheckRun();
}

void RuntimeLayer::finishCheckRun() {
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_check.started).count();
    if (!m_check.pixels.empty()) {
        CheckShot shot;
        shot.width = m_check.width;
        shot.height = m_check.height;
        shot.bottomUp = Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft;
        shot.pixels = std::move(m_check.pixels);
        if (shot.write(m_check.shotFile)) {
            LOG_INFO("RUNTIME: check run: the last frame is in %s", m_check.shotFile.string().c_str());
        } else {
            LOG_ERROR("RUNTIME: check run: the last frame could not be written to %s", m_check.shotFile.string().c_str());
        }
    }
    LOG_INFO(
        "RUNTIME: check run: %u frames in %.2f s (%.2f ms a frame with the loading)%s", m_check.frame, seconds,
        m_check.frame > 0 ? seconds * 1000.0 / m_check.frame : 0.0, m_loaded ? "" : " — the data of the game did not load"
    );
    s_exitCode = m_loaded ? CheckRun::EXIT_RAN : CheckRun::EXIT_NO_DATA;
    m_check.frames = 0;
    Application::get()->close();
}

void RuntimeLayer::developFrame(const Miren::ViewDescription &output) {
    // HDR: the scene is linear 16F, the pipeline always runs — at least its implicit Tonemap, which
    // is what puts the frame on the screen; camera.postprocessingEnabled controls only the user chain.
    AssetRef<PostprocessingAsset> chain;
    PostprocessingFrameInputs inputs = m_view->postprocessingInputs(*m_world);
    Entity cameraEntity = m_world->findMainCameraEntity();
    if (cameraEntity.isValid()) {
        CameraComponent &camera = cameraEntity.getComponent<CameraComponent>();
        if (camera.postprocessingEnabled) { chain = camera.postprocessing.as<PostprocessingAsset>(); }
        inputs.setCamera(camera);
    }
    m_view->developInto(chain, inputs, Application::get()->getTime(), output);
}

void RuntimeLayer::onEvent(Fern::Event *event) {
    if (event->type == Fern::EventType::WindowResize) {
        syncViewportWithWindow();
        if (m_gameUI) { m_gameUI->syncWindow(event->getWindow()); }
    }
    // In a game the window is the game: its focus and its minimizing are the application's.
    if (event->type == Fern::EventType::WindowFocus) { Input::setFocused(true); }
    if (event->type == Fern::EventType::WindowLostFocus) { Input::setFocused(false); }
    if (m_world && m_world->isRunning()) {
        switch (event->type) {
            case Fern::EventType::WindowFocus:
                ScriptSystem::applicationFocus(*m_world, true);
                break;
            case Fern::EventType::WindowLostFocus:
                ScriptSystem::applicationFocus(*m_world, false);
                break;
            case Fern::EventType::WindowMinimized:
                ScriptSystem::applicationPause(*m_world, true);
                break;
            case Fern::EventType::WindowRestored:
                ScriptSystem::applicationPause(*m_world, false);
                break;
            default:
                break;
        }
    }

    if (m_gameUI && m_gameUI->handleEvent(event)) { event->isHandled = true; }
}

void RuntimeLayer::onDetach() {
    Fern::setCursorLocked(false);
    GameContext::setWorldLoadRequestHandler(nullptr);

    if (m_world) {
        if (m_world->isRunning()) { m_world->finishRunning(); }
        F_DELETE(Foundation::getAllocator(), m_world);
        m_world = nullptr;
    }
    m_view.reset();
    if (m_check.shot.isValid()) {
        Miren::deleteFrameBuffer(m_check.shotBuffer);
        Miren::deleteTexture(m_check.shot);
    }

    if (m_projectLoader) {
        F_DELETE(Foundation::getAllocator(), m_projectLoader);
        m_projectLoader = nullptr;
    }

    if (m_scriptEngine) {
        GameContext::setScriptEngine(nullptr);
        F_DELETE(Foundation::getAllocator(), m_scriptEngine);
        m_scriptEngine = nullptr;
    }

    if (m_gameUI) {
        m_gameUI->shutdown();
        F_DELETE(Foundation::getAllocator(), m_gameUI);
        m_gameUI = nullptr;
    }
    StaticResources::deinitStaticResources();

    if (m_assetHandler) {
        m_assetHandler->cleanup();
        GameContext::setAssetHandler(nullptr);
        F_DELETE(Foundation::getAllocator(), m_assetHandler);
        m_assetHandler = nullptr;
    }
    GameFiles::unmount(); // the pack of the game: nothing reads it any more
    if (!m_check.saves.empty()) {
        std::error_code error;
        std::filesystem::remove_all(m_check.saves, error); // a game that saved nothing left none
    }
}

bool RuntimeLayer::loadStaticScripts() {
    return m_scriptEngine->loadStatic(pandaLoadScriptBundle);
}

void RuntimeLayer::requestWorldLoad(AssetId worldAssetId) {
    m_pendingWorldLoad = worldAssetId;
}

void RuntimeLayer::loadPendingWorldRequest() {
    if (!m_pendingWorldLoad || !m_world || !m_projectLoader || !m_assetHandler) { return; }

    AssetId worldAssetId = m_pendingWorldLoad;
    m_pendingWorldLoad = AssetId(0);

    const bool wasRunning = m_world->isRunning();
    if (wasRunning) { m_world->finishRunning(); }

    if (!m_projectLoader->loadWorldAsset(worldAssetId, *m_assetHandler, *m_world)) {
        LOG_ERROR("RUNTIME: Failed to load requested world %u", (uint32_t)worldAssetId);
        if (wasRunning) { m_world->startRunning(); }
        return;
    }

    if (m_scriptEngine && m_scriptEngine->isLoaded()) { m_world->updateScriptsAndFields(); }
    syncViewportWithWindow();
    if (wasRunning) { m_world->startRunning(); }
}

void RuntimeLayer::syncViewportWithWindow() {
    Fern::Window *window = Application::get()->getMainWindow();
    if (!window) { return; }

    Fern::Size windowSize = window->getSize();
    if (windowSize.width <= 0.f || windowSize.height <= 0.f) { return; }

    Fern::Size dpi = window->getDpi();
    Size viewportSize(windowSize.width, windowSize.height);
    Size viewportDpi(dpi.width, dpi.height);
    if (m_viewportSize != viewportSize || m_viewportDpi != viewportDpi) {
        window->getDrawingContext()->update();
        m_view->resize(
            static_cast<uint32_t>(viewportSize.width * viewportDpi.width),
            static_cast<uint32_t>(viewportSize.height * viewportDpi.height)
        );
        m_viewportSize = viewportSize;
        m_viewportDpi = viewportDpi;
    }

    Input::setViewportFrame(Rect(0, 0, viewportSize.width, viewportSize.height));

    if (!m_world) { return; }
    Camera *camera = m_world->findMainCamera();
    if (camera && camera->getViewportSize() != viewportSize) { camera->setViewportSize(viewportSize); }
}

} // namespace Panda
