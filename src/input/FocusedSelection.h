#ifndef FOCUSED_SELECTION_H
#define FOCUSED_SELECTION_H

#include <QString>

// Read-only native accessibility query. Empty text without a platform error
// means the focused control has no nonempty selection (e.g. only a caret).
struct FocusedSelection {
    QString text;
    QString error;
    // Set on Windows when a non-password control does not expose UI Automation
    // text selection so SelectionTextProvider may try a guarded copy fallback.
    bool canFallbackToCopy = false;
    bool permissionRequired = false;
};

FocusedSelection readFocusedSelection();

#endif // FOCUSED_SELECTION_H
