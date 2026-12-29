#include "input/ShortcutConflict.h"

#include <QTest>

// QHotkey itself accepts duplicates. Exercise the arbiter without grabbing
// real desktop shortcuts or requiring a window system.
class TestShortcutConflict : public QObject {
    Q_OBJECT

    const QHash<QString, QString> defaults{
        {"translate-selection", "Alt+E"},
        {"translate-screenshot", "Alt+D"},
        {"extract-text", "Alt+F"},
    };

private slots:
    void differentChordsDoNotConflict() {
        QCOMPARE(findConflictingAction({}, "extract-text", "Alt+F"), QString());
        QCOMPARE(findConflictingAction(defaults, "extract-text", "Ctrl+E"), QString());
    }

    void duplicateChordReportsTheOwnerExceptForRebinding() {
        for (auto action = defaults.cbegin(); action != defaults.cend(); ++action) {
            for (auto chord = defaults.cbegin(); chord != defaults.cend(); ++chord) {
                QCOMPARE(findConflictingAction(defaults, action.key(), chord.value()),
                         action == chord ? QString() : chord.key());
            }
        }
    }

    void modifierOrderAndCaseAreNormalized() {
        const QHash<QString, QString> registered{{"translate-selection", "Ctrl+Shift+A"}};
        QCOMPARE(findConflictingAction(registered, "extract-text", "Shift+Ctrl+A"), "translate-selection");
        QCOMPARE(findConflictingAction(registered, "translate-screenshot", "ctrl+shift+a"), "translate-selection");
    }

    void emptyBindingsAreIgnored() {
        QCOMPARE(findConflictingAction(defaults, "extract-text", {}), QString());
        const QHash<QString, QString> cleared{{"extract-text", QString()}};
        QCOMPARE(findConflictingAction(cleared, "translate-selection", "Alt+F"), QString());
    }
};

QTEST_GUILESS_MAIN(TestShortcutConflict)
#include "tst_shortcutconflict.moc"
