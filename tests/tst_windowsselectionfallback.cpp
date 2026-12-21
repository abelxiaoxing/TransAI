#include "input/WindowsSelectionFallbackPolicy.h"

#include <QtTest>

using namespace WindowsSelectionFallbackPolicy;

class WindowsSelectionFallbackPolicyTest : public QObject {
    Q_OBJECT

private slots:
    void blocksKnownTerminalWindowClasses()
    {
        QVERIFY(isBlockedCopyFallbackWindowClass(u"ConsoleWindowClass"));
        QVERIFY(isBlockedCopyFallbackWindowClass(u"consolewindowclass"));
        QVERIFY(isBlockedCopyFallbackWindowClass(u"CASCADIA_HOSTING_WINDOW_CLASS"));
        QVERIFY(isBlockedCopyFallbackWindowClass(u"mintty"));
        QVERIFY(isBlockedCopyFallbackWindowClass(u"PuTTY"));
        QVERIFY(isBlockedCopyFallbackWindowClass(u"VirtualConsoleClass"));

        QVERIFY(!isBlockedCopyFallbackWindowClass(u"Chrome_WidgetWin_1"));
        QVERIFY(!isBlockedCopyFallbackWindowClass(u"WeChatMainWndForPC"));
        QVERIFY(!isBlockedCopyFallbackWindowClass(u""));
    }

    void standardClipboardFormatsFollowDeduplicationAndSafetyRules()
    {
        QVERIFY(shouldSnapshotStandardClipboardFormat(kCfUnicodeText, true, false));
        QVERIFY(shouldSnapshotStandardClipboardFormat(kCfLocale, true, false));
        QVERIFY(shouldSnapshotStandardClipboardFormat(kCfHdrop, true, false));

        // Skip ANSI/OEM text when Unicode text is already present; keep when not.
        QVERIFY(!shouldSnapshotStandardClipboardFormat(kCfText, true, false));
        QVERIFY(!shouldSnapshotStandardClipboardFormat(kCfOemText, true, false));
        QVERIFY(shouldSnapshotStandardClipboardFormat(kCfText, false, false));
        QVERIFY(shouldSnapshotStandardClipboardFormat(kCfOemText, false, false));

        // Save at most one DIB variant to avoid doubling large bitmaps.
        QVERIFY(shouldSnapshotStandardClipboardFormat(kCfDib, true, false));
        QVERIFY(shouldSnapshotStandardClipboardFormat(kCfDibV5, true, false));
        QVERIFY(!shouldSnapshotStandardClipboardFormat(kCfDib, true, true));
        QVERIFY(!shouldSnapshotStandardClipboardFormat(kCfDibV5, true, true));

        // GDI / metafile / non-HGLOBAL standard formats must never be snapshotted.
        constexpr unsigned int kCfBitmap = 2u;
        constexpr unsigned int kCfMetafilePict = 3u;
        constexpr unsigned int kCfEnhMetafile = 14u;
        QVERIFY(!shouldSnapshotStandardClipboardFormat(kCfBitmap, false, false));
        QVERIFY(!shouldSnapshotStandardClipboardFormat(kCfMetafilePict, false, false));
        QVERIFY(!shouldSnapshotStandardClipboardFormat(kCfEnhMetafile, false, false));
    }

    void registeredClipboardFormatsUseStrictAllowlist()
    {
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"HTML Format"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"html format"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"Rich Text Format"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"PNG"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"image/png"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"image/jpeg"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"JFIF"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"GIF"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"UniformResourceLocatorW"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"UniformResourceLocator"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"CSV"));
        QVERIFY(isAllowedRegisteredClipboardFormatName(u"Preferred DropEffect"));

        // OLE / delayed-render / clipboard-history / arbitrary private formats must be excluded.
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"Embed Source"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"Embedded Object"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"FileContents"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"FileGroupDescriptorW"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"DataObject"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"Ole Private Data"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"CanIncludeInClipboardHistory"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"CanUploadToCloudClipboard"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"ExcludeClipboardContentFromMonitorProcessing"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u"CustomAppPrivatePointerBlob"));
        QVERIFY(!isAllowedRegisteredClipboardFormatName(u""));
    }

    void copyChordSequenceWithoutHeldModifiers()
    {
        const QVector<KeyStroke> seq = buildCopyChordSequence({});
        const QVector<KeyStroke> expected = {
            {kVkLControl, false, false},
            {kVkKeyC, false, false},
            {kVkKeyC, true, false},
            {kVkLControl, true, false},
        };
        QCOMPARE(seq, expected);
    }

    void copyChordSequencePressesCtrlBeforeReleasingAltOrWin()
    {
        // Holding Alt/Win/Shift across timeout must press LCtrl BEFORE releasing
        // Alt/Win so the target window does not activate its menu bar or Start Menu,
        // and must release all non-Ctrl modifiers before pressing 'C'.
        const QVector<KeyStroke> seq = buildCopyChordSequence(
            {kVkLShift, kVkLMenu, kVkRMenu, kVkLWin, kVkRWin, kVkLControl});

        const QVector<KeyStroke> expected = {
            {kVkLControl, false, false},
            {kVkLShift, true, false},
            {kVkLMenu, true, false},
            {kVkRMenu, true, true},
            {kVkLWin, true, true},
            {kVkRWin, true, true},
            {kVkKeyC, false, false},
            {kVkKeyC, true, false},
            {kVkLControl, true, false},
        };
        QCOMPARE(seq, expected);
    }
};

QTEST_GUILESS_MAIN(WindowsSelectionFallbackPolicyTest)
#include "tst_windowsselectionfallback.moc"
