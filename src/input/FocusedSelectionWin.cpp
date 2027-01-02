#include "input/FocusedSelection.h"
#include "input/WindowsSelectionFallbackPolicy.h"

#include <QDebug>
#include <QScopeGuard>
#include <iterator>
#include <windows.h>
#include <uiautomation.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

// XAML Islands (Windows Terminal) and Electron/Chromium trees frequently place
// TextPattern 5–8 hops above the focused leaf node.
constexpr int kMaxParentDepth = 8;

QString elementSummary(IUIAutomationElement* element)
{
    if (!element) {
        return QStringLiteral("<null>");
    }
    CONTROLTYPEID controlType = 0;
    element->get_CurrentControlType(&controlType);
    BSTR className = nullptr;
    const auto freeClass = qScopeGuard([&] { SysFreeString(className); });
    element->get_CurrentClassName(&className);
    const QString cls = className ? QString::fromWCharArray(className, static_cast<qsizetype>(SysStringLen(className))) : QString();
    return QStringLiteral("controlType=%1 class=%2").arg(controlType).arg(cls);
}

QString foregroundWindowClassName(HWND* hwndOut = nullptr)
{
    HWND fg = GetForegroundWindow();
    if (hwndOut) {
        *hwndOut = fg;
    }
    if (!fg) {
        return {};
    }
    wchar_t className[128] = {};
    const int len = GetClassNameW(fg, className, static_cast<int>(std::size(className)));
    return len > 0 ? QString::fromWCharArray(className, len) : QString();
}

void logUiaFailure(const char* step, HRESULT hr, IUIAutomationElement* element = nullptr)
{
    qDebug().noquote() << QStringLiteral("UIA selection lookup failed at %1 (hr=0x%2, %3)")
                              .arg(QString::fromLatin1(step))
                              .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'))
                              .arg(elementSummary(element));
}

bool isPasswordOrUnknownElement(IUIAutomationElement* element)
{
    BOOL password = FALSE;
    const HRESULT hr = element->get_CurrentIsPassword(&password);
    if (FAILED(hr)) {
        logUiaFailure("get_CurrentIsPassword", hr, element);
        // Fail closed: never read or send synthetic copy when password state
        // cannot be verified.
        return true;
    }
    return password != FALSE;
}

bool extractSelectedText(IUIAutomationTextPattern* pattern, QString* selectedOut, HRESULT* failedHr, const char** failedStep)
{
    ComPtr<IUIAutomationTextRangeArray> ranges;
    HRESULT hr = pattern->GetSelection(ranges.GetAddressOf());
    if (FAILED(hr) || !ranges) {
        *failedHr = hr;
        *failedStep = "TextPattern::GetSelection";
        return false;
    }
    int count = 0;
    hr = ranges->get_Length(&count);
    if (FAILED(hr)) {
        *failedHr = hr;
        *failedStep = "TextRangeArray::get_Length";
        return false;
    }
    QString selected;
    for (int i = 0; i < count; ++i) {
        ComPtr<IUIAutomationTextRange> range;
        hr = ranges->GetElement(i, range.GetAddressOf());
        if (FAILED(hr) || !range) {
            *failedHr = hr;
            *failedStep = "TextRangeArray::GetElement";
            return false;
        }
        BSTR text = nullptr;
        const auto freeText = qScopeGuard([&] { SysFreeString(text); });
        hr = range->GetText(-1, &text);
        if (FAILED(hr)) {
            *failedHr = hr;
            *failedStep = "TextRange::GetText";
            return false;
        }
        const UINT length = SysStringLen(text);
        if (length != 0) {
            if (!selected.isEmpty()) {
                selected += u'\n';
            }
            selected += QStringView(text, length);
        }
    }
    *selectedOut = std::move(selected);
    return true;
}

bool tryReadTextPattern(IUIAutomationElement* element, bool* hasPattern, QString* selectedOut, HRESULT* failedHr, const char** failedStep)
{
    *hasPattern = false;
    selectedOut->clear();

    ComPtr<IUIAutomationTextPattern> pattern;
    HRESULT hr = element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(pattern.GetAddressOf()));
    if (SUCCEEDED(hr) && pattern) {
        *hasPattern = true;
        if (extractSelectedText(pattern.Get(), selectedOut, failedHr, failedStep)) {
            if (!selectedOut->isEmpty()) {
                return true;
            }
        } else {
            return false;
        }
    } else {
        *failedHr = hr;
        *failedStep = "GetCurrentPatternAs(TextPattern)";
    }

    // Some modern WinUI / RichEdit controls expose caret/selection through TextPattern2
    // without advertising TextPattern. Skip this RPC when TextPattern already succeeded,
    // because IUIAutomationTextPattern2::GetSelection() is inherited unchanged.
    if (!*hasPattern) {
        ComPtr<IUIAutomationTextPattern2> pattern2;
        const HRESULT hr2 = element->GetCurrentPatternAs(UIA_TextPattern2Id, IID_PPV_ARGS(pattern2.GetAddressOf()));
        if (SUCCEEDED(hr2) && pattern2) {
            *hasPattern = true;
            QString selected2;
            if (extractSelectedText(pattern2.Get(), &selected2, failedHr, failedStep)) {
                if (!selected2.isEmpty()) {
                    *selectedOut = std::move(selected2);
                }
                return true;
            }
            return false;
        }
    }

    return *hasPattern;
}

bool tryReadTerminalDescendantTextPattern(IUIAutomation* automation, IUIAutomationElement* root,
                                          bool* sawPassword, bool* sawEmptyPattern, QString* selectedOut)
{
    if (!automation || !root) {
        return false;
    }
    VARIANT trueVal;
    VariantInit(&trueVal);
    trueVal.vt = VT_BOOL;
    trueVal.boolVal = VARIANT_TRUE;

    ComPtr<IUIAutomationCondition> cond;
    if (FAILED(automation->CreatePropertyCondition(UIA_IsTextPatternAvailablePropertyId, trueVal, cond.GetAddressOf())) || !cond) {
        return false;
    }
    ComPtr<IUIAutomationElementArray> matches;
    if (FAILED(root->FindAll(TreeScope_Descendants, cond.Get(), matches.GetAddressOf())) || !matches) {
        return false;
    }
    int length = 0;
    if (FAILED(matches->get_Length(&length)) || length <= 0) {
        return false;
    }
    constexpr int kMaxTerminalDescendants = 16;
    const int limit = length < kMaxTerminalDescendants ? length : kMaxTerminalDescendants;
    bool foundEmpty = false;
    for (int i = 0; i < limit; ++i) {
        ComPtr<IUIAutomationElement> match;
        if (FAILED(matches->GetElement(i, match.GetAddressOf())) || !match) {
            continue;
        }
        if (isPasswordOrUnknownElement(match.Get())) {
            *sawPassword = true;
            return false;
        }
        bool hasPattern = false;
        HRESULT failedHr = S_OK;
        const char* failedStep = "";
        if (tryReadTextPattern(match.Get(), &hasPattern, selectedOut, &failedHr, &failedStep)) {
            if (!selectedOut->isEmpty()) {
                return true;
            }
            foundEmpty = true;
        }
    }
    if (foundEmpty) {
        *sawEmptyPattern = true;
    }
    return false;
}

} // namespace

void warmUpFocusedSelection()
{
    // Preload UIAutomationCore.dll and COM marshaling on a background thread
    // shortly after launch so the first Alt+E never pays cold-DLL startup cost.
    const HRESULT coInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldUninitialize = SUCCEEDED(coInit);
    if (FAILED(coInit) && coInit != RPC_E_CHANGED_MODE) {
        return;
    }
    const auto uninitialize = qScopeGuard([shouldUninitialize] {
        if (shouldUninitialize) {
            CoUninitialize();
        }
    });
    ComPtr<IUIAutomation> automation;
    const HRESULT hr = CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(automation.GetAddressOf()));
    if (FAILED(hr)) {
        logUiaFailure("warmUp CoCreateInstance(CUIAutomation)", hr);
    }
}

FocusedSelection readFocusedSelection()
{
    // Called on a non-UI thread, in its own COM apartment. Release interfaces
    // before balancing CoInitializeEx, including when it returns S_FALSE.
    const auto makeResult = [](FocusedSelectionStatus status, bool canFallbackToCopy) {
        const QString err = status == FocusedSelectionStatus::EmptyTextPattern
            ? QString()
            : QStringLiteral("The focused control does not expose selected text through Windows UI Automation");
        return FocusedSelection{{}, err, canFallbackToCopy, false, status};
    };

    const HRESULT coInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldUninitialize = SUCCEEDED(coInit);
    if (FAILED(coInit) && coInit != RPC_E_CHANGED_MODE) {
        logUiaFailure("CoInitializeEx", coInit);
        return makeResult(FocusedSelectionStatus::TransientFailure, false);
    }
    const auto uninitialize = qScopeGuard([shouldUninitialize] {
        if (shouldUninitialize) {
            CoUninitialize();
        }
    });
    ComPtr<IUIAutomation> automation;
    HRESULT hr = CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(automation.GetAddressOf()));
    if (FAILED(hr) || !automation) {
        logUiaFailure("CoCreateInstance(CUIAutomation)", hr);
        return makeResult(FocusedSelectionStatus::TransientFailure, false);
    }
    ComPtr<IUIAutomationElement> focus;
    hr = automation->GetFocusedElement(focus.GetAddressOf());
    if (FAILED(hr) || !focus) {
        logUiaFailure("GetFocusedElement", hr);
        return makeResult(FocusedSelectionStatus::TransientFailure, false);
    }
    if (isPasswordOrUnknownElement(focus.Get())) {
        return makeResult(FocusedSelectionStatus::BlockedOrPassword, false);
    }

    bool sawEmptyTextPattern = false;
    bool sawTransientFailure = false;
    bool hasPattern = false;
    QString selected;
    HRESULT failedHr = S_OK;
    const char* failedStep = "GetCurrentPatternAs(TextPattern)";
    if (tryReadTextPattern(focus.Get(), &hasPattern, &selected, &failedHr, &failedStep)) {
        if (!selected.isEmpty()) {
            return {selected, {}, false, false, FocusedSelectionStatus::Selected};
        }
        // Do not bail out immediately on an empty focus TextPattern: the active
        // selection may still live on TextChildPattern's container or a parent
        // document/editor control (e.g. Electron / XAML Islands).
        sawEmptyTextPattern = true;
    } else if (hasPattern) {
        logUiaFailure(failedStep, failedHr, focus.Get());
        sawTransientFailure = true;
    }

    // Some controls place focus on a child element while exposing TextPattern
    // through TextChildPattern's container or a nearby ancestor.
    ComPtr<IUIAutomationTextChildPattern> childPattern;
    if (SUCCEEDED(focus->GetCurrentPatternAs(UIA_TextChildPatternId, IID_PPV_ARGS(childPattern.GetAddressOf()))) && childPattern) {
        ComPtr<IUIAutomationElement> container;
        if (SUCCEEDED(childPattern->get_TextContainer(container.GetAddressOf())) && container) {
            if (isPasswordOrUnknownElement(container.Get())) {
                return makeResult(FocusedSelectionStatus::BlockedOrPassword, false);
            }
            bool containerHasPattern = false;
            HRESULT containerHr = S_OK;
            const char* containerStep = "";
            if (tryReadTextPattern(container.Get(), &containerHasPattern, &selected, &containerHr, &containerStep)) {
                if (!selected.isEmpty()) {
                    return {selected, {}, false, false, FocusedSelectionStatus::Selected};
                }
                sawEmptyTextPattern = true;
            }
        }
    }

    ComPtr<IUIAutomationTreeWalker> walker;
    if (SUCCEEDED(automation->get_ControlViewWalker(walker.GetAddressOf())) && walker) {
        ComPtr<IUIAutomationElement> current = focus;
        for (int depth = 0; depth < kMaxParentDepth; ++depth) {
            CONTROLTYPEID controlType = 0;
            if (SUCCEEDED(current->get_CurrentControlType(&controlType)) && controlType == UIA_WindowControlTypeId) {
                break;
            }
            ComPtr<IUIAutomationElement> parent;
            if (FAILED(walker->GetParentElement(current.Get(), parent.GetAddressOf())) || !parent) {
                break;
            }
            if (isPasswordOrUnknownElement(parent.Get())) {
                return makeResult(FocusedSelectionStatus::BlockedOrPassword, false);
            }
            bool parentHasPattern = false;
            HRESULT parentHr = S_OK;
            const char* parentStep = "";
            if (tryReadTextPattern(parent.Get(), &parentHasPattern, &selected, &parentHr, &parentStep)) {
                if (!selected.isEmpty()) {
                    return {selected, {}, false, false, FocusedSelectionStatus::Selected};
                }
                sawEmptyTextPattern = true;
            }
            current = std::move(parent);
        }
    }

    // Terminal-only controlled descendant search: Windows Terminal (XAML Islands)
    // and conhost have tiny UIA trees (~10 nodes), and on first wake-up focus
    // sometimes lands on the outer host Window/Pane while TermControl holds
    // TextPattern as a descendant. Never scan siblings when the focused control
    // already reported an empty TextPattern (protects split panes / search box),
    // and never run descendant scans on large browser DOMs.
    HWND fgHwnd = nullptr;
    const QString fgClass = foregroundWindowClassName(&fgHwnd);
    if (!sawEmptyTextPattern && WindowsSelectionFallbackPolicy::isBlockedCopyFallbackWindowClass(fgClass)) {
        bool sawPassword = false;
        if (tryReadTerminalDescendantTextPattern(automation.Get(), focus.Get(), &sawPassword, &sawEmptyTextPattern, &selected)) {
            return {selected, {}, false, false, FocusedSelectionStatus::Selected};
        }
        if (sawPassword) {
            return makeResult(FocusedSelectionStatus::BlockedOrPassword, false);
        }
        if (fgHwnd) {
            ComPtr<IUIAutomationElement> fgRoot;
            if (SUCCEEDED(automation->ElementFromHandle(fgHwnd, fgRoot.GetAddressOf())) && fgRoot) {
                if (tryReadTerminalDescendantTextPattern(automation.Get(), fgRoot.Get(), &sawPassword, &sawEmptyTextPattern, &selected)) {
                    return {selected, {}, false, false, FocusedSelectionStatus::Selected};
                }
                if (sawPassword) {
                    return makeResult(FocusedSelectionStatus::BlockedOrPassword, false);
                }
            }
        }
    }

    if (sawEmptyTextPattern) {
        return makeResult(FocusedSelectionStatus::EmptyTextPattern, false);
    }
    if (sawTransientFailure) {
        return makeResult(FocusedSelectionStatus::TransientFailure, false);
    }
    logUiaFailure(failedStep, failedHr, focus.Get());
    return makeResult(FocusedSelectionStatus::NoTextPattern, true);
}
