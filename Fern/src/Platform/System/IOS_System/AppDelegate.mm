#import "AppDelegate.h"
#import "SceneDelegate.h"

#import <filesystem>

std::filesystem::path g_ios_resources_path;

@implementation WonderAppDelegate

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    g_ios_resources_path = NSBundle.mainBundle.resourcePath.UTF8String;
    return YES;
}

- (void)applicationWillTerminate:(UIApplication *)application {
    FernIOSSuspendGame();
}

// The scene life cycle of UIKit, adopted here and not in the Info.plist of a game: UIKit asks
// which delegate a scene gets. The game is the scene of the application. Any other one — a
// display that was plugged in — gets none, and the system shows the game there by itself.
- (UISceneConfiguration *)application:(UIApplication *)application
    configurationForConnectingSceneSession:(UISceneSession *)connectingSceneSession
                                   options:(UISceneConnectionOptions *)options {
    UISceneConfiguration *configuration =
        [[[UISceneConfiguration alloc] initWithName:nil sessionRole:connectingSceneSession.role] autorelease];
    if ([connectingSceneSession.role isEqualToString:UIWindowSceneSessionRoleApplication]) {
        configuration.delegateClass = [WonderSceneDelegate class];
    }
    return configuration;
}

@end
