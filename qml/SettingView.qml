import QtQuick
import QtQuick.Controls
import TransAI
import "."
import "settings"

// Settings page skeleton: fixed frameless top bar (matching AppView) +
// scrollable section cards.
Item {
    id: root
    signal backClicked()
    signal updateNowRequested()
    signal dragStarted(real globalX, real globalY)
    signal dragMoved(real globalX, real globalY)
    signal dragEnded()
    signal dragCanceled()

    property real cornerRadius: 0
    property bool ready: false
    property string selectedProvider: "openai"
    property alias selectedModel: modelSection.modelText
    property alias hotkeys: hotkeySection
    readonly property bool modelPopupOpen: modelSection.popupOpen
    property bool nativeGlass: false
    property QtObject shortcutRegistrar: null
    property bool hotkeysSupported: true
    readonly property bool isOllamaProvider: selectedProvider === "ollama"
    readonly property string defaultOpenAiApiServer: setting.defaultOpenAiApiServer
    readonly property string defaultOpenAiModel: setting.defaultOpenAiModel

    readonly property int topBarHeight: 40
    readonly property int chromeInset: 40

    function providerFromIndex(index) {
        return index === 1 ? "ollama" : "openai"
    }

    function providerIndex(provider) {
        return provider === "ollama" ? 1 : 0
    }

    function displayLanguageFromIndex(index) {
        return index === 1 ? "zh-CN" : "en"
    }

    function displayLanguageIndex(language) {
        return language === "zh-CN" ? 1 : 0
    }

    function canDetect() {
        const server = providerSection.serverText.trim()
        return server.length > 0 && (isOllamaProvider ||
            (server === setting.openaiApiServer.trim() && setting.hasPlausibleApiKey(setting.openaiApiKey)))
    }

    function applyProviderSettings(provider) {
        var isOllama = provider === "ollama"
        selectedProvider = isOllama ? "ollama" : "openai"
        modelSection.openPopupAfterDetect = false
        modelSection.closePopup()

        if (isOllama) {
            providerSection.serverText = setting.ollamaApiServer
            providerSection.keyText = ""
            selectedModel = setting.ollamaModel.trim().length > 0 ? setting.ollamaModel : ""
        } else {
            providerSection.serverText = setting.openaiApiServer
            providerSection.keyText = setting.openaiApiKey
            selectedModel = setting.openaiModel.trim().length > 0 ? setting.openaiModel : defaultOpenAiModel
        }
        setting.applyProviderConfig(selectedProvider)
    }

    function reload() {
        ready = false
        setting.loadConfig()
        selectedProvider = setting.provider === "ollama" ? "ollama" : "openai"
        providerSection.providerIndex = providerIndex(selectedProvider)
        applyProviderSettings(selectedProvider)
        hotkeySection.load(false)
        languageSection.languageIndex = displayLanguageIndex(setting.displayLanguage)
        languageSection.followCursorEnabled = setting.followCursor
        languageSection.autoStartError = ""
        if (typeof autoStartManager !== "undefined" && autoStartManager !== null) {
            autoStartManager.refresh()
            languageSection.autoStartEnabled = autoStartManager.enabled
        } else {
            languageSection.autoStartEnabled = setting.autoStart
        }

        screenshotSection.restoreMode(setting.screenshotTranslateMode)
        screenshotSection.restoreVisionModel(setting.screenshotVisionModel)
        screenshotSection.restoreAdvanced(setting.screenshotMaxImageWidth, setting.screenshotJpegQuality)
        screenshotSection.autoCopyEnabled = setting.ocrAutoCopy

        updateSection.autoCheckEnabled = setting.autoCheckUpdates
        updateSection.restoreMirrorMode(setting.updateMirrorMode)
        updateSection.customMirrorText = setting.updateCustomMirror

        ready = true
        Qt.callLater(function() { detectModels(false) })
    }

    function saveConfig() {
        if (!ready) {
            return
        }
        if (isOllamaProvider) {
            setting.ollamaModel = selectedModel.trim()
        } else {
            setting.openaiModel = selectedModel.trim().length > 0 ? selectedModel.trim() : defaultOpenAiModel
        }
        setting.displayLanguage = displayLanguageFromIndex(languageSection.languageIndex)
        setting.followCursor = languageSection.followCursorEnabled
        setting.autoStart = languageSection.autoStartEnabled
        setting.autoCheckUpdates = updateSection.autoCheckEnabled
        setting.updateMirrorMode = updateSection.mirrorMode
        setting.updateCustomMirror = updateSection.customMirrorText.trim()
        setting.screenshotTranslateMode = screenshotSection.translateMode
        setting.screenshotVisionModel = screenshotSection.selectedVisionModel.trim()
        setting.ocrAutoCopy = screenshotSection.autoCopyEnabled
        if (screenshotSection.maxImageWidth() > 0) {
            setting.screenshotMaxImageWidth = screenshotSection.maxImageWidth()
        }
        if (screenshotSection.jpegQuality() > 0) {
            setting.screenshotJpegQuality = screenshotSection.jpegQuality()
        }
        setting.applyProviderConfig(selectedProvider)
        setting.updateConfig()
        savedHint.opacity = 1
        savedTimer.restart()
    }

    function saveConfigSoon() {
        if (!ready) {
            return
        }
        saveDebounceTimer.restart()
    }

    function flushPendingSave() {
        saveDebounceTimer.stop()
        saveConfig()
    }

    function focusSection(target) {
        if (!target) {
            flickable.contentY = 0
            return
        }
        Qt.callLater(function() {
            var item = null
            if (target === "apiKey") item = providerSection
            else if (target === "model") item = modelSection
            else if (target === "screenshot") item = screenshotSection
            else if (target === "update") item = updateSection
            if (!item) return
            const maxY = Math.max(0, flickable.contentHeight - flickable.height)
            flickable.contentY = Math.max(0, Math.min(maxY, item.y))
            if (target === "apiKey") providerSection.focusApiKey()
            else if (target === "model") modelSection.focusInput()
        })
    }

    function detectModels(force) {
        if (canDetect()) {
            modelSection.detect(providerSection.serverText.trim(), isOllamaProvider ? "" : setting.openaiApiKey, selectedProvider, force !== false)
        }
    }

    function queueAutoDetectModels() {
        autoDetectTimer.stop()
        if (ready && canDetect()) {
            autoDetectTimer.restart()
        }
    }

    AppBackground {
        cornerRadius: root.cornerRadius
        nativeGlass: root.nativeGlass
    }

    MouseArea {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        onClicked: hotkeySection.releaseFocus()
    }

    // -----------------------------------------------------------------------
    // Fixed top bar matching AppView (pinned above the scrolling cards)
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
        color: ThemeColors.toolbarTint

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

        Row {
            id: leftCluster
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Text {
                id: settingTitle
                anchors.verticalCenter: parent.verticalCenter
                text: I18n.t("Settings")
                color: ThemeColors.foreground
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            Text {
                id: savedHint
                anchors.verticalCenter: parent.verticalCenter
                visible: opacity > 0
                text: I18n.t("Saved ✓")
                color: ThemeColors.success
                font.pixelSize: 12
                font.weight: Font.Medium
                opacity: 0
                Behavior on opacity { NumberAnimation { duration: 220 } }
            }
        }

        Row {
            id: statusRow
            readonly property real availableWidth: Math.max(
                0,
                header.width - (leftCluster.x + leftCluster.width) - (root.chromeInset + 4) - 10
            )
            anchors.right: parent.right
            anchors.rightMargin: root.chromeInset + 4
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            StatusPill {
                id: providerPill
                visible: root.width >= 410 && statusRow.availableWidth >= 145
                label: selectedProvider === "ollama" ? I18n.t("LOCAL") : I18n.t("CLOUD")
                dotColor: selectedProvider === "ollama" ? ThemeColors.accentPurple : ThemeColors.accent
            }

            StatusPill {
                readonly property real maxPillWidth: Math.max(
                    48,
                    statusRow.availableWidth - (providerPill.visible ? providerPill.width + statusRow.spacing : 0)
                )
                visible: statusRow.availableWidth >= 48
                label: selectedModel.trim().length > 0 ? selectedModel.trim() : I18n.t("NO MODEL")
                dotColor: modelSection.detector.error !== "" ? ThemeColors.error : ThemeColors.success
                width: Math.min(maxPillWidth, implicitWidth)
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

    Flickable {
        id: flickable
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        contentHeight: contentColumn.height + 6
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {
            id: settingsScrollBar
            policy: flickable.contentHeight > flickable.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
            width: 8
            padding: 2
            background: Item {}
            contentItem: Rectangle {
                implicitWidth: 4
                radius: 2
                color: settingsScrollBar.pressed || settingsScrollBar.hovered
                    ? ThemeColors.scrollbarThumbHover
                    : ThemeColors.scrollbarThumb
                opacity: settingsScrollBar.active || settingsScrollBar.hovered ? 1.0 : 0.45
                Behavior on opacity { NumberAnimation { duration: 150 } }
            }
        }

        Column {
            id: contentColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.rightMargin: flickable.contentHeight > flickable.height ? 8 : 0
            anchors.top: parent.top
            spacing: 10

            LanguageSection {
                id: languageSection
                onLanguageActivated: saveConfig()
                onFollowCursorToggled: saveConfig()
                onAutoStartToggled: function(enabled) {
                    if (typeof autoStartManager !== "undefined" && autoStartManager !== null) {
                        const ok = autoStartManager.setEnabled(enabled)
                        languageSection.autoStartEnabled = autoStartManager.enabled
                        languageSection.autoStartError = ok ? "" : autoStartManager.lastError
                        if (!ok) {
                            return
                        }
                    }
                    saveConfig()
                }
            }

            ProviderSection {
                id: providerSection
                ollama: root.isOllamaProvider
                defaultServerText: root.defaultOpenAiApiServer
                onProviderActivated: function(index) {
                    flushPendingSave()
                    selectedProvider = providerFromIndex(index)
                    applyProviderSettings(selectedProvider)
                    saveConfig()
                    queueAutoDetectModels()
                }
                onServerEdited: {
                    if (ready) {
                        if (isOllamaProvider) {
                            setting.ollamaApiServer = providerSection.serverText.trim()
                        } else {
                            setting.openaiApiServer = providerSection.serverText.trim()
                            providerSection.keyText = setting.openaiApiKey
                        }
                        saveConfigSoon()
                        queueAutoDetectModels()
                    }
                }
                onKeyEdited: {
                    if (ready && !isOllamaProvider) {
                        setting.openaiApiKey = providerSection.keyText
                        saveConfigSoon()
                        queueAutoDetectModels()
                    }
                }
            }

            ModelSection {
                id: modelSection
                detectAllowed: root.canDetect()
                onEdited: {
                    if (ready) {
                        saveConfigSoon()
                    }
                }
                onSaveRequested: saveConfig()
                onDetectRequested: {
                    setting.clearVisionCapabilitiesForActiveServer()
                    detectModels(true)
                }
            }

            HotkeySection {
                id: hotkeySection
                hotkeysSupported: root.hotkeysSupported
                shortcutRegistrar: root.shortcutRegistrar
                onEdited: saveConfigSoon()
            }

            ScreenshotSection {
                id: screenshotSection
                detector: modelSection.detector
                currentModel: root.selectedModel
                onEdited: saveConfigSoon()
                onSaveRequested: saveConfig()
            }

            UpdateSection {
                id: updateSection
                onEdited: saveConfigSoon()
                onSaveRequested: saveConfig()
                onUpdateNowRequested: {
                    flushPendingSave()
                    root.updateNowRequested()
                }
            }
        }
    }

    Timer {
        id: saveDebounceTimer
        interval: 400
        repeat: false
        onTriggered: saveConfig()
    }

    Timer {
        id: savedTimer
        interval: 1400
        repeat: false
        onTriggered: savedHint.opacity = 0
    }

    Timer {
        id: autoDetectTimer
        interval: 700
        repeat: false
        onTriggered: detectModels(true)
    }
}
