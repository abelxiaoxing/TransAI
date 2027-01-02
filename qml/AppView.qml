import QtQuick
import QtQuick.Controls
import QtQuick.Window
import "."

Item {
    id: root

    property real cornerRadius: 0
    property bool nativeGlass: false
    property alias inputText: inputArea.text
    property bool inputCollapsed: false
    property bool temporaryTargetOverride: false
    property string submittedSource: ""
    property string permissionHint: ""
    property string lastAutoCopiedOcrText: ""
    property bool ocrClipboardSyncActive: false
    property bool ocrClipboardDirty: false
    readonly property bool inputHasFocus: inputArea.textedit.activeFocus
    readonly property bool statusBusy: session.busy
    readonly property bool extracting: session.task === TranslationSession.Extract
    readonly property bool screenshotTranslation: session.task === TranslationSession.Screenshot
    readonly property bool failed: session.phase === TranslationSession.Failed
    readonly property bool incomplete: session.phase === TranslationSession.Incomplete
    readonly property bool hasPreview: session.preview !== null
    readonly property bool hasCapturedImage: session.capturedImage !== null
    readonly property string previewImageUrl: session.capturedImage ? screenshotPreview.publish(session.capturedImage).toString() : ""
    readonly property real fontScale: Math.max(0.85, Math.min(1.45, setting.fontScale || 1.0))
    readonly property bool isOllamaActive: setting.provider === "ollama"
    readonly property bool isConfigured: isOllamaActive
        ? setting.ollamaModel.trim().length > 0
        : setting.hasPlausibleApiKey(setting.openaiApiKey)
    readonly property string activeModelLabel: {
        const m = isOllamaActive ? setting.ollamaModel.trim() : setting.openaiModel.trim()
        return m.length > 0 ? m : (isOllamaActive ? I18n.t("Ollama (Local)") : setting.defaultOpenAiModel)
    }
    property bool previewPinned: false
    readonly property bool previewWindowOpen: screenshotPreviewWindow.visible
    readonly property bool previewWindowHovered: screenshotPreviewWindow.hovered
    readonly property bool previewWindowActive: screenshotPreviewWindow.active
    readonly property bool historyOpen: historyPopup.opened
    readonly property string errorFocusTarget: {
        if (!failed) return ""
        const e = session.rawError.toLowerCase()
        if (e.indexOf("vision-capable model") !== -1) return "screenshot"
        if (e.indexOf("select a model") !== -1) return "model"
        if (e.indexOf("apikey") !== -1 || e.indexOf("api key") !== -1
            || e.indexOf("401") !== -1 || e.indexOf("403") !== -1
            || e.indexOf("unauthorized") !== -1 || e.indexOf("request rejected") !== -1) {
            return "apiKey"
        }
        return ""
    }
    readonly property bool isConfigError: errorFocusTarget.length > 0
    readonly property bool sourceOnly: !failed && !incomplete && !session.output && !hasPreview
                                       && session.phase !== TranslationSession.Translating
    readonly property bool canCollapseInput: !sourceOnly && !hasPreview && inputArea.lineCount > 2
    readonly property bool canClearInput: !hasPreview && !session.busy && inputText.length > 0 && !inputCollapsed
    readonly property bool canReverseTranslate: !hasPreview && !extracting && !failed && !session.busy
                                                && session.output.trim().length > 0
    readonly property bool canRetranslate: !sourceOnly && !hasPreview && inputText.trim().length > 0
                                           && inputText === submittedSource
                                           && (session.phase === TranslationSession.Cached
                                               || session.phase === TranslationSession.Ready
                                               || session.phase === TranslationSession.Incomplete
                                               || session.phase === TranslationSession.Failed)
    readonly property string copyText: failed ? "" : (extracting && !statusBusy ? inputText : session.output)
    readonly property string statusText: {
        switch (session.phase) {
        case TranslationSession.Recognizing: return I18n.t("Recognizing text...")
        case TranslationSession.Translating: return I18n.t("Translating...")
        case TranslationSession.Incomplete: return I18n.t("Incomplete")
        case TranslationSession.Stopped: return I18n.t("Stopped")
        case TranslationSession.Cached:
            return session.cacheHitSource.length > 0 && session.cacheHitSource !== root.activeModelLabel
                ? I18n.t("From history · %1", session.cacheHitSource)
                : I18n.t("From history")
        }
        if (failed || !sourceOnly) return ""
        if (permissionHint) return I18n.t(permissionHint)
        if (extracting) {
            if (ocrClipboardDirty) return I18n.t("Edited · click Copy to update clipboard")
            return I18n.t("Text extracted")
        }
        return ""
    }

    signal settingClicked(string focusTarget)
    signal screenshotRequested()
    signal sessionStarted()
    signal copyAndCloseRequested()
    signal cancelPendingSelection()
    signal dragStarted(real globalX, real globalY)
    signal dragMoved(real globalX, real globalY)
    signal dragEnded()
    signal dragCanceled()

    readonly property int chromeInset: 40
    // Intrinsic sizes are independent of the animated window height. The
    // viewport clips/scrolls long passages without feeding back into the fit.
    readonly property int desiredInputHeight: hasPreview ? 0 : inputCollapsed ? 38
        : Math.max(46, Math.min(sourceOnly ? setting.maxWindowHeight : 116,
                                Math.ceil(inputArea.contentImplicitHeight) + 4))
    readonly property int desiredResultHeight: sourceOnly ? 0 : failed ? Math.max(96, Math.min(220, errorCard.implicitHeight + 20))
        : Math.max(54, Math.ceil(result.contentImplicitHeight)) + (incomplete ? incompleteBanner.height + 8 : 0)
    readonly property int desiredWindowHeight: Math.max(setting.minWindowHeight,
        Math.min(setting.maxWindowHeight, header.height + (hasPreview ? 0 : desiredInputHeight + 10)
                 + desiredResultHeight + footer.height))

    function preconnect() {
        session.preconnect()
    }

    function adjustFontScale(delta) {
        const next = Math.round(Math.max(0.85, Math.min(1.45, fontScale + delta)) * 20) / 20
        if (Math.abs(next - setting.fontScale) > 0.001) {
            setting.fontScale = next
            fontScaleSaveTimer.restart()
        }
    }

    function resetFontScale() {
        if (Math.abs(1.0 - setting.fontScale) > 0.001) {
            setting.fontScale = 1.0
            fontScaleSaveTimer.restart()
        }
    }

    Timer {
        id: fontScaleSaveTimer
        interval: 400
        onTriggered: setting.updateConfig()
    }

    function shouldAutoCollapse(text) {
        return text.length > 280 || text.split("\n").length > 4
    }

    function restorePreferredTargetLanguage() {
        if (!temporaryTargetOverride) return
        temporaryTargetOverride = false
        const idx = langSelector.model.indexOf(root.normalizeTargetLanguage(setting.targetLanguage))
        langSelector.currentIndex = idx >= 0 ? idx : 0
    }

    function focusInput() {
        inputArea.textedit.forceActiveFocus()
        inputArea.textedit.selectAll()
    }

    function setSource(text) {
        inputCollapsed = false
        submittedSource = text
        inputArea.text = text
        inputArea.contentY = 0
    }

    function showManualInput(hint) {
        restorePreferredTargetLanguage()
        const draft = inputText !== submittedSource ? inputText : ""
        session.reset(TranslationSession.Text)
        setSource("")
        inputText = draft
        session.started()
        permissionHint = hint || ""
        focusInput()
    }

    function translateSelection(text) {
        if (!text.trim()) {
            showManualInput("")
            return
        }
        restorePreferredTargetLanguage()
        setSource(text)
        if (shouldAutoCollapse(text)) {
            inputCollapsed = true
        }
        session.translate(text, targetLanguage(text))
    }

    function reverseTranslate() {
        const text = session.output.trim()
        if (!text) return
        const reverseLang = session.resolveAutoTextLanguage(text, I18n.isChinese ? "__auto_zh__" : "__auto_en__")
        if (langSelector.currentIndex !== 0) {
            const reverseIdx = langSelector.model.indexOf(normalizeTargetLanguage(reverseLang))
            temporaryTargetOverride = true
            langSelector.currentIndex = reverseIdx >= 0 ? reverseIdx : 0
        }
        setSource(text)
        if (shouldAutoCollapse(text)) {
            inputCollapsed = true
        }
        session.translate(text, reverseLang)
    }

    function switchProvider(nextProvider) {
        enginePopup.close()
        if (setting.provider === nextProvider) return
        setting.applyProviderConfig(nextProvider)
        setting.updateConfig()
        session.preconnect()
        if ((!root.sourceOnly || root.hasPreview) && !root.extracting
            && (root.hasPreview || root.inputText.trim().length > 0)) {
            root.submitTranslation(true)
        }
    }

    function normalizeTargetLanguage(lang) {
        switch (lang) {
        case "Japanese": return "日本語"
        case "German": return "Deutsch"
        case "Korean": return "한국어"
        case "français": return "Français"
        default: return lang
        }
    }

    function targetLanguage(text) {
        if (langSelector.currentIndex !== 0) return langSelector.currentText
        return session.resolveAutoTextLanguage(text, I18n.isChinese ? "__auto_zh__" : "__auto_en__")
    }

    function screenshotTargetLanguage() {
        if (langSelector.currentIndex !== 0) return langSelector.currentText
        return I18n.isChinese ? "__auto_zh__" : "__auto_en__"
    }

    function closeScreenshotPreview() {
        previewHoverTimer.stop()
        previewCloseTimer.stop()
        previewPinned = false
        screenshotPreviewWindow.closePreview()
        screenshotHoverPreview.close()
    }

    function openScreenshotPreview(pinMode) {
        if (!root.hasCapturedImage || !root.previewImageUrl) return
        previewHoverTimer.stop()
        previewCloseTimer.stop()
        if (pinMode) previewPinned = true
        if (windowDismiss.floatingWindowPositioningSupported || pinMode) {
            screenshotHoverPreview.close()
            screenshotPreviewWindow.openPreview(pinMode)
        } else {
            screenshotHoverPreview.open()
        }
    }

    function togglePinnedPreview() {
        if (!root.hasCapturedImage) return
        if (screenshotPreviewWindow.visible && previewPinned) {
            closeScreenshotPreview()
        } else {
            openScreenshotPreview(true)
        }
    }

    function dismissScreenshotPreview() {
        closeScreenshotPreview()
        session.preview = null
        session.capturedImage = null
        inputArea.textedit.forceActiveFocus()
    }

    function syncPreviewHoverState() {
        if (!root.hasCapturedImage) {
            closeScreenshotPreview()
            return
        }
        const pointerOnEither = previewAreaHover.hovered || ocrPreviewHover.hovered || screenshotPreviewWindow.hovered
        if (pointerOnEither) {
            previewCloseTimer.stop()
            if (!screenshotPreviewWindow.visible && !screenshotHoverPreview.opened && !previewPinned) {
                previewHoverTimer.restart()
            }
        } else {
            previewHoverTimer.stop()
            if (!previewPinned) {
                if (screenshotPreviewWindow.visible) previewCloseTimer.restart()
                else screenshotHoverPreview.close()
            }
        }
    }

    function dismissPopups() {
        var dismissed = false
        if (screenshotPreviewWindow.visible || screenshotHoverPreview.opened) {
            closeScreenshotPreview()
            dismissed = true
        }
        if (historyPopup.opened) {
            historyPopup.close()
            dismissed = true
        }
        if (enginePopup.opened) {
            enginePopup.close()
            dismissed = true
        }
        if (langSelector.popup.opened) {
            langSelector.popup.close()
            dismissed = true
        }
        return dismissed
    }

    function clearInput() {
        restorePreferredTargetLanguage()
        session.reset(TranslationSession.Text)
        setSource("")
        permissionHint = ""
        session.started()
        inputArea.textedit.forceActiveFocus()
    }

    function startTrans() {
        submitTranslation(false)
    }

    function submitTranslation(forceBypass) {
        if (hasPreview) {
            startScreenshotTranslation(session.preview)
        } else if (inputText.trim()) {
            const isNewSubmission = sourceOnly || inputText !== submittedSource
            submittedSource = inputText
            if (isNewSubmission && shouldAutoCollapse(inputText)) {
                inputCollapsed = true
                root.forceActiveFocus()
            }
            session.translate(inputText, targetLanguage(inputText), !!forceBypass)
        }
    }

    function startScreenshotTranslation(image) {
        restorePreferredTargetLanguage()
        inputCollapsed = false
        session.screenshot(image, screenshotTargetLanguage())
    }

    function startTextExtraction(image) {
        setSource("")
        session.extract(image)
    }

    function showScreenshotError(message) {
        session.reset(TranslationSession.Screenshot)
        session.fail(message)
        session.started()
    }

    function localizeError(message) {
        const sep = message.indexOf("\n\n")
        return sep > 0 ? I18n.t(message.substring(0, sep)) + message.substring(sep) : I18n.t(message)
    }

    function copyAll() {
        if (!copyText.length) return
        ocrSyncTimer.stop()
        clipboard.setText(copyText)
        copyFeedback.restart()
        if (root.extracting) {
            root.ocrClipboardDirty = false
            if (setting.ocrAutoCopy) {
                root.lastAutoCopiedOcrText = copyText
                root.ocrClipboardSyncActive = true
            }
        }
    }

    function copyAllAndClose() {
        if (!copyText.length) return
        copyAll()
        copyAndCloseRequested()
    }

    onCanCollapseInputChanged: if (!canCollapseInput) inputCollapsed = false
    onInputTextChanged: {
        copyFeedback.stop()
        if (root.extracting && !session.busy && setting.ocrAutoCopy && root.ocrClipboardSyncActive
            && inputText !== root.lastAutoCopiedOcrText) {
            ocrSyncTimer.restart()
        }
    }

    Timer {
        id: ocrSyncTimer
        interval: 450
        repeat: false
        onTriggered: {
            if (!root.extracting || session.busy || !setting.ocrAutoCopy || !root.ocrClipboardSyncActive) {
                return
            }
            if (root.inputText === root.lastAutoCopiedOcrText || root.inputText.length === 0) {
                return
            }
            if (typeof clipboard.text === "function" && clipboard.text() !== root.lastAutoCopiedOcrText) {
                // Respect external clipboard writes rather than overwriting them.
                root.ocrClipboardSyncActive = false
                root.ocrClipboardDirty = true
                return
            }
            clipboard.setText(root.inputText)
            root.lastAutoCopiedOcrText = root.inputText
            root.ocrClipboardDirty = false
            copyFeedback.restart()
        }
    }
    onHasCapturedImageChanged: {
        if (!hasCapturedImage) {
            closeScreenshotPreview()
            screenshotPreview.clear()
        }
    }
    onVisibleChanged: if (!visible) closeScreenshotPreview()

    Connections {
        target: root.Window.window
        function onVisibleChanged() {
            if (!root.Window.window || !root.Window.window.visible) root.closeScreenshotPreview()
        }
        function onXChanged() {
            if (screenshotPreviewWindow.visible && !screenshotPreviewWindow.manuallyMoved) screenshotPreviewWindow.reposition()
        }
        function onYChanged() {
            if (screenshotPreviewWindow.visible && !screenshotPreviewWindow.manuallyMoved) screenshotPreviewWindow.reposition()
        }
        function onWidthChanged() {
            if (screenshotPreviewWindow.visible && !screenshotPreviewWindow.manuallyMoved) screenshotPreviewWindow.reposition()
        }
        function onHeightChanged() {
            if (screenshotPreviewWindow.visible && !screenshotPreviewWindow.manuallyMoved) screenshotPreviewWindow.reposition()
        }
    }

    TranslationSession {
        id: session
        onCancelPendingSelection: root.cancelPendingSelection()
        onStarted: {
            root.closeScreenshotPreview()
            historyPopup.close()
            enginePopup.close()
            langSelector.popup.close()
            copyFeedback.stop()
            ocrSyncTimer.stop()
            if (!root.extracting) {
                root.ocrClipboardSyncActive = false
                root.lastAutoCopiedOcrText = ""
                root.ocrClipboardDirty = false
            }
            root.permissionHint = ""
            root.sessionStarted()
        }
        onSourceReady: text => {
            root.setSource(text)
            if (session.task === TranslationSession.Screenshot && root.shouldAutoCollapse(text)) {
                root.inputCollapsed = true
            }
        }
        onExtracted: {
            if (setting.ocrAutoCopy) {
                root.copyAll()
            } else {
                root.ocrClipboardSyncActive = false
                root.lastAutoCopiedOcrText = ""
                root.ocrClipboardDirty = false
            }
            inputArea.textedit.forceActiveFocus()
            inputArea.textedit.cursorPosition = 0
        }
        onRestored: entry => {
            if (entry && entry.targetLanguage) {
                const idx = langSelector.model.indexOf(root.normalizeTargetLanguage(entry.targetLanguage))
                if (idx >= 0) {
                    const preferred = langSelector.model.indexOf(root.normalizeTargetLanguage(setting.targetLanguage))
                    root.temporaryTargetOverride = (idx !== (preferred >= 0 ? preferred : 0))
                    langSelector.currentIndex = idx
                }
            }
        }
    }

    Shortcut {
        sequences: ["Ctrl+Return", "Meta+Return", "Ctrl+Enter", "Meta+Enter"]
        enabled: root.visible && !session.busy && transBtn.enabled
        onActivated: root.startTrans()
    }
    Shortcut {
        sequences: ["Ctrl+L", "Meta+L"]
        enabled: root.visible && !session.busy && !root.hasPreview && (root.inputText.length > 0 || !root.sourceOnly)
        onActivated: root.clearInput()
    }
    Shortcut {
        sequences: ["Ctrl+H", "Meta+H"]
        enabled: root.visible
        onActivated: {
            if (historyPopup.opened) historyPopup.close()
            else historyPopup.open()
        }
    }
    Shortcut {
        sequences: ["Ctrl+=", "Ctrl++", "Meta+=", "Meta++"]
        enabled: root.visible
        onActivated: root.adjustFontScale(0.1)
    }
    Shortcut {
        sequences: ["Ctrl+-", "Meta+-"]
        enabled: root.visible
        onActivated: root.adjustFontScale(-0.1)
    }
    Shortcut {
        sequences: ["Ctrl+0", "Meta+0"]
        enabled: root.visible
        onActivated: root.resetFontScale()
    }
    Shortcut {
        sequences: [StandardKey.Copy]
        enabled: root.visible && !historyPopup.visible && !langSelector.popup.visible && root.copyText.length > 0
                 && !inputArea.textedit.selectedText && !result.textedit.selectedText
        onActivated: root.copyAll()
    }
    Shortcut {
        sequences: ["Ctrl+Shift+C", "Meta+Shift+C"]
        enabled: root.visible && !historyPopup.visible && !langSelector.popup.visible && root.copyText.length > 0
        onActivated: root.copyAllAndClose()
    }
    Shortcut {
        sequences: [StandardKey.Paste]
        enabled: root.visible && !historyPopup.visible && !langSelector.popup.visible
                 && !inputArea.textedit.activeFocus
                 && typeof clipboard !== "undefined" && typeof clipboard.hasImage === "function"
                 && clipboard.hasImage()
        onActivated: root.startScreenshotTranslation(clipboard.image())
    }

    WheelHandler {
        acceptedModifiers: Qt.ControlModifier
        onWheel: function(event) {
            if (event.angleDelta.y > 0) root.adjustFontScale(0.05)
            else if (event.angleDelta.y < 0) root.adjustFontScale(-0.05)
            event.accepted = true
        }
    }

    AppBackground {
        cornerRadius: root.cornerRadius
        nativeGlass: root.nativeGlass
    }

    Rectangle {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 40
        topLeftRadius: root.cornerRadius
        topRightRadius: root.cornerRadius
        color: ThemeColors.toolbarTint

        MouseArea {
            anchors.fill: parent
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

        ThemedComboBox {
            id: langSelector
            compact: true
            anchors.left: parent.left
            anchors.leftMargin: root.chromeInset + 4
            anchors.verticalCenter: parent.verticalCenter
            model: [I18n.t("Auto"), "简体中文", "繁体中文", "English", "日本語", "Deutsch", "한국어", "Español", "Français"]
            Component.onCompleted: currentIndex = Math.max(0, model.indexOf(root.normalizeTargetLanguage(setting.targetLanguage)))
            onActivated: {
                root.temporaryTargetOverride = false
                setting.targetLanguage = currentIndex === 0 ? "__auto__" : currentText
                setting.updateConfig()
                if ((!root.sourceOnly || root.hasPreview) && !root.extracting
                    && (root.hasPreview || root.inputText.trim().length > 0)) {
                    root.startTrans()
                }
            }
        }

        Row {
            id: headerActions
            anchors.right: parent.right
            anchors.rightMargin: root.chromeInset
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            ToolIconButton {
                id: ocrPreviewButton
                visible: !root.hasPreview && root.hasCapturedImage
                iconName: "image"
                active: root.previewWindowOpen
                text: I18n.t("Preview screenshot")
                tooltipText: I18n.t("Preview screenshot")
                onClicked: root.togglePinnedPreview()
                HoverHandler {
                    id: ocrPreviewHover
                    onHoveredChanged: root.syncPreviewHoverState()
                }
            }
            ToolIconButton {
                id: screenshotButton
                visible: !root.hasPreview || root.width >= 400
                iconName: "screenshot"
                text: I18n.t("Screenshot translate")
                tooltipText: setting.screenshotShortCut.length > 0
                    ? I18n.t("Screenshot translate (%1)", setting.screenshotShortCut)
                    : I18n.t("Screenshot translate")
                onClicked: root.screenshotRequested()
            }
            ToolIconButton {
                id: historyButton
                iconName: "history"
                text: I18n.t("History")
                tooltipText: I18n.t("Translation history") + (Qt.platform.os === "macos" ? " (⌘H)" : " (Ctrl+H)")
                active: historyPopup.opened
                onClicked: {
                    if (historyPopup.opened) historyPopup.close()
                    else if (Date.now() - historyPopup.closedAt > 250) historyPopup.open()
                }
            }
            ToolIconButton {
                iconName: "settings"
                text: I18n.t("Settings")
                tooltipText: I18n.t("Settings") + (Qt.platform.os === "macos" ? " (⌘,)" : " (Ctrl+,)")
                onClicked: root.settingClicked("")
            }
        }

        // Crisp 1px bottom hairline matching SettingView.
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: ThemeColors.border
        }

        // Obsidian prism shimmer sweep while waiting for the first token / OCR.
        Item {
            id: shimmerTrack
            visible: session.busy && session.output.length === 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 2
            clip: true

            Rectangle {
                id: shimmerBeam
                width: Math.max(96, parent.width * 0.42)
                height: parent.height
                radius: 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.35; color: ThemeColors.accent }
                    GradientStop { position: 0.70; color: ThemeColors.accentPurple }
                    GradientStop { position: 1.0; color: "transparent" }
                }
                NumberAnimation on x {
                    running: shimmerTrack.visible
                    loops: Animation.Infinite
                    from: -shimmerBeam.width
                    to: shimmerTrack.width
                    duration: 1150
                    easing.type: Easing.InOutSine
                }
            }
        }
    }

    MainHistoryPopup {
        id: historyPopup
        onEntryActivated: entry => session.restore(entry)
    }

    GlassSurface {
        id: inputItem
        visible: !root.hasPreview
        anchors.top: header.bottom
        anchors.topMargin: 5
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        readonly property real available: Math.max(38, footer.y - y - 5)
        height: root.sourceOnly ? available : Math.max(38, Math.min(root.desiredInputHeight, available - 55))
        highlighted: root.inputHasFocus
        inset: true

        GTextEdit {
            id: inputArea
            onCopyWithoutSelection: root.copyAll()
            onImagePasted: image => root.startScreenshotTranslation(image)
            anchors.fill: parent
            anchors.margins: 2
            textedit.focus: true
            readOnly: session.phase === TranslationSession.Recognizing
            horizontalPadding: 12
            verticalPadding: 10
            rightExtraPadding: 34 + (root.canCollapseInput ? 28 : 0) + (root.canClearInput ? 28 : 0)
            fontPixelSize: Math.round((root.sourceOnly ? 15 : 13) * root.fontScale)
            textColor: root.sourceOnly ? ThemeColors.foreground : ThemeColors.secondaryForeground
            placeholderText: session.phase === TranslationSession.Recognizing
                             ? I18n.t("Recognizing text...")
                             : (Qt.platform.os === "macos"
                                ? I18n.t("Type or paste text to translate... (⌘Enter)")
                                : I18n.t("Type or paste text to translate... (Ctrl+Enter)"))
            visible: !root.inputCollapsed
        }

        // First-run inline setup hint (kept inside the existing input box so
        // it never inflates the compact startup window height).
        Row {
            id: onboardingHint
            visible: !root.isConfigured && root.sourceOnly && root.inputText.length === 0
                     && !root.extracting && !root.permissionHint && !root.inputCollapsed
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.bottomMargin: 8
            spacing: 8

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - setupChip.width - 8)
                text: I18n.t("Configure an API key or local Ollama to start translating")
                color: ThemeColors.subtleForeground
                font.pixelSize: 12
                elide: Text.ElideRight
            }

            Rectangle {
                id: setupChip
                height: 22
                width: setupChipLabel.implicitWidth + 14
                radius: 6
                color: setupChipArea.containsMouse ? Qt.alpha(ThemeColors.accent, 0.22) : ThemeColors.accentSoft
                border.width: 1
                border.color: ThemeColors.accentBorder
                Behavior on color { ColorAnimation { duration: 100 } }
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Open Settings")
                Accessible.onPressAction: root.settingClicked(root.isOllamaActive ? "model" : "apiKey")

                Text {
                    id: setupChipLabel
                    anchors.centerIn: parent
                    text: I18n.t("Set up")
                    color: ThemeColors.accentHover
                    font.pixelSize: 11
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: setupChipArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.settingClicked(root.isOllamaActive ? "model" : "apiKey")
                }
            }
        }

        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 14
            anchors.rightMargin: 70
            anchors.verticalCenter: parent.verticalCenter
            visible: root.inputCollapsed
            text: visible ? root.inputText.replace(/\s+/g, " ").trim() : ""
            color: ThemeColors.mutedForeground
            font.pixelSize: 13
            elide: Text.ElideRight
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    root.inputCollapsed = false
                    inputArea.textedit.forceActiveFocus()
                }
            }
        }
    }

    // Vision has no editable source. Keep its thumbnail and the same retry/stop
    // controls in the toolbar so the entire body is available for reading.
    Row {
        anchors.right: root.hasPreview ? header.right : inputItem.right
        anchors.rightMargin: root.hasPreview ? root.chromeInset + headerActions.width + 8 : 7
        anchors.top: root.hasPreview ? header.top : inputItem.top
        anchors.topMargin: root.hasPreview ? (header.height - height) / 2 : Math.min(9, (inputItem.height - height) / 2)
        spacing: 2

        Rectangle {
            id: screenshotPreviewPill
            visible: root.hasPreview
            height: 26
            width: screenshotPreviewBtn.width + previewDivider.width + dismissScreenshotBtn.width
            radius: 8
            color: root.previewWindowOpen || previewAreaHover.hovered
                   ? ThemeColors.accentSoft : ThemeColors.chipBg
            border.width: 1
            border.color: root.previewPinned || root.previewWindowOpen
                          ? ThemeColors.accentBorder
                          : (previewAreaHover.hovered || dismissScreenshotArea.containsMouse
                             ? ThemeColors.borderStrong : ThemeColors.chipBorder)
            Behavior on color { ColorAnimation { duration: 110 } }
            Behavior on border.color { ColorAnimation { duration: 110 } }

            Item {
                id: screenshotPreviewBtn
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: root.width < 400 ? 65 : 71
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Preview screenshot")
                Accessible.onPressAction: root.togglePinnedPreview()

                HoverHandler {
                    id: previewAreaHover
                    onHoveredChanged: root.syncPreviewHoverState()
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.togglePinnedPreview()
                }

                // An ultrawide single line can be just a few pixels high.
                VectorIcon {
                    id: previewGlyph
                    anchors.left: parent.left
                    anchors.leftMargin: 5
                    anchors.verticalCenter: parent.verticalCenter
                    width: 13; height: 13
                    name: "image"
                    color: ThemeColors.accent
                }
                Item {
                    id: thumbSlot
                    anchors.left: previewGlyph.right
                    anchors.leftMargin: 4
                    anchors.right: parent.right
                    anchors.rightMargin: 5
                    anchors.verticalCenter: parent.verticalCenter
                    height: 18

                    Image {
                        id: screenshotPreviewImage
                        anchors.centerIn: parent
                        source: root.previewImageUrl
                        sourceSize: Qt.size(Math.max(1, Math.ceil(thumbSlot.width * Screen.devicePixelRatio)),
                                            Math.max(1, Math.ceil(thumbSlot.height * Screen.devicePixelRatio)))
                        width: Math.min(thumbSlot.width, implicitWidth / Screen.devicePixelRatio)
                        height: Math.min(thumbSlot.height, implicitHeight / Screen.devicePixelRatio)
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        cache: false
                        Accessible.ignored: true
                    }
                }
            }

            Rectangle {
                id: previewDivider
                anchors.left: screenshotPreviewBtn.right
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: 14
                color: ThemeColors.borderStrong
            }

            Item {
                id: dismissScreenshotBtn
                anchors.left: previewDivider.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 22
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Return to text input")
                Accessible.onPressAction: root.dismissScreenshotPreview()

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: 6
                    color: dismissScreenshotArea.pressed ? ThemeColors.controlDown
                         : dismissScreenshotArea.containsMouse ? ThemeColors.controlHover : "transparent"
                    Behavior on color { ColorAnimation { duration: 100 } }
                }

                VectorIcon {
                    anchors.centerIn: parent
                    width: 10; height: 10
                    name: "close"
                    color: dismissScreenshotArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground
                }

                MouseArea {
                    id: dismissScreenshotArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.dismissScreenshotPreview()
                }

                ToolTip {
                    id: dismissScreenshotTip
                    visible: dismissScreenshotArea.containsMouse
                    delay: 420
                    text: I18n.t("Return to text input")
                    padding: 6
                    leftPadding: 8
                    rightPadding: 8
                    contentItem: Text {
                        text: dismissScreenshotTip.text
                        color: ThemeColors.foreground
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }
                    background: Rectangle {
                        color: ThemeColors.tooltipBg
                        radius: 6
                        border.width: 1
                        border.color: ThemeColors.tooltipBorder
                    }
                }
            }
        }
        ToolIconButton {
            visible: root.canCollapseInput
            width: 26; height: 26
            iconSize: 13
            iconName: root.inputCollapsed ? "chevron-down" : "chevron-up"
            tooltipText: root.inputCollapsed ? I18n.t("Expand source") : I18n.t("Collapse source")
            onClicked: root.inputCollapsed = !root.inputCollapsed
        }
        ToolIconButton {
            id: clearInputBtn
            visible: root.canClearInput
            width: 26; height: 26
            iconSize: 11
            iconName: "close"
            text: I18n.t("Clear input")
            tooltipText: I18n.t("Clear input") + (Qt.platform.os === "macos" ? " (⌘L)" : " (Ctrl+L)")
            onClicked: root.clearInput()
        }
        ToolIconButton {
            id: transBtn
            visible: !session.busy
            enabled: root.hasPreview || root.inputText.trim().length > 0
            width: 26; height: 26
            iconName: root.canRetranslate ? "refresh" : "send"
            iconSize: root.canRetranslate ? 14 : 15
            iconColor: ThemeColors.accent
            hoverColor: ThemeColors.accentHover
            hoverBg: ThemeColors.accentSoft
            text: root.canRetranslate
                  ? (Qt.platform.os === "macos" ? I18n.t("Retranslate ⌘Enter") : I18n.t("Retranslate (Ctrl+Enter)"))
                  : (Qt.platform.os === "macos" ? I18n.t("Translate ⌘Enter") : I18n.t("Translate (Ctrl+Enter)"))
            onClicked: root.startTrans()
        }
        ToolIconButton {
            visible: session.busy
            width: 26; height: 26
            iconSize: 13
            iconName: "stop"
            iconColor: ThemeColors.error
            hoverColor: ThemeColors.error
            dangerHover: true
            text: I18n.t("Stop")
            onClicked: session.stop()
        }
    }

    Timer {
        id: previewHoverTimer
        interval: 180
        onTriggered: if ((previewAreaHover.hovered || ocrPreviewHover.hovered) && root.hasCapturedImage) root.openScreenshotPreview(false)
    }

    Timer {
        id: previewCloseTimer
        interval: 220
        onTriggered: {
            if (!previewAreaHover.hovered && !ocrPreviewHover.hovered && !screenshotPreviewWindow.hovered && !root.previewPinned) {
                screenshotPreviewWindow.closePreview()
            }
        }
    }

    ScreenshotPreviewWindow {
        id: screenshotPreviewWindow
        hostWindow: root.Window.window
        imageSource: root.previewImageUrl
        naturalPixelSize: screenshotPreview.imageSize
        sourceImage: session.capturedImage
        pinned: root.previewPinned
        canExtractText: root.hasPreview && ocrEngine.available
        onHoveredChanged: root.syncPreviewHoverState()
        onPinRequested: root.previewPinned = true
        onPinToggled: root.previewPinned = !root.previewPinned
        onExtractRequested: {
            const img = session.capturedImage
            root.closeScreenshotPreview()
            if (img) root.startTextExtraction(img)
        }
        onDismissRequested: root.closeScreenshotPreview()
    }

    // Wayland fallback for hover-peek (Wayland clients cannot position
    // independent floating windows at explicit coordinates; clicking the
    // thumbnail still opens the full-size transient ScreenshotPreviewWindow).
    Popup {
        id: screenshotHoverPreview
        visible: false
        x: Math.max(10, Math.min(root.width - width - 10, (root.width - width) / 2))
        y: header.height + 6
        padding: 6
        modal: false
        dim: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        readonly property real maxW: Math.min(root.width - 28, 420)
        readonly property real maxH: Math.max(80, Math.min(root.height - header.height - 24, 260))

        background: Rectangle {
            radius: 10
            color: ThemeColors.surfaceElevated
            border.width: 1
            border.color: ThemeColors.popupBorder
        }

        contentItem: Item {
            readonly property real naturalW: screenshotPreview.imageSize.width > 0
                ? screenshotPreview.imageSize.width / Screen.devicePixelRatio : 160
            readonly property real naturalH: screenshotPreview.imageSize.height > 0
                ? screenshotPreview.imageSize.height / Screen.devicePixelRatio : 90
            readonly property real scaleFactor: Math.min(1, screenshotHoverPreview.maxW / naturalW, screenshotHoverPreview.maxH / naturalH)
            implicitWidth: Math.max(48, Math.round(naturalW * scaleFactor))
            implicitHeight: Math.max(24, Math.round(naturalH * scaleFactor))

            Image {
                id: hoverPreviewImage
                anchors.fill: parent
                source: screenshotHoverPreview.opened ? root.previewImageUrl : ""
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                asynchronous: true
                cache: false
            }
        }
    }

    Item {
        id: resultPanel
        visible: !root.sourceOnly
        anchors.top: root.hasPreview ? header.bottom : inputItem.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footer.top
        clip: true

        Rectangle {
            id: incompleteBanner
            visible: root.incomplete
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            y: 6
            height: visible ? incompleteNotice.implicitHeight + 12 : 0
            radius: 8
            color: ThemeColors.warningBg
            border.color: ThemeColors.warningBorder
            Text {
                id: incompleteNotice
                anchors.centerIn: parent
                width: parent.width - 18
                text: root.incomplete ? root.localizeError(session.rawError) : ""
                color: ThemeColors.warningText
                wrapMode: Text.Wrap
                font.pixelSize: 12
            }
        }

        // Structured Obsidian glass error card (keeps details selectable).
        Rectangle {
            id: errorCard
            visible: root.failed
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.topMargin: 10
            implicitHeight: errorRow.implicitHeight + 22
            height: Math.min(parent.height - 16, implicitHeight)
            radius: 10
            color: ThemeColors.errorBg
            border.width: 1
            border.color: ThemeColors.errorBorder

            Row {
                id: errorRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 11
                spacing: 9

                VectorIcon {
                    width: 15
                    height: 15
                    y: 2
                    name: "alert"
                    color: ThemeColors.error
                }

                TextEdit {
                    id: errorDetailText
                    width: Math.max(0, parent.width - 24)
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    color: ThemeColors.error
                    selectionColor: Qt.alpha(ThemeColors.error, 0.28)
                    selectedTextColor: ThemeColors.foreground
                    font.pixelSize: Math.round(13 * root.fontScale)
                    text: root.failed ? root.localizeError(session.rawError) : ""
                }
            }
        }

        GTextEdit {
            id: result
            visible: !root.failed
            onCopyWithoutSelection: root.copyAll()
            anchors.fill: parent
            anchors.topMargin: root.incomplete ? incompleteBanner.height + 8 : 0
            autoScroll: true
            readOnly: true
            fontPixelSize: Math.round(15 * root.fontScale)
            horizontalPadding: 18
            verticalPadding: 12
            textColor: ThemeColors.foreground
            text: session.output
        }

        // Subtle Obsidian edge fades when long translations scroll.
        Rectangle {
            visible: !root.failed && result.canScrollUp
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: result.top
            height: 14
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.alpha(ThemeColors.background, 0.82) }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
        Rectangle {
            visible: !root.failed && result.canScrollDown
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 14
            gradient: Gradient {
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 1.0; color: Qt.alpha(ThemeColors.background, 0.82) }
            }
        }
    }

    Item {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.permissionHint ? Math.max(36, statusLabel.implicitHeight + 10) : 36

        Rectangle {
            id: dot
            anchors.left: parent.left
            anchors.leftMargin: 17
            anchors.verticalCenter: parent.verticalCenter
            visible: !enginePill.visible && (session.busy || session.phase === TranslationSession.Cached
                     || (root.extracting && session.phase === TranslationSession.Ready))
            width: 6; height: 6; radius: 3
            color: session.busy ? ThemeColors.accent : ThemeColors.success
            SequentialAnimation on opacity {
                running: dot.visible && session.busy
                loops: Animation.Infinite
                onRunningChanged: if (!running) dot.opacity = 1.0
                NumberAnimation { to: 0.28; duration: 650; easing.type: Easing.InOutSine }
                NumberAnimation { to: 1.0; duration: 650; easing.type: Easing.InOutSine }
            }
        }
        // Engine quick-switcher pill stays available across translation/cache/incomplete states
        // (hidden only for multi-line permission hints and local-OCR-only extraction).
        Rectangle {
            id: enginePill
            visible: !root.permissionHint && !root.extracting
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            height: 24
            readonly property real footerAvail: Math.max(0, footerActions.x - 20)
            readonly property real maxWidth: root.statusText.length > 0
                ? Math.min(footerAvail, Math.max(56, Math.floor(footerAvail * 0.44)))
                : footerAvail
            width: Math.min(maxWidth, enginePillText.implicitWidth + 28)
            radius: 12
            color: enginePopup.opened ? ThemeColors.controlDown
                 : (enginePillArea.containsMouse ? ThemeColors.controlHover : ThemeColors.chipBg)
            border.width: 1
            border.color: enginePopup.opened ? ThemeColors.borderActive
                        : (enginePillArea.containsMouse ? ThemeColors.borderStrong : ThemeColors.chipBorder)
            Behavior on color { ColorAnimation { duration: 100 } }
            Accessible.role: Accessible.Button
            Accessible.name: root.activeModelLabel
            Accessible.onPressAction: enginePillArea.clicked(null)

            Row {
                id: enginePillRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Rectangle {
                    id: engineDot
                    width: 6; height: 6; radius: 3
                    anchors.verticalCenter: parent.verticalCenter
                    color: !root.isConfigured ? ThemeColors.warningText
                         : (root.isOllamaActive ? ThemeColors.accentPurple : ThemeColors.accent)
                    SequentialAnimation on opacity {
                        running: enginePill.visible && session.busy
                        loops: Animation.Infinite
                        onRunningChanged: if (!running) engineDot.opacity = 1.0
                        NumberAnimation { to: 0.28; duration: 650; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 1.0; duration: 650; easing.type: Easing.InOutSine }
                    }
                }

                Text {
                    id: enginePillText
                    width: Math.max(0, enginePill.width - 28)
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.activeModelLabel
                    color: enginePillArea.containsMouse || enginePopup.opened
                           ? ThemeColors.foreground : ThemeColors.mutedForeground
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
            }

            MouseArea {
                id: enginePillArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (enginePopup.opened) enginePopup.close()
                    else if (Date.now() - enginePopup.closedAt > 250) enginePopup.open()
                }
            }

            ToolTip {
                id: enginePillTip
                visible: enginePillArea.containsMouse && !enginePopup.opened
                delay: 420
                text: I18n.t("Switch provider")
                padding: 6
                leftPadding: 8
                rightPadding: 8
                contentItem: Text {
                    text: enginePillTip.text
                    color: ThemeColors.foreground
                    font.pixelSize: 11
                    font.weight: Font.Medium
                }
                background: Rectangle {
                    color: ThemeColors.tooltipBg
                    radius: 6
                    border.width: 1
                    border.color: ThemeColors.tooltipBorder
                }
            }
        }

        // Minimal Cloud <-> Ollama switcher popover.
        Popup {
            id: enginePopup
            property double closedAt: 0
            x: 12
            y: -implicitHeight - 6
            width: Math.min(248, root.width - 24)
            padding: 6
            modal: false
            dim: false
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            onClosed: closedAt = Date.now()

            background: Rectangle {
                radius: 10
                color: ThemeColors.surfaceElevated
                border.width: 1
                border.color: ThemeColors.popupBorder

                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: parent.radius
                    anchors.rightMargin: parent.radius
                    height: 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 0.18; color: ThemeColors.glassGlint }
                        GradientStop { position: 0.72; color: ThemeColors.hairline }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }
            }

            contentItem: Column {
                spacing: 3

                Repeater {
                    model: [
                        { id: "openai", title: I18n.t("OpenAI / Compatible API"),
                          sub: setting.openaiModel.trim() || setting.defaultOpenAiModel,
                          dot: ThemeColors.accent },
                        { id: "ollama", title: I18n.t("Ollama (Local)"),
                          sub: setting.ollamaModel.trim() || I18n.t("NO MODEL"),
                          dot: ThemeColors.accentPurple }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool selected: setting.provider === modelData.id
                        width: enginePopup.width - 12
                        height: 40
                        radius: 7
                        color: engineOptArea.containsMouse ? ThemeColors.rowHighlightColor
                             : (selected ? ThemeColors.chipBg : "transparent")

                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 9
                            anchors.rightMargin: 9
                            spacing: 8

                            Rectangle {
                                width: 6; height: 6; radius: 3
                                anchors.verticalCenter: parent.verticalCenter
                                color: modelData.dot
                                opacity: selected ? 1.0 : 0.45
                            }

                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.max(0, parent.width - 30)
                                spacing: 1

                                Text {
                                    width: parent.width
                                    text: modelData.title
                                    color: selected ? ThemeColors.foreground : ThemeColors.secondaryForeground
                                    font.pixelSize: 12
                                    font.weight: selected ? Font.DemiBold : Font.Normal
                                    elide: Text.ElideRight
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.sub
                                    color: ThemeColors.subtleForeground
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            VectorIcon {
                                visible: selected
                                width: 12; height: 12
                                anchors.verticalCenter: parent.verticalCenter
                                name: "check"
                                color: ThemeColors.accent
                            }
                        }

                        MouseArea {
                            id: engineOptArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.switchProvider(modelData.id)
                        }
                    }
                }

                Rectangle {
                    width: enginePopup.width - 12
                    height: 1
                    color: ThemeColors.hairline
                }

                Rectangle {
                    width: enginePopup.width - 12
                    height: 30
                    radius: 7
                    color: engineSettingsArea.containsMouse ? ThemeColors.rowHighlightColor : "transparent"

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 9
                        spacing: 7

                        VectorIcon {
                            width: 12; height: 12
                            anchors.verticalCenter: parent.verticalCenter
                            name: "settings"
                            color: ThemeColors.mutedForeground
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: I18n.t("Open Settings")
                            color: ThemeColors.secondaryForeground
                            font.pixelSize: 12
                        }
                    }

                    MouseArea {
                        id: engineSettingsArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            enginePopup.close()
                            root.settingClicked("")
                        }
                    }
                }
            }
        }

        Text {
            id: statusLabel
            visible: root.statusText.length > 0
            anchors.left: enginePill.visible ? enginePill.right : parent.left
            anchors.leftMargin: enginePill.visible ? 8 : (dot.visible ? 30 : 17)
            anchors.right: footerActions.left
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: root.statusText
            color: root.incomplete || root.permissionHint ? ThemeColors.warningText : ThemeColors.mutedForeground
            font.pixelSize: 12
            wrapMode: root.permissionHint ? Text.Wrap : Text.NoWrap
            elide: Text.ElideRight
        }
        Row {
            id: footerActions
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Rectangle {
                id: openSettingsButton
                visible: root.failed && root.isConfigError && !session.busy
                height: 25
                width: openSettingsRow.implicitWidth + 16
                radius: 12
                color: openSettingsArea.containsMouse ? ThemeColors.controlHover : ThemeColors.chipBg
                border.width: 1
                border.color: openSettingsArea.containsMouse ? ThemeColors.borderStrong : ThemeColors.chipBorder
                Behavior on color { ColorAnimation { duration: 100 } }
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Open Settings")
                Accessible.onPressAction: root.settingClicked(root.errorFocusTarget)

                Row {
                    id: openSettingsRow
                    anchors.centerIn: parent
                    spacing: 5
                    VectorIcon {
                        width: 12; height: 12
                        anchors.verticalCenter: parent.verticalCenter
                        name: "settings"
                        color: ThemeColors.secondaryForeground
                    }
                    Text {
                        text: I18n.t("Open Settings")
                        color: ThemeColors.secondaryForeground
                        font.pixelSize: 12
                    }
                }
                MouseArea {
                    id: openSettingsArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.settingClicked(root.errorFocusTarget)
                }
            }

            Rectangle {
                id: retryButton
                visible: (root.failed || root.incomplete) && !session.busy
                         && (root.hasPreview || root.inputText.trim().length > 0)
                height: 25
                width: retryRow.implicitWidth + 16
                radius: 12
                color: retryArea.containsMouse ? Qt.alpha(ThemeColors.accent, 0.22) : ThemeColors.accentSoft
                border.width: 1
                border.color: ThemeColors.accentBorder
                Behavior on color { ColorAnimation { duration: 100 } }
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Retry")
                Accessible.onPressAction: root.startTrans()

                Row {
                    id: retryRow
                    anchors.centerIn: parent
                    spacing: 5
                    VectorIcon {
                        width: 12; height: 12
                        anchors.verticalCenter: parent.verticalCenter
                        name: "refresh"
                        color: ThemeColors.accentHover
                    }
                    Text {
                        text: I18n.t("Retry")
                        color: ThemeColors.accentHover
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }
                MouseArea {
                    id: retryArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.startTrans()
                }
            }

            ToolIconButton {
                id: reverseTranslateBtn
                visible: root.canReverseTranslate
                width: 25; height: 25
                iconSize: 13
                iconName: "swap"
                text: I18n.t("Reverse translate")
                tooltipText: I18n.t("Use translation as source")
                onClicked: root.reverseTranslate()
            }

            Rectangle {
                id: copyButton
                visible: root.copyText.length > 0
                height: 25
                width: copyRow.implicitWidth + 18
                radius: 12
                color: copyFeedback.running ? Qt.alpha(ThemeColors.success, 0.14)
                                            : copyArea.containsMouse ? ThemeColors.controlHover : ThemeColors.chipBg
                Behavior on color { ColorAnimation { duration: 100 } }
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Copy result")
                Accessible.onPressAction: root.copyAll()
                Row {
                    id: copyRow
                    anchors.centerIn: parent
                    spacing: 5
                    VectorIcon {
                        width: 13; height: 13
                        anchors.verticalCenter: parent.verticalCenter
                        name: copyFeedback.running ? "check" : "copy"
                        color: copyLabel.color
                    }
                    Text {
                        id: copyLabel
                        text: copyFeedback.running ? I18n.t("Copied") : I18n.t("Copy")
                        color: copyFeedback.running ? ThemeColors.success : ThemeColors.secondaryForeground
                        font.pixelSize: 12
                    }
                }
                MouseArea {
                    id: copyArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.copyAll()
                }
                ToolTip {
                    id: copyButtonTip
                    visible: copyArea.containsMouse && !copyFeedback.running
                    delay: 420
                    text: Qt.platform.os === "macos"
                          ? I18n.t("Copy (⌘C) · Copy & close (⌘⇧C)")
                          : I18n.t("Copy (Ctrl+C) · Copy & close (Ctrl+Shift+C)")
                    padding: 6
                    leftPadding: 8
                    rightPadding: 8
                    contentItem: Text {
                        text: copyButtonTip.text
                        color: ThemeColors.foreground
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }
                    background: Rectangle {
                        color: ThemeColors.tooltipBg
                        radius: 6
                        border.width: 1
                        border.color: ThemeColors.tooltipBorder
                    }
                }
                Timer { id: copyFeedback; interval: 1500 }
            }
        }
    }

    // Drag & drop local image files or text directly onto the translator window.
    DropArea {
        id: dropArea
        anchors.fill: parent
        z: 30
        onEntered: function(drag) {
            drag.accepted = drag.hasUrls || drag.hasText
        }
        onDropped: function(drop) {
            if (drop.hasUrls && drop.urls.length > 0) {
                for (var i = 0; i < drop.urls.length; ++i) {
                    const img = screenshotPreview.loadImageFile(drop.urls[i])
                    if (img && img.width >= 8 && img.height >= 8) {
                        root.startScreenshotTranslation(img)
                        return
                    }
                }
            }
            if (drop.hasText && drop.text.trim().length > 0) {
                root.translateSelection(drop.text)
            }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 8
            visible: dropArea.containsDrag
            radius: 12
            color: Qt.alpha(ThemeColors.surfaceElevated, 0.88)
            border.width: 1.5
            border.color: ThemeColors.accentBorder

            Row {
                anchors.centerIn: parent
                spacing: 8
                VectorIcon {
                    width: 18; height: 18
                    anchors.verticalCenter: parent.verticalCenter
                    name: "image"
                    color: ThemeColors.accent
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: I18n.t("Drop image or text to translate")
                    color: ThemeColors.foreground
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
            }
        }
    }
}
