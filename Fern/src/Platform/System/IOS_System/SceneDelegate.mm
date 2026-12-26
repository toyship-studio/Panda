#import "SceneDelegate.h"
#import "Fern/Fern.hpp"
#import "UIKitWindow/UIKitWindow.h"
#import "UIKitWindow/WonderController.h"

extern int startApp(int argc, const char **argv);

namespace {

// The controller and its view live as long as the process: the engine holds the layer of the
// view. A window belongs to its scene and goes with it.
WonderController *s_controller = nil;
bool s_isSuspended = false;

// What a desktop says of its window a phone says of the application: it has the input while it is
// active, and in the background it is as a minimized window — with no frames there.
void setGameFocused(bool focused) {
    UIKitWindow *window = FernIOSMainWindow();
    if (window == nullptr || window->isFocused() == focused) { return; }
    window->setFocused(focused);
    Fern::getEventQueue()->postWindowFocusEvent(focused, window);
}

void setGameSuspended(bool suspended) {
    UIKitWindow *window = FernIOSMainWindow();
    if (window == nullptr || s_isSuspended == suspended) { return; }
    s_isSuspended = suspended;
    Fern::getEventQueue()->postWindowMinimizedEvent(suspended, window);
    if (suspended) { Fern::dispatchEvents(); } // no frame will come to take it
}

} // namespace

void FernIOSSuspendGame() {
    setGameSuspended(true);
}

UIView *FernIOSGameView() {
    return s_controller.view;
}

@implementation WonderSceneDelegate {
    UIWindow *_window;
}

// The game starts with its first scene and plays on in the ones that follow: UIKit may let the
// scene of a process in the background go (sceneDidDisconnect) and connect one again later.
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)connectionOptions {
    const bool isFirstScene = s_controller == nil;
    if (isFirstScene) { s_controller = [[WonderController alloc] init]; }

    _window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    _window.rootViewController = s_controller;
    [_window makeKeyAndVisible];

    if (isFirstScene) { startApp(0, nullptr); }
}

- (void)sceneDidBecomeActive:(UIScene *)scene {
    setGameFocused(true);
}

- (void)sceneWillResignActive:(UIScene *)scene {
    setGameFocused(false);
}

- (void)sceneDidEnterBackground:(UIScene *)scene {
    setGameSuspended(true);
}

- (void)sceneWillEnterForeground:(UIScene *)scene {
    setGameSuspended(false);
}

- (void)sceneDidDisconnect:(UIScene *)scene {
    setGameSuspended(true); // an application closed in the switcher may not pass the background
    _window.rootViewController = nil; // the view stays with the controller for the next window
    [_window release];
    _window = nil;
}

- (void)dealloc {
    [_window release];
    [super dealloc];
}

@end
