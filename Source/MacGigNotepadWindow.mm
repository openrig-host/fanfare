#include "GigNotepadWindow.h"

#import <AppKit/AppKit.h>

namespace {
NSWindow* getNativeWindow(juce::Component& component) {
    if (auto* peer = component.getPeer())
        return [(NSView*)peer->getNativeHandle() window];

    return nil;
}

NSRect workAreaFor(NSWindow* window) {
    NSScreen* screen = window.screen ?: NSScreen.mainScreen;
    if (screen == nil)
        return NSZeroRect;

    auto workArea = screen.visibleFrame;
    if ([NSScreen screensHaveSeparateSpaces] || screen == NSScreen.screens.firstObject) {
        // Also reserve title-bar clearance when the menu bar is auto-hidden.
        const auto menuBottom = NSMaxY(screen.frame) - NSStatusBar.systemStatusBar.thickness;
        workArea.size.height = juce::jmin(NSMaxY(workArea), menuBottom) - NSMinY(workArea);
    }
    return workArea;
}

void fitWindowToWorkArea(NSWindow* window) {
    if (window == nil)
        return;
    const auto workArea = workAreaFor(window);
    if (NSIsEmptyRect(workArea))
        return;

    const auto original = window.frame;
    auto frame = original;
    frame.size.width = juce::jmin(NSWidth(frame), NSWidth(workArea));
    frame.size.height = juce::jmin(NSHeight(frame), NSHeight(workArea));
    frame.origin.x = juce::jlimit(NSMinX(workArea), NSMaxX(workArea) - NSWidth(frame), NSMinX(original));
    frame.origin.y = juce::jlimit(NSMinY(workArea), NSMaxY(workArea) - NSHeight(frame),
                                 NSMaxY(original) - NSHeight(frame));
    if (!NSEqualRects(frame, original))
        [window setFrame:frame display:YES];
}
}

@interface FanfareNotepadWindowControls : NSObject {
@public
    NSWindow* window;
    id keyMonitor;
    id displayObserver;
@private
    NSRect frameBeforeZoom;
    NSRect zoomedFrame;
}
- (void)zoomToWorkArea:(id)sender;
@end

@implementation FanfareNotepadWindowControls

- (void)zoomToWorkArea:(id)sender {
    const auto workArea = workAreaFor(window);
    if (NSIsEmptyRect(workArea))
        return;

    if (NSEqualRects(window.frame, zoomedFrame) && NSContainsRect(workArea, frameBeforeZoom)) {
        [window setFrame:frameBeforeZoom display:YES animate:YES];
        zoomedFrame = NSZeroRect;
    } else {
        fitWindowToWorkArea(window);
        frameBeforeZoom = window.frame;
        [window setFrame:workArea display:YES animate:YES];
        zoomedFrame = window.frame;
    }
}

@end

void GigNotepadWindow::fitToMacWorkArea() {
    fitWindowToWorkArea(getNativeWindow(*this));
}

void GigNotepadWindow::installMacWindowControls() {
    auto* chart = getNativeWindow(*this);
    if (chart == nil)
        return;

    auto* controls = [[FanfareNotepadWindowControls alloc] init];
    macWindowControls = controls;
    controls->window = chart;

    // Keep the chart on the same desktop as the mixer when using the green button.
    chart.collectionBehavior = NSWindowCollectionBehaviorFullScreenNone
                              | NSWindowCollectionBehaviorParticipatesInCycle;
    auto* zoomButton = [chart standardWindowButton:NSWindowZoomButton];
    zoomButton.target = controls;
    zoomButton.action = @selector(zoomToWorkArea:);

    controls->displayObserver = [NSNotificationCenter.defaultCenter
        addObserverForName:NSApplicationDidChangeScreenParametersNotification
                    object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification*) {
        if (chart.isVisible && !chart.isMiniaturized)
            fitWindowToWorkArea(chart);
    }];

    const auto owner = mixerOwner;
    controls->keyMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
        handler:^NSEvent*(NSEvent* event) {
            const auto modifiers = event.modifierFlags & (NSEventModifierFlagCommand
                | NSEventModifierFlagShift | NSEventModifierFlagOption | NSEventModifierFlagControl);
            if (modifiers != NSEventModifierFlagCommand)
                return event;

            auto* focused = NSApp.keyWindow;
            auto* key = event.charactersIgnoringModifiers.lowercaseString;
            if (focused == chart && [key isEqualToString:@"w"]) {
                [chart performClose:nil];
                return nil;
            }

            if (![key isEqualToString:@"`"] || !chart.isVisible || chart.isMiniaturized)
                return event;

            auto* mixerComponent = owner.getComponent();
            auto* mixer = mixerComponent != nullptr ? getNativeWindow(*mixerComponent) : nil;
            if (mixer == nil || !mixer.isVisible || mixer.isMiniaturized)
                return event;

            if (focused == chart) {
                [mixer makeKeyAndOrderFront:nil];
                return nil;
            }
            if (focused == mixer) {
                fitWindowToWorkArea(chart);
                [chart makeKeyAndOrderFront:nil];
                return nil;
            }

            return event;
        }];
}

void GigNotepadWindow::removeMacWindowControls() {
    auto* controls = (FanfareNotepadWindowControls*)macWindowControls;
    if (controls == nil)
        return;

    if (controls->keyMonitor != nil)
        [NSEvent removeMonitor:controls->keyMonitor];
    if (controls->displayObserver != nil)
        [NSNotificationCenter.defaultCenter removeObserver:controls->displayObserver];

    auto* zoomButton = [controls->window standardWindowButton:NSWindowZoomButton];
    zoomButton.target = nil;
    zoomButton.action = nullptr;
    [controls release];
}
