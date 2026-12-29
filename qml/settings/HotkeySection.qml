import QtQuick
import ".."

// The hotkey ID is also the single-instance command. Desktop shortcut
// recorders and Wayland command rows are two views of the same actions.
SectionCard {
    id: section
    title: I18n.t("Global Hotkey")
    property bool hotkeysSupported: true
    property QtObject shortcutRegistrar: null
    signal edited()

    readonly property var actions: [
        { command: "translate-selection", key: "shortCut" },
        { command: "translate-screenshot", key: "screenshotShortCut" },
        { command: "extract-text", key: "extractTextShortCut" }
    ]
    readonly property var labels: [I18n.t("SELECTION"), I18n.t("SCREENSHOT"), I18n.t("EXTRACT TEXT")]

    function load(registerActions) {
        for (let i = 0; i < rows.count; ++i) {
            const recorder = rows.itemAt(i).recorder
            recorder.shortcut = setting[actions[i].key]
            if (registerActions && hotkeysSupported && shortcutRegistrar && recorder.shortcut) {
                if (!shortcutRegistrar.setShortcut(recorder.actionId, recorder.shortcut))
                    recorder.errorText = shortcutRegistrar.lastError
            }
        }
    }

    function releaseFocus() {
        for (let i = 0; i < rows.count; ++i)
            rows.itemAt(i).recorder.focus = false
    }

    Text {
        width: parent.width
        visible: !section.hotkeysSupported
        text: I18n.t("Global hotkeys aren't available on Wayland. Bind shortcuts in your desktop settings to run these commands:")
        color: ThemeColors.infoText
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }

    Repeater {
        id: rows
        model: section.actions
        delegate: SettingsRow {
            id: row
            required property int index
            required property var modelData
            property alias recorder: shortcutRecorder
            label: section.labels[index]

            Column {
                width: parent.width
                spacing: 4
                ShortcutRecorder {
                    id: shortcutRecorder
                    visible: section.hotkeysSupported
                    width: parent.width
                    actionId: row.modelData.command
                    registrar: section.shortcutRegistrar
                    onEdited: {
                        setting[row.modelData.key] = shortcut
                        section.edited()
                    }
                }
                Text {
                    width: parent.width
                    visible: row.modelData.command === "extract-text"
                    text: I18n.t("Local OCR only. Recognized text replaces the clipboard contents.")
                    color: ThemeColors.mutedForeground
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Text {
                    width: parent.width
                    visible: section.hotkeysSupported && shortcutRecorder.errorText.length > 0
                    text: I18n.t(shortcutRecorder.errorText)
                    color: ThemeColors.error
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Rectangle {
                    visible: !section.hotkeysSupported
                    width: parent.width
                    height: 34
                    radius: 8
                    color: ThemeColors.fieldColor
                    Text {
                        id: commandLabel
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.right: copy.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: "TransAI --" + row.modelData.command
                        color: ThemeColors.secondaryForeground
                        font.pixelSize: 12
                        font.family: "monospace"
                        elide: Text.ElideRight
                    }
                    ToolIconButton {
                        id: copy
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: feedback.running ? "check" : "copy"
                        text: feedback.running ? I18n.t("Copied ✓") : I18n.t("Copy command")
                        onClicked: {
                            clipboard.setText(commandLabel.text)
                            feedback.restart()
                        }
                        Timer { id: feedback; interval: 1500 }
                    }
                }
            }
        }
    }

    Text {
        visible: !section.hotkeysSupported && !globalClickMonitor.available
        width: parent.width
        text: I18n.t("Click-outside-to-hide is unavailable: TransAI can't read the pointer devices (/dev/input). See docs/hyprland-integration.md for the udev rule.")
        color: ThemeColors.mutedForeground
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
}
