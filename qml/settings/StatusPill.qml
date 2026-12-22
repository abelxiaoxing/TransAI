import QtQuick
import ".."

// Compact status chip (colored dot + label) used in the settings top bar.
Rectangle {
    id: pill

    property string label: ""
    property color dotColor: ThemeColors.accent
    implicitWidth: pillText.implicitWidth + 26
    width: implicitWidth
    height: 22
    radius: 11
    color: ThemeColors.chipBg
    border.width: 1
    border.color: ThemeColors.chipBorder

    Rectangle {
        width: 6
        height: 6
        radius: 3
        anchors.left: parent.left
        anchors.leftMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        color: pill.dotColor
    }

    Text {
        id: pillText
        anchors.left: parent.left
        anchors.leftMargin: 18
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: pill.label
        color: ThemeColors.mutedForeground
        font.pixelSize: 11
        font.weight: Font.Medium
        elide: Text.ElideRight
    }
}
