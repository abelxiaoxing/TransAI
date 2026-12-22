import QtQuick
import ".."

// Compact graphite-themed toggle switch matching ThemeColors.
Item {
    id: control

    property bool checked: false
    property string accessibleLabel: ""

    signal toggled(bool newChecked)

    implicitWidth: 36
    implicitHeight: 20
    width: implicitWidth
    height: implicitHeight
    opacity: enabled ? 1.0 : 0.45

    Accessible.role: Accessible.CheckBox
    Accessible.name: accessibleLabel
    Accessible.checked: checked
    Accessible.onPressAction: if (enabled) mouseArea.clicked(null)

    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: control.checked
            ? (mouseArea.containsMouse && control.enabled ? ThemeColors.accentHover : ThemeColors.accent)
            : (mouseArea.containsMouse && control.enabled ? ThemeColors.surfaceHover : ThemeColors.fieldColor)
        border.width: control.checked ? 0 : 1
        border.color: mouseArea.containsMouse && control.enabled ? ThemeColors.borderStrong : ThemeColors.border

        Behavior on color { ColorAnimation { duration: 140 } }

        Rectangle {
            id: thumb
            width: 14
            height: 14
            radius: 7
            anchors.verticalCenter: parent.verticalCenter
            x: control.checked ? (parent.width - width - 3) : 3
            color: control.checked ? ThemeColors.accentForeground : ThemeColors.secondaryForeground

            Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        enabled: control.enabled
        cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            control.checked = !control.checked
            control.toggled(control.checked)
        }
    }
}
