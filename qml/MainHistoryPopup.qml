import QtQuick
import QtQuick.Controls
import "."

// Recent-translations popup (newest first). Lives in the window scene like any
// other in-window popup, so main.qml's click-outside logic treats it as inside.
Popup {
    id: popup

    signal entryActivated(var entry)
    property bool clearFailed: false
    // Timestamp of the last close so clicking the toggle button while open
    // (which closes on press via CloseOnPressOutside) does not immediately
    // re-open the popup on release.
    property double closedAt: 0
    onClosed: {
        clearFailed = false
        closedAt = Date.now()
    }

    x: 10
    y: 44
    width: parent ? parent.width - 20 : 0
    height: Math.min(parent ? parent.height - 60 : 0, contentColumn.implicitHeight + 20)
    padding: 10
    modal: false
    dim: false

    background: Rectangle {
        radius: 10
        color: ThemeColors.surfaceElevated
        border.width: 1
        border.color: ThemeColors.popupBorder
    }

    contentItem: Column {
        id: contentColumn
        spacing: 8

        Item {
            width: contentColumn.width
            height: 24

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 2
                anchors.verticalCenter: parent.verticalCenter
                text: I18n.t("History")
                color: ThemeColors.foreground
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            Rectangle {
                id: clearChip
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: translationHistory.entries.length > 0
                height: 22
                width: clearText.implicitWidth + 14
                radius: 6
                color: clearArea.containsMouse ? ThemeColors.errorBg : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Clear")
                Accessible.onPressAction: clearArea.clicked(null)

                Text {
                    id: clearText
                    anchors.centerIn: parent
                    text: I18n.t("Clear")
                    color: clearArea.containsMouse ? ThemeColors.error : ThemeColors.mutedForeground
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: clearArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: popup.clearFailed = !translationHistory.clear()
                }
            }
        }

        Rectangle {
            width: contentColumn.width
            height: 1
            color: ThemeColors.border
        }

        Text {
            id: clearError
            visible: popup.clearFailed
            width: contentColumn.width
            text: I18n.t("Could not clear history. Check disk space and file permissions.")
            color: ThemeColors.error
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        Text {
            visible: translationHistory.entries.length === 0
            width: contentColumn.width
            horizontalAlignment: Text.AlignHCenter
            text: I18n.t("No history yet")
            color: ThemeColors.subtleForeground
            font.pixelSize: 12
            topPadding: 20
            bottomPadding: 20
        }

        ListView {
            id: entryList
            visible: translationHistory.entries.length > 0
            width: contentColumn.width
            // Reserve the header, separator and optional wrapped error even
            // when the translator is at its compact minimum height.
            height: Math.min(contentHeight, popup.parent ? Math.max(0, popup.parent.height - 121
                        - (clearError.visible ? clearError.height + contentColumn.spacing : 0)) : contentHeight)
            clip: true
            spacing: 5
            boundsBehavior: Flickable.StopAtBounds
            model: translationHistory.entries

            ScrollBar.vertical: ScrollBar {
                id: historyScrollBar
                policy: entryList.contentHeight > entryList.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                width: 6
                padding: 1
                background: Item {}
                contentItem: Rectangle {
                    implicitWidth: 4
                    radius: 2
                    color: historyScrollBar.pressed || historyScrollBar.hovered
                        ? ThemeColors.scrollbarThumbHover
                        : ThemeColors.scrollbarThumb
                }
            }

            delegate: Rectangle {
                required property var modelData
                width: entryList.width
                height: entryColumn.implicitHeight + 16
                radius: 8
                color: entryArea.containsMouse ? ThemeColors.surfaceHover : ThemeColors.panelColor
                border.width: 1
                border.color: entryArea.containsMouse ? ThemeColors.borderStrong : ThemeColors.border
                Behavior on color { ColorAnimation { duration: 100 } }

                Column {
                    id: entryColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 3

                    Row {
                        width: parent.width
                        spacing: 5

                        VectorIcon {
                            visible: modelData.type === "screenshot"
                            width: 12
                            height: 12
                            anchors.verticalCenter: parent.verticalCenter
                            name: "image"
                            color: ThemeColors.accent
                        }

                        Text {
                            width: modelData.type === "screenshot" ? parent.width - 17 : parent.width
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            text: modelData.type === "screenshot"
                                  ? (modelData.source.length > 0
                                     ? I18n.t("[Screenshot]") + " " + modelData.source.replace(/\s+/g, " ")
                                     : I18n.t("[Screenshot]"))
                                  : modelData.source.replace(/\s+/g, " ")
                            color: ThemeColors.mutedForeground
                            font.pixelSize: 12
                        }
                    }

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                        lineHeight: 1.35
                        text: modelData.result
                        color: ThemeColors.foreground
                        font.pixelSize: 13
                    }
                }

                MouseArea {
                    id: entryArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: popup.entryActivated(modelData)
                }
            }
        }
    }
}
