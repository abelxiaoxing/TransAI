import QtQuick
import QtQuick.Controls
import TransAI
import "."

Item {
    id:root
    property alias inputText: inputArea.text
    property bool inputHasFocus: inputArea.textedit.activeFocus
    property bool resultHasFocus: result.textedit.activeFocus
    enum Phase { Ready, Recognizing, Translating, Cached, Stopped, Failed, NoSelection, Incomplete }
    property int phase: AppView.Ready
    property string lastRawError: ""
    // A fresh object is the request ID. Its source, target and owner never
    // change, even if the input or settings change while the reply streams.
    property var activeRequest: null
    // A direct QML property retains the original QImage across event turns.
    // A QImage nested in a JS object is released by QML after the handler.
    property var preview: null
    readonly property string screenshotPreviewUrl: preview ? screenshotPreview.publish(preview).toString() : ""
    // Pending streamed text for the throttled result-panel refresh. A TextEdit
    // relayout (plus scroll-to-bottom) per SSE chunk is measurably wasteful on
    // long answers, so chunks are coalesced into ~20 updates/second.
    property string pendingResultText: ""
    // Key of the request whose answer was served from the history store
    // (see reuseCachedTranslation). Non-empty ⇒ the result panel shows a
    // cached translation and no request is in flight; pressing Translate
    // again on the same request forces a real translation.
    property string cacheHitKey: ""

    readonly property bool statusBusy: phase === AppView.Recognizing || phase === AppView.Translating
    readonly property string statusText: {
        switch (phase) {
        case AppView.NoSelection: return I18n.t("Selection unavailable")
        case AppView.Recognizing: return I18n.t("Recognizing text...")
        case AppView.Translating: return I18n.t("Translating...")
        case AppView.Failed: return I18n.t("Error")
        case AppView.Incomplete: return I18n.t("Incomplete")
        case AppView.Stopped: return I18n.t("Stopped")
        case AppView.Cached: return I18n.t("From history")
        }
        return I18n.t("Ready")
    }
    signal settingClicked;
    // 显式关闭请求（✕ 按钮）；main.qml 收到后播放隐藏动画。Wayland 等平台
    // 无法感知“点击窗口外”，必须提供一个明确的鼠标关闭入口。
    signal closeRequested();

    // 主题颜色（统一来自 ThemeColors 单例）
    readonly property color accent: ThemeColors.accent
    readonly property color accentHover: ThemeColors.accentHover
    readonly property color border: ThemeColors.border
    readonly property color borderActive: ThemeColors.borderActive
    readonly property color panelColor: ThemeColors.panelColor
    readonly property color panelColorAlt: ThemeColors.panelColorAlt
    readonly property color error: ThemeColors.error
    readonly property color borderIdle: ThemeColors.borderIdle
    readonly property color accentForeground: ThemeColors.accentForeground
    readonly property color accentForegroundDisabled: ThemeColors.accentForegroundDisabled
    readonly property color infoBg: ThemeColors.infoBg
    readonly property color warningBg: ThemeColors.warningBg
    readonly property color infoText: ThemeColors.infoText
    readonly property color mutedForeground: ThemeColors.mutedForeground
    readonly property color warningText: ThemeColors.warningText
    readonly property int fontSizeSmall: 12
    readonly property int fontSizeNormal: 16
    readonly property int fontSizeLarge: 18
    readonly property real radius: 8
    signal cancelPendingSelection()

    Shortcut {
        sequences: ["Ctrl+Return", "Meta+Return", "Ctrl+Enter", "Meta+Enter"]
        enabled: root.visible && (root.preview !== null || inputArea.text.length > 0)
        onActivated: root.startTrans()
    }

    function startTrans() {
        if (preview) {
            const target = effectiveScreenshotTargetLang()
            const route = setting.resolveScreenshotRoute(ocrEngine.available)
            if (route === "ocr") {
                startOcrForImage(preview, target)
            } else {
                translateVision(route === "vision-or-ocr", target)
            }
        } else {
            translateText(inputArea.text)
        }
    }

    function translateSelection(text) {
        inputArea.text = text
        translateText(text)
    }

    function translateText(text) {
        if (!text.length) return
        const target = effectiveTargetLang(text)
        const allowCache = cacheHitKey !== translationCacheKey(text, target)
        preview = null
        submitText("text", text, target, allowCache)
    }

    function submitText(kind, text, language, allowCache) {
        const request = beginSession(kind, text, language, translationService)
        if (allowCache && reuseCachedTranslation(request)) return
        translationService.translate(request.source, request.language, setting.provider,
                                     setting.apiServer, setting.apiKey, setting.model)
    }

    // One identical request = same source text and target language (whitespace
    // around the source is ignored). The history entry is never rewritten by a
    // cache hit, so the newest saved answer to that sentence stays served.
    function translationCacheKey(sourceText, targetLanguage) {
        return targetLanguage + "\n" + sourceText.trim()
    }

    // Serves an identical earlier translation from the history store instead of
    // hitting the provider again. Returns true when the result panel was
    // filled. The cache *is* the history list (nothing extra is stored).
    function reuseCachedTranslation(request) {
        const cached = translationHistory.findCachedResult(request.source, request.language)
        if (cached === "") return false
        activeRequest = null
        result.text = cached
        cacheHitKey = translationCacheKey(request.source, request.language)
        phase = AppView.Cached
        return true
    }

    function startOcrForImage(image, targetLanguage) {
        preview = null
        beginSession("ocr", "", targetLanguage, null)
        if (!ocrEngine.available) {
            showScreenshotError(ocrEngine.unavailableReason || "OCR is not available on this platform")
            return
        }
        ocrWatchdogTimer.restart()
        ocrEngine.recognize(image)
    }

    // Screenshot translation entry point. The image comes from
    // ScreenshotCaptureService; routing is resolved by
    // setting.resolveScreenshotRoute(), probing vision first in auto mode and
    // falling back to local OCR when the endpoint rejects image input.
    function startScreenshotTranslation(image) {
        const target = effectiveScreenshotTargetLang()
        const route = setting.resolveScreenshotRoute(ocrEngine.available)
        if (route === "ocr") {
            startOcrForImage(image, target)
        } else {
            preview = image
            translateVision(route === "vision-or-ocr", target)
        }
    }

    function translateVision(allowOcrFallback, targetLanguage) {
        const target = targetLanguage || effectiveScreenshotTargetLang()
        const provider = setting.provider
        const apiServer = setting.apiServer
        const model = setting.effectiveScreenshotVisionModel()
        const request = beginSession("vision", "", target, visionService, {
            provider: provider,
            apiServer: apiServer,
            model: model,
            allowOcrFallback: !!allowOcrFallback
        })
        visionService.translateImage(preview, request.language, provider,
                                     apiServer, setting.apiKey, model,
                                     setting.screenshotMaxImageWidth, setting.screenshotJpegQuality)
    }

    // Capture failed before any request could be sent (portal unavailable,
    // platform unsupported, ...). Distinct from a translation failure.
    function showScreenshotError(message) {
        preview = null
        showError(message, AppView.Failed)
    }

    function showSelectionError(message) {
        preview = null
        showError(message, AppView.NoSelection)
    }

    // True when the text contains CJK ideographs / Japanese kana / Korean
    // hangul — the heuristic behind the "Auto" target-language direction.
    function containsCjk(text) {
        return /[\u3400-\u9fff\uf900-\ufaff\u3040-\u30ff\uac00-\ud7af]/.test(text)
    }

    // Resolves the effective target language for text translation. With the
    // "Auto" selector entry (index 0), the direction follows the source
    // script: CJK input → English, everything else → 简体中文.
    function effectiveTargetLang(sourceText) {
        if (langSelector.currentIndex !== 0) {
            return langSelector.currentText
        }
        return containsCjk(sourceText) ? "English" : "简体中文"
    }

    // Auto direction for screenshots: the source text is not known up front,
    // so follow the UI language (Chinese UI → 简体中文, otherwise English).
    function effectiveScreenshotTargetLang() {
        if (langSelector.currentIndex !== 0) {
            return langSelector.currentText
        }
        return I18n.isChinese ? "简体中文" : "English"
    }

    // Localizes the fixed, app-generated error strings while leaving dynamic
    // server payloads untouched. Composite "<guidance>\n\n<raw api error>"
    // messages (e.g. the vision-unsupported hint) translate only the head
    // when it has a table entry; the raw tail is kept for troubleshooting.
    function localizeError(message) {
        const sep = message.indexOf("\n\n")
        if (sep > 0) {
            const head = message.substring(0, sep)
            const translatedHead = I18n.t(head)
            if (translatedHead !== head) {
                return translatedHead + message.substring(sep)
            }
        }
        return I18n.t(message)
    }

    // Invalidate the owner *before* aborting: abort() delivers Stopped
    // synchronously. The clients also disconnect and discard old replies.
    function cancelSession() {
        activeRequest = null
        cancelPendingSelection()
        resultFlushTimer.stop()
        ocrWatchdogTimer.stop()
        translationService.abort()
        visionService.abort()
        ocrEngine.cancel()
    }

    function beginSession(kind, source, language, service, extra) {
        cancelSession()
        lastRawError = ""
        cacheHitKey = ""
        pendingResultText = ""
        result.text = ""
        const meta = extra || {}
        const request = Object.freeze({
            kind: kind,
            source: source,
            language: language,
            service: service,
            provider: meta.provider || "",
            apiServer: meta.apiServer || "",
            model: meta.model || "",
            allowOcrFallback: !!meta.allowOcrFallback
        })
        activeRequest = request
        phase = service ? AppView.Translating : AppView.Recognizing
        return request
    }

    function updateResultText(data) {
        pendingResultText = data
        if (!resultFlushTimer.running) resultFlushTimer.start()
    }

    function flushResultText() {
        resultFlushTimer.stop()
        if (result.text !== pendingResultText) {
            result.text = pendingResultText
        }
    }

    function showError(message, errorPhase) {
        cancelSession()
        cacheHitKey = ""
        lastRawError = message
        phase = errorPhase
        result.text = localizeError(message)
    }

    function finishSession(request, text) {
        if (request !== activeRequest) return
        resultFlushTimer.stop()
        activeRequest = null
        result.text = text
        phase = AppView.Ready
        translationHistory.addEntry(request.kind === "text" ? "text" : "screenshot",
                                    request.source, text, request.language)
    }

    // Restores a history entry into the panels.
    function restoreHistoryEntry(entry) {
        cancelSession()
        inputArea.text = entry.source || ""
        preview = null
        result.text = entry.result
        lastRawError = ""
        cacheHitKey = ""
        phase = AppView.Ready
        historyPopup.close()
    }

    // Throttled result-panel refresh (see pendingResultText).
    Timer {
        id: resultFlushTimer
        interval: 50
        repeat: false
        onTriggered: {
            if (root.pendingResultText !== result.text) {
                result.text = root.pendingResultText
            }
        }
    }

    // A late OCR completion is dropped by the backend on cancel.
    Timer {
        id: ocrWatchdogTimer
        interval: 20000
        repeat: false
        onTriggered: {
            if (root.phase !== AppView.Recognizing) return
            root.showScreenshotError("OCR timed out: no text was recognized")
        }
    }

    AppBackground {
        // Defaults match the previous hand-rolled layout.
    }

    Item{
        z:2
        id:header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right:parent.right
        anchors.margins: 15
        opacity: 1
        height:26

        Text {
            id: titleText
            text: I18n.t("Quick Translate")
            color: root.accent
            anchors.left: parent.left
            // 让位给窗口级置顶按钮（main.qml 的左上角 chrome）
            anchors.leftMargin: 32
            anchors.verticalCenter: parent.verticalCenter
            font.pixelSize: root.fontSizeLarge + 2
            font.weight: Font.DemiBold
            opacity: 0.85
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: -10
            height: 1
            color: Qt.alpha(root.infoText, 0.12)
        }


        IconButton{
            id:settingBtn
            z:1
            width: 26
            height:26
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 58
            normalUrl:"qrc:///res/setting1.png"
            hoveredUrl:"qrc:///res/setting1.png"
            pressedUrl:"qrc:///res/setting2.png"
            accessibleName: I18n.t("Settings")
            onClicked: {
                settingClicked();
            }
        }

        Text {
            id: closeButton
            z: 1
            width: 26
            height: 26
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 16
            text: "✕"
            color: closeArea.containsMouse ? root.accentHover : root.mutedForeground
            font.pixelSize: root.fontSizeNormal
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            Accessible.role: Accessible.Button
            Accessible.name: I18n.t("Close")
            Accessible.onPressAction: root.closeRequested()
            MouseArea {
                id: closeArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.closeRequested()
            }
        }

        // History button: opens the recent-translations popup. Styled like
        // the ✕ close button (muted → accent on hover).
        Text {
            id: historyButton
            z: 1
            height: 26
            anchors.right: settingBtn.left
            anchors.bottom: parent.bottom
            anchors.rightMargin: 12
            verticalAlignment: Text.AlignVCenter
            text: I18n.t("History")
            color: historyArea.containsMouse ? root.accentHover : root.mutedForeground
            font.pixelSize: root.fontSizeSmall
            font.weight: Font.DemiBold
            Accessible.role: Accessible.Button
            Accessible.name: I18n.t("Translation history")
            Accessible.onPressAction: historyPopup.open()
            MouseArea {
                id: historyArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: historyPopup.open()
            }
        }

        Rectangle {
            id: statusPill
            anchors.top: parent.top
            // 右上角依次是 ✕ 关闭、设置和历史按钮，pill 让位到历史按钮左侧，
            // 避免与 closeButton 交叠（曾出现 ✕ 直接压在状态文字上）
            anchors.right: historyButton.left
            anchors.rightMargin: 8
            height: 18
            radius: 9
            color: root.statusBusy ? root.warningBg : root.infoBg
            border.width: 1
            border.color: root.statusBusy ? root.warningText : root.infoText
            opacity: 1
            Behavior on color {
                ColorAnimation {
                    duration: 80
                }
            }
            Behavior on border.color {
                ColorAnimation {
                    duration: 80
                }
            }
            Behavior on opacity {
                NumberAnimation {
                    duration: 80
                }
            }

            Text {
                id: statusTextItem
                anchors.centerIn: parent
                text: root.statusText
                color: root.statusBusy ? root.warningText : root.infoText
                font.pixelSize: root.fontSizeSmall
                font.weight: Font.DemiBold
                Behavior on color {
                    ColorAnimation {
                        duration: 80
                    }
                }
            }

            implicitWidth: statusTextItem.implicitWidth + 16
            implicitHeight: 18
        }

    }

    // Recent translations (newest first). Selecting an entry restores its
    // source/result into the panels; the popup itself only reports the pick.
    MainHistoryPopup {
        id: historyPopup
        z: 10
        onEntryActivated: function(entry) { root.restoreHistoryEntry(entry) }
    }

    Item{
        z:2
        id:inputItem
        anchors.margins: 10
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        clip:true
        opacity: 1
        Rectangle {
            id: inputPanelBg
            radius: root.radius
            color: root.panelColor
            border.width : 1
            border.color: root.inputHasFocus ? root.borderActive : root.borderIdle
            Behavior on border.color {
                ColorAnimation {
                    duration: 80
                    easing.type: Easing.OutQuad
                }
            }
            anchors.fill: parent
        }
        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: "transparent"
            border.width: 1
            border.color: root.accent
            opacity: root.inputHasFocus ? 0.35 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: 80
                }
            }
        }
        GTextEdit{
            id:inputArea
            anchors.fill: parent
            autoScroll:false
            textedit.focus : true
            // Hidden, not cleared, while the screenshot is shown: the draft the
            // user typed before the screenshot stays intact and comes back when
            // the preview is dismissed.
            visible: root.screenshotPreviewUrl === ""
        }
        // The source of a vision translation, shown where the text would be.
        Image {
            id: screenshotPreviewImage
            visible: root.screenshotPreviewUrl !== ""
            z: 1
            anchors.fill: parent
            anchors.margins: 6
            source: root.screenshotPreviewUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            cache: false
            Accessible.role: Accessible.Graphic
            Accessible.name: I18n.t("Screenshot image")
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    // Back to text editing (the screenshot stays in the result
                    // panel below as the translated content).
                    root.preview = null
                }
            }
        }
        // Names the image shown above; explains why there is no text in the
        // input panel ("one click on it brings the draft back").
        Rectangle {
            id: imageOnlyBadge
            visible: root.preview !== null
            z: 1
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.margins: 8
            height: imageOnlyBadgeLabel.implicitHeight + 6
            width: imageOnlyBadgeLabel.implicitWidth + 16
            radius: height / 2
            color: Qt.alpha(root.accent, 0.16)
            border.width: 1
            border.color: Qt.alpha(root.accent, 0.35)
            Text {
                id: imageOnlyBadgeLabel
                anchors.centerIn: parent
                text: I18n.t("Screenshot image")
                color: root.accent
                font.pixelSize: root.fontSizeSmall
                Accessible.role: Accessible.StaticText
                Accessible.name: imageOnlyBadgeLabel.text
            }
        }
        // Height follows the window so the layout stays usable after resizing;
        // the Behavior keeps the (formerly animated) intro transition subtle.
        Behavior on height {
            NumberAnimation {
                duration: 80
            }
        }
        height: root.height / 3
    }

    // 置顶按钮已上移到 main.qml 的窗口级 chrome（翻译页与设置页共用，恒定
    // 停在窗口左上角），这里不再维护页面内的副本。
    Text{
        id:indictor
        text: I18n.t("Translated")
        anchors.left: inputItem.left
        anchors.top:inputItem.bottom
        opacity: 1
        font.bold: true
        color:root.accent
        anchors.topMargin: 28
        font.pixelSize: root.fontSizeNormal
        font.weight: Font.DemiBold
        z:2
    }

    // Copies the whole result text without requiring a selection. Shows a
    // brief "Copied ✓" confirmation (same feedback pattern as "Saved ✓").
    Text {
        id: copyButton
        z: 2
        visible: result.text.length > 0
        anchors.right: inputItem.right
        anchors.rightMargin: 10
        anchors.verticalCenter: indictor.verticalCenter
        text: copyFeedbackTimer.running ? I18n.t("Copied ✓") : I18n.t("Copy")
        color: copyFeedbackTimer.running ? root.accent
                                         : (copyArea.containsMouse ? root.accentHover : root.mutedForeground)
        font.pixelSize: root.fontSizeSmall
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Button
        Accessible.name: I18n.t("Copy result")
        Accessible.onPressAction: {
            clipboard.setText(result.text)
            copyFeedbackTimer.restart()
        }
        MouseArea {
            id: copyArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                clipboard.setText(result.text)
                copyFeedbackTimer.restart()
            }
        }
        Timer {
            id: copyFeedbackTimer
            interval: 1500
        }
    }

    Text {
        id: incompleteNotice
        anchors.top: indictor.bottom
        anchors.left: inputItem.left
        anchors.right: inputItem.right
        anchors.topMargin: 6
        visible: root.phase === AppView.Incomplete
        text: visible ? root.localizeError(root.lastRawError) : ""
        color: root.warningText
        wrapMode: Text.Wrap
        font.pixelSize: root.fontSizeSmall
    }

    Item{
        id:resultPanel
        z:2
        anchors.left: inputItem.left
        anchors.right: inputItem.right
        anchors.top: incompleteNotice.visible ? incompleteNotice.bottom : indictor.bottom
        anchors.topMargin: 8
        anchors.bottom: langSelector.top
        anchors.bottomMargin: 10
        opacity: 1
        clip:true
        Rectangle {
            id: resultPanelBg
            anchors.fill: parent
            radius: root.radius
            color: root.panelColorAlt
            border.width: 1
            border.color: root.resultHasFocus ? root.borderActive : root.border
            Behavior on border.color {
                ColorAnimation {
                    duration: 80
                    easing.type: Easing.OutQuad
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: "transparent"
            border.width: 1
            border.color: root.accent
            opacity: root.resultHasFocus ? 0.35 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: 80
                }
            }
        }
        GTextEdit{
            id:result
            anchors.fill: parent
            anchors.margins: 1
            autoScroll:true
            readOnly:true
        }
    }

    Button{
        id:transBtn
        z:2
        anchors.bottom: parent.bottom
        anchors.right:parent.right
        anchors.margins:10
        opacity: 1
        text: Qt.platform.os === "macos" ? I18n.t("Translate ⌘Enter") : I18n.t("Translate (Ctrl+Enter)")
        font.capitalization: Font.MixedCase
        enabled: root.preview !== null || inputArea.text.length > 0
        visible: !root.statusBusy
        onClicked: {
            root.startTrans()
        }
        height:50
        background: Rectangle {
            color: transBtn.enabled
                ? (transBtn.pressed ? Qt.darker(root.accent, 1.35) : (transBtn.hovered ? root.accentHover : root.accent))
                : Qt.alpha(root.accent, 0.35)
            radius: root.radius
            border.width: 1
            border.color: root.borderActive
            Behavior on color {
                ColorAnimation {
                    duration: 80
                    easing.type: Easing.OutQuad
                }
            }
        }
        contentItem: Text {
            text: transBtn.text
            color: transBtn.enabled ? root.accentForeground : root.accentForegroundDisabled
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: root.fontSizeNormal
            font.weight: Font.Medium
        }
    }
    BusyIndicator {
        anchors.verticalCenter: stopBtn.verticalCenter
        anchors.right:stopBtn.left
        anchors.rightMargin: 10
        running: root.statusBusy
        visible:root.statusBusy
        width:transBtn.height - 10
        height:width
    }
    Button{
        id:stopBtn
        visible: root.statusBusy
        z:2
        anchors.bottom: parent.bottom
        anchors.right:parent.right
        anchors.margins:10
        text:I18n.t("Stop")
        onClicked: {
            root.flushResultText()
            root.cancelSession()
            root.phase = AppView.Stopped
        }
        height:50
        background: Rectangle {
            id: stopBtnBg
            color: root.error
            radius: root.radius
            border.width: 1
            border.color: Qt.darker(root.error, 1.2)
            Behavior on color {
                ColorAnimation {
                    duration: 80
                    easing.type: Easing.OutQuad
                }
            }
            Behavior on border.color {
                ColorAnimation {
                    duration: 80
                    easing.type: Easing.OutQuad
                }
            }
        }
        contentItem: Text {
            text: stopBtn.text
            color: "white"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: root.fontSizeNormal
        }
    }

    ThemedComboBox {
        id: langSelector
        z: 2
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.margins: 10
        // The first entry is the localized "Auto" (direction follows the
        // source script / UI language); the rest are native language names,
        // deliberately not localized.
        model: [I18n.t("Auto"), "简体中文", "繁体中文", "English", "Japanese", "German", "Korean", "Español", "français"]
        // Restore the persisted target language. "Auto" is stored as the
        // never-localized sentinel "__auto__" so a UI-language switch keeps
        // the selection; an empty/unknown stored value falls back to it.
        Component.onCompleted: {
            if (setting.targetLanguage === "__auto__") {
                currentIndex = 0
                return
            }
            const idx = model.indexOf(setting.targetLanguage)
            if (idx > 0) {
                currentIndex = idx
            }
        }
        // onActivated only fires for user picks, so restoring above does not
        // trigger a redundant config write.
        onActivated: {
            setting.targetLanguage = currentIndex === 0 ? "__auto__" : currentText
            setting.updateConfig()
        }
    }

    TranslationService { id: translationService }
    VisionTranslationService { id: visionService }

    // Only the current request's service is connected to the view. In
    // particular a cache hit, a restored entry, and an error have no producer.
    Connections {
        id: stream
        readonly property var request: root.activeRequest
        target: request ? request.service : null
        function onResponseDataChanged() { root.updateResultText(target.responseData) }
        function onTranslationFinished(text) {
            if (request && request.kind === "vision") {
                setting.recordVisionCapability(request.provider, request.apiServer, request.model, true)
            }
            root.finishSession(request, text)
        }
        function onTranslationFailed(error) {
            // The service is already delivering its terminal signal. Detach,
            // but do not re-enter it via abort() from its finished handler.
            if (request !== root.activeRequest) return
            if (request.kind === "vision" && visionService.lastFailureVisionUnsupported) {
                setting.recordVisionCapability(request.provider, request.apiServer, request.model, false)
                if (request.allowOcrFallback && ocrEngine.available && root.preview !== null) {
                    const fallbackImage = root.preview
                    root.startOcrForImage(fallbackImage, request.language)
                    return
                }
            }
            resultFlushTimer.stop()
            root.activeRequest = null
            root.lastRawError = error
            result.text = root.localizeError(error)
            root.phase = AppView.Failed
        }
        function onTranslationIncomplete(partial, reason) {
            if (request !== root.activeRequest) return
            if (request.kind === "vision" && partial.length > 0) {
                setting.recordVisionCapability(request.provider, request.apiServer, request.model, true)
            }
            resultFlushTimer.stop()
            root.activeRequest = null
            result.text = partial
            root.lastRawError = reason
            root.phase = AppView.Incomplete
        }
    }

    Connections {
        target: ocrEngine
        function onRecognized(text) {
            if (root.phase !== AppView.Recognizing || !root.activeRequest) return
            const trimmed = text.trim()
            if (trimmed.length === 0) {
                root.showScreenshotError("No text recognized in the screenshot")
                return
            }
            inputArea.text = trimmed
            root.submitText("ocr", trimmed, root.activeRequest.language, true)
        }
        function onRecognitionFailed(message) {
            if (root.phase === AppView.Recognizing) root.showScreenshotError(message)
        }
    }

    // Errors are displayed through imperative assignments (bindings would be
    // broken by streaming writes), so a live UI-language switch re-renders
    // the currently shown error explicitly.
    Connections {
        target: I18n
        function onLanguageChanged() {
            if (root.phase === AppView.Failed || root.phase === AppView.NoSelection) {
                result.text = root.localizeError(root.lastRawError)
            }
        }
    }
}
