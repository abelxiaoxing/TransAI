import QtQuick
import QtQuick.Controls
import TransAI
import "."

Item {
    id: root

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
    // Pending streamed text for the throttled result-panel refresh.
    property string pendingResultText: ""
    // Key of the request whose answer was served from the history store.
    property string cacheHitKey: ""
    // Manual collapse toggle for multi-line source passages (>2 lines).
    property bool inputCollapsed: false

    readonly property bool statusBusy: phase === AppView.Recognizing || phase === AppView.Translating
    readonly property bool isErrorPhase: phase === AppView.Failed || phase === AppView.NoSelection
    readonly property bool canCollapseInput: preview === null && inputArea.lineCount > 2
    readonly property bool showStatusFoot: phase !== AppView.Ready && !isErrorPhase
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
    readonly property color statusDotColor: {
        switch (phase) {
        case AppView.Recognizing:
        case AppView.Translating: return ThemeColors.accent
        case AppView.Cached: return ThemeColors.success
        case AppView.Incomplete: return ThemeColors.warningText
        case AppView.Stopped: return ThemeColors.mutedForeground
        case AppView.Failed:
        case AppView.NoSelection: return ThemeColors.error
        }
        return ThemeColors.subtleForeground
    }

    signal settingClicked()
    signal cancelPendingSelection()
    signal dragStarted(real globalX, real globalY)
    signal dragMoved(real globalX, real globalY)
    signal dragEnded()
    signal dragCanceled()

    property real cornerRadius: 0

    // Window-chrome reservation for the shared pin (top-left) and close (top-right)
    // buttons hosted by main.qml.
    readonly property int topBarHeight: 38
    readonly property int chromeInset: 40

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
        inputCollapsed = false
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

    function translationCacheKey(sourceText, targetLanguage) {
        return targetLanguage + "\n" + sourceText.trim()
    }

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

    function startScreenshotTranslation(image) {
        inputCollapsed = false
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

    function showScreenshotError(message) {
        preview = null
        showError(message, AppView.Failed)
    }

    function showSelectionError(message) {
        preview = null
        showError(message, AppView.NoSelection)
    }

    function containsCjk(text) {
        return /[\u3400-\u9fff\uf900-\ufaff\u3040-\u30ff\uac00-\ud7af]/.test(text)
    }

    function effectiveTargetLang(sourceText) {
        if (langSelector.currentIndex !== 0) {
            return langSelector.currentText
        }
        return containsCjk(sourceText) ? "English" : "简体中文"
    }

    function effectiveScreenshotTargetLang() {
        if (langSelector.currentIndex !== 0) {
            return langSelector.currentText
        }
        return I18n.isChinese ? "简体中文" : "English"
    }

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

    function restoreHistoryEntry(entry) {
        cancelSession()
        inputCollapsed = false
        inputArea.text = entry.source || ""
        preview = null
        result.text = entry.result
        lastRawError = ""
        cacheHitKey = ""
        phase = AppView.Ready
        historyPopup.close()
    }

    onCanCollapseInputChanged: {
        if (!canCollapseInput) {
            inputCollapsed = false
        }
    }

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
        cornerRadius: root.cornerRadius
    }

    // -----------------------------------------------------------------------
    // Unified 38px frameless top bar (Surface 1)
    // Left: [pin slot] | [target language]   Right: [history] [settings] [close slot]
    // -----------------------------------------------------------------------
    Rectangle {
        id: header
        z: 4
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.topBarHeight
        topLeftRadius: root.cornerRadius
        topRightRadius: root.cornerRadius
        color: ThemeColors.panelColor

        // Blank area of the top bar initiates window dragging (native or fallback).
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onPressed: function(mouse) {
                const g = mapToGlobal(mouse.x, mouse.y)
                root.dragStarted(g.x, g.y)
            }
            onPositionChanged: function(mouse) {
                if (!pressed) return
                const g = mapToGlobal(mouse.x, mouse.y)
                root.dragMoved(g.x, g.y)
            }
            onReleased: root.dragEnded()
            onCanceled: root.dragCanceled()
        }

        // Subtle divider separating window-level pin button from language picker.
        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: root.chromeInset
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 14
            color: ThemeColors.border
        }

        ThemedComboBox {
            id: langSelector
            compact: true
            anchors.left: parent.left
            anchors.leftMargin: root.chromeInset + 8
            anchors.verticalCenter: parent.verticalCenter
            model: [I18n.t("Auto"), "简体中文", "繁体中文", "English", "Japanese", "German", "Korean", "Español", "français"]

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

            onActivated: {
                setting.targetLanguage = currentIndex === 0 ? "__auto__" : currentText
                setting.updateConfig()
            }
        }

        Row {
            id: headerActions
            anchors.right: parent.right
            anchors.rightMargin: root.chromeInset
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            ToolIconButton {
                id: historyButton
                iconName: "history"
                text: I18n.t("History")
                tooltipText: I18n.t("Translation history")
                active: historyPopup.opened
                onClicked: {
                    if (historyPopup.opened) {
                        historyPopup.close()
                    } else if (Date.now() - historyPopup.closedAt > 250) {
                        historyPopup.open()
                    }
                }
            }

            ToolIconButton {
                id: settingBtn
                iconName: "settings"
                text: I18n.t("Settings")
                tooltipText: I18n.t("Settings")
                onClicked: root.settingClicked()
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: ThemeColors.border
        }
    }

    MainHistoryPopup {
        id: historyPopup
        z: 10
        onEntryActivated: function(entry) { root.restoreHistoryEntry(entry) }
    }

    // -----------------------------------------------------------------------
    // Adaptive source input strip (Surface 1)
    // Shrinks to ~42px for single words/phrases and caps at ~28% height for
    // passages so the translation owns the viewport.
    // -----------------------------------------------------------------------
    Rectangle {
        id: inputItem
        z: 2
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        clip: true
        color: ThemeColors.panelColor

        readonly property real expandedTextHeight: Math.max(
            42,
            Math.min(Math.ceil(inputArea.contentImplicitHeight) + 2,
                     Math.min(116, Math.max(56, Math.round(root.height * 0.28))))
        )
        readonly property real imagePreviewHeight: Math.min(88, Math.max(64, Math.round(root.height * 0.22)))

        height: root.preview !== null
            ? imagePreviewHeight
            : (root.inputCollapsed ? 38 : expandedTextHeight)

        Behavior on height {
            NumberAnimation {
                duration: 120
                easing.type: Easing.OutCubic
            }
        }

        // Subtle left accent bar while actively editing source text.
        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 2
            color: ThemeColors.accent
            opacity: root.inputHasFocus && root.preview === null ? 0.75 : 0
            Behavior on opacity { NumberAnimation { duration: 120 } }
        }

        GTextEdit {
            id: inputArea
            anchors.fill: parent
            autoScroll: false
            textedit.focus: true
            fontPixelSize: 13
            horizontalPadding: 16
            verticalPadding: 11
            rightExtraPadding: root.canCollapseInput ? 56 : 30
            textColor: root.inputHasFocus ? ThemeColors.secondaryForeground : ThemeColors.mutedForeground
            placeholderText: I18n.t("Type or paste text to translate...")
            visible: root.screenshotPreviewUrl === "" && !root.inputCollapsed
        }

        // Collapsed single-line preview for long source passages.
        Item {
            id: collapsedSourceRow
            anchors.fill: parent
            visible: root.screenshotPreviewUrl === "" && root.inputCollapsed

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 16
                anchors.rightMargin: 72
                anchors.verticalCenter: parent.verticalCenter
                text: inputArea.text.replace(/\s+/g, " ").trim()
                color: ThemeColors.mutedForeground
                font.pixelSize: 13
                elide: Text.ElideRight
                maximumLineCount: 1
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    root.inputCollapsed = false
                    inputArea.textedit.forceActiveFocus()
                }
            }
        }

        // Vision-session screenshot preview (center stays unobstructed).
        Image {
            id: screenshotPreviewImage
            visible: root.screenshotPreviewUrl !== ""
            z: 1
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 48
            anchors.topMargin: 8
            anchors.bottomMargin: 8
            source: root.screenshotPreviewUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            cache: false
            Accessible.role: Accessible.Graphic
            Accessible.name: I18n.t("Screenshot image")

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.preview = null
            }
        }

        Rectangle {
            id: imageOnlyBadge
            visible: root.preview !== null
            z: 2
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.leftMargin: 14
            anchors.bottomMargin: 6
            height: 20
            width: imageBadgeRow.implicitWidth + 12
            radius: 10
            color: Qt.alpha(ThemeColors.surfaceElevated, 0.90)
            border.width: 1
            border.color: ThemeColors.borderStrong

            Row {
                id: imageBadgeRow
                anchors.centerIn: parent
                spacing: 4

                VectorIcon {
                    width: 11
                    height: 11
                    anchors.verticalCenter: parent.verticalCenter
                    name: "image"
                    color: ThemeColors.accent
                }

                Text {
                    id: imageOnlyBadgeLabel
                    anchors.verticalCenter: parent.verticalCenter
                    text: I18n.t("Screenshot image")
                    color: ThemeColors.secondaryForeground
                    font.pixelSize: 11
                    Accessible.role: Accessible.StaticText
                    Accessible.name: imageOnlyBadgeLabel.text
                }
            }
        }

        // Compact inline actions pinned to the right edge of the source strip.
        Row {
            z: 3
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.top: parent.top
            anchors.topMargin: root.preview !== null || inputItem.height <= 48
                ? Math.round((parent.height - height) / 2)
                : 8
            spacing: 2

            ToolIconButton {
                id: collapseBtn
                visible: root.canCollapseInput
                width: 26
                height: 26
                iconSize: 13
                iconName: root.inputCollapsed ? "chevron-down" : "chevron-up"
                tooltipText: root.inputCollapsed ? I18n.t("Expand source") : I18n.t("Collapse source")
                onClicked: root.inputCollapsed = !root.inputCollapsed
            }

            ToolIconButton {
                id: transBtn
                visible: !root.statusBusy
                enabled: root.preview !== null || inputArea.text.length > 0
                width: 26
                height: 26
                iconSize: 14
                iconName: "send"
                iconColor: enabled ? ThemeColors.accent : ThemeColors.subtleForeground
                hoverColor: ThemeColors.accentHover
                hoverBg: ThemeColors.accentSoft
                text: Qt.platform.os === "macos" ? I18n.t("Translate ⌘Enter") : I18n.t("Translate (Ctrl+Enter)")
                tooltipText: text
                onClicked: root.startTrans()
            }

            ToolIconButton {
                id: stopBtn
                visible: root.statusBusy
                width: 26
                height: 26
                iconSize: 13
                iconName: "stop"
                iconColor: ThemeColors.error
                hoverColor: ThemeColors.error
                dangerHover: true
                activeBg: ThemeColors.errorBg
                text: I18n.t("Stop")
                tooltipText: I18n.t("Stop")
                onClicked: {
                    root.flushResultText()
                    root.cancelSession()
                    root.phase = AppView.Stopped
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // Hairline separator + animated streaming progress shimmer
    // -----------------------------------------------------------------------
    Item {
        id: divider
        z: 3
        anchors.top: inputItem.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1

        Rectangle {
            anchors.fill: parent
            color: root.inputHasFocus && root.preview === null
                ? Qt.alpha(ThemeColors.accent, 0.35)
                : ThemeColors.border
            Behavior on color { ColorAnimation { duration: 120 } }
        }

        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: 2
            clip: true
            visible: root.statusBusy

            Rectangle {
                id: shimmerBar
                width: Math.max(72, parent.width * 0.36)
                height: parent.height
                radius: 1
                x: -width

                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.5; color: ThemeColors.accent }
                    GradientStop { position: 1.0; color: "transparent" }
                }

                SequentialAnimation on x {
                    running: root.statusBusy
                    loops: Animation.Infinite
                    NumberAnimation {
                        from: -shimmerBar.width
                        to: divider.width
                        duration: 1150
                        easing.type: Easing.InOutQuad
                    }
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // Result stage (Surface 0 — owns 75%+ of the window)
    // Frameless reading surface with generous typography & zero clutter.
    // -----------------------------------------------------------------------
    Item {
        id: resultPanel
        z: 2
        anchors.top: divider.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footerBar.top
        clip: true

        // Incomplete-response warning strip (only when truncated / filtered).
        Rectangle {
            id: incompleteBanner
            visible: root.phase === AppView.Incomplete
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 10
            height: visible ? incompleteNotice.implicitHeight + 14 : 0
            radius: 8
            color: ThemeColors.warningBg
            border.width: 1
            border.color: ThemeColors.warningBorder

            Text {
                id: incompleteNotice
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                text: incompleteBanner.visible ? root.localizeError(root.lastRawError) : ""
                color: ThemeColors.warningText
                wrapMode: Text.Wrap
                font.pixelSize: 12
                lineHeight: 1.35
            }
        }

        // Primary translation canvas.
        GTextEdit {
            id: result
            visible: !root.isErrorPhase
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: incompleteBanner.visible ? incompleteBanner.bottom : parent.top
            anchors.topMargin: incompleteBanner.visible ? 4 : 0
            anchors.bottom: parent.bottom
            autoScroll: true
            readOnly: true
            fontPixelSize: 15
            horizontalPadding: 16
            verticalPadding: 14
            textColor: ThemeColors.foreground
        }

        // Quiet empty-state cue when opened manually before any translation.
        Text {
            visible: !root.isErrorPhase && !root.statusBusy && result.text.length === 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            anchors.topMargin: 16
            text: I18n.t("Translation will appear here")
            color: ThemeColors.subtleForeground
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }

        // Single-place error / selection-unavailable notice (no duplicate status pill).
        Rectangle {
            id: errorNoticeCard
            visible: root.isErrorPhase
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 14
            height: Math.max(0, Math.min(parent.height - 28, errorColumn.implicitHeight + 28))
            radius: 10
            color: root.phase === AppView.NoSelection ? ThemeColors.panelColor : ThemeColors.errorBg
            border.width: 1
            border.color: root.phase === AppView.NoSelection ? ThemeColors.border : ThemeColors.errorBorder

            Flickable {
                anchors.fill: parent
                anchors.margins: 14
                contentWidth: width
                contentHeight: errorColumn.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: errorColumn
                    width: parent.width
                    spacing: 7

                    Row {
                        width: parent.width
                        spacing: 7

                        VectorIcon {
                            width: 15
                            height: 15
                            anchors.verticalCenter: parent.verticalCenter
                            name: "alert"
                            color: root.phase === AppView.NoSelection ? ThemeColors.mutedForeground : ThemeColors.error
                        }

                        Text {
                            width: parent.width - 22
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.phase === AppView.NoSelection
                                ? I18n.t("Selection unavailable")
                                : I18n.t("Error")
                            color: root.phase === AppView.NoSelection ? ThemeColors.foreground : ThemeColors.error
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                    }

                    TextEdit {
                        id: errorMessageText
                        width: parent.width
                        padding: 0
                        readOnly: true
                        selectByMouse: true
                        selectByKeyboard: true
                        text: root.isErrorPhase ? root.localizeError(root.lastRawError) : ""
                        color: ThemeColors.secondaryForeground
                        selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
                        selectedTextColor: ThemeColors.foreground
                        font.pixelSize: 13
                        wrapMode: TextEdit.Wrap
                    }

                    Text {
                        visible: root.phase === AppView.NoSelection
                        width: parent.width
                        text: I18n.t("You can type or paste text above to translate.")
                        color: ThemeColors.mutedForeground
                        font.pixelSize: 12
                        lineHeight: 1.4
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // Whisper-quiet 32px footer (merges seamlessly into Surface 0)
    // Left: on-demand status dot + label.  Right: quick copy action.
    // -----------------------------------------------------------------------
    Item {
        id: footerBar
        z: 2
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 32

        Row {
            id: statusIndicator
            visible: root.showStatusFoot
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Rectangle {
                id: statusDot
                width: 6
                height: 6
                radius: 3
                anchors.verticalCenter: parent.verticalCenter
                color: root.statusDotColor

                SequentialAnimation on opacity {
                    running: root.statusBusy
                    loops: Animation.Infinite
                    onRunningChanged: if (!running) statusDot.opacity = 1.0
                    NumberAnimation { to: 0.3; duration: 600; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 1.0; duration: 600; easing.type: Easing.InOutSine }
                }
            }

            Text {
                id: statusTextItem
                anchors.verticalCenter: parent.verticalCenter
                text: root.statusText
                color: root.phase === AppView.Incomplete ? ThemeColors.warningText : ThemeColors.mutedForeground
                font.pixelSize: 12
                font.weight: Font.Medium
            }
        }

        Rectangle {
            id: copyButton
            visible: result.text.length > 0 && root.phase !== AppView.NoSelection
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            height: 24
            width: copyRow.implicitWidth + 14
            radius: 6
            color: copyFeedbackTimer.running
                ? Qt.alpha(ThemeColors.success, 0.14)
                : (copyArea.containsMouse ? ThemeColors.controlHover : "transparent")
            Behavior on color { ColorAnimation { duration: 110 } }

            Accessible.role: Accessible.Button
            Accessible.name: I18n.t("Copy result")
            Accessible.onPressAction: copyArea.clicked(null)

            Row {
                id: copyRow
                anchors.centerIn: parent
                spacing: 5

                VectorIcon {
                    width: 13
                    height: 13
                    anchors.verticalCenter: parent.verticalCenter
                    name: copyFeedbackTimer.running ? "check" : "copy"
                    color: copyFeedbackTimer.running
                        ? ThemeColors.success
                        : (copyArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground)
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: copyFeedbackTimer.running ? I18n.t("Copied") : I18n.t("Copy")
                    color: copyFeedbackTimer.running
                        ? ThemeColors.success
                        : (copyArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground)
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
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
    }

    TranslationService { id: translationService }
    VisionTranslationService { id: visionService }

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
            inputCollapsed = false
            inputArea.text = trimmed
            root.submitText("ocr", trimmed, root.activeRequest.language, true)
        }
        function onRecognitionFailed(message) {
            if (root.phase === AppView.Recognizing) root.showScreenshotError(message)
        }
    }

    Connections {
        target: I18n
        function onLanguageChanged() {
            if (root.phase === AppView.Failed || root.phase === AppView.NoSelection) {
                result.text = root.localizeError(root.lastRawError)
            }
        }
    }
}
