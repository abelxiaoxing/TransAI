import QtQuick
import ".."

// Settings-page card container: clean graphite surface with subtle header
// typography and vertically-stacked SettingsRow body.
Rectangle {
    id: card

    readonly property color accent: ThemeColors.accent
    readonly property color accentHover: ThemeColors.accentHover
    readonly property color accentPurple: ThemeColors.accentPurple
    readonly property color foreground: ThemeColors.foreground
    readonly property color cardColor: ThemeColors.cardColor
    readonly property int fontSizeLarge: 13
    readonly property real radiusLarge: 10
    // Shared control-column alignment across all SettingsRow entries.
    readonly property real fieldColumnX: I18n.isChinese ? 88 : 114

    width: parent ? parent.width : 0
    height: cardColumn.height + 24
    radius: radiusLarge
    color: cardColor
    border.width: 1
    border.color: ThemeColors.border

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
            height: childrenRect.height
        }
    }
}
