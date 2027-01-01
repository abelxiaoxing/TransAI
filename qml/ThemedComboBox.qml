import QtQuick
import QtQuick.Controls
import QtQuick.Window

// Shared dark-theme ComboBox used by both the main toolbar (compact: true) and
// the settings page (compact: false).
ComboBox {
    id: control

    property bool compact: false
    property int popupMinWidth: compact ? 132 : 0
    readonly property var _hostWindow: Window.window

    padding: 0
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0

    implicitHeight: compact ? 26 : 34
    height: implicitHeight
    implicitWidth: compact
        ? Math.max(58, Math.ceil(labelMetrics.implicitWidth) + 34)
        : 160
    font.pixelSize: compact ? 12 : 13
    font.weight: compact ? Font.Medium : Font.Normal
    hoverEnabled: true

    Text {
        id: labelMetrics
        visible: false
        text: control.displayText
        font: control.font
    }

    background: Rectangle {
        color: control.compact
            ? (control.popup.opened ? ThemeColors.controlDown
               : (control.hovered ? ThemeColors.controlHover : "transparent"))
            : (control.hovered || control.popup.opened ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor)
        radius: control.compact ? 6 : 8
        border.width: control.compact ? (control.popup.opened ? 1 : 0) : 1
        border.color: control.popup.opened ? ThemeColors.borderActive
                    : (control.hovered ? ThemeColors.borderStrong : ThemeColors.border)
        Behavior on color { ColorAnimation { duration: 120 } }
        Behavior on border.color { ColorAnimation { duration: 120 } }
    }

    contentItem: Text {
        text: control.displayText
        color: control.compact
            ? (control.hovered || control.popup.opened ? ThemeColors.foreground : ThemeColors.secondaryForeground)
            : ThemeColors.foreground
        font: control.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        leftPadding: control.compact ? 8 : 11
        rightPadding: control.compact ? 22 : 30
    }

    indicator: VectorIcon {
        x: control.width - width - (control.compact ? 6 : 10)
        y: (control.height - height) / 2
        width: control.compact ? 12 : 13
        height: control.compact ? 12 : 13
        name: control.popup.opened ? "chevron-up" : "chevron-down"
        color: control.hovered || control.popup.opened ? ThemeColors.foreground : ThemeColors.mutedForeground
    }

    delegate: ItemDelegate {
        width: ListView.view ? ListView.view.width : control.width
        height: 30
        highlighted: control.highlightedIndex === index

        contentItem: Row {
            spacing: 8
            leftPadding: 8
            rightPadding: 8

            Rectangle {
                width: 5
                height: 5
                radius: 2.5
                anchors.verticalCenter: parent.verticalCenter
                color: control.currentIndex === index ? ThemeColors.accent : "transparent"
            }

            Text {
                width: Math.max(0, parent.width - 29)
                anchors.verticalCenter: parent.verticalCenter
                text: modelData
                color: control.currentIndex === index ? ThemeColors.foreground : ThemeColors.secondaryForeground
                font.pixelSize: 13
                font.weight: control.currentIndex === index ? Font.DemiBold : Font.Normal
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        background: Rectangle {
            color: control.highlightedIndex === index ? ThemeColors.rowHighlightColor : "transparent"
            radius: 6
        }
    }

    popup: Popup {
        id: comboPopup
        property bool openUpward: false
        property real listMaxHeight: 280

        y: openUpward ? -implicitHeight - 5 : control.height + 5
        width: Math.max(control.width, control.popupMinWidth)
        implicitHeight: Math.min(contentItem.implicitHeight + 10, listMaxHeight)
        padding: 5

        onAboutToShow: {
            const pos = control.mapToItem(null, 0, 0)
            const win = control._hostWindow
            const winHeight = win ? win.height : 460
            const below = winHeight - pos.y - control.height - 10
            const above = pos.y - 10
            const desired = Math.min(contentItem.implicitHeight + 10, 280)
            openUpward = below < desired && above > below
            const available = Math.max(72, openUpward ? above : below)
            listMaxHeight = Math.min(280, available)
        }

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
        }

        background: Rectangle {
            color: ThemeColors.surfaceElevated
            radius: 10
            border.width: 1
            border.color: ThemeColors.popupBorder

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: parent.radius
                anchors.rightMargin: parent.radius
                height: 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 0.18; color: ThemeColors.glassGlint }
                    GradientStop { position: 0.72; color: ThemeColors.hairline }
                    GradientStop { position: 1; color: "transparent" }
                }
            }
        }
    }
}
