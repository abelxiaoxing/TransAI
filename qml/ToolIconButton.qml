import QtQuick
import QtQuick.Controls

// Compact monochrome toolbar / action icon button (28x28 default).
// Uses VectorIcon for crisp zero-dependency line icons and exposes a semantic
// `text` property (used for accessibility, tooltip fallback, and UI tests).
Item {
    id: control

    property string iconName: ""
    property int iconSize: 15
    property real strokeWidth: 1.85
    property color iconColor: ThemeColors.mutedForeground
    property color hoverColor: ThemeColors.foreground
    property color activeColor: ThemeColors.accent
    property color hoverBg: ThemeColors.controlHover
    property color pressedBg: ThemeColors.controlDown
    property color activeBg: ThemeColors.accentSoft
    property bool active: false
    property bool dangerHover: false
    property string text: ""
    property string tooltipText: ""
    property real cornerRadius: Math.min(width, height) / 2

    signal clicked()

    implicitWidth: 28
    implicitHeight: 28
    width: implicitWidth
    height: implicitHeight
    opacity: enabled ? 1.0 : 0.36

    Accessible.role: Accessible.Button
    Accessible.name: control.text.length > 0 ? control.text : control.tooltipText
    Accessible.onPressAction: if (control.enabled) control.clicked()

    Rectangle {
        anchors.fill: parent
        radius: control.cornerRadius
        color: !control.enabled ? "transparent"
             : (mouseArea.pressed ? control.pressedBg
                : (mouseArea.containsMouse ? (control.dangerHover ? ThemeColors.errorBg : control.hoverBg)
                   : (control.active ? control.activeBg : "transparent")))
        border.width: 1
        border.color: control.active ? ThemeColors.accentBorder
                                     : mouseArea.containsMouse ? ThemeColors.borderStrong : "transparent"
        Behavior on border.color { ColorAnimation { duration: 100 } }
        scale: mouseArea.pressed && control.enabled ? 0.93 : 1.0

        Behavior on color { ColorAnimation { duration: 110 } }
        Behavior on scale { NumberAnimation { duration: 90 } }

        VectorIcon {
            anchors.centerIn: parent
            name: control.iconName
            width: control.iconSize
            height: control.iconSize
            strokeWidth: control.strokeWidth
            color: !control.enabled ? ThemeColors.subtleForeground
                 : (control.active ? control.activeColor
                    : (mouseArea.containsMouse
                       ? (control.dangerHover ? ThemeColors.error : control.hoverColor)
                       : control.iconColor))
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        enabled: control.enabled
        hoverEnabled: true
        cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: control.clicked()
    }

    ToolTip {
        id: tip
        visible: mouseArea.containsMouse && (control.tooltipText.length > 0 || control.text.length > 0)
        delay: 480
        text: control.tooltipText.length > 0 ? control.tooltipText : control.text
        padding: 6
        leftPadding: 8
        rightPadding: 8
        contentItem: Text {
            text: tip.text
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
