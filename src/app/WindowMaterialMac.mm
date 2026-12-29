#import <AppKit/AppKit.h>
#include <QWindow>

// A sibling behind Qt's content view keeps the blur behind the Metal layer
// and out of Qt's input path. AppKit owns the effect for the frame's lifetime.
bool installMacBackdrop(QWindow *window)
{
    NSView *view = reinterpret_cast<NSView *>(window->winId());
    NSView *frame = view.superview;
    if (!frame) return false;
    NSString *identifier = @"TransAI.WindowBackdrop";
    for (NSView *sibling in frame.subviews) {
        if ([sibling.identifier isEqualToString:identifier]) return true;
    }
    NSVisualEffectView *effect = [[NSVisualEffectView alloc] initWithFrame:view.frame];
    effect.identifier = identifier;
    effect.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    effect.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    effect.material = NSVisualEffectMaterialHUDWindow;
    effect.state = NSVisualEffectStateActive;
    [frame addSubview:effect positioned:NSWindowBelow relativeTo:view];
#if !__has_feature(objc_arc)
    [effect release];
#endif
    return true;
}
