#import <UIKit/UIKit.h>

// The screen of a game: a window of the scene with the view the engine draws into.
@interface WonderSceneDelegate : UIResponder <UIWindowSceneDelegate>

@end

// The view the engine draws into; nil until the first scene is there.
UIView *FernIOSGameView();
