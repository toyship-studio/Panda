#import "WonderController.h"
#import "WonderView.h"

@implementation WonderController {
    WonderView* customView;
}

- (void)loadView {
    customView = [[WonderView alloc] init];
    self.view = customView;
}

// The screen is the game's, whole: no status bar over it (an iPad shows one in landscape too).
- (BOOL)prefersStatusBarHidden {
    return YES;
}

// A drag that begins at an edge of the screen belongs to the game first: the system takes its
// own gesture there — home, the Dock, the notifications — at the second swipe.
- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures {
    return UIRectEdgeAll;
}

@end
