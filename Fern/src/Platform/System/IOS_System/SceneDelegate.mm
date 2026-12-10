#import "SceneDelegate.h"
#import "UIKitWindow/WonderController.h"

extern int startApp(int argc, const char **argv);

namespace {

// The controller and its view live as long as the process: the engine holds the layer of the
// view. A window belongs to its scene and goes with it.
WonderController *s_controller = nil;

} // namespace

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

- (void)sceneDidDisconnect:(UIScene *)scene {
    _window.rootViewController = nil; // the view stays with the controller for the next window
    [_window release];
    _window = nil;
}

- (void)dealloc {
    [_window release];
    [super dealloc];
}

@end
