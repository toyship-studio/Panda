#import <PandaRuntime/PandaRuntime.h>

#import "Runtime.hpp"

#import <UIKit/UIKit.h>

// The application of a phone is UIKit's. Its delegate is the one of Fern, which calls startApp
// when the screen of the game is there.
@interface WonderAppDelegate : UIResponder <UIApplicationDelegate>
@end

int startApp(int, const char **) {
    return Panda::Runtime::run();
}

int pandaRunGame(int argc, char **argv) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass([WonderAppDelegate class]));
    }
}
