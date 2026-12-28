#include "Runtime.hpp"

#include "RuntimeLayer.hpp"

#include <Fern/Fern.hpp>
#include <Miren/Miren.hpp>
#include <Panda/Application/Application.hpp>
#include <Panda/Runtime/RuntimeManifest.hpp>

#include "ProjectLoader/RuntimeProjectLoader.hpp"

#include <Foundation/PlatformDetection.hpp>

#include <filesystem>
#include <utility>

namespace {

#if defined(PLATFORM_IOS)
struct MobileRuntimeState {
    Panda::Application *application = nullptr;
    Fern::Window *window = nullptr;
};

MobileRuntimeState s_mobileRuntimeState;

void tickMobileRuntime(double deltaTime, void *userData) {
    auto *state = static_cast<MobileRuntimeState *>(userData);
    if (!state || !state->application) { return; }
    if (!state->application->tick(deltaTime)) { Fern::clearFrameCallback(); }
}

void handleMobileEvents(void *userData) {
    auto *state = static_cast<MobileRuntimeState *>(userData);
    if (state && state->application) { state->application->processFernEvents(); }
}
#endif

} // namespace

namespace Panda::Runtime {

int run() {
    if (RuntimeLayer::isCheckRun()) { Fern::setUnattended(true); } // nobody is at it: Panda/Runtime/CheckRun.hpp
    Fern::initialize();
    // Everything a game has besides its executable is one folder, made by the cook of the editor
    // (context/export.md): the resources of the engine and the data of the game.
    const std::filesystem::path runtimeDataPath = Fern::getStaticResourcesPath() / "Data";
    Fern::setStaticResourcesPath(runtimeDataPath);

    // Asked before the first window opens: a game carried away from its files has nothing to draw
    // one with.
    RuntimeManifest manifest;
    if (!RuntimeProjectLoader::loadManifest(runtimeDataPath, manifest)) {
        RuntimeLayer::reportMissingData(runtimeDataPath);
        Fern::terminate();
        return RuntimeLayer::exitCode();
    }

    Fern::Rect rect(0, 0, 1280, 720);
    Fern::Window *window = Fern::createWindow("Panda Game", rect, Fern::WindowState::WindowStateNormal);

    Miren::initialize(window->getDrawingContext());

    auto *application = new Panda::Application();
    application->setMainWindow(window);
    application->pushLayer(new Panda::RuntimeLayer(runtimeDataPath, std::move(manifest)));

#if defined(PLATFORM_IOS)
    s_mobileRuntimeState.application = application;
    s_mobileRuntimeState.window = window;
    Fern::setFrameCallback(tickMobileRuntime, handleMobileEvents, &s_mobileRuntimeState);
    return 0;
#else
    application->loop();

    delete application;
    Miren::terminate();
    Fern::disposeWindow(window);
    Fern::terminate();
    return Panda::RuntimeLayer::exitCode(); // 0, or the verdict of a check run
#endif
}

} // namespace Panda::Runtime
