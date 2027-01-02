#include "input/FocusedSelection.h"

#include <ApplicationServices/ApplicationServices.h>

void warmUpFocusedSelection()
{
}

FocusedSelection readFocusedSelection()
{
    if (!AXIsProcessTrusted()) {
        return {{}, QStringLiteral("Allow TransAI in System Settings > Privacy & Security > Accessibility to read selected text"), false, true};
    }
    // The system-wide focused UI element is the control in the foreground
    // application, not the TransAI window or the current pasteboard owner.
    const AXUIElementRef system = AXUIElementCreateSystemWide();
    CFTypeRef focus = nullptr;
    AXError status = AXUIElementCopyAttributeValue(system, kAXFocusedUIElementAttribute, &focus);
    CFRelease(system);
    CFTypeRef selected = nullptr;
    if (status == kAXErrorSuccess && focus && CFGetTypeID(focus) == AXUIElementGetTypeID()) {
        status = AXUIElementCopyAttributeValue(static_cast<AXUIElementRef>(focus), kAXSelectedTextAttribute, &selected);
    }
    if (focus) {
        CFRelease(focus);
    }
    if (status == kAXErrorNoValue) {
        return {};
    }
    if (status == kAXErrorSuccess && selected && CFGetTypeID(selected) == CFStringGetTypeID()) {
        const QString text = QString::fromCFString(static_cast<CFStringRef>(selected));
        CFRelease(selected);
        return {text, {}};
    }
    if (selected) {
        CFRelease(selected);
    }
    return {{}, QStringLiteral("The focused control does not expose selected text through macOS Accessibility")};
}
