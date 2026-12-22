import QtQuick
import QtQuick.Controls
import ".."

// "Global Hotkey" card: selection & screenshot shortcut recorders plus Wayland
// CLI command guidance and evdev click-outside availability notice.
SectionCard {
    id: section
    title: I18n.t("Global Hotkey")

    readonly property int fontSizeHint: 12

    property alias shortcut: selectionRecorder.shortcut
    property alias screenshotShortcut: screenshotRecorder.shortcut
    property alias hotkeyError: selectionRecorder.errorText
    property alias screenshotHotkeyError: screenshotRecorder.errorText
    property bool hotkeysSupported: true
    property QtObject shortcutRegistrar: null

    signal edited()

    function releaseFocus() {
        selectionRecorder.focus = false
        screenshotRecorder.focus = false
    }

    function reapplyShortcut() {
        if (shortcutRegistrar === null) {
            return
        }
        if (shortcut.length > 0) {
            shortcutRegistrar.setShortcut(selectionRecorder.actionId, shortcut)
        }
        if (screenshotShortcut.length > 0) {
            shortcutRegistrar.setShortcut(screenshotRecorder.actionId, screenshotShortcut)
        }
    }

    SettingsRow {
        label: I18n.t("SELECTION")

        ShortcutRecorder {
            id: selectionRecorder
            width: parent.width
            actionId: "translateSelection"
            registrar: section.shortcutRegistrar
            hotkeysSupported: section.hotkeysSupported
            onEdited: section.edited()
        }
    }

    Text {
        width: parent.width
        leftPadding: section.fieldColumnX
        visible: section.hotkeysSupported && section.hotkeyError.length > 0
        text: I18n.t(section.hotkeyError)
        color: ThemeColors.error
        font.pixelSize: section.fontSizeHint
        wrapMode: Text.WordWrap
        lineHeight: 1.3
    }

    SettingsRow {
        label: I18n.t("SCREENSHOT")

        ShortcutRecorder {
            id: screenshotRecorder
            width: parent.width
            actionId: "translateScreenshot"
            registrar: section.shortcutRegistrar
            hotkeysSupported: section.hotkeysSupported
            onEdited: section.edited()
        }
    }

    Text {
        width: parent.width
        leftPadding: section.fieldColumnX
        visible: section.hotkeysSupported && section.screenshotHotkeyError.length > 0
        text: I18n.t(section.screenshotHotkeyError)
        color: ThemeColors.error
        font.pixelSize: section.fontSizeHint
        wrapMode: Text.WordWrap
        lineHeight: 1.3
    }

    // Wayland CLI command card.
    Rectangle {
        width: parent.width
        visible: !section.hotkeysSupported
        height: visible ? waylandColumn.implicitHeight + 20 : 0
        radius: 8
        color: ThemeColors.infoBg
        border.width: 1
        border.color: ThemeColors.accentBorder

        Column {
            id: waylandColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 7

            Text {
                width: parent.width
                text: I18n.t("Global hotkeys aren't available on Wayland. Bind shortcuts in your desktop settings to run these commands:")
                color: ThemeColors.infoText
                font.pixelSize: section.fontSizeHint
                wrapMode: Text.WordWrap
                lineHeight: 1.35
            }

            Rectangle {
                width: parent.width
                height: 28
                radius: 6
                color: ThemeColors.fieldColor
                border.width: 1
                border.color: ThemeColors.border

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 9
                    anchors.right: selectionCopy.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: "TransAI --translate-selection"
                    color: ThemeColors.secondaryForeground
                    font.pixelSize: 12
                    font.family: "monospace"
                    elide: Text.ElideRight
                }

                Text {
                    id: selectionCopy
                    anchors.right: parent.right
                    anchors.rightMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    text: selectionCopyFeedback.running ? I18n.t("Copied ✓") : I18n.t("Copy command")
                    color: selectionCopyFeedback.running ? ThemeColors.success
                         : (selectionCopyArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground)
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    Accessible.role: Accessible.Button
                    Accessible.name: I18n.t("Copy command")
                    Accessible.onPressAction: selectionCopyArea.clicked(null)

                    MouseArea {
                        id: selectionCopyArea
                        anchors.fill: parent
                        anchors.margins: -4
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            clipboard.setText("TransAI --translate-selection")
                            selectionCopyFeedback.restart()
                        }
                    }
                    Timer { id: selectionCopyFeedback; interval: 1500 }
                }
            }

            Rectangle {
                width: parent.width
                height: 28
                radius: 6
                color: ThemeColors.fieldColor
                border.width: 1
                border.color: ThemeColors.border

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 9
                    anchors.right: screenshotCopy.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: "TransAI --translate-screenshot"
                    color: ThemeColors.secondaryForeground
                    font.pixelSize: 12
                    font.family: "monospace"
                    elide: Text.ElideRight
                }

                Text {
                    id: screenshotCopy
                    anchors.right: parent.right
                    anchors.rightMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    text: screenshotCopyFeedback.running ? I18n.t("Copied ✓") : I18n.t("Copy command")
                    color: screenshotCopyFeedback.running ? ThemeColors.success
                         : (screenshotCopyArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground)
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    Accessible.role: Accessible.Button
                    Accessible.name: I18n.t("Copy command")
                    Accessible.onPressAction: screenshotCopyArea.clicked(null)

                    MouseArea {
                        id: screenshotCopyArea
                        anchors.fill: parent
                        anchors.margins: -4
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            clipboard.setText("TransAI --translate-screenshot")
                            screenshotCopyFeedback.restart()
                        }
                    }
                    Timer { id: screenshotCopyFeedback; interval: 1500 }
                }
            }
        }
    }

    Text {
        visible: !section.hotkeysSupported && !globalClickMonitor.available
        width: parent.width
        text: I18n.t("Click-outside-to-hide is unavailable: TransAI can't read the pointer devices (/dev/input). See docs/hyprland-integration.md for the udev rule.")
        color: ThemeColors.mutedForeground
        font.pixelSize: section.fontSizeHint
        wrapMode: Text.WordWrap
        lineHeight: 1.35
    }
}
