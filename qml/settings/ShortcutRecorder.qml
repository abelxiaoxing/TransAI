import QtQuick
import QtQuick.Controls
import ".."

// Self-contained shortcut recorder with crisp tactile keycap chips.
Rectangle {
    id: recorder

    readonly property int fontSizeHint: 11
    readonly property int fontSizeSmall: 12
    readonly property real cornerRadius: 8

    property string shortcut: ""
    property string actionId: ""
    property QtObject registrar: null
    property string errorText: ""
    property string beforeRecording: ""
    property bool recordingAccepted: false
    property bool hotkeysSupported: true
    signal edited()

    function keyNameFromEvent(event) {
        if ((event.key >= Qt.Key_A && event.key <= Qt.Key_Z)
            || (event.key >= Qt.Key_0 && event.key <= Qt.Key_9)) {
            return String.fromCharCode(event.key)
        }
        if (event.key >= Qt.Key_F1 && event.key <= Qt.Key_F12) {
            return "F" + (event.key - Qt.Key_F1 + 1)
        }
        return ""
    }

    function shortcutFromEvent(event) {
        var parts = []
        if (event.modifiers & Qt.ControlModifier) {
            parts.push("Ctrl")
        }
        if (event.modifiers & Qt.MetaModifier) {
            parts.push("Meta")
        }
        if (event.modifiers & Qt.AltModifier) {
            parts.push("Alt")
        }
        if (event.modifiers & Qt.ShiftModifier) {
            parts.push("Shift")
        }

        var keyName = keyNameFromEvent(event)
        if (keyName.length === 0) {
            return ""
        }

        var isFunctionKey = keyName.charAt(0) === "F"
        if (parts.length === 0 && !isFunctionKey) {
            return ""
        }
        return parts.length > 0 ? parts.join("+") + "+" + keyName : keyName
    }

    height: 36
    color: activeFocus ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
    radius: recorder.cornerRadius
    border.width: 1
    border.color: activeFocus ? ThemeColors.borderActive
                : (recorderHover.containsMouse && hotkeysSupported ? ThemeColors.borderStrong : ThemeColors.border)
    opacity: hotkeysSupported ? 1.0 : 0.48

    Accessible.role: Accessible.Button
    Accessible.name: recorder.shortcut.length > 0 ? recorder.shortcut : I18n.t("Click to record a shortcut")
    Accessible.onPressAction: if (recorder.hotkeysSupported) { recorder.forceActiveFocus() }

    onActiveFocusChanged: {
        if (activeFocus) {
            beforeRecording = shortcut
            recordingAccepted = false
            errorText = ""
            if (beforeRecording.length > 0 && registrar !== null) {
                registrar.setShortcut(actionId, "")
            }
        } else if (!recordingAccepted && beforeRecording.length > 0 && registrar !== null) {
            registrar.setShortcut(actionId, beforeRecording)
        }
    }

    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on border.color { ColorAnimation { duration: 120 } }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: 9
        anchors.right: parent.right
        anchors.rightMargin: recorder.activeFocus ? 82 : (recorderClear.visible ? 32 : 10)
        anchors.verticalCenter: parent.verticalCenter
        spacing: 5
        clip: true

        Repeater {
            model: !recorder.activeFocus && recorder.shortcut.length > 0 ? recorder.shortcut.split("+") : []

            delegate: Rectangle {
                height: 22
                width: chipText.implicitWidth + 14
                radius: 5
                color: ThemeColors.surfaceHover
                border.width: 1
                border.color: ThemeColors.borderStrong

                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: modelData
                    color: ThemeColors.foreground
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
            }
        }

        Text {
            visible: recorder.shortcut.length === 0 && !recorder.activeFocus
            text: recorder.hotkeysSupported ? I18n.t("Click to record a shortcut") : I18n.t("Unavailable on this platform")
            color: ThemeColors.subtleForeground
            font.pixelSize: recorder.fontSizeSmall
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            visible: recorder.activeFocus
            text: I18n.t("Press keys…")
            color: ThemeColors.accent
            font.pixelSize: recorder.fontSizeSmall
            font.weight: Font.Medium
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Text {
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        visible: recorder.activeFocus
        text: I18n.t("Esc to cancel")
        color: ThemeColors.subtleForeground
        font.pixelSize: recorder.fontSizeHint
    }

    Keys.onPressed: (event) => {
        if (!recorder.activeFocus) {
            return
        }

        if (event.key === Qt.Key_Escape) {
            recorder.focus = false
            event.accepted = true
            return
        }

        var shortcut = shortcutFromEvent(event)
        if (shortcut.length > 0) {
            if (recorder.registrar !== null && recorder.registrar.setShortcut(recorder.actionId, shortcut) === false) {
                var reason = recorder.registrar.lastError !== undefined ? recorder.registrar.lastError : ""
                recorder.errorText = reason.length > 0 ? reason
                    : I18n.t("Couldn't register '%1'. It may be reserved by the system or another app.", shortcut)
                if (recorder.beforeRecording.length > 0) {
                    recorder.registrar.setShortcut(recorder.actionId, recorder.beforeRecording)
                }
                recorder.focus = false
                event.accepted = true
                return
            }
            recorder.recordingAccepted = true
            recorder.errorText = ""
            recorder.shortcut = shortcut
            recorder.edited()
            recorder.focus = false
        }
        event.accepted = true
    }

    MouseArea {
        id: recorderHover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: recorder.hotkeysSupported ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            if (recorder.hotkeysSupported) {
                recorder.forceActiveFocus()
            }
        }
    }

    ToolIconButton {
        id: recorderClear
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        visible: recorder.hotkeysSupported && !recorder.activeFocus && recorder.shortcut.length > 0
        width: 24
        height: 24
        iconSize: 11
        iconName: "close"
        dangerHover: true
        text: I18n.t("Clear")
        tooltipText: I18n.t("Clear")
        onClicked: {
            if (recorder.registrar !== null) {
                recorder.registrar.setShortcut(recorder.actionId, "")
            }
            recorder.errorText = ""
            recorder.shortcut = ""
            recorder.edited()
        }
    }
}
