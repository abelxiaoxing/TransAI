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
    readonly property bool historyOpen: historyPopup.opened
    readonly property bool sourceOnly: !failed && !incomplete && !session.output && !hasPreview
                                       && session.phase !== TranslationSession.Translating
    readonly property bool canCollapseInput: !sourceOnly && !hasPreview && inputArea.lineCount > 2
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

    function targetLanguage(text) {
        if (langSelector.currentIndex !== 0) return langSelector.currentText
        if (!text) return I18n.isChinese ? "简体中文" : "English"
        return /[\u3400-\u9fff\uf900-\ufaff\u3040-\u30ff\uac00-\ud7af]/.test(text) ? "English" : "简体中文"
    }

    function dismissPopups() {
        var dismissed = false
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

    TranslationSession {
        id: session
        onCancelPendingSelection: root.cancelPendingSelection()
        onStarted: {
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
            model: [I18n.t("Auto"), "简体中文", "繁体中文", "English", "Japanese", "German", "Korean", "Español", "français"]
            Component.onCompleted: currentIndex = Math.max(0, model.indexOf(setting.targetLanguage))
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
            anchors.fill: parent
            anchors.margins: 2
            textedit.focus: true
            readOnly: session.phase === TranslationSession.Recognizing
            horizontalPadding: 12
            verticalPadding: 10
            rightExtraPadding: root.canCollapseInput ? 58 : 32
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

        ToolIconButton {
            visible: root.hasPreview
            width: 76; height: 26
            cornerRadius: 8
            active: true
            activeBg: ThemeColors.chipBg
            text: I18n.t("Return to text input")
            onClicked: {
                session.preview = null
                inputArea.textedit.forceActiveFocus()
            }
            // An ultrawide single line can be just a few pixels high.
            VectorIcon {
                anchors.left: parent.left
                anchors.leftMargin: 5
                anchors.verticalCenter: parent.verticalCenter
                width: 14; height: 14
                name: "image"
                color: ThemeColors.accent
            }
            Image {
                id: screenshotPreviewImage
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: 8
                width: Math.min(50, sourceSize.width / Screen.devicePixelRatio)
                height: Math.min(18, sourceSize.height / Screen.devicePixelRatio)
                source: session.preview ? screenshotPreview.publish(session.preview).toString() : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
                Accessible.ignored: true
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
            id: transBtn
            visible: !session.busy
            enabled: root.hasPreview || root.inputText.trim().length > 0
            width: 26; height: 26
            iconName: "send"
            iconColor: ThemeColors.accent
            hoverColor: ThemeColors.accentHover
            hoverBg: ThemeColors.accentSoft
            text: Qt.platform.os === "macos" ? I18n.t("Translate ⌘Enter") : I18n.t("Translate (Ctrl+Enter)")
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
        }
        Text {
            id: statusLabel
            anchors.left: parent.left
            anchors.leftMargin: dot.visible ? 30 : 17
            anchors.right: copyButton.left
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: root.statusText
            color: root.incomplete || root.permissionHint ? ThemeColors.warningText : ThemeColors.mutedForeground
            font.pixelSize: 12
            wrapMode: root.permissionHint ? Text.Wrap : Text.NoWrap
            elide: Text.ElideRight
        }
        Rectangle {
            id: copyButton
            visible: root.copyText.length > 0
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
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
