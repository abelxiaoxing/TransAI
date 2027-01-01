import QtQuick
import ".."

// Shared glass cards keep the settings fields aligned across sections.
GlassSurface {
    id: card

    readonly property color accent: ThemeColors.accent
    readonly property color accentHover: ThemeColors.accentHover
    readonly property color accentPurple: ThemeColors.accentPurple
    readonly property color foreground: ThemeColors.foreground
    readonly property int fontSizeLarge: 13
    // Shared control-column alignment across all SettingsRow entries.
    readonly property real fieldColumnX: I18n.isChinese ? 88 : 114

    width: parent ? parent.width : 0
    implicitHeight: cardColumn.implicitHeight + 24
    height: implicitHeight

    default property alias contentData: bodyColumn.data
    property string title: ""

    Column {
        id: cardColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 12
        spacing: 10

        Item {
            id: cardHeader
            width: parent.width
            height: Math.max(18, titleText.implicitHeight)

            Text {
                id: titleText
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: card.title
                color: ThemeColors.secondaryForeground
                font.pixelSize: 13
                font.weight: Font.DemiBold
                font.letterSpacing: 0.3
            }
        }

        Rectangle {
            width: parent.width
            height: 1
            color: ThemeColors.hairline
        }

        Column {
            id: bodyColumn
            width: parent.width
            spacing: 9
        }
    }
}
