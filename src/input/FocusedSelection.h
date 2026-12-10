#ifndef FOCUSED_SELECTION_H
#define FOCUSED_SELECTION_H

#include <QString>

// Read-only native accessibility query. Empty text without a platform error
// means the focused control has no nonempty selection (e.g. only a caret).
struct FocusedSelection {
    QString text;
    QString error;
};

FocusedSelection readFocusedSelection();

#endif // FOCUSED_SELECTION_H
