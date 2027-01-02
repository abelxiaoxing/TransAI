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
        QVERIFY(isBlockedCopyFallbackWindowClass(u"org.wezfurlong.wezterm"));

        QVERIFY(!isBlockedCopyFallbackWindowClass(u"Chrome_WidgetWin_1"));
        QVERIFY(!isBlockedCopyFallbackWindowClass(u"WeChatMainWndForPC"));
        QVERIFY(!isBlockedCopyFallbackWindowClass(u""));
    }

    void selectsSafeCopyChordPerWindowClass()
    {
        // Known Ctrl+Insert-safe terminals never receive Ctrl+C (SIGINT).
        QCOMPARE(copyFallbackChordForWindowClass(u"CASCADIA_HOSTING_WINDOW_CLASS"), CopyFallbackChord::CtrlInsert);
        QCOMPARE(copyFallbackChordForWindowClass(u"ConsoleWindowClass"), CopyFallbackChord::CtrlInsert);
        QCOMPARE(copyFallbackChordForWindowClass(u"mintty"), CopyFallbackChord::CtrlInsert);
        QCOMPARE(copyFallbackChordForWindowClass(u"PuTTY"), CopyFallbackChord::CtrlInsert);
        QCOMPARE(copyFallbackChordForWindowClass(u"VirtualConsoleClass"), CopyFallbackChord::CtrlInsert);

        // Strict-blocked terminals (where Ctrl+Insert may leak escape sequences) get None.
        QCOMPARE(copyFallbackChordForWindowClass(u"org.wezfurlong.wezterm"), CopyFallbackChord::None);

        // Standard apps (browsers, JetBrains, Notepad++, WeChat, etc.) use Ctrl+C.
        QCOMPARE(copyFallbackChordForWindowClass(u"Chrome_WidgetWin_1"), CopyFallbackChord::CtrlC);
        QCOMPARE(copyFallbackChordForWindowClass(u"SunAwtFrame"), CopyFallbackChord::CtrlC);
        QCOMPARE(copyFallbackChordForWindowClass(u"WeChatMainWndForPC"), CopyFallbackChord::CtrlC);
    }

    void lazyUiaRetryPolicyCoversColdAndWarmTargets()
    {
        // Selected or password/blocked never retries.
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::Selected, true, u"Chrome_WidgetWin_1", 1), 0);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::BlockedOrPassword, true, u"Chrome_WidgetWin_1", 1), 0);

        // Cold Chromium / Electron / Windows Terminal retries twice on EmptyTextPattern or NoTextPattern.
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::EmptyTextPattern, true, u"Chrome_WidgetWin_1", 1), kColdUiaFirstRetryDelayMs);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::EmptyTextPattern, true, u"Chrome_WidgetWin_1", 2), kColdUiaSecondRetryDelayMs);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::EmptyTextPattern, true, u"Chrome_WidgetWin_1", 3), 0);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, true, u"CASCADIA_HOSTING_WINDOW_CLASS", 1), kColdUiaFirstRetryDelayMs);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, true, u"CASCADIA_HOSTING_WINDOW_CLASS", 2), kColdUiaSecondRetryDelayMs);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, true, u"CASCADIA_HOSTING_WINDOW_CLASS", 3), 0);

        // Cold non-lazy app returning NoTextPattern (e.g. JetBrains, mintty) skips UIA retries for instant fallback.
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, true, u"SunAwtFrame", 1), 0);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, true, u"mintty", 1), 0);

        // Cold non-lazy app returning EmptyTextPattern / TransientFailure still settles briefly.
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::EmptyTextPattern, true, u"HwndWrapper[DefaultDomain;;1]", 1), kColdUiaFirstRetryDelayMs);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::TransientFailure, true, u"SunAwtFrame", 1), kColdUiaFirstRetryDelayMs);

        // Warm target: EmptyTextPattern has 0ms retry (instant manual input);
        // transient failures or a fresh tab/pane in a lazy host get 1 short retry.
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::EmptyTextPattern, false, u"Chrome_WidgetWin_1", 1), 0);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, false, u"SunAwtFrame", 1), 0);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, false, u"Chrome_WidgetWin_1", 1), kColdUiaFirstRetryDelayMs);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::NoTextPattern, false, u"Chrome_WidgetWin_1", 2), 0);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::TransientFailure, false, u"Chrome_WidgetWin_1", 1), kColdUiaFirstRetryDelayMs);
        QCOMPARE(uiaRetryDelayMs(UiaProbeOutcome::TransientFailure, false, u"Chrome_WidgetWin_1", 2), 0);
    }

    void copyFallbackOnlyTriggersAfterVerifiedNoTextPattern()
    {
        // EmptyTextPattern must NEVER trigger copy fallback (prevents VS Code empty-line copy).
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::EmptyTextPattern, u"Chrome_WidgetWin_1"), CopyFallbackChord::None);
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::EmptyTextPattern, u"CASCADIA_HOSTING_WINDOW_CLASS"), CopyFallbackChord::None);

        // Password / transient unverified failures fail closed.
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::BlockedOrPassword, u"Chrome_WidgetWin_1"), CopyFallbackChord::None);
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::TransientFailure, u"Chrome_WidgetWin_1"), CopyFallbackChord::None);

        // Verified NoTextPattern routes to Ctrl+Insert for safe terminals, Ctrl+C for regular apps, None for WezTerm.
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::NoTextPattern, u"mintty"), CopyFallbackChord::CtrlInsert);
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::NoTextPattern, u"CASCADIA_HOSTING_WINDOW_CLASS"), CopyFallbackChord::CtrlInsert);
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::NoTextPattern, u"SunAwtFrame"), CopyFallbackChord::CtrlC);
        QCOMPARE(shouldFallbackToCopyAfterUia(UiaProbeOutcome::NoTextPattern, u"org.wezfurlong.wezterm"), CopyFallbackChord::None);
    }

    void copyInsertChordUsesExtendedInsertKeyAndNoneIsEmpty()
    {
        const QVector<KeyStroke> seq = buildCopyChordSequence({kVkLMenu}, CopyFallbackChord::CtrlInsert);
        const QVector<KeyStroke> expected = {
            {kVkLControl, false, false},
            {kVkLMenu, true, false},
            {kVkInsert, false, true},
            {kVkInsert, true, true},
            {kVkLControl, true, false},
        };
        QCOMPARE(seq, expected);
        QVERIFY(buildCopyChordSequence({}, CopyFallbackChord::None).isEmpty());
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
