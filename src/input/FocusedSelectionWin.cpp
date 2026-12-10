#include "input/FocusedSelection.h"

#include <QScopeGuard>
#include <windows.h>
#include <uiautomation.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

FocusedSelection readFocusedSelection()
{
    // Called on a non-UI thread, in its own COM apartment. Release interfaces
    // before balancing CoInitializeEx, including when it returns S_FALSE.
    const auto unavailable = [] {
        return FocusedSelection{{}, QStringLiteral("The focused control does not expose selected text through Windows UI Automation")};
    };
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
        return unavailable();
    }
    const auto uninitialize = qScopeGuard([] { CoUninitialize(); });
    ComPtr<IUIAutomation> automation;
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(automation.GetAddressOf())))) {
        return unavailable();
    }
    ComPtr<IUIAutomationElement> focus;
    if (FAILED(automation->GetFocusedElement(focus.GetAddressOf())) || !focus) {
        return unavailable();
    }
    BOOL password = FALSE;
    if (FAILED(focus->get_CurrentIsPassword(&password)) || password) {
        return unavailable();
    }
    ComPtr<IUIAutomationTextPattern> pattern;
    if (FAILED(focus->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(pattern.GetAddressOf()))) || !pattern) {
        return unavailable();
    }
    ComPtr<IUIAutomationTextRangeArray> ranges;
    if (FAILED(pattern->GetSelection(ranges.GetAddressOf())) || !ranges) {
        return unavailable();
    }
    int count = 0;
    if (FAILED(ranges->get_Length(&count))) {
        return unavailable();
    }
    QString selected;
    for (int i = 0; i < count; ++i) {
        ComPtr<IUIAutomationTextRange> range;
        if (FAILED(ranges->GetElement(i, range.GetAddressOf())) || !range) {
            return unavailable();
        }
        BSTR text = nullptr;
        const auto freeText = qScopeGuard([&] { SysFreeString(text); });
        if (FAILED(range->GetText(-1, &text))) {
            return unavailable();
        }
        const UINT length = SysStringLen(text);
        if (length != 0) {
            if (!selected.isEmpty()) {
                selected += u'\n';
            }
            selected += QStringView(text, length);
        }
    }
    return {selected, {}};
}
