#import "AppDelegate.h"
#import "Fern/Events/EventQueue.hpp"
#import "Fern/Fern.hpp"

using namespace Fern;

namespace Fern {
EventQueue* getEventQueue();
}

@implementation AppDelegate {
    id keyUpMonitor;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    NSEvent* event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                        location:NSMakePoint(0, 0)
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:0
                                           data1:0
                                           data2:0];
    [NSApp postEvent:event atStart:YES];
    [NSApp stop:nil];
    NSEvent* (^block)(NSEvent*) = ^ NSEvent* (NSEvent* event) {
        if ([event modifierFlags] & NSEventModifierFlagCommand) {
            [[NSApp keyWindow] sendEvent:event];
        }
        return event;
    };
    keyUpMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyUp
                                                         handler:block];
    if (!Fern::isUnattended()) { [NSApp activateIgnoringOtherApps:YES]; }
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    if (keyUpMonitor) {
        [NSEvent removeMonitor:keyUpMonitor];
        keyUpMonitor = nil;
    }
}

- (void)dealloc {
    if (keyUpMonitor) {
        [NSEvent removeMonitor:keyUpMonitor];
        keyUpMonitor = nil;
    }
    [super dealloc];
}

// The application decides: the request waits in the queue for its loop. An open menu holds that loop
// (Cmd+Q and the Quit of the Dock come while it is open too), so the menu closes with the request.
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    getEventQueue()->postAppQuitRequest();
    [[NSApp mainMenu] cancelTrackingWithoutAnimation];
    return NSTerminateCancel;
}

@end
