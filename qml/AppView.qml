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
    property string submittedSource: ""
    property string permissionHint: ""
    readonly property bool inputHasFocus: inputArea.textedit.activeFocus
    readonly property bool statusBusy: session.busy
    readonly property bool extracting: session.task === TranslationSession.Extract
    readonly property bool screenshotTranslation: session.task === TranslationSession.Screenshot
    readonly property bool failed: session.phase === TranslationSession.Failed
    readonly property bool incomplete: session.phase === TranslationSession.Incomplete
    readonly property bool hasPreview: session.preview !== null
    readonly property string previewImageUrl: session.preview ? screenshotPreview.publish(session.preview).toString() : ""
    property bool previewPinned: false
    readonly property bool previewWindowOpen: screenshotPreviewWindow.visible
    readonly property bool previewWindowHovered: screenshotPreviewWindow.hovered
    readonly property bool previewWindowActive: screenshotPreviewWindow.active
    readonly property bool historyOpen: historyPopup.opened
    readonly property bool isConfigError: {
        if (!failed) return false
        const e = session.rawError.toLowerCase()
        return e.indexOf("apikey") !== -1 || e.indexOf("api key") !== -1
               || e.indexOf("select a model") !== -1 || e.indexOf("request rejected") !== -1
               || e.indexOf("vision-capable model") !== -1 || e.indexOf("401") !== -1
               || e.indexOf("403") !== -1 || e.indexOf("unauthorized") !== -1
    }
    readonly property bool sourceOnly: !failed && !incomplete && !session.output && !hasPreview
                                       && session.phase !== TranslationSession.Translating
    readonly property bool canCollapseInput: !sourceOnly && !hasPreview && inputArea.lineCount > 2
    readonly property bool canClearInput: !hasPreview && !session.busy && inputText.length > 0 && !inputCollapsed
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
        case TranslationSession.Cached: return I18n.t("From history")
        }
        if (failed || !sourceOnly) return ""
        if (permissionHint) return I18n.t(permissionHint)
        return extracting ? I18n.t("Text extracted") : transBtn.text
    }

    signal settingClicked()
    signal screenshotRequested()
    signal sessionStarted()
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
    readonly property int desiredResultHeight: sourceOnly ? 0 : failed ? 104
        : Math.max(54, Math.ceil(result.contentImplicitHeight)) + (incomplete ? incompleteBanner.height + 8 : 0)
    readonly property int desiredWindowHeight: Math.max(setting.minWindowHeight,
        Math.min(setting.maxWindowHeight, header.height + (hasPreview ? 0 : desiredInputHeight + 10)
                 + desiredResultHeight + footer.height))

    function setSource(text) {
        inputCollapsed = false
        submittedSource = text
        inputArea.text = text
        inputArea.contentY = 0
    }

    function showManualInput(hint) {
        const draft = inputText !== submittedSource ? inputText : ""
        session.reset(TranslationSession.Text)
        setSource("")
        inputText = draft
        session.started()
        permissionHint = hint || ""
        inputArea.textedit.forceActiveFocus()
        inputArea.textedit.selectAll()
    }

    function translateSelection(text) {
        if (!text.trim()) {
            showManualInput("")
            return
        }
        setSource(text)
        session.translate(text, targetLanguage(text))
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
        if (!text) return I18n.isChinese ? "简体中文" : "English"
        // Japanese Kana or Korean Hangul: translate into the UI's primary language
        // (Chinese UI -> 简体中文, English UI -> English).
        if (/[\u3040-\u30ff\uac00-\ud7af]/.test(text)) {
            return I18n.isChinese ? "简体中文" : "English"
        }
        return /[\u3400-\u9fff\uf900-\ufaff]/.test(text) ? "English" : "简体中文"
    }

    function closeScreenshotPreview() {
        previewHoverTimer.stop()
        previewCloseTimer.stop()
        previewPinned = false
        screenshotPreviewWindow.closePreview()
        screenshotHoverPreview.close()
    }

    function openScreenshotPreview(pinMode) {
        if (!root.hasPreview || !root.previewImageUrl) return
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
        if (!root.hasPreview) return
        if (screenshotPreviewWindow.visible && previewPinned) {
            closeScreenshotPreview()
        } else {
            openScreenshotPreview(true)
        }
    }

    function dismissScreenshotPreview() {
        closeScreenshotPreview()
        session.preview = null
        inputArea.textedit.forceActiveFocus()
    }

    function syncPreviewHoverState() {
        if (!root.hasPreview) {
            closeScreenshotPreview()
            return
        }
        const pointerOnEither = previewAreaHover.hovered || screenshotPreviewWindow.hovered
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
        if (langSelector.popup.opened) {
            langSelector.popup.close()
            dismissed = true
        }
        return dismissed
    }

    function clearInput() {
        session.reset(TranslationSession.Text)
        setSource("")
        permissionHint = ""
        session.started()
        inputArea.textedit.forceActiveFocus()
    }

    function startTrans() {
        if (hasPreview) {
            startScreenshotTranslation(session.preview)
        } else if (inputText.trim()) {
            submittedSource = inputText
            session.translate(inputText, targetLanguage(inputText))
        }
    }

    function startScreenshotTranslation(image) {
        inputCollapsed = false
        session.screenshot(image, targetLanguage(""))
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
        clipboard.setText(copyText)
        copyFeedback.restart()
    }

    onCanCollapseInputChanged: if (!canCollapseInput) inputCollapsed = false
    onInputTextChanged: copyFeedback.stop()
    onHasPreviewChanged: {
        if (!hasPreview) {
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
            langSelector.popup.close()
            copyFeedback.stop()
            root.permissionHint = ""
            root.sessionStarted()
        }
        onSourceReady: text => root.setSource(text)
        onExtracted: {
            root.copyAll()
            inputArea.textedit.forceActiveFocus()
            inputArea.textedit.cursorPosition = 0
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
        sequences: [StandardKey.Copy]
        enabled: root.visible && !historyPopup.visible && !langSelector.popup.visible && root.copyText.length > 0
                 && !inputArea.textedit.selectedText && !result.textedit.selectedText
        onActivated: root.copyAll()
    }
    Shortcut {
        sequences: [StandardKey.Paste]
        enabled: root.visible && !historyPopup.visible && !langSelector.popup.visible
                 && !inputArea.textedit.activeFocus
                 && typeof clipboard !== "undefined" && typeof clipboard.hasImage === "function"
                 && clipboard.hasImage()
        onActivated: root.startScreenshotTranslation(clipboard.image())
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
                tooltipText: I18n.t("Translation history")
                active: historyPopup.opened
                onClicked: {
                    if (historyPopup.opened) historyPopup.close()
                    else if (Date.now() - historyPopup.closedAt > 250) historyPopup.open()
                }
            }
            ToolIconButton {
                iconName: "settings"
                text: I18n.t("Settings")
                onClicked: root.settingClicked()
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
            fontPixelSize: root.sourceOnly ? 15 : 13
            textColor: root.sourceOnly ? ThemeColors.foreground : ThemeColors.secondaryForeground
            placeholderText: session.phase === TranslationSession.Recognizing ? I18n.t("Recognizing text...")
                                                                            : I18n.t("Type or paste text to translate...")
            visible: !root.inputCollapsed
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
            tooltipText: I18n.t("Clear input")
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
        onTriggered: if (previewAreaHover.hovered && root.hasPreview) root.openScreenshotPreview(false)
    }

    Timer {
        id: previewCloseTimer
        interval: 220
        onTriggered: {
            if (!previewAreaHover.hovered && !screenshotPreviewWindow.hovered && !root.previewPinned) {
                screenshotPreviewWindow.closePreview()
            }
        }
    }

    ScreenshotPreviewWindow {
        id: screenshotPreviewWindow
        hostWindow: root.Window.window
        imageSource: root.previewImageUrl
        naturalPixelSize: screenshotPreview.imageSize
        sourceImage: session.preview
        pinned: root.previewPinned
        onHoveredChanged: root.syncPreviewHoverState()
        onPinRequested: root.previewPinned = true
        onPinToggled: root.previewPinned = !root.previewPinned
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

        // Subtle three-dot waiting indicator before the first streamed token arrives.
        Row {
            id: waitingDots
            visible: session.phase === TranslationSession.Translating && session.output.length === 0
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.top: parent.top
            anchors.topMargin: 18
            spacing: 6

            Repeater {
                model: 3
                delegate: Rectangle {
                    required property int index
                    width: 5; height: 5; radius: 2.5
                    color: ThemeColors.accent
                    opacity: 0.25
                    SequentialAnimation on opacity {
                        running: waitingDots.visible
                        loops: Animation.Infinite
                        PauseAnimation { duration: index * 150 }
                        NumberAnimation { to: 0.95; duration: 360; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0.25; duration: 360; easing.type: Easing.InOutSine }
                        PauseAnimation { duration: (2 - index) * 150 }
                    }
                }
            }
        }

        GTextEdit {
            id: result
            onCopyWithoutSelection: root.copyAll()
            anchors.fill: parent
            anchors.topMargin: root.incomplete ? incompleteBanner.height + 8 : 0
            autoScroll: !root.failed
            readOnly: true
            fontPixelSize: root.failed ? 13 : 15
            horizontalPadding: 18
            verticalPadding: 12
            textColor: root.failed ? ThemeColors.error : ThemeColors.foreground
            text: root.failed ? root.localizeError(session.rawError) : session.output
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
            visible: session.busy || session.phase === TranslationSession.Cached
                     || (root.extracting && session.phase === TranslationSession.Ready)
            width: 6; height: 6; radius: 3
            color: session.busy ? ThemeColors.accent : ThemeColors.success
            SequentialAnimation on opacity {
                running: session.busy
                loops: Animation.Infinite
                onRunningChanged: if (!running) dot.opacity = 1.0
                NumberAnimation { to: 0.28; duration: 650; easing.type: Easing.InOutSine }
                NumberAnimation { to: 1.0; duration: 650; easing.type: Easing.InOutSine }
            }
        }
        Text {
            id: statusLabel
            anchors.left: parent.left
            anchors.leftMargin: dot.visible ? 30 : 17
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
                Accessible.onPressAction: root.settingClicked()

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
                    onClicked: root.settingClicked()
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
                Timer { id: copyFeedback; interval: 1500 }
            }
        }
    }
}
