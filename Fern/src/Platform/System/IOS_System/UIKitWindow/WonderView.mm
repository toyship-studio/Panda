#import "WonderView.h"
#import "Fern/Events/EventQueue.hpp"
#import "Fern/Fern.hpp"
#import "UIKitWindow.h"

#include <Foundation/Profile.hpp>

#include <algorithm>
#include <climits>
#include <utility>
#include <vector>

#import <OpenGLES/ES3/gl.h>
#ifdef PANDA_GRAPHICS_METAL
#import <QuartzCore/CAMetalLayer.h>
#endif

using namespace Fern;

namespace Fern {
EventQueue* getEventQueue();
}

@implementation WonderView {
    CADisplayLink* displayLink;
    CGSize lastPostedSize;
    CFTimeInterval lastFrameTimestamp;
    BOOL hasPostedSize;
    BOOL hasFrameTimestamp;
    // The fingers on the screen, each with the id it got when it came down. A UITouch object does
    // not name a touch: UIKit hands the same object to the finger that lands right after another
    // one lifted, and a game that asks for the touches once a frame would take the two for one
    // finger that jumped across the screen. The object is only the key while its finger is down.
    std::vector<std::pair<const void *, int>> fingers;
    int lastTouchId;
}

// MARK: - Init

- (instancetype)init {
    self = [super initWithFrame:UIScreen.mainScreen.bounds];
    [self commonInit];
    return self;
}

- (instancetype)deinit {
    NSLog(@"UIView deinit");
}

- (void)commonInit {
    hasPostedSize = NO;
    hasFrameTimestamp = NO;
    lastPostedSize = CGSizeMake(0, 0);
    lastFrameTimestamp = 0;
    lastTouchId = 0;
    [self setupPlatform];
    [self initDisplayLink];
}

- (void) setupPlatform {
    // self.backgroundColor = UIColor.redColor;
    [self setMultipleTouchEnabled:true];
    CGFloat scale = UIScreen.mainScreen.nativeScale;
    [self setContentScaleFactor:scale];
    CGFloat width = self.frame.size.width * scale;
    CGFloat height = self.frame.size.height * scale;
    NSLog(@"UIView initialized, width: %f, height: %f\n", width, height);
}

// MARK: - Backing layer (graphics backend)

+ (Class) layerClass {
#ifdef PANDA_GRAPHICS_METAL
    return [CAMetalLayer class];
#else
    return [CAEAGLLayer class];
#endif
}

// MARK: - Action handlers

- (void) initDisplayLink {
    displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(displayRefreshed:)];
    NSInteger maximumFramesPerSecond = UIScreen.mainScreen.maximumFramesPerSecond;
    if (@available(iOS 15.0, *)) {
        displayLink.preferredFrameRateRange =
            CAFrameRateRangeMake(60, maximumFramesPerSecond, maximumFramesPerSecond);
    } else {
        displayLink.preferredFramesPerSecond = maximumFramesPerSecond;
    }
    [displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

-(void) displayRefreshed:(CADisplayLink*)displayLink {
    PANDA_PROFILE_SCOPE_N("CADisplayLink frame");
    CFTimeInterval deltaTime = displayLink.duration;
    if (hasFrameTimestamp) {
        deltaTime = displayLink.timestamp - lastFrameTimestamp;
    }
    if (deltaTime <= 0) {
        deltaTime = displayLink.duration;
    }
    lastFrameTimestamp = displayLink.timestamp;
    hasFrameTimestamp = YES;
    Fern::dispatchFrame(deltaTime);
}

- (void)refreshMetricsAndPostResize:(BOOL)force {
    UIKitWindow *window = FernIOSRefreshMainWindowMetrics();
    if (!window) { return; }

    CGSize size = self.bounds.size;
    if (size.width <= 0 || size.height <= 0) { return; }
    if (!force && hasPostedSize && CGSizeEqualToSize(size, lastPostedSize)) { return; }

    hasPostedSize = YES;
    lastPostedSize = size;
    getEventQueue()->postSizeEvent(static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height), window);
}

- (void)layoutSubviews {
    [super layoutSubviews];
    [self refreshMetricsAndPostResize:NO];
}

- (void)safeAreaInsetsDidChange {
    [super safeAreaInsetsDidChange];
    [self refreshMetricsAndPostResize:YES];
}

// The id of a finger: a number of its own from the moment it comes down, never given to another
// one (Fern/Events/TouchEvents.hpp). 0 — a finger this view did not see come down.
- (int)idOfFinger:(UITouch *)touch {
    const void *key = (__bridge const void *)touch;
    for (const auto &finger : fingers) {
        if (finger.first == key) { return finger.second; }
    }
    return 0;
}

// What is posted of a touch happened when the screen noted it, not when the view was told.
- (void)takeMomentOf:(UITouch *)touch {
    getEventQueue()->setEventAge([[NSProcessInfo processInfo] systemUptime] - touch.timestamp);
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    for (UITouch *touch in touches) {
        [self takeMomentOf:touch];
        const void *key = (__bridge const void *)touch;
        // A finger whose end never came (it cannot, but the table must not grow by it).
        fingers.erase(
            std::remove_if(fingers.begin(), fingers.end(), [key](const auto &finger) { return finger.first == key; }), fingers.end()
        );
        lastTouchId = lastTouchId == INT_MAX ? 1 : lastTouchId + 1;
        fingers.emplace_back(key, lastTouchId);
        CGPoint touchLocation = [touch locationInView:self];
        getEventQueue()->postTouchBeganEvent(lastTouchId, touchLocation.x, touchLocation.y, nullptr);
    }
    getEventQueue()->setEventAge(0.0);
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    for (UITouch *touch in touches) {
        const int touchId = [self idOfFinger:touch];
        if (touchId == 0) { continue; }
        [self takeMomentOf:touch];
        CGPoint touchLocation = [touch locationInView:self];
        getEventQueue()->postTouchMovedEvent(touchId, touchLocation.x, touchLocation.y, nullptr);
    }
    getEventQueue()->setEventAge(0.0);
}

// A finger left the screen, or the system took the touches away (a call, a gesture of its own):
// either way the touch is over.
- (void)endFingers:(NSSet<UITouch *> *)touches {
    for (UITouch *touch in touches) {
        const int touchId = [self idOfFinger:touch];
        if (touchId == 0) { continue; }
        const void *key = (__bridge const void *)touch;
        fingers.erase(
            std::remove_if(fingers.begin(), fingers.end(), [key](const auto &finger) { return finger.first == key; }), fingers.end()
        );
        [self takeMomentOf:touch];
        getEventQueue()->postTouchEndedEvent(touchId, nullptr);
    }
    getEventQueue()->setEventAge(0.0);
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    [self endFingers:touches];
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    [self endFingers:touches];
}

@end
