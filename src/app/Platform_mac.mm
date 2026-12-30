#include "app/Platform.h"
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

namespace dupplatform {
namespace {

bool releaseDrops(NSView* view)
{
    bool found = false;
    if ([view isKindOfClass:[WKWebView class]]) {
        [view unregisterDraggedTypes];
        found = true;
    }
    for (NSView* child in view.subviews) found = releaseDrops(child) || found;
    return found;
}

} // namespace

/* A web page never receives the real path of a dropped folder. The web view stops
   accepting drags so that they reach the window, which does know the path. */
bool passFileDropsToWindow(juce::Component& component)
{
    auto* peer = component.getPeer();
    return peer != nullptr && releaseDrops((__bridge NSView*) peer->getNativeHandle());
}

void setDockProgress(int percent)
{
    NSApp.dockTile.badgeLabel = percent < 0 ? nil : [NSString stringWithFormat:@"%d%%", percent];
}

void setAppearance(bool dark)
{
    NSApp.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
}

} // namespace dupplatform
