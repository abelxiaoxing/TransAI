#include "input/FocusedSelection.h"

#include <QDebug>
#include <QScopeGuard>
#include <windows.h>
#include <uiautomation.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int kMaxParentDepth = 4;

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
        // Fail closed: never read or send synthetic Ctrl+C when password state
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
    ComPtr<IUIAutomationTextPattern> pattern;
    const HRESULT hr = element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(pattern.GetAddressOf()));
    if (FAILED(hr) || !pattern) {
        *hasPattern = false;
        *failedHr = hr;
        *failedStep = "GetCurrentPatternAs(TextPattern)";
        return false;
    }
    *hasPattern = true;
    return extractSelectedText(pattern.Get(), selectedOut, failedHr, failedStep);
}

} // namespace

FocusedSelection readFocusedSelection()
{
    // Called on a non-UI thread, in its own COM apartment. Release interfaces
    // before balancing CoInitializeEx, including when it returns S_FALSE.
    const auto unavailable = [](bool canFallbackToCopy) {
        return FocusedSelection{{}, QStringLiteral("The focused control does not expose selected text through Windows UI Automation"), canFallbackToCopy};
    };
    const HRESULT coInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldUninitialize = SUCCEEDED(coInit);
    if (FAILED(coInit) && coInit != RPC_E_CHANGED_MODE) {
        logUiaFailure("CoInitializeEx", coInit);
        return unavailable(false);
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
        return unavailable(false);
    }
    ComPtr<IUIAutomationElement> focus;
    hr = automation->GetFocusedElement(focus.GetAddressOf());
    if (FAILED(hr) || !focus) {
        logUiaFailure("GetFocusedElement", hr);
        return unavailable(false);
    }
    if (isPasswordOrUnknownElement(focus.Get())) {
        return unavailable(false);
    }

    bool hasPattern = false;
    QString selected;
    HRESULT failedHr = S_OK;
    const char* failedStep = "GetCurrentPatternAs(TextPattern)";
    if (tryReadTextPattern(focus.Get(), &hasPattern, &selected, &failedHr, &failedStep)) {
        return {selected, {}, false};
    }
    if (hasPattern) {
        logUiaFailure(failedStep, failedHr, focus.Get());
        return unavailable(true);
    }

    // Some controls place focus on a child element while exposing TextPattern
    // through TextChildPattern's container or a nearby ancestor.
    ComPtr<IUIAutomationTextChildPattern> childPattern;
    if (SUCCEEDED(focus->GetCurrentPatternAs(UIA_TextChildPatternId, IID_PPV_ARGS(childPattern.GetAddressOf()))) && childPattern) {
        ComPtr<IUIAutomationElement> container;
        if (SUCCEEDED(childPattern->get_TextContainer(container.GetAddressOf())) && container) {
            if (isPasswordOrUnknownElement(container.Get())) {
                return unavailable(false);
            }
            bool containerHasPattern = false;
            HRESULT containerHr = S_OK;
            const char* containerStep = "";
            if (tryReadTextPattern(container.Get(), &containerHasPattern, &selected, &containerHr, &containerStep)
                && !selected.isEmpty()) {
                return {selected, {}, false};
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
                return unavailable(false);
            }
            bool parentHasPattern = false;
            HRESULT parentHr = S_OK;
            const char* parentStep = "";
            if (tryReadTextPattern(parent.Get(), &parentHasPattern, &selected, &parentHr, &parentStep)
                && !selected.isEmpty()) {
                return {selected, {}, false};
            }
            current = std::move(parent);
        }
    }

    logUiaFailure(failedStep, failedHr, focus.Get());
    return unavailable(true);
}
