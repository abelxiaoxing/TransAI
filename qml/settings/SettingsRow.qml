import QtQuick
import ".."

// Single-row setting layout: restrained left label + control aligned at fieldColumnX.
Item {
    id: settingsRow

    readonly property real fieldColumnX: I18n.isChinese ? 88 : 114

    property string label: ""
    default property alias contentData: contentArea.data
    width: parent ? parent.width : 0
    implicitHeight: Math.max(rowLabel.implicitHeight, contentArea.childrenRect.height)
    height: implicitHeight

    Text {
        id: rowLabel
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: contentArea.anchors.leftMargin - 10
        text: settingsRow.label
        color: ThemeColors.mutedForeground
        font.pixelSize: 12
        font.weight: Font.Medium
        font.letterSpacing: 0.3
        elide: Text.ElideRight
    }

    Item {
        id: contentArea
        anchors.left: parent.left
        anchors.leftMargin: Math.max(settingsRow.fieldColumnX, Math.min(rowLabel.implicitWidth + 14, 132))
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        height: childrenRect.height
    }
}
