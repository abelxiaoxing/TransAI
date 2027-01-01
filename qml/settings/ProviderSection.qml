import QtQuick
import QtQuick.Controls
import ".."

// "AI Provider" card: provider combo, API server, API key (with eye toggle)
// and key plausibility / keychain status hints.
SectionCard {
    id: section
    title: I18n.t("AI Provider")

    readonly property int fontSizeHint: 12
    readonly property int fontSizeNormal: 13
    readonly property real controlRadius: 8
    readonly property int controlHeight: 34

    property alias providerIndex: providerCombo.currentIndex
    property alias serverText: serverInput.text
    property alias keyText: keyInput.text
    property bool ollama: false
    property string defaultServerText: ""

    readonly property var serverPresets: [
        { name: "OpenAI", url: "https://api.openai.com" },
        { name: "DeepSeek", url: "https://api.deepseek.com" },
        { name: "OpenRouter", url: "https://openrouter.ai/api" },
        { name: "SiliconFlow", url: "https://api.siliconflow.cn" },
        { name: "DashScope", url: "https://dashscope.aliyuncs.com/compatible-mode" },
        { name: "Zhipu", url: "https://open.bigmodel.cn/api/paas/v4" }
    ]

    signal providerActivated(int index)
    signal serverEdited()
    signal keyEdited()

    SettingsRow {
        label: I18n.t("PROVIDER")

        ThemedComboBox {
            id: providerCombo
            width: parent.width
            model: [I18n.t("OpenAI / Compatible API"), I18n.t("Ollama (Local)")]
            onActivated: function(index) { section.providerActivated(index) }
        }
    }

    SettingsRow {
        label: I18n.t("PRESETS")
        visible: !section.ollama

        Flow {
            width: parent.width
            spacing: 6

            Repeater {
                model: section.serverPresets
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool active: section.serverText.trim().replace(/\/+$/, "").toLowerCase()
                                                   === modelData.url.toLowerCase()
                    height: 24
                    width: presetLabel.implicitWidth + 16
                    radius: 6
                    color: active ? ThemeColors.accentSoft
                         : (presetArea.containsMouse ? ThemeColors.surfaceHover : ThemeColors.chipBg)
                    border.width: 1
                    border.color: active ? ThemeColors.accentBorder
                                : (presetArea.containsMouse ? ThemeColors.borderStrong : ThemeColors.chipBorder)
                    Behavior on color { ColorAnimation { duration: 110 } }
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.name
                    Accessible.onPressAction: presetArea.clicked(null)

                    Text {
                        id: presetLabel
                        anchors.centerIn: parent
                        text: modelData.name
                        color: active ? ThemeColors.accentHover : ThemeColors.secondaryForeground
                        font.pixelSize: 11
                        font.weight: active ? Font.DemiBold : Font.Medium
                    }

                    MouseArea {
                        id: presetArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            section.serverText = modelData.url
                            section.serverEdited()
                        }
                    }
                }
            }
        }
    }

    SettingsRow {
        label: I18n.t("API SERVER")

        TextField {
            id: serverInput
            objectName: "apiServerInput"
            width: parent.width
            height: section.controlHeight
            text: section.defaultServerText
            color: ThemeColors.foreground
            selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
            selectedTextColor: ThemeColors.foreground
            font.pixelSize: section.fontSizeNormal
            leftPadding: 11
            rightPadding: 11
            verticalAlignment: TextInput.AlignVCenter
            onTextEdited: section.serverEdited()

            background: Rectangle {
                color: serverInput.activeFocus ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
                radius: section.controlRadius
                border.width: 1
                border.color: serverInput.activeFocus ? ThemeColors.borderActive
                            : (serverInput.hovered ? ThemeColors.borderStrong : ThemeColors.border)
                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on border.color { ColorAnimation { duration: 120 } }
            }
        }
    }

    SettingsRow {
        label: I18n.t("API KEY")
        visible: !section.ollama

        Item {
            width: parent.width
            height: section.controlHeight

            TextField {
                id: keyInput
                objectName: "apiKeyInput"
                enabled: setting.acceptsApiKey
                anchors.fill: parent
                echoMode: keyToggle.show ? TextInput.Normal : TextInput.Password
                passwordCharacter: "•"
                color: ThemeColors.foreground
                selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
                selectedTextColor: ThemeColors.foreground
                font.pixelSize: section.fontSizeNormal
                leftPadding: 11
                rightPadding: 34
                verticalAlignment: TextInput.AlignVCenter
                onTextEdited: section.keyEdited()

                background: Rectangle {
                    color: keyInput.activeFocus ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
                    radius: section.controlRadius
                    border.width: 1
                    border.color: keyInput.activeFocus ? ThemeColors.borderActive
                                : (keyInput.hovered ? ThemeColors.borderStrong : ThemeColors.border)
                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on border.color { ColorAnimation { duration: 120 } }
                }
            }

            ToolIconButton {
                id: keyToggle
                property bool show: false
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                visible: keyInput.text.length > 0
                width: 26
                height: 26
                iconSize: 14
                iconName: show ? "eye-off" : "eye"
                text: show ? I18n.t("Hide") : I18n.t("Show")
                tooltipText: text
                onClicked: show = !show
            }
        }
    }

    Item {
        width: parent.width
        height: visible ? 30 : 0
        visible: !section.ollama && setting.apiKeyReadFailed

        Button {
            id: clearKeyButton
            anchors.left: parent.left
            anchors.leftMargin: section.fieldColumnX
            height: 28
            leftPadding: 10
            rightPadding: 10
            topPadding: 0
            bottomPadding: 0
            hoverEnabled: true
            text: I18n.t("Clear saved key")
            onClicked: {
                section.keyText = ""
                section.keyEdited()
            }

            contentItem: Text {
                text: clearKeyButton.text
                color: ThemeColors.error
                font.pixelSize: 12
                font.weight: Font.Medium
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                radius: 7
                color: clearKeyButton.hovered || clearKeyButton.down ? ThemeColors.errorBg : "transparent"
                border.width: 1
                border.color: ThemeColors.errorBorder
            }
        }
    }

    Text {
        width: parent.width
        leftPadding: section.fieldColumnX
        readonly property string trimmedKey: keyInput.text.trim()
        visible: !section.ollama && (trimmedKey.length === 0 || !setting.hasPlausibleApiKey(trimmedKey))
        text: trimmedKey.length === 0
              ? I18n.t("Required — paste the API key for your provider.")
              : I18n.t("This key doesn't look like a typical API key. Double-check it if requests fail.")
        color: trimmedKey.length === 0 ? ThemeColors.error : ThemeColors.warningText
        font.pixelSize: section.fontSizeHint
        lineHeight: 1.35
        wrapMode: Text.WordWrap
    }

    Text {
        width: parent.width
        leftPadding: section.fieldColumnX
        visible: !section.ollama && setting.apiKeyStoredSecurely
        text: I18n.t("Stored in your system keychain")
        color: ThemeColors.subtleForeground
        font.pixelSize: section.fontSizeHint
        wrapMode: Text.WordWrap
    }
}
