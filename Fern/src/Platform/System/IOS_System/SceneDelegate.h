#import <UIKit/UIKit.h>

// The screen of a game: a window of the scene with the view the engine draws into.
@interface WonderSceneDelegate : UIResponder <UIWindowSceneDelegate>

@end

// The view the engine draws into; nil until the first scene is there.
UIView *FernIOSGameView();
// The game goes to the background, or the process ends: it is told at once (WindowMinimized), and
// writes down what it keeps. Nothing when it knows already.
void FernIOSSuspendGame();
